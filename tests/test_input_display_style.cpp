// Tests for the input display style helpers (UI/InputDisplayStyle.h).

#include <gtest/gtest.h>

#include "UI/InputDisplayStyle.h"

using namespace InputDisplay;

TEST(InputDisplayStyle, StyleFromIntAcceptsKnownValuesAndFallsBackToIcon) {
    EXPECT_EQ(StyleFromInt(0), Style::Icon);
    EXPECT_EQ(StyleFromInt(1), Style::MappingName);
    EXPECT_EQ(StyleFromInt(2), Style::SdlName);
    EXPECT_EQ(StyleFromInt(-1), Style::Icon);
    EXPECT_EQ(StyleFromInt(3), Style::Icon);
}

TEST(InputDisplayStyle, LegacyNamedInputsMigration) {
    EXPECT_EQ(StyleFromLegacyNamedInputs(true), Style::Icon);
    EXPECT_EQ(StyleFromLegacyNamedInputs(false), Style::SdlName);
}

TEST(InputDisplayStyle, ButtonTextFollowsStyle) {
    EXPECT_EQ(ButtonText(Style::SdlName, "Cross", 0), "B0");
    EXPECT_EQ(ButtonText(Style::MappingName, "Cross", 0), "Cross");
    // Icon style cannot draw a glyph in a combo row: it shows the mapping name.
    EXPECT_EQ(ButtonText(Style::Icon, "Cross", 0), "Cross");
}

TEST(InputDisplayStyle, ButtonTextWithoutMappingNameFallsBackToSdlName) {
    EXPECT_EQ(ButtonText(Style::MappingName, "", 7), "B7");
    EXPECT_EQ(ButtonText(Style::Icon, "", 7), "B7");
}

TEST(InputDisplayStyle, TooltipShowsTheOtherTwoForms) {
    // Main form is the icon: tooltip lists mapping name and SDL name.
    EXPECT_EQ(ButtonTooltip(Style::Icon, "Cross", 0), "Cross (mapping name)\nB0 (SDL name)");
    // Main form is the mapping name: only the SDL name is left.
    EXPECT_EQ(ButtonTooltip(Style::MappingName, "Cross", 0), "B0 (SDL name)");
    // Main form is the SDL name: only the mapping name is left.
    EXPECT_EQ(ButtonTooltip(Style::SdlName, "Cross", 0), "Cross (mapping name)");
}

TEST(InputDisplayStyle, TooltipNeverEmpty) {
    EXPECT_EQ(ButtonTooltip(Style::SdlName, "", 3), "B3");
    EXPECT_EQ(ButtonTooltip(Style::Icon, "", 3), "B3 (SDL name)");
}

TEST(InputDisplayStyle, LabelsAreDistinct) {
    EXPECT_STRNE(StyleLabel(Style::Icon), StyleLabel(Style::MappingName));
    EXPECT_STRNE(StyleLabel(Style::MappingName), StyleLabel(Style::SdlName));
}

TEST(InputDisplayStyle, AxisTextFollowsStyle) {
    EXPECT_EQ(AxisText(Style::SdlName, "Left Stick X", 0), "Axis 0");
    EXPECT_EQ(AxisText(Style::MappingName, "Left Stick X", 0), "Left Stick X");
    EXPECT_EQ(AxisText(Style::Icon, "Left Stick X", 0), "Left Stick X");
    EXPECT_EQ(AxisText(Style::MappingName, "", 2), "Axis 2");
}

TEST(InputDisplayStyle, HatTextFollowsStyle) {
    EXPECT_EQ(HatText(Style::SdlName, "D-Pad", 0, "Up"), "Hat 0 Up");
    EXPECT_EQ(HatText(Style::MappingName, "D-Pad", 0, "Up"), "D-Pad Up");
    EXPECT_EQ(HatText(Style::Icon, "", 1, "Left"), "Hat 1 Left");
}

TEST(InputDisplayStyle, AxisAndHatTooltipsShowTheOtherForms) {
    EXPECT_EQ(AxisTooltip(Style::Icon, "Left Stick X", 0), "Left Stick X (mapping name)\nAxis 0 (SDL name)");
    EXPECT_EQ(AxisTooltip(Style::SdlName, "Left Stick X", 0), "Left Stick X (mapping name)");
    EXPECT_EQ(AxisTooltip(Style::MappingName, "Left Stick X", 0), "Axis 0 (SDL name)");
    EXPECT_EQ(HatTooltip(Style::Icon, "D-Pad", 0, "Up"), "D-Pad Up (mapping name)\nHat 0 Up (SDL name)");
    EXPECT_EQ(HatTooltip(Style::MappingName, "D-Pad", 0, "Up"), "Hat 0 Up (SDL name)");
}

