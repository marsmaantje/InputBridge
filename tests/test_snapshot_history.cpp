#include "Core/SnapshotHistory.h"
#include "Mappers/InputMapping/ProfileChangeLabel.h"
#include "Protocols/RegistryChangeLabel.h"

#include <gtest/gtest.h>

namespace {
std::string Name(const std::string&, const std::string& after) { return "to " + after; }
void See(SnapshotHistory& h, const char* state, bool busy = false, const char* doc = "p") {
    h.Observe(doc, state, busy, Name);
}
} // namespace

TEST(SnapshotHistory, UndoRedoRoundTrip) {
    SnapshotHistory h;
    See(h, "a");
    See(h, "b");
    EXPECT_EQ(h.UndoLabel(), "to b");
    EXPECT_EQ(h.Undo(), "a");
    See(h, "a"); // the restored state is not a new edit
    EXPECT_TRUE(h.CanRedo());
    EXPECT_EQ(h.Redo(), "b");
    EXPECT_FALSE(h.CanRedo());
}

TEST(SnapshotHistory, ADragIsOneEntry) {
    SnapshotHistory h;
    See(h, "0");
    See(h, "1", true);
    See(h, "2", true);
    See(h, "3");
    EXPECT_EQ(h.Undo(), "0");
    EXPECT_FALSE(h.CanUndo());
}

TEST(SnapshotHistory, NewEditClearsRedo) {
    SnapshotHistory h;
    See(h, "a");
    See(h, "b");
    h.Undo();
    See(h, "c");
    EXPECT_FALSE(h.CanRedo());
    EXPECT_EQ(h.Undo(), "a");
}

TEST(SnapshotHistory, AnotherDocumentClearsHistory) {
    SnapshotHistory h;
    See(h, "a");
    See(h, "b");
    See(h, "x", false, "q");
    EXPECT_FALSE(h.CanUndo());
    EXPECT_FALSE(h.Undo().has_value());
}

TEST(SnapshotHistory, LimitIsHonoured) {
    SnapshotHistory h(2);
    for (const char* s : {"a", "b", "c", "d"}) See(h, s);
    EXPECT_EQ(h.Undo(), "c");
    EXPECT_EQ(h.Undo(), "b");
    EXPECT_FALSE(h.CanUndo());
}

TEST(ProfileChangeLabel, NamesSectionAndSingleField) {
    using InputMapping::DescribeProfileChange;
    const std::string before = R"({"channel_mixes":[{"target_field_id":"axis_throttle","w":1}]})";
    const std::string after = R"({"channel_mixes":[{"target_field_id":"axis_throttle","w":2}]})";
    EXPECT_EQ(DescribeProfileChange(before, after), "Channel mix, axis_throttle");
    EXPECT_EQ(DescribeProfileChange(R"({"mappings":{}})", R"({"mappings":{"a":1}})"), "Axis mapping, a");
    EXPECT_EQ(DescribeProfileChange("{}", R"({"mappings":{},"haptic_targets":[]})"), "Several edits");
    EXPECT_EQ(DescribeProfileChange(R"({"osc_input_protocol_id":"a"})", R"({"osc_input_protocol_id":""})"),
              "OSC receive protocol");
}

TEST(RegistryChangeLabel, NamesProtocolsAndFields) {
    const std::string empty = "{}";
    const std::string def = R"({"definitions":{"1":{"name":"Car"}}})";
    EXPECT_EQ(DescribeRegistryChange(empty, def), "Create protocol Car");
    EXPECT_EQ(DescribeRegistryChange(def, empty), "Delete protocol Car");
    const std::string field = R"({"output":[{"id":"x","label":"X"}]})";
    const std::string edited = R"({"output":[{"id":"x","label":"Y"}]})";
    EXPECT_EQ(DescribeRegistryChange(empty, field), "Create field X");
    EXPECT_EQ(DescribeRegistryChange(field, edited), "Edit field Y");
    EXPECT_EQ(DescribeRegistryChange(field, empty), "Delete field X");
}
