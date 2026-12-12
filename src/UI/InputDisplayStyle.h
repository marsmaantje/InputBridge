#pragma once
// -----------------------------------------------------------------------------
// How an input (button, later also axis and hat) is named in the UI.
//
// Three styles, switchable in Settings:
//   Icon         - the controller glyph (falls back to the mapping name when the
//                  device family has no glyph for the input)
//   MappingName  - the name InputBridge's own mapping uses ("Cross", "Left Stick X")
//   SdlName      - the raw SDL index ("B0")
// The text that is NOT shown in the main spot goes into the tooltip.
//
// Free of ImGui and SDL so it is covered by unit tests.
// -----------------------------------------------------------------------------

#include <string>

namespace InputDisplay {

enum class Style { Icon = 0, MappingName = 1, SdlName = 2 };

constexpr int kStyleCount = 3;

inline const char* StyleLabel(Style s) {
    switch (s) {
        case Style::MappingName: return "Mapping name";
        case Style::SdlName:     return "SDL name";
        default:                 return "Icon";
    }
}

// Stored value -> style. Anything outside 0..2 gives Icon.
inline Style StyleFromInt(int v) {
    return (v >= 0 && v < kStyleCount) ? static_cast<Style>(v) : Style::Icon;
}

// Preference migration: before the style existed there was only the
// "Named Inputs" checkbox (icons on, off = numbered "B0").
inline Style StyleFromLegacyNamedInputs(bool namedInputs) {
    return namedInputs ? Style::Icon : Style::SdlName;
}

// "B0" for button 0.
inline std::string SdlButtonName(int index) { return "B" + std::to_string(index); }

// Text for a button in places that cannot draw a glyph (combo rows, table
// cells). Icon style falls back to the mapping name there.
inline std::string ButtonText(Style style, const std::string& mappingName, int index) {
    if (style == Style::SdlName || mappingName.empty()) return SdlButtonName(index);
    return mappingName;
}

// Tooltip: every form that is not the main one, plus the raw index.
// Example (style Icon, mapping name "Cross", index 0): "Cross (mapping name) / B0 (SDL name)".
inline std::string ButtonTooltip(Style style, const std::string& mappingName, int index) {
    std::string tip;
    auto add = [&](const std::string& text, const char* what) {
        if (!tip.empty()) tip += "\n";
        tip += text + " (" + what + ")";
    };
    if (style != Style::MappingName && !mappingName.empty()) add(mappingName, "mapping name");
    if (style != Style::SdlName) add(SdlButtonName(index), "SDL name");
    if (tip.empty()) tip = SdlButtonName(index);
    return tip;
}

// Process-wide current style (set at start-up from preferences, changed from
// Settings). The UI is single threaded, so a plain variable is enough.
inline Style& CurrentStyle() {
    static Style s = Style::Icon;
    return s;
}

} // namespace InputDisplay
