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
