#pragma once
// -----------------------------------------------------------------------------
// D-Pad glyphs of the Kenney Input Prompts fonts.
//
// Every controller family ships the same set: `<family>_dpad_none` (an outline
// pad with nothing highlighted) and `<family>_dpad_<direction>_outline` (the
// same outline pad with that direction highlighted), next to the solid
// `<family>_dpad_<direction>` glyphs. InputBridge shows the outline set: the
// idle pad, and the highlighted outline pad for the chosen / held direction.
//
// Plain data, no ImGui, so the table is unit tested.
// -----------------------------------------------------------------------------

#include <cstdint>

namespace DpadGlyphs {

enum class Family { Xbox, PlayStation, Switch, SteamDeck, SteamController, Wii };
enum class Direction { None, Up, Down, Left, Right };

struct Set {
    uint32_t none, up, down, left, right;
};

// Code points of the outline set in each family's font
// (fonts/Kenney/<Family>/*_map.txt).
inline constexpr Set OutlineSet(Family f) {
    switch (f) {
        case Family::Xbox:            return {0xE02A, 0xE036, 0xE025, 0xE029, 0xE02C}; // xbox_dpad_none, _up_outline, ...
        case Family::PlayStation:     return {0xE05D, 0xE061, 0xE058, 0xE05C, 0xE05F}; // playstation_dpad_*
        case Family::Switch:          return {0xE039, 0xE03D, 0xE034, 0xE038, 0xE03B}; // switch_dpad_*
        case Family::SteamDeck:       return {0xE029, 0xE02D, 0xE024, 0xE028, 0xE02B}; // steamdeck_dpad_*
        case Family::SteamController: return {0xE042, 0xE046, 0xE03D, 0xE041, 0xE044}; // steam_dpad_*
        case Family::Wii:             return {0xE036, 0xE03A, 0xE031, 0xE035, 0xE038}; // wii_dpad_*
    }
    return {};
}

inline constexpr uint32_t OutlineGlyph(Family f, Direction d) {
    const Set s = OutlineSet(f);
    switch (d) {
        case Direction::Up:    return s.up;
        case Direction::Down:  return s.down;
        case Direction::Left:  return s.left;
        case Direction::Right: return s.right;
        default:               return s.none;
    }
}

// Direction held on a hat. Diagonals prefer the vertical component, as the
// rest of the label code does (UP+RIGHT shows "Up").
// Bits are SDL's: UP 1, RIGHT 2, DOWN 4, LEFT 8.
inline constexpr Direction FromHatValue(unsigned hat) {
    if (hat & 1) return Direction::Up;
    if (hat & 4) return Direction::Down;
    if (hat & 8) return Direction::Left;
    if (hat & 2) return Direction::Right;
    return Direction::None;
}

} // namespace DpadGlyphs
