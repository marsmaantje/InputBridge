#include "UI/HapticReferencePanel.h"
#include "Network/HapticFieldTable.h"
#include "imgui.h"
#include <SDL3/SDL_clipboard.h>
#include <string>

namespace {

void DrawIntro(int receivePort, const std::vector<int>& virtualIds) {
    ImGui::TextWrapped("Send these OSC messages to port %d. The first argument is the virtual device id of a target above%s.",
                       receivePort, virtualIds.empty() ? " (no targets yet)" : "");
    if (!virtualIds.empty()) {
        std::string ids;
        for (int id : virtualIds) {
            if (!ids.empty()) ids += ", ";
            ids += std::to_string(id);
        }
        ImGui::Text("Configured ids: %s", ids.c_str());
    }
    ImGui::TextWrapped("Paths shown are the defaults; a path changed in the Protocols editor replaces them. "
                       "Rumble, constant, periodic and condition also accept /haptic/<effect>/<slot>. "
                       "The slot argument is still required and is the one that is used.");
    ImGui::Spacing();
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

    constexpr ImGuiTableFlags flags = ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg |
                                      ImGuiTableFlags_Resizable | ImGuiTableFlags_ScrollX;
    if (!ImGui::BeginTable("HapticCommandReference", 5, flags)) return;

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