TEST(InputDisplayStyle, SetStyleCallsHookOnlyOnChange) {
    int calls = 0;
    Style last = Style::Icon;
    CurrentStyle() = Style::Icon;
    StyleChangedHook() = [&](Style s) { ++calls; last = s; };
    SetStyle(Style::Icon);        // unchanged
    EXPECT_EQ(calls, 0);
    SetStyle(Style::SdlName);
    EXPECT_EQ(calls, 1);
    EXPECT_EQ(last, Style::SdlName);
    EXPECT_EQ(CurrentStyle(), Style::SdlName);
    StyleChangedHook() = nullptr;
    SetStyle(Style::MappingName); // no hook set: must not crash
    EXPECT_EQ(CurrentStyle(), Style::MappingName);
    CurrentStyle() = Style::Icon;
}

TEST(InputDisplayStyle, GamepadSdlNameIsUsedAndRawIndexStaysInTooltip) {
    EXPECT_EQ(ButtonText(Style::SdlName, "Cross", 0, "a"), "a");
    EXPECT_EQ(AxisText(Style::SdlName, "Left Stick X", 0, "leftx"), "leftx");
    EXPECT_EQ(HatText(Style::SdlName, "D-Pad", 0, "Up", "dpup"), "dpup");
    EXPECT_EQ(ButtonTooltip(Style::Icon, "Cross", 0, "a"),
              "Cross (mapping name)\na (SDL name)\nB0 (raw index)");
    EXPECT_EQ(ButtonTooltip(Style::SdlName, "Cross", 0, "a"), "Cross (mapping name)\nB0 (raw index)");
    EXPECT_EQ(AxisTooltip(Style::MappingName, "Left Stick X", 0, "leftx"),
              "leftx (SDL name)\nAxis 0 (raw index)");
}

TEST(InputDisplayStyle, NamesPerControllerFamily) {
    // Sample names as InputLabelProvider gives them; the provider itself needs
    // SDL and fonts and is not exercised here.
    struct Case { const char* mapping; const char* sdl; const char* icon; const char* sdlText; };
    const Case cases[] = {
        {"A", "a", "A", "a"},               // Xbox
        {"Cross", "a", "Cross", "a"},       // PlayStation
        {"B", "a", "B", "a"},               // Switch
        {"Button 0", "", "Button 0", "B0"}, // plain joystick
        {"A", "", "A", "B0"},               // Wii bridge (not a gamepad)
    };
    for (const auto& c : cases) {
        EXPECT_EQ(ButtonText(Style::Icon, c.mapping, 0, c.sdl), c.icon);
        EXPECT_EQ(ButtonText(Style::MappingName, c.mapping, 0, c.sdl), c.icon);
        EXPECT_EQ(ButtonText(Style::SdlName, c.mapping, 0, c.sdl), c.sdlText);
    }
}

TEST(InputDisplayStyle, MappedFieldsAreAppendedOnlyWhenPresent) {
    EXPECT_EQ(WithMappedFields("tip", 1, InputKind::Button, 0), "tip");
    MappedFieldsHook() = [](unsigned, InputKind, int index, int) {
        return index == 0 ? std::string("/input/brake") : std::string();
    };
    EXPECT_EQ(WithMappedFields("tip", 1, InputKind::Button, 0), "tip\nMapped to:\n/input/brake");
    EXPECT_EQ(WithMappedFields("tip", 1, InputKind::Button, 1), "tip");
    MappedFieldsHook() = nullptr;
}

TEST(InputDisplayStyle, SdlStyleUsesGamepadIdentifierWhenThereIsOne) {
    EXPECT_EQ(ButtonText(Style::SdlName, "Cross", 0, "a"), "a");
    EXPECT_EQ(ButtonText(Style::SdlName, "Cross", 0, ""), "B0");
    EXPECT_EQ(ButtonText(Style::MappingName, "Cross", 0, "a"), "Cross");
    EXPECT_EQ(AxisText(Style::SdlName, "Left Stick X", 0, "leftx"), "leftx");
    EXPECT_EQ(HatText(Style::SdlName, "D-Pad", 0, "Up", "dpup"), "dpup");
}

TEST(InputDisplayStyle, TooltipListsMappingSdlAndRawForms) {
    EXPECT_EQ(ButtonTooltip(Style::Icon, "Cross", 0, "a"),
              "Cross (mapping name)\na (SDL name)\nB0 (raw index)");
    EXPECT_EQ(ButtonTooltip(Style::SdlName, "Cross", 0, "a"),
              "Cross (mapping name)\nB0 (raw index)");
    EXPECT_EQ(ButtonTooltip(Style::MappingName, "Cross", 0, "a"),
              "a (SDL name)\nB0 (raw index)");
}
