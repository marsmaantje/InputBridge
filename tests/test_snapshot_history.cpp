#include "Core/SnapshotHistory.h"
#include "Mappers/InputMapping/ProfileChangeLabel.h"
#include "Mappers/InputMapping/ProfileJson.h"
#include "Protocols/RegistryChangeLabel.h"

#include <gtest/gtest.h>

#include <stdexcept>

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

// -----------------------------------------------------------------------------
// The restore path (stage 7a): EditStateOf() + ApplyEditState() are what
// MappingProfileStore::RestoreEditState runs between the history and the disk.
// -----------------------------------------------------------------------------

namespace {
using namespace InputMapping;

const std::string kPad = "030000005e0400008e02000014010000";

MappingProfile SampleProfile() {
    MappingProfile p;
    p.name = "Undo Me";
    InputSource steer;
    steer.deviceGuid = kPad;
    steer.axisIndex = 0;
    steer.deadzone = 0.1f;
    p.outputToInput["steer"] = steer;

    ButtonToDigitalMapping horn;
    horn.device_guid = kPad;
    horn.button_index = 3;
    horn.target_field_id = "btn_horn";
    p.digitalMappings.push_back(horn);

    ConstantMapping gear;
    gear.target_field_id = "gear";
    gear.kind = ConstantMapping::Kind::Analog;
    gear.analog_value = 0.5f;
    p.constantMappings.push_back(gear);

    p.oscOutputProtocolId = "proto_a";
    p.oscSendHost = "127.0.0.1";
    p.oscSendPort = 9066;
    return p;
}

// Edits that touch several sections at once.
void MessUp(MappingProfile& p) {
    p.outputToInput.clear();
    p.digitalMappings.clear();
    p.constantMappings[0].analog_value = -1.f;
    ButtonToAnalogMapping extra;
    extra.device_guid = kPad;
    extra.button_index = 9;
    extra.target_output_name = "boost";
    p.buttonMappings.push_back(extra);
    p.portable = true;
}
} // namespace

TEST(RestorePath, UndoPutsEverySectionBack) {
    MappingProfile p = SampleProfile();
    const std::string before = EditStateOf(p);
    MessUp(p);
    ASSERT_NE(EditStateOf(p), before);

    ApplyEditState(p, before);
    EXPECT_EQ(EditStateOf(p), before);
    EXPECT_EQ(p.outputToInput.count("steer"), 1u);
    EXPECT_EQ(p.digitalMappings.size(), 1u);
    EXPECT_TRUE(p.buttonMappings.empty());
    EXPECT_FLOAT_EQ(p.constantMappings[0].analog_value, 0.5f);
    EXPECT_FALSE(p.portable);
}

TEST(RestorePath, HistoryUndoThenRedoRestoresBothStates) {
    MappingProfile p = SampleProfile();
    const std::string original = EditStateOf(p);
    SnapshotHistory h;
    auto name = [](const std::string&, const std::string&) { return "edit"; };
    h.Observe("Undo Me", EditStateOf(p), false, name);
    MessUp(p);
    const std::string edited = EditStateOf(p);
    h.Observe("Undo Me", edited, false, name);

    auto undone = h.Undo();
    ASSERT_TRUE(undone.has_value());
    ApplyEditState(p, *undone);
    EXPECT_EQ(EditStateOf(p), original);
    h.Observe("Undo Me", EditStateOf(p), false, name); // the restore is not a new edit

    auto redone = h.Redo();
    ASSERT_TRUE(redone.has_value());
    ApplyEditState(p, *redone);
    EXPECT_EQ(EditStateOf(p), edited);
}

TEST(RestorePath, KeepsNameAndLiveServerSettings) {
    MappingProfile p = SampleProfile();
    const std::string before = EditStateOf(p);
    // Live state that changed after the snapshot and is not part of an undo.
    p.oscSendHost = "192.168.1.20";
    p.oscSendPort = 9100;
    p.wsPort = 5000;
    p.oscOutputEnabled = false;
    p.digitalToggleStates["btn_horn"] = true;
    MessUp(p);

    ApplyEditState(p, before);
    EXPECT_EQ(p.name, "Undo Me");
    EXPECT_EQ(p.oscSendHost, "192.168.1.20");
    EXPECT_EQ(p.oscSendPort, 9100);
    EXPECT_EQ(p.wsPort, 5000);
    EXPECT_FALSE(p.oscOutputEnabled);
    EXPECT_TRUE(p.digitalToggleStates["btn_horn"]);
}

TEST(RestorePath, ProtocolIdsAreReportedNotApplied) {
    MappingProfile p = SampleProfile();
    const std::string before = EditStateOf(p);

    EXPECT_FALSE(ApplyEditState(p, before).protocolsChanged);

    p.oscOutputProtocolId = "proto_b";
    const EditRestoreResult r = ApplyEditState(p, before);
    EXPECT_TRUE(r.protocolsChanged);
    EXPECT_EQ(r.oscOutputProtocolId, "proto_a");
    // The store switches them after it has snapshotted the live server settings.
    EXPECT_EQ(p.oscOutputProtocolId, "proto_b");
}

TEST(RestorePath, BindingToAnUnpluggedDeviceKeepsItsGuid) {
    // Question 13: restored unbound, GUID kept, so it rebinds when the pad returns.
    MappingProfile p = SampleProfile();
    const std::string before = EditStateOf(p);
    p.outputToInput["steer"].deviceGuid = "ffffffff000000000000000000000000";
    ApplyEditState(p, before);
    EXPECT_EQ(p.outputToInput["steer"].deviceGuid, kPad);
    EXPECT_EQ(p.digitalMappings[0].device_guid, kPad);
}

TEST(RestorePath, TextThatIsNotAStateThrowsAndChangesNothing) {
    MappingProfile p = SampleProfile();
    const std::string before = EditStateOf(p);
    EXPECT_ANY_THROW(ApplyEditState(p, "not json"));
    EXPECT_ANY_THROW(ApplyEditState(p, R"({"mappings":{}})")); // no name
    EXPECT_EQ(EditStateOf(p), before);
}
