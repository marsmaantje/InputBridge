#include "UI/DiagnosticsPanel.h"

#include "Network/NetworkDebugIndex.h"
#include "Network/NetworkMessageStore.h"
#include "Network/OSCServer.h"
#include "Network/WebSocketServer.h"
#include "Preferences/Preferences.h"
#include "Utils/XdgDirs.h"

#include "imgui.h"
#include <SDL3/SDL_clipboard.h>

#include <algorithm>
#include <cstring>
#include <fstream>
#include <map>
#include <optional>
#include <sstream>
#include <string>

using namespace NetDebug;

namespace {

constexpr const char* kPrefCapture = "NetDebugCapture";
constexpr const char* kPrefKeep    = "NetDebugKeepCapturing";
constexpr const char* kPrefSideBySide = "NetDebugSideBySide";

bool  s_loaded       = false;
bool  s_capture      = true;   // user switch on the page
bool  s_keepInBackground = false;
bool  s_sideBySide   = false;
char  s_filter[96]   = "";
bool  s_onlyUnknown  = false;
bool  s_changingOnly = false;
int   s_sort         = 0;      // 0 first seen (rows never move), 1 name, 2 last change
std::string s_selectedKey;
std::string s_status;

// Index of known paths, rebuilt twice a second.
PathIndex s_index;
uint64_t  s_indexBuiltMs = 0;
std::string s_indexOscDef, s_indexWsDef;
std::vector<int> s_indexTargets;

// Colours chosen to stay readable on the dark and on the light theme; the text
// badge carries the same information for readers who cannot tell them apart.
ImVec4 StateColor(MatchState s) {
    switch (s) {
    case MatchState::Active:        return ImVec4(0.15f, 0.65f, 0.30f, 1.f);
    case MatchState::InactiveKnown: return ImVec4(0.85f, 0.50f, 0.05f, 1.f);
    default:                        return ImVec4(0.85f, 0.20f, 0.20f, 1.f);
    }
}

void EnsureLoaded(PreferencesManager& prefs) {
    if (s_loaded) return;
    s_capture = prefs.GetBool(kPrefCapture, true);
    s_keepInBackground = prefs.GetBool(kPrefKeep, false);
    s_sideBySide = prefs.GetBool(kPrefSideBySide, false);
    s_loaded = true;
}

void RefreshIndex(const std::vector<int>& targets, uint64_t now) {
    const std::string oscDef = OSCServer::GetInstance().GetInputDefinitionId();
    const std::string wsDef  = WebSocketServer::GetInstance().GetInputDefinitionId();
    const bool stale = (now - s_indexBuiltMs) > 500 || oscDef != s_indexOscDef || wsDef != s_indexWsDef ||
                       targets != s_indexTargets;
    if (!stale) return;
    s_index = BuildPathIndex(oscDef, wsDef, targets);
    s_indexBuiltMs = now;
    s_indexOscDef = oscDef;
    s_indexWsDef = wsDef;
    s_indexTargets = targets;
}

std::string EntryKey(const Entry& e) {
    return PeerGroupLabel(e) + "\x1f" + e.path;
}

// OSC rows whose arguments are all booleans (type tags T and F). Their history holds
// only 0 and 1, one entry per change.
bool IsBoolRow(const Entry& e) {
    if (e.transport != Transport::Osc || e.types.empty()) return false;
    for (const char tag : e.types)
        if (tag != 'T' && tag != 'F') return false;
    return true;
}
constexpr std::size_t kBoolGraphSamples = 12;

std::string ValueText(const Entry& e) {
    std::string v;
    for (std::size_t i = 0; i < e.args.size(); ++i) {
        if (i) v += ", ";
        v += e.args[i];
    }
    return v;
}

std::string AgeText(uint64_t now, uint64_t then) {
    const double s = static_cast<double>(now - then) / 1000.0;
    char buf[32];
    if (s < 10.0) std::snprintf(buf, sizeof(buf), "%.1f s", s);
    else          std::snprintf(buf, sizeof(buf), "%.0f s", s);
    return buf;
}

// Ready-to-send test message for the detail view and the Copy button.
std::string TestMessage(const Entry& e, int oscPort, int wsPort) {
    if (e.transport == Transport::Osc) {
        std::string s = "oscsend localhost " + std::to_string(oscPort) + " " + e.path + " " + e.types;
        // T, F, N and I carry their value in the tag, so oscsend takes no argument for them.
        for (std::size_t i = 0; i < e.args.size(); ++i)
            if (i >= e.types.size() || std::strchr("TFNI", e.types[i]) == nullptr) s += " " + e.args[i];
        return s;
    }
    (void)wsPort;
    return e.args.empty() ? std::string("{}") : e.args[0];
}

enum class View { OscSend, OscReceive, WsSend, WsReceive };

struct Row {
    const Entry* e;
    Classification cls;
    bool classified;
};

bool InView(const Entry& e, const Classification* cls, View v) {
    bool inView = false;
    switch (v) {
    case View::OscSend:    inView = e.transport == Transport::Osc       && e.direction == Direction::Out; break;
    case View::OscReceive: inView = e.transport == Transport::Osc       && e.direction == Direction::In;  break;
    case View::WsSend:     inView = e.transport == Transport::WebSocket && e.direction == Direction::Out; break;
    case View::WsReceive:  inView = e.transport == Transport::WebSocket && e.direction == Direction::In;  break;
    }
    if (!inView) return false;
    // "Unknown only" applies to the receive tabs; sent rows have no state and stay visible.
    if (s_onlyUnknown && e.direction == Direction::In && !(cls && cls->state == MatchState::Unknown)) return false;
    return true;
}

bool Passes(const Entry& e, uint64_t now) {
    if (s_changingOnly && (now - e.lastChangeMs) > 2000) return false;
    if (s_filter[0]) {
        std::string hay = PeerGroupLabel(e) + " " + e.path;
        auto lower = [](std::string s) { std::transform(s.begin(), s.end(), s.begin(), ::tolower); return s; };
        if (lower(hay).find(lower(s_filter)) == std::string::npos) return false;
    }
    return true;
}

std::string BuildReport(const std::vector<Entry>& all, uint64_t now) {
    std::ostringstream os;
    os << "InputBridge network debug, " << all.size() << " rows\n";
    for (const Entry& e : all) {
        os << PeerGroupLabel(e) << "  " << e.path << "  [" << DataTypeLabel(e) << "]  " << ValueText(e)
           << "  changes=" << e.changeCount << " rate=" << e.ratePerSec << "/s last=" << AgeText(now, e.lastSeenMs) << " ago";
        if (e.direction == Direction::In) {
            std::optional<int> id;
            if (e.hasFirstInt) id = e.firstInt;
            const Classification c = ClassifyReceived(s_index, e.transport, e.path, id);
            os << "  " << StateBadge(c.state) << " (" << c.reason << ")";
        }
        os << '\n';
    }
    return os.str();
}

void DrawToolbar(PreferencesManager& prefs, Store& store, const std::vector<Entry>& all, uint64_t now) {
    if (ImGui::Checkbox("Capture", &s_capture)) prefs.SetBool(kPrefCapture, s_capture);
    ImGui::SetItemTooltip("Record OSC and WebSocket messages.");

    ImGui::SameLine();
    bool paused = store.IsPaused();
    if (ImGui::Checkbox("Pause", &paused)) store.SetPaused(paused);
    ImGui::SetItemTooltip("Freeze the table.");

    ImGui::SameLine();
    if (ImGui::Button("Clear")) { store.Clear(); s_selectedKey.clear(); }

    ImGui::SameLine();
    if (ImGui::Button("Copy table")) {
        SDL_SetClipboardText(BuildReport(all, now).c_str());
        s_status = "Copied " + std::to_string(all.size()) + " rows to the clipboard.";
    }
    ImGui::SameLine();
    if (ImGui::Button("Save to file")) {
        const std::string path = XdgDirs::dataDir() + "network_debug.txt";
        std::ofstream out(path, std::ios::binary);
        if (out) { out << BuildReport(all, now); s_status = "Saved to " + path; }
        else     { s_status = "Could not write " + path; }
    }

    ImGui::SetNextItemWidth(180.f);
    ImGui::InputTextWithHint("##netfilter", "Filter by client or path", s_filter, sizeof(s_filter));

    ImGui::SameLine();
    ImGui::Checkbox("Unknown only", &s_onlyUnknown);
    ImGui::SetItemTooltip("Received only: show unhandled messages.");
    ImGui::SameLine();
    ImGui::Checkbox("Changing only", &s_changingOnly);
    ImGui::SetItemTooltip("Show rows changed in the last 2 s.");

    ImGui::SameLine();
    ImGui::SetNextItemWidth(150.f);
    const char* sorts[] = {"Sort: first seen", "Sort: name", "Sort: last change"};
    ImGui::Combo("##netsort", &s_sort, sorts, IM_ARRAYSIZE(sorts));

    if (ImGui::Checkbox("Keep capturing when this page is closed", &s_keepInBackground))
        prefs.SetBool(kPrefKeep, s_keepInBackground);
    ImGui::SetItemTooltip("Keep recording on other pages.");

    if (ImGui::Checkbox("Side by side", &s_sideBySide)) prefs.SetBool(kPrefSideBySide, s_sideBySide);
    ImGui::SetItemTooltip("Show send and receive together.");
}

void DrawDetail(const std::vector<Entry>& all, int oscPort, int wsPort) {
    if (s_selectedKey.empty()) return;
    const Entry* sel = nullptr;
    for (const Entry& e : all) if (EntryKey(e) == s_selectedKey) { sel = &e; break; }
    if (!sel) { s_selectedKey.clear(); return; }

    // A modal over the table. The fixed ID keeps it open while the values update.
    constexpr const char* kPopup = "Message details###netdetail";
    if (!ImGui::IsPopupOpen(kPopup)) ImGui::OpenPopup(kPopup);
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(520.f, 420.f), ImGuiCond_Appearing);
    bool open = true; // false once the title bar close button is used
    if (!ImGui::BeginPopupModal(kPopup, &open)) {
        if (!open) s_selectedKey.clear();
        return;
    }

