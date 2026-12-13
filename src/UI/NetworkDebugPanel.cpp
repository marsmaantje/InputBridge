#include "UI/NetworkDebugPanel.h"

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

bool  s_loaded       = false;
bool  s_capture      = true;   // user switch on the page
bool  s_keepInBackground = false;
char  s_filter[96]   = "";
int   s_dirFilter    = 0;      // 0 all, 1 in, 2 out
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
        for (const auto& a : e.args) s += " " + a;
        return s;
    }
    (void)wsPort;
    return e.args.empty() ? std::string("{}") : e.args[0];
}

struct Row {
    const Entry* e;
    Classification cls;
    bool classified;
};

bool Passes(const Entry& e, const Classification* cls, uint64_t now) {
    if (s_dirFilter == 1 && e.direction != Direction::In) return false;
    if (s_dirFilter == 2 && e.direction != Direction::Out) return false;
    if (s_onlyUnknown && !(cls && cls->state == MatchState::Unknown)) return false;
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
        os << PeerGroupLabel(e) << "  " << e.path << "  [" << e.types << "]  " << ValueText(e)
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
    ImGui::SetItemTooltip("Record OSC and WebSocket messages. Off means nothing is stored and sending costs nothing extra.");

    ImGui::SameLine();
    bool paused = store.IsPaused();
    if (ImGui::Checkbox("Pause", &paused)) store.SetPaused(paused);
    ImGui::SetItemTooltip("Freeze the rows on screen. New messages are ignored while paused.");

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
    ImGui::SetNextItemWidth(90.f);
    const char* dirs[] = {"In and out", "In only", "Out only"};
    ImGui::Combo("##netdir", &s_dirFilter, dirs, IM_ARRAYSIZE(dirs));

    ImGui::SameLine();
    ImGui::Checkbox("Unknown only", &s_onlyUnknown);
    ImGui::SameLine();
    ImGui::Checkbox("Changing only", &s_changingOnly);
    ImGui::SetItemTooltip("Hide rows whose value has not changed in the last 2 seconds.");

    ImGui::SameLine();
    ImGui::SetNextItemWidth(150.f);
    const char* sorts[] = {"Sort: first seen", "Sort: name", "Sort: last change"};
    ImGui::Combo("##netsort", &s_sort, sorts, IM_ARRAYSIZE(sorts));

    if (ImGui::Checkbox("Keep capturing when this page is closed", &s_keepInBackground))
        prefs.SetBool(kPrefKeep, s_keepInBackground);
    ImGui::SetItemTooltip("Off by default. When on, the capture keeps running on the other pages.");
}

void DrawDetail(const std::vector<Entry>& all, int oscPort, int wsPort) {
    if (s_selectedKey.empty()) return;
    const Entry* sel = nullptr;
    for (const Entry& e : all) if (EntryKey(e) == s_selectedKey) { sel = &e; break; }
    if (!sel) return;

    ImGui::Separator();
    ImGui::Text("Details: %s", sel->path.c_str());
    ImGui::TextDisabled("%s", PeerGroupLabel(*sel).c_str());
    ImGui::Text("Type string: %s", sel->types.c_str());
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
}

} // namespace

void NetworkDebugPanel::Tick(bool pageVisible, PreferencesManager& prefs) {
    EnsureLoaded(prefs);
    Store::Instance().SetEnabled(s_capture && (pageVisible || s_keepInBackground));
}

void NetworkDebugPanel::Draw(PreferencesManager& prefs, const std::vector<int>& hapticTargetIds) {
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
        if (!Passes(e, r.classified ? &r.cls : nullptr, now)) continue;
        groups[PeerGroupLabel(e)].push_back(r);
    }

    ImGui::Separator();
    const float detailH = s_selectedKey.empty() ? 0.f : ImGui::GetTextLineHeightWithSpacing() * 14.f;
    ImGui::BeginChild("##netgroups", ImVec2(0, -detailH), false);
    if (groups.empty()) ImGui::TextDisabled("No messages yet.");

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
        ImGui::TableSetupColumn("State",   ImGuiTableColumnFlags_WidthFixed, 80.f);
        ImGui::TableSetupColumn("Types",   ImGuiTableColumnFlags_WidthFixed, 90.f);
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
            ImGui::TextUnformatted(e.types.c_str());

            ImGui::TableSetColumnIndex(3);
            ImGui::TextUnformatted(ValueText(e).c_str());

            ImGui::TableSetColumnIndex(4);
            if (e.history.size() >= 2)
                ImGui::PlotLines("##h", e.history.data(), static_cast<int>(e.history.size()), 0, nullptr,
                                 FLT_MAX, FLT_MAX, ImVec2(-FLT_MIN, ImGui::GetTextLineHeight()));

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

    DrawDetail(all, oscPort, wsPort);
}
