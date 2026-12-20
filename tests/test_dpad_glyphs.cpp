// Tests for the D-Pad glyph table (UI/DpadGlyphs.h): the outline set is used
// for the idle pad and for the chosen / held direction.

#include <gtest/gtest.h>

#include "UI/DpadGlyphs.h"

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <regex>
#include <set>
#include <sstream>
#include <string>

using namespace DpadGlyphs;

namespace {
const Family kFamilies[] = {Family::Xbox, Family::PlayStation, Family::Switch,
                            Family::SteamDeck, Family::SteamController, Family::Wii};
const Direction kDirections[] = {Direction::None, Direction::Up, Direction::Down, Direction::Left,
                                 Direction::Right};
} // namespace

TEST(DpadGlyphs, EveryGlyphOfAFamilyIsDifferent) {
    for (Family f : kFamilies) {
        std::set<uint32_t> seen;
        for (Direction d : kDirections) {
            const uint32_t cp = OutlineGlyph(f, d);
            EXPECT_NE(cp, 0u);
            EXPECT_TRUE(seen.insert(cp).second) << "duplicate code point " << std::hex << cp;
        }
    }
}

TEST(DpadGlyphs, ChosenDirectionDiffersFromIdle) {
    for (Family f : kFamilies)
        for (Direction d : {Direction::Up, Direction::Down, Direction::Left, Direction::Right})
            EXPECT_NE(OutlineGlyph(f, d), OutlineGlyph(f, Direction::None));
}

TEST(DpadGlyphs, HatValueToDirection) {
    EXPECT_EQ(FromHatValue(0), Direction::None);
    EXPECT_EQ(FromHatValue(1), Direction::Up);
    EXPECT_EQ(FromHatValue(2), Direction::Right);
    EXPECT_EQ(FromHatValue(4), Direction::Down);
    EXPECT_EQ(FromHatValue(8), Direction::Left);
    // Diagonals prefer the vertical component.
    EXPECT_EQ(FromHatValue(1 | 2), Direction::Up);
    EXPECT_EQ(FromHatValue(4 | 8), Direction::Down);
}

#ifdef IB_FONTS_DIR
namespace {
// Text of the "*_map.txt" file in a font folder; empty when there is none.
std::string ReadMapFile(const std::string& folder) {
    namespace fs = std::filesystem;
    std::error_code ec;
    for (const auto& entry : fs::directory_iterator(folder, ec)) {
        const std::string name = entry.path().filename().string();
        if (name.size() > 8 && name.compare(name.size() - 8, 8, "_map.txt") == 0) {
            std::ifstream in(entry.path());
            std::stringstream ss;
            ss << in.rdbuf();
            return ss.str();
        }
    }
    return {};
}

uint32_t CodePointOf(const std::string& text, const std::string& glyph) {
    std::smatch m;
    const std::regex re("(^|\\n)" + glyph + ": U\\+([0-9A-Fa-f]+)");
    return std::regex_search(text, m, re) ? static_cast<uint32_t>(std::stoul(m[2], nullptr, 16)) : 0u;
}
} // namespace

// The table must match the glyph names in the font map files that ship with
// the fonts: `<prefix>_dpad_none` and `<prefix>_dpad_<direction>_outline`.
TEST(DpadGlyphs, MatchesTheFontMapFiles) {
    struct Entry { Family f; const char* folder; const char* prefix; };
    const Entry entries[] = {
        {Family::Xbox, "Xbox", "xbox"},
        {Family::PlayStation, "PlayStation", "playstation"},
        {Family::Switch, "NintendoSwitch", "switch"},
        {Family::SteamDeck, "SteamDeck", "steamdeck"},
        {Family::SteamController, "SteamController", "steam"},
        {Family::Wii, "NintendoWii", "wii"},
    };
    for (const auto& e : entries) {
        const std::string text = ReadMapFile(std::string(IB_FONTS_DIR) + "/" + e.folder);
        if (text.empty()) GTEST_SKIP() << "no font map in " << e.folder;
        const std::string p = std::string(e.prefix) + "_dpad_";
        EXPECT_EQ(OutlineGlyph(e.f, Direction::None), CodePointOf(text, p + "none")) << e.prefix;
        EXPECT_EQ(OutlineGlyph(e.f, Direction::Up), CodePointOf(text, p + "up_outline")) << e.prefix;
        EXPECT_EQ(OutlineGlyph(e.f, Direction::Down), CodePointOf(text, p + "down_outline")) << e.prefix;
        EXPECT_EQ(OutlineGlyph(e.f, Direction::Left), CodePointOf(text, p + "left_outline")) << e.prefix;
        EXPECT_EQ(OutlineGlyph(e.f, Direction::Right), CodePointOf(text, p + "right_outline")) << e.prefix;
    }
}
#endif