    ImGui::TextWrapped("%s", sel->path.c_str());
    ImGui::TextDisabled("%s", PeerGroupLabel(*sel).c_str());
    ImGui::Text("Types: %s", DataTypeLabel(*sel).c_str());
    ImGui::Text("Messages: %llu, changes: %llu", static_cast<unsigned long long>(sel->messageCount),
                static_cast<unsigned long long>(sel->changeCount));

    if (sel->direction == Direction::In) {
        std::optional<int> id;
        if (sel->hasFirstInt) id = sel->firstInt;
        const Classification c = ClassifyReceived(s_index, sel->transport, sel->path, id);
        ImGui::TextColored(StateColor(c.state), "%s", StateBadge(c.state));
        ImGui::SameLine();
        ImGui::TextWrapped("%s", c.reason.c_str());
    }

    ImGui::TextUnformatted("Arguments:");
    for (std::size_t i = 0; i < sel->args.size(); ++i)
        ImGui::BulletText("[%zu] %s", i, sel->args[i].c_str());

    if (ImGui::Button("Copy path")) SDL_SetClipboardText(sel->path.c_str());
    ImGui::SameLine();
    if (ImGui::Button("Copy test message"))
        SDL_SetClipboardText(TestMessage(*sel, oscPort, wsPort).c_str());
    ImGui::SetItemTooltip("%s", TestMessage(*sel, oscPort, wsPort).c_str());

