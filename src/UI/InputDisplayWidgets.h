#pragma once
// ImGui helpers for showing inputs in the user's chosen style
// (see UI/InputDisplayStyle.h): a style switch, and combo rows / previews that
// can carry a controller glyph.

#include "UI/DeviceIconProvider.h"
#include "UI/InputDisplayStyle.h"

#include "imgui.h"

#include <string>

namespace InputDisplay {

// Small combo that switches the style where the user is looking at inputs.
inline void DrawStyleSwitch(const char* id = "##inputDisplayStyle") {
    ImGui::SetNextItemWidth(150.0f);
    if (ImGui::BeginCombo(id, StyleLabel(CurrentStyle()))) {
        for (int i = 0; i < kStyleCount; ++i) {
            const Style s = static_cast<Style>(i);
            if (ImGui::Selectable(StyleLabel(s), s == CurrentStyle())) SetStyle(s);
        }
        ImGui::EndCombo();
    }
    ImGui::SetItemTooltip("How inputs are shown: icon, mapping name or SDL name.\n"
                          "Hover an input to see the other forms.");
}

// True when the glyph should be drawn: Icon style and the family has one.
inline bool ShowGlyph(const DeviceIcon* icon) {
    return icon && icon->IsValid() && CurrentStyle() == Style::Icon;
}

// A combo row with an optional leading glyph. `id` keeps rows with equal text apart.
inline bool SelectableWithIcon(const std::string& text, const DeviceIcon* icon, bool selected, int id) {
    ImGui::PushID(id);
    bool clicked;
    if (!ShowGlyph(icon)) {
        clicked = ImGui::Selectable(text.c_str(), selected);
    } else {
        const ImVec2 p     = ImGui::GetCursorScreenPos();
        const float  lineH = ImGui::GetTextLineHeight();
        clicked = ImGui::Selectable("##row", selected);
        ImDrawList* dl  = ImGui::GetWindowDrawList();
        const ImU32 col = ImGui::GetColorU32(ImGuiCol_Text);
        dl->AddText(icon->font, lineH, p, col, icon->glyph());
        dl->AddText(ImVec2(p.x + lineH + ImGui::GetStyle().ItemInnerSpacing.x, p.y), col, text.c_str());
    }
    ImGui::PopID();
    return clicked;
}

// BeginCombo whose closed preview shows a glyph in front of the text.
// Pair with ImGui::EndCombo() when it returns true.
//
// Uses only the public Dear ImGui API (the project does not include
// imgui_internal.h): the preview text is padded with spaces and the glyph is
// drawn over the padding, into the draw list of the window that holds the
// combo, after the combo frame.
inline bool BeginComboWithIcon(const char* id, const std::string& previewText, const DeviceIcon* icon) {
    if (!ShowGlyph(icon)) return ImGui::BeginCombo(id, previewText.c_str());

    const ImGuiStyle& st = ImGui::GetStyle();
    const float lineH    = ImGui::GetTextLineHeight();
    const float padW     = lineH + st.ItemInnerSpacing.x;
    const float spaceW   = ImGui::CalcTextSize(" ").x;
    const int   nSpaces  = spaceW > 0.f ? static_cast<int>(padW / spaceW) + 1 : 2;

    const ImVec2 p  = ImGui::GetCursorScreenPos();   // top-left of the combo frame
    ImDrawList*  dl = ImGui::GetWindowDrawList();    // the parent window, not the popup
    const std::string padded = std::string(static_cast<size_t>(nSpaces), ' ') + previewText;

    const bool open = ImGui::BeginCombo(id, padded.c_str());
    dl->AddText(icon->font, lineH, ImVec2(p.x + st.FramePadding.x, p.y + st.FramePadding.y),
                ImGui::GetColorU32(ImGuiCol_Text), icon->glyph());
    return open;
}

} // namespace InputDisplay
