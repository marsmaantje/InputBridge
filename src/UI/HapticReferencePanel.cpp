#include "UI/HapticReferencePanel.h"
#include "Network/HapticFieldTable.h"
#include "imgui.h"
#include <SDL3/SDL_clipboard.h>
#include <algorithm>
#include <string>

namespace {

// One line above the table; the details are in the tooltip so the table keeps its height.
void DrawIntro(int receivePort, const std::vector<int>& virtualIds) {
    std::string ids;
    for (int id : virtualIds) {
        if (!ids.empty()) ids += ", ";
        ids += std::to_string(id);
    }
    ImGui::Text("OSC port %d, target ids: %s", receivePort, ids.empty() ? "none" : ids.c_str());
    ImGui::SameLine();
    ImGui::TextDisabled("(?)");
    ImGui::SetItemTooltip("The first argument is the target id.\n"
                          "Paths are defaults; the Protocols editor can change them.\n"
                          "Rumble, constant, periodic and condition also accept\n"
                          "/haptic/<effect>/<slot>; the slot argument is still used.");
}

// Per-device caveats, one wrapped line each, above the table.
void DrawDeviceNotes() {
    for (const auto& n : HapticFieldTable::kDeviceNotes)
        ImGui::TextDisabled("%s: %s", n.device, n.text);
}

void DrawRow(const HapticFieldTable::Entry& e, int receivePort, int index) {
    ImGui::TableNextRow();
    ImGui::PushID(index);

    ImGui::TableSetColumnIndex(0);
    ImGui::TextUnformatted(e.path);
    if (e.legacy) {
        ImGui::SameLine();
        ImGui::TextDisabled("(legacy)");
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", e.description);

    ImGui::TableSetColumnIndex(1);
    ImGui::TextUnformatted(e.typespec);

    ImGui::TableSetColumnIndex(2);
    ImGui::TextWrapped("%s", HapticFieldTable::Signature(e).c_str() + std::string(e.typespec).size() + 1);

    ImGui::TableSetColumnIndex(3);
    if (e.wsEffectType) ImGui::Text("%s / %s", e.wsEffect, e.wsEffectType);
    else                ImGui::TextUnformatted(e.wsEffect);

    ImGui::TableSetColumnIndex(4);
    if (ImGui::SmallButton("Copy")) {
        SDL_SetClipboardText(HapticFieldTable::ExampleCommand(e, receivePort).c_str());
    }
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Copy an example oscsend command:\n%s",
                          HapticFieldTable::ExampleCommand(e, receivePort).c_str());

    ImGui::PopID();
}

} // namespace

void HapticReferencePanel::Draw(int receivePort, const std::vector<int>& virtualIds) {
    if (!ImGui::CollapsingHeader("Command reference")) return;

    DrawIntro(receivePort, virtualIds);
    DrawDeviceNotes();

    constexpr ImGuiTableFlags flags = ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg |
                                      ImGuiTableFlags_Resizable | ImGuiTableFlags_ScrollX |
                                      ImGuiTableFlags_ScrollY;
    // Fill the rest of the pane, but never less than about twelve rows.
    const float height = std::max(ImGui::GetContentRegionAvail().y, ImGui::GetFrameHeightWithSpacing() * 12.f);
    if (!ImGui::BeginTable("HapticCommandReference", 5, flags, ImVec2(0.f, height))) return;
    ImGui::TableSetupScrollFreeze(0, 1);

    ImGui::TableSetupColumn("OSC path",   ImGuiTableColumnFlags_WidthFixed, 330.0f);
    ImGui::TableSetupColumn("Types",      ImGuiTableColumnFlags_WidthFixed, 110.0f);
    ImGui::TableSetupColumn("Arguments",  ImGuiTableColumnFlags_WidthStretch);
    ImGui::TableSetupColumn("WebSocket",  ImGuiTableColumnFlags_WidthFixed, 200.0f);
    ImGui::TableSetupColumn("",           ImGuiTableColumnFlags_WidthFixed, 50.0f);
    ImGui::TableHeadersRow();

    int index = 0;
    for (const auto& e : HapticFieldTable::kEntries)
        DrawRow(e, receivePort, index++);

    ImGui::EndTable();
}