    ImGui::SameLine();
    if (ImGui::Button("Close") || ImGui::IsKeyPressed(ImGuiKey_Escape, false) || !open) {
        s_selectedKey.clear();
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

const char* EmptyText(View v) {
    switch (v) {
    case View::OscSend:    return "No OSC messages sent yet. Messages appear while the OSC server is running and an output is mapped.";
    case View::OscReceive: return "No OSC messages received yet.";
    case View::WsSend:     return "No WebSocket messages sent yet. Messages appear while a client is connected.";
    case View::WsReceive:  return "No WebSocket messages received yet.";
    }
    return "";
}

void DrawView(View view, const std::vector<Entry>& all, uint64_t now) {
    const bool received = (view == View::OscReceive || view == View::WsReceive);

    // Group by client label.
    std::map<std::string, std::vector<Row>> groups;
    for (const Entry& e : all) {
        Row r{&e, {}, false};
        if (e.direction == Direction::In) {
            std::optional<int> id;
            if (e.hasFirstInt) id = e.firstInt;
            r.cls = ClassifyReceived(s_index, e.transport, e.path, id);
            r.classified = true;
        }
        if (!InView(e, r.classified ? &r.cls : nullptr, view)) continue;
        if (!Passes(e, now)) continue;
        groups[PeerGroupLabel(e)].push_back(r);
    }

    ImGui::BeginChild("##netgroups", ImVec2(0, 0), false);
    if (groups.empty()) ImGui::TextDisabled("%s", EmptyText(view));

    for (auto& [label, rows] : groups) {
        std::sort(rows.begin(), rows.end(), [](const Row& a, const Row& b) {
            // "First seen" (the default) never changes for a row, so rows stay where they are
            // while their values update. Ties fall back to the path so the order is total.
            if (s_sort == 1) return a.e->path < b.e->path;
            if (s_sort == 2 && a.e->lastChangeMs != b.e->lastChangeMs) return a.e->lastChangeMs > b.e->lastChangeMs;
            if (a.e->firstSeenMs != b.e->firstSeenMs) return a.e->firstSeenMs < b.e->firstSeenMs;
            return a.e->path < b.e->path;
        });

        const std::string header = label + "  (" + std::to_string(rows.size()) + ")###grp_" + label;
        if (!ImGui::CollapsingHeader(header.c_str(), ImGuiTreeNodeFlags_DefaultOpen)) continue;

        constexpr ImGuiTableFlags flags = ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg |
                                          ImGuiTableFlags_Resizable | ImGuiTableFlags_ScrollX;
        if (!ImGui::BeginTable(("##tbl_" + label).c_str(), 8, flags)) continue;
        ImGui::TableSetupColumn("Path",    ImGuiTableColumnFlags_WidthFixed, 260.f);
        ImGui::TableSetupColumn("State",   ImGuiTableColumnFlags_WidthFixed | (received ? ImGuiTableColumnFlags_None : ImGuiTableColumnFlags_Disabled), 80.f);
        ImGui::TableSetupColumn("Types",   ImGuiTableColumnFlags_WidthFixed, 150.f);
        ImGui::TableSetupColumn("Value",   ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("Graph",   ImGuiTableColumnFlags_WidthFixed, 110.f);
        ImGui::TableSetupColumn("Changes", ImGuiTableColumnFlags_WidthFixed, 70.f);
        ImGui::TableSetupColumn("Rate",    ImGuiTableColumnFlags_WidthFixed, 70.f);
        ImGui::TableSetupColumn("Last",    ImGuiTableColumnFlags_WidthFixed, 70.f);
        ImGui::TableHeadersRow();

        for (const Row& r : rows) {
            const Entry& e = *r.e;
            ImGui::TableNextRow();
            ImGui::PushID(EntryKey(e).c_str());

            // Flash the row for a short time after a change.
            const uint64_t sinceChange = now - e.lastChangeMs;
            if (sinceChange < 400) {
                const float a = 0.35f * (1.f - static_cast<float>(sinceChange) / 400.f);
                ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg1, ImGui::GetColorU32(ImVec4(0.3f, 0.6f, 0.9f, a)));
            }

            ImGui::TableSetColumnIndex(0);
            const bool selected = (EntryKey(e) == s_selectedKey);
            if (ImGui::Selectable(e.path.c_str(), selected, ImGuiSelectableFlags_SpanAllColumns))
                s_selectedKey = selected ? std::string() : EntryKey(e);

            ImGui::TableSetColumnIndex(1);
            if (r.classified) {
                ImGui::TextColored(StateColor(r.cls.state), "%s", StateBadge(r.cls.state));
                if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", r.cls.reason.c_str());
            } else {
                ImGui::TextDisabled("sent");
            }

            ImGui::TableSetColumnIndex(2);
            ImGui::TextUnformatted(DataTypeLabel(e).c_str());

            ImGui::TableSetColumnIndex(3);
            ImGui::TextUnformatted(ValueText(e).c_str());

            ImGui::TableSetColumnIndex(4);
            if (e.history.size() >= 2) {
                // Every point of the history is a change, so a boolean that toggles draws a
                // zigzag with one tooth per sample. Showing only the latest few samples on a
                // fixed 0..1 scale gives it about the line density of the Re-point graph.
                std::size_t count = e.history.size();
                float lo = FLT_MAX, hi = FLT_MAX;
                if (IsBoolRow(e)) {
                    count = std::min(count, kBoolGraphSamples);
                    lo = 0.f; hi = 1.f;
                }
                const float* first = e.history.data() + (e.history.size() - count);
                ImGui::PlotLines("##h", first, static_cast<int>(count), 0, nullptr,
                                 lo, hi, ImVec2(-FLT_MIN, ImGui::GetTextLineHeight()));
            }

            ImGui::TableSetColumnIndex(5);
            ImGui::Text("%llu", static_cast<unsigned long long>(e.changeCount));
            ImGui::TableSetColumnIndex(6);
            if ((now - e.lastSeenMs) > 2000) ImGui::TextUnformatted("0/s");
            else                              ImGui::Text("%.0f/s", static_cast<double>(e.ratePerSec));
            ImGui::TableSetColumnIndex(7);
            ImGui::TextUnformatted(AgeText(now, e.lastSeenMs).c_str());

            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    ImGui::EndChild();
}

// Send and receive of one transport at once. The panes stack when the page is too
// narrow for two readable tables.
void DrawSideBySide(View send, View receive, const std::vector<Entry>& all, uint64_t now) {
    const ImVec2 avail = ImGui::GetContentRegionAvail();
    const ImVec2 spacing = ImGui::GetStyle().ItemSpacing;
    const bool stacked = avail.x < ImGui::GetFontSize() * 55.f;
    const ImVec2 size = stacked ? ImVec2(avail.x, (avail.y - spacing.y) * 0.5f)
                                : ImVec2((avail.x - spacing.x) * 0.5f, avail.y);

    auto pane = [&](const char* id, const char* title, View view) {
        if (ImGui::BeginChild(id, size, ImGuiChildFlags_Borders)) {
            ImGui::TextUnformatted(title);
            ImGui::Separator();
            DrawView(view, all, now);
        }
        ImGui::EndChild();
    };

    pane("##sendpane", "Send", send);
    if (!stacked) ImGui::SameLine();
    pane("##receivepane", "Receive", receive);
}

} // namespace

void DiagnosticsPanel::Tick(bool pageVisible, PreferencesManager& prefs) {
    EnsureLoaded(prefs);
    Store::Instance().SetEnabled(s_capture && (pageVisible || s_keepInBackground));
}

void DiagnosticsPanel::Draw(PreferencesManager& prefs, const std::vector<int>& hapticTargetIds) {
    EnsureLoaded(prefs);
    Store& store = Store::Instance();
    const uint64_t now = NowMs();
    RefreshIndex(hapticTargetIds, now);

    const int oscPort = OSCServer::GetInstance().GetReceivePort();
    const int wsPort  = WebSocketServer::GetInstance().GetPort();

    std::vector<Entry> all = store.Snapshot();

    DrawToolbar(prefs, store, all, now);

    ImGui::Text("OSC listens on port %d, WebSocket on port %d. %zu rows from %zu clients.", oscPort, wsPort,
                all.size(), store.PeerCount());
    if (store.DroppedCount() > 0)
        ImGui::TextColored(StateColor(MatchState::InactiveKnown),
                           "%llu rows or messages were dropped because a limit was reached (2000 rows, 64 clients). Clear to reset.",
                           static_cast<unsigned long long>(store.DroppedCount()));
    if (!store.IsEnabled())
        ImGui::TextDisabled("Capture is off. Tick Capture to record messages.");
    if (!s_status.empty()) ImGui::TextDisabled("%s", s_status.c_str());

    // Tabs: one per transport and direction, plus everything nothing handles.
    ImGui::Separator();
    struct Tab { const char* title; View view; };
    static const Tab tabs[] = {
        {"OSC send", View::OscSend}, {"OSC receive", View::OscReceive},
        {"WebSocket send", View::WsSend}, {"WebSocket receive", View::WsReceive},
    };
    if (s_sideBySide) {
        if (ImGui::BeginTabBar("##diagsplittabs")) {
            if (ImGui::BeginTabItem("OSC")) {
                DrawSideBySide(View::OscSend, View::OscReceive, all, now);
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("WebSocket")) {
                DrawSideBySide(View::WsSend, View::WsReceive, all, now);
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }
    } else if (ImGui::BeginTabBar("##diagtabs")) {
        for (const Tab& t : tabs) {
            if (ImGui::BeginTabItem(t.title)) {
                ImGui::PushID(static_cast<int>(t.view));
                DrawView(t.view, all, now);
                ImGui::PopID();
                ImGui::EndTabItem();
            }
        }
        ImGui::EndTabBar();
    }

    DrawDetail(all, oscPort, wsPort);
}