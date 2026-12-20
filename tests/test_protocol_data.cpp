#include <gtest/gtest.h>
#include "Protocols/ProtocolDefinition.h"
#include "Protocols/BuiltinFieldCatalog.h"
#include "Protocols/FieldCatalogJson.h"
#include "Devices/VirtualDeviceManager.h"
#include "Mappers/InputMapping/FieldUsage.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <set>
#include <string> 

// ═════════════════════════════════════════════════════════════════════════════
// ProtocolDefinition - default values
// ═════════════════════════════════════════════════════════════════════════════

TEST(ProtocolDefinition, DefaultTransportIsOSC) {
    ProtocolDefinition def;
    EXPECT_EQ(def.transport, ProtocolTransport::OSC);
}

TEST(ProtocolDefinition, DefaultDirectionIsSend) {
    ProtocolDefinition def;
    EXPECT_EQ(def.direction, ProtocolDirection::Send);
}

TEST(ProtocolDefinition, DefaultOSCHost) {
    ProtocolDefinition def;
    EXPECT_EQ(def.oscHost, "127.0.0.1");
}

TEST(ProtocolDefinition, DefaultOSCSendPort) {
    ProtocolDefinition def;
    EXPECT_EQ(def.oscSendPort, 9066);
}

TEST(ProtocolDefinition, DefaultOSCRecvPort) {
    ProtocolDefinition def;
    EXPECT_EQ(def.oscRecvPort, 9068);
}

TEST(ProtocolDefinition, DefaultWSSPort) {
    ProtocolDefinition def;
    EXPECT_EQ(def.wssPort, 4269);
}

TEST(ProtocolDefinition, DefaultActiveIsFalse) {
    ProtocolDefinition def;
    EXPECT_FALSE(def.active);
}

TEST(ProtocolDefinition, DefaultFieldsIsEmpty) {
    ProtocolDefinition def;
    EXPECT_TRUE(def.fields.empty());
}

TEST(ProtocolDefinition, DefaultIdAndNameAreEmpty) {
    ProtocolDefinition def;
    EXPECT_TRUE(def.id.empty());
    EXPECT_TRUE(def.name.empty());
}

// ═════════════════════════════════════════════════════════════════════════════
// ProtocolDefinition - mutation
// ═════════════════════════════════════════════════════════════════════════════

TEST(ProtocolDefinition, CanSetTransportToWebSocket) {
    ProtocolDefinition def;
    def.transport = ProtocolTransport::WebSocket;
    EXPECT_EQ(def.transport, ProtocolTransport::WebSocket);
}

TEST(ProtocolDefinition, CanSetDirectionToReceive) {
    ProtocolDefinition def;
    def.direction = ProtocolDirection::Receive;
    EXPECT_EQ(def.direction, ProtocolDirection::Receive);
}

TEST(ProtocolDefinition, CanAddField) {
    ProtocolDefinition def;
    ProtocolField f;
    f.fieldId = "axis_steering";
    f.oscPath = "/input/steering";
    f.wsKey   = "steering";
    def.fields.push_back(f);
    ASSERT_EQ(def.fields.size(), 1u);
    EXPECT_EQ(def.fields[0].fieldId, "axis_steering");
}

TEST(ProtocolDefinition, CanActivate) {
    ProtocolDefinition def;
    def.active = true;
    EXPECT_TRUE(def.active);
}

// ═════════════════════════════════════════════════════════════════════════════
// ProtocolField - defaults
// ═════════════════════════════════════════════════════════════════════════════

TEST(ProtocolField, DefaultEnabledIsTrue) {
    ProtocolField f;
    EXPECT_TRUE(f.enabled);
}

TEST(ProtocolField, DefaultStringsAreEmpty) {
    ProtocolField f;
    EXPECT_TRUE(f.fieldId.empty());
    EXPECT_TRUE(f.oscPath.empty());
    EXPECT_TRUE(f.wsKey.empty());
}

TEST(ProtocolField, CanDisable) {
    ProtocolField f;
    f.enabled = false;
    EXPECT_FALSE(f.enabled);
}

// ═════════════════════════════════════════════════════════════════════════════
// FieldDescriptor - defaults and mutation
// ═════════════════════════════════════════════════════════════════════════════

TEST(FieldDescriptor, DefaultIsBuiltInIsFalse) {
    FieldDescriptor fd;
    EXPECT_FALSE(fd.isBuiltIn);
}

TEST(FieldDescriptor, DefaultStringsAreEmpty) {
    FieldDescriptor fd;
    EXPECT_TRUE(fd.id.empty());
    EXPECT_TRUE(fd.label.empty());
    EXPECT_TRUE(fd.category.empty());
    EXPECT_TRUE(fd.defaultOscPath.empty());
    EXPECT_TRUE(fd.defaultWsKey.empty());
}

TEST(FieldDescriptor, CanSetAllFields) {
    FieldDescriptor fd;
    fd.id             = "axis_steering";
    fd.label          = "Steering / Yaw";
    fd.category       = "Analog";
    fd.type           = FieldType::AnalogAxis;
    fd.defaultOscPath = "/input/steering";
    fd.defaultWsKey   = "steering";
    fd.isBuiltIn      = true;

    EXPECT_EQ(fd.id,             "axis_steering");
    EXPECT_EQ(fd.label,          "Steering / Yaw");
    EXPECT_EQ(fd.category,       "Analog");
    EXPECT_EQ(fd.type,           FieldType::AnalogAxis);
    EXPECT_EQ(fd.defaultOscPath, "/input/steering");
    EXPECT_EQ(fd.defaultWsKey,   "steering");
    EXPECT_TRUE(fd.isBuiltIn);
}

TEST(FieldDescriptor, DigitalButtonType) {
    FieldDescriptor fd;
    fd.type = FieldType::DigitalButton;
    EXPECT_EQ(fd.type, FieldType::DigitalButton);
}

// ═════════════════════════════════════════════════════════════════════════════
// VirtualDeviceTypeName helper
// ═════════════════════════════════════════════════════════════════════════════

TEST(VirtualDeviceTypeName, GamepadLabel) {
    EXPECT_STREQ(VirtualDeviceTypeName(VirtualDeviceType::Gamepad), "Gamepad");
}

TEST(VirtualDeviceTypeName, SteeringWheelLabel) {
    EXPECT_STREQ(VirtualDeviceTypeName(VirtualDeviceType::SteeringWheel), "Steering Wheel");
}

TEST(VirtualDeviceTypeName, FlightStickLabel) {
    EXPECT_STREQ(VirtualDeviceTypeName(VirtualDeviceType::FlightStick), "Flight Stick");
}

TEST(VirtualDeviceTypeName, GenericLabel) {
    EXPECT_STREQ(VirtualDeviceTypeName(VirtualDeviceType::Generic), "Generic");
}

// ═════════════════════════════════════════════════════════════════════════════
// ProtocolDefinition - copy semantics (field vector is deep-copied)
// ═════════════════════════════════════════════════════════════════════════════

TEST(ProtocolDefinition, CopyHasIndependentFieldVector) {
    ProtocolDefinition def;
    ProtocolField f;
    f.fieldId = "axis_throttle";
    def.fields.push_back(f);

    ProtocolDefinition copy = def;
    copy.fields[0].fieldId = "axis_brake";

    EXPECT_EQ(def.fields[0].fieldId,  "axis_throttle");
    EXPECT_EQ(copy.fields[0].fieldId, "axis_brake");
}

TEST(ProtocolDefinition, MoveTransfersFields) {
    ProtocolDefinition def;
    ProtocolField f;
    f.fieldId = "axis_clutch";
    def.fields.push_back(f);

    ProtocolDefinition moved = std::move(def);
    ASSERT_EQ(moved.fields.size(), 1u);
    EXPECT_EQ(moved.fields[0].fieldId, "axis_clutch");
}
// ═════════════════════════════════════════════════════════════════════════════
// Built-in catalog as shipped data (stage 6a)
// ═════════════════════════════════════════════════════════════════════════════

namespace {

std::filesystem::path ShippedCatalogPath() {
    return std::filesystem::path(IB_SOURCE_DIR) / "protocols" / "builtin_fields.json";
}

nlohmann::json ReadShippedCatalog() {
    std::ifstream in(ShippedCatalogPath());
    EXPECT_TRUE(in.is_open()) << "missing " << ShippedCatalogPath();
    nlohmann::json j;
    if (in.is_open()) in >> j;
    return j;
}

// Reads one section the same way ProtocolRegistry::LoadShippedBuiltinCatalog
// does, so the shipped file and the compiled table are compared field by field.
std::vector<FieldDescriptor> ParseShippedSection(const nlohmann::json& catalog, const char* key) {
    std::vector<FieldDescriptor> fields;
    if (!catalog.contains(key)) return fields;
    for (const auto& item : catalog[key]) {
        FieldDescriptor fd = FieldCatalogJson::ParseField(item, true);
        if (fd.id.empty()) continue;
        if (!item.contains("system") && BuiltinFieldCatalog::IsSystemField(fd.id))
            fd.isSystem = true;
        fields.push_back(std::move(fd));
    }
    std::stable_sort(fields.begin(), fields.end(),
                     [](const FieldDescriptor& a, const FieldDescriptor& b) { return a.order < b.order; });
    return fields;
}

void ExpectSameField(const FieldDescriptor& actual, const FieldDescriptor& expected) {
    EXPECT_EQ(actual.id,             expected.id);
    EXPECT_EQ(actual.label,          expected.label);
    EXPECT_EQ(actual.category,       expected.category);
    EXPECT_EQ(actual.type,           expected.type);
    EXPECT_EQ(actual.defaultOscPath, expected.defaultOscPath);
    EXPECT_EQ(actual.defaultWsKey,   expected.defaultWsKey);
    EXPECT_EQ(actual.order,          expected.order);
    EXPECT_TRUE(actual.isBuiltIn);
    EXPECT_EQ(actual.isSystem,       expected.isSystem);
}

} // namespace

TEST(BuiltinFieldCatalog, IdsAreUniqueWithinAndAcrossCatalogs) {
    std::set<std::string> seen;
    for (const auto& fd : BuiltinFieldCatalog::OutputFields()) {
        EXPECT_FALSE(fd.id.empty());
        EXPECT_TRUE(seen.insert(fd.id).second) << "duplicate output id " << fd.id;
    }
    for (const auto& fd : BuiltinFieldCatalog::InputFields()) {
        EXPECT_FALSE(fd.id.empty());
        EXPECT_TRUE(seen.insert(fd.id).second) << "duplicate input id " << fd.id;
    }
}

TEST(BuiltinFieldCatalog, OrderIsSequentialAndPositive) {
    int expected = 1;
    for (const auto& fd : BuiltinFieldCatalog::OutputFields())
        EXPECT_EQ(fd.order, expected++);
    expected = 1;
    for (const auto& fd : BuiltinFieldCatalog::InputFields())
        EXPECT_EQ(fd.order, expected++);
}

TEST(BuiltinFieldCatalog, CodeBoundHapticFieldsAreSystemFields) {
    EXPECT_TRUE(BuiltinFieldCatalog::IsSystemField("haptic_rumble"));
    EXPECT_TRUE(BuiltinFieldCatalog::IsSystemField("haptic_gain"));
    EXPECT_TRUE(BuiltinFieldCatalog::IsSystemField("xbox_trigger"));
    EXPECT_TRUE(BuiltinFieldCatalog::IsSystemField("ds_trigger_left_feedback"));
    EXPECT_TRUE(BuiltinFieldCatalog::IsSystemField("ds_trigger_right_off"));

    // Addressed through the mapping profile, not dispatched by id.
    EXPECT_FALSE(BuiltinFieldCatalog::IsSystemField("rumble_left"));
    EXPECT_FALSE(BuiltinFieldCatalog::IsSystemField("rumble_right"));
    // Output fields carry no code binding at all.
    EXPECT_FALSE(BuiltinFieldCatalog::IsSystemField("btn_weapon_main"));
    EXPECT_FALSE(BuiltinFieldCatalog::IsSystemField("axis_steering"));
    EXPECT_FALSE(BuiltinFieldCatalog::IsSystemField("no_such_field"));
}

TEST(BuiltinFieldCatalog, ShippedFileMatchesTheCompiledTable) {
    const nlohmann::json catalog = ReadShippedCatalog();
    ASSERT_TRUE(catalog.contains("output_fields"));
    ASSERT_TRUE(catalog.contains("input_fields"));

    const auto shippedOut = ParseShippedSection(catalog, "output_fields");
    const auto shippedIn  = ParseShippedSection(catalog, "input_fields");
    const auto& compiledOut = BuiltinFieldCatalog::OutputFields();
    const auto& compiledIn  = BuiltinFieldCatalog::InputFields();

    ASSERT_EQ(shippedOut.size(), compiledOut.size());
    ASSERT_EQ(shippedIn.size(),  compiledIn.size());

    for (size_t i = 0; i < compiledOut.size(); ++i) {
        SCOPED_TRACE("output " + std::to_string(i));
        ExpectSameField(shippedOut[i], compiledOut[i]);
    }
    for (size_t i = 0; i < compiledIn.size(); ++i) {
        SCOPED_TRACE("input " + std::to_string(i));
        ExpectSameField(shippedIn[i], compiledIn[i]);
    }
}

TEST(BuiltinFieldCatalog, ShippedFileStatesTheSystemFlagOnlyWhereCodeBindsAnId) {
    const nlohmann::json catalog = ReadShippedCatalog();
    for (const auto& item : catalog["output_fields"])
        EXPECT_FALSE(item.value("system", false)) << item.value("id", "");
    for (const auto& item : catalog["input_fields"]) {
        const std::string id = item.value("id", "");
        const bool expected = BuiltinFieldCatalog::IsSystemField(id);
        EXPECT_EQ(item.value("system", false), expected) << id;
    }
}

// ═════════════════════════════════════════════════════════════════════════════
// User catalog overrides
// ═════════════════════════════════════════════════════════════════════════════

TEST(FieldCatalogJson, ParseFieldDefaultsAndTypes) {
    const FieldDescriptor empty = FieldCatalogJson::ParseField(nlohmann::json::object(), false);
    EXPECT_TRUE(empty.id.empty());
    EXPECT_EQ(empty.type, FieldType::AnalogAxis);
    EXPECT_EQ(empty.order, 0);
    EXPECT_FALSE(empty.isBuiltIn);
    EXPECT_FALSE(empty.isSystem);

    const FieldDescriptor digital = FieldCatalogJson::ParseField(
        {{"id", "x"}, {"type", "digital"}, {"order", 7}}, true);
    EXPECT_EQ(digital.type, FieldType::DigitalButton);
    EXPECT_EQ(digital.order, 7);
    EXPECT_TRUE(digital.isBuiltIn);
}

TEST(FieldCatalogJson, SerializeRoundTripCarriesOrderAndOverrideFlag) {
    FieldDescriptor fd;
    fd.id = "axis_pitch";
    fd.label = "Pitch";
    fd.category = "Analog Axes";
    fd.type = FieldType::AnalogAxis;
    fd.defaultOscPath = "/input/pitch";
    fd.defaultWsKey = "pitch";
    fd.order = 3;

    const nlohmann::json custom = FieldCatalogJson::SerializeField(fd, false);
    EXPECT_EQ(custom["order"], 3);
    EXPECT_FALSE(custom.contains("override"));

    const nlohmann::json over = FieldCatalogJson::SerializeField(fd, true);
    EXPECT_TRUE(over.contains("override"));
    EXPECT_TRUE(over["override"].get<bool>());

    const FieldDescriptor parsed = FieldCatalogJson::ParseField(over, true);
    EXPECT_EQ(parsed.id, fd.id);
    EXPECT_EQ(parsed.order, fd.order);
    EXPECT_TRUE(parsed.isBuiltIn);
}

TEST(FieldCatalogJson, SameAsDefaultIgnoresTheOverrideFlag) {
    FieldDescriptor def;
    def.id = "btn_horn";
    def.label = "Horn";
    def.category = "Digital: Other";
    def.type = FieldType::DigitalButton;
    def.defaultOscPath = "/input/horn";
    def.defaultWsKey = "horn";
    def.order = 5;
    def.isBuiltIn = true;

    FieldDescriptor copy = def;
    copy.isSystem = false;
    EXPECT_TRUE(FieldCatalogJson::SameAsDefault(copy, def));

    copy.label = "Klaxon";
    EXPECT_FALSE(FieldCatalogJson::SameAsDefault(copy, def));
}

TEST(FieldCatalogJson, ApplyOverrideReplacesTheMatchingBuiltIn) {
    std::vector<FieldDescriptor> fields = BuiltinFieldCatalog::BuildInputFields();
    const FieldDescriptor base = *FieldCatalogJson::FindById(fields, "haptic_rumble");
    const FieldDescriptor over = FieldCatalogJson::ParseOverride(
        {{"id", "haptic_rumble"},
         {"label", "Rumble (renamed)"},
         {"category", "Custom Haptic"},
         {"type", "digital"},             // hand edit: system fields keep their type
         {"oscPath", "/haptic/my_rumble"},
         {"wsKey", "my_rumble"},
         {"override", true}},
        base);

    ASSERT_TRUE(FieldCatalogJson::ApplyOverride(fields, over));
    const FieldDescriptor* fd = FieldCatalogJson::FindById(fields, "haptic_rumble");
    ASSERT_NE(fd, nullptr);
    EXPECT_EQ(fd->label, "Rumble (renamed)");
    EXPECT_EQ(fd->category, "Custom Haptic");
    EXPECT_EQ(fd->defaultOscPath, "/haptic/my_rumble");
    EXPECT_EQ(fd->defaultWsKey, "my_rumble");
    EXPECT_EQ(fd->type, FieldType::AnalogAxis); // protected
    EXPECT_TRUE(fd->isBuiltIn);
    EXPECT_TRUE(fd->isSystem);
}

TEST(FieldCatalogJson, ParseOverrideKeepsShippedValuesForMissingKeys) {
    const FieldDescriptor base = *FieldCatalogJson::FindById(
        BuiltinFieldCatalog::OutputFields(), "axis_steering");

    const FieldDescriptor over = FieldCatalogJson::ParseOverride(
        {{"id", "axis_steering"}, {"oscPath", "/input/steer"}}, base);

    EXPECT_EQ(over.id, "axis_steering");
    EXPECT_EQ(over.defaultOscPath, "/input/steer");
    // Everything the override did not mention stays as shipped.
    EXPECT_EQ(over.label, base.label);
    EXPECT_EQ(over.category, base.category);
    EXPECT_EQ(over.type, base.type);
    EXPECT_EQ(over.defaultWsKey, base.defaultWsKey);
    EXPECT_EQ(over.order, base.order);
    EXPECT_TRUE(over.isBuiltIn);
}

TEST(FieldCatalogJson, ParseOverrideNeverChangesASystemFieldType) {
    const FieldDescriptor base = *FieldCatalogJson::FindById(
        BuiltinFieldCatalog::InputFields(), "xbox_trigger");
    const FieldDescriptor over = FieldCatalogJson::ParseOverride(
        {{"type", "digital"}}, base);
    EXPECT_EQ(over.type, base.type);
    EXPECT_TRUE(over.isSystem);
}

TEST(FieldCatalogJson, ApplyOverrideLeavesOtherFieldsAlone) {
    std::vector<FieldDescriptor> fields = BuiltinFieldCatalog::BuildOutputFields();
    const auto before = fields.size();
    FieldDescriptor over;
    over.id = "axis_steering";
    over.label = "Steering";
    ASSERT_TRUE(FieldCatalogJson::ApplyOverride(fields, over));
    ASSERT_EQ(fields.size(), before);
    EXPECT_EQ(FieldCatalogJson::FindById(fields, "axis_throttle")->label, "Throttle");
}

TEST(FieldCatalogJson, ApplyOverrideRejectsUnknownAndCustomIds) {
    std::vector<FieldDescriptor> fields = BuiltinFieldCatalog::BuildOutputFields();
    FieldDescriptor unknown;
    unknown.id = "does_not_exist";
    EXPECT_FALSE(FieldCatalogJson::ApplyOverride(fields, unknown));

    FieldDescriptor custom;
    custom.id = "my_custom_axis";
    custom.label = "My axis";
    fields.push_back(custom); // isBuiltIn stays false
    custom.label = "Renamed";
    EXPECT_FALSE(FieldCatalogJson::ApplyOverride(fields, custom));
    EXPECT_EQ(FieldCatalogJson::FindById(fields, "my_custom_axis")->label, "My axis");
}

// ═════════════════════════════════════════════════════════════════════════════
// Edit Field (stage 6b)
// ═════════════════════════════════════════════════════════════════════════════

TEST(FieldCatalogJson, MergeEditKeepsShippedIdAndFixedParts) {
    const FieldDescriptor def = *FieldCatalogJson::FindById(
        BuiltinFieldCatalog::InputFields(), "haptic_rumble");

    FieldDescriptor edited = def;
    edited.id             = "some_other_id"; // the editor never gets to change it
    edited.label          = "Rumble (mine)";
    edited.category       = "My haptics";
    edited.type           = (def.type == FieldType::DigitalButton)
                            ? FieldType::AnalogAxis : FieldType::DigitalButton;
    edited.defaultOscPath = "/haptic/mine";
    edited.defaultWsKey   = "mine";
    edited.isBuiltIn      = false; // attribute comes from the catalog
    edited.isSystem       = false;

    const FieldDescriptor merged = FieldCatalogJson::MergeEdit(def, edited);
    EXPECT_EQ(merged.id, def.id);
    EXPECT_EQ(merged.label, "Rumble (mine)");
    EXPECT_EQ(merged.category, "My haptics");
    EXPECT_EQ(merged.defaultOscPath, "/haptic/mine");
    EXPECT_EQ(merged.defaultWsKey, "mine");
    EXPECT_EQ(merged.type, def.type); // system field: type is fixed
    EXPECT_TRUE(merged.isBuiltIn);
    EXPECT_TRUE(merged.isSystem);
}

TEST(FieldCatalogJson, MergeEditOnACustomFieldTakesTheEditedType) {
    FieldDescriptor existing;
    existing.id = "my_axis";
    existing.label = "My axis";
    existing.type = FieldType::AnalogAxis;

    FieldDescriptor edited = existing;
    edited.type = FieldType::DigitalButton;
    edited.label = "My button";

    const FieldDescriptor merged = FieldCatalogJson::MergeEdit(existing, edited);
    EXPECT_EQ(merged.id, "my_axis");
    EXPECT_EQ(merged.label, "My button");
    EXPECT_EQ(merged.type, FieldType::DigitalButton);
    EXPECT_FALSE(merged.isBuiltIn);
    EXPECT_FALSE(merged.isSystem);
}

TEST(FieldCatalogJson, EditedShippedFieldRoundTripsAndRestoresTheDefault) {
    std::vector<FieldDescriptor> fields = BuiltinFieldCatalog::BuildOutputFields();
    const FieldDescriptor def = *FieldCatalogJson::FindById(fields, "axis_steering");

    FieldDescriptor edited = def;
    edited.label          = "Steering angle";
    edited.category       = "Chassis";
    edited.defaultOscPath = "/input/steer";
    edited.defaultWsKey   = "steer";

    const FieldDescriptor merged = FieldCatalogJson::MergeEdit(def, edited);
    const nlohmann::json saved = FieldCatalogJson::SerializeField(merged, true);
    ASSERT_TRUE(saved.contains("override"));
    EXPECT_EQ(saved["id"], "axis_steering");

    // Save and reload: parse the override on top of the shipped field.
    const FieldDescriptor parsed = FieldCatalogJson::ParseOverride(saved, def);
    ASSERT_TRUE(FieldCatalogJson::ApplyOverride(fields, parsed));

    const FieldDescriptor* after = FieldCatalogJson::FindById(fields, "axis_steering");
    ASSERT_NE(after, nullptr);
    EXPECT_EQ(after->label, "Steering angle");
    EXPECT_EQ(after->category, "Chassis");
    EXPECT_EQ(after->defaultOscPath, "/input/steer");
    EXPECT_EQ(after->defaultWsKey, "steer");
    EXPECT_TRUE(after->isBuiltIn);
    EXPECT_FALSE(FieldCatalogJson::SameAsDefault(*after, def));

    // "Restore default" puts the shipped values back.
    *FieldCatalogJson::FindById(fields, "axis_steering") = def;
    EXPECT_TRUE(FieldCatalogJson::SameAsDefault(
        *FieldCatalogJson::FindById(fields, "axis_steering"), def));
}

// ═════════════════════════════════════════════════════════════════════════════
// Field usage (stage 6b type-change warning)
// ═════════════════════════════════════════════════════════════════════════════

TEST(FieldUsage, SectionsInProfileFindsEveryReferenceKind) {
    const nlohmann::json profile = {
        {"name", "Test"},
        {"mappings", {{"steer", {{"axis", 0}}}}},
        {"button_mappings",           {{{"target_output_name", "steer"}}}},
        {"digital_mappings",          {{{"target_field_id", "steer"}}}},
        {"analog_to_digital_mappings", {{{"target_field_id", "steer"}}}},
        {"channel_mixes",             {{{"target_field_id", "steer"}}}},
        {"constant_mappings",         {{{"target_field_id", "steer"}}}},
        {"digital_toggle_states",     {{"steer", true}}},
    };

    const auto sections = InputMapping::FieldUsage::SectionsInProfile(profile, "steer");
    ASSERT_EQ(sections.size(), 7u);
    EXPECT_EQ(sections[0], "axis source");
    EXPECT_EQ(sections[1], "button mapping");
    EXPECT_EQ(sections[2], "digital mapping");
    EXPECT_EQ(sections[3], "analog-to-digital mapping");
    EXPECT_EQ(sections[4], "channel mix");
    EXPECT_EQ(sections[5], "constant");
    EXPECT_EQ(sections[6], "toggle state");

    EXPECT_TRUE(InputMapping::FieldUsage::SectionsInProfile(profile, "other").empty());
    EXPECT_TRUE(InputMapping::FieldUsage::SectionsInProfile(nlohmann::json::array(), "steer").empty());
}

TEST(FieldUsage, ScanMappingDirectoryFindsProfilesAndSkipsBrokenFiles) {
    namespace fs = std::filesystem;
    const fs::path dir = fs::temp_directory_path() / "inputbridge_field_usage_test";
    std::error_code ec;
    fs::remove_all(dir, ec);
    fs::create_directories(dir);

    auto write = [&](const char* name, const nlohmann::json& body) {
        std::ofstream out(dir / name);
        out << body.dump();
    };

    write("b_profile.json", {
        {"name", "Bravo"},
        {"digital_mappings", {{{"target_field_id", "btn_horn"}}}},
    });
    write("a_profile.json", {
        {"name", "Alpha"},
        {"mappings", {{"btn_horn", {{"axis", 0}}}}},
    });
    write("unrelated.json", {{"name", "Unrelated"}});
    write("broken.json", {{"not", "a profile"}});
    {
        std::ofstream out(dir / "malformed.json");
        out << "{ this is not json";
    }

    const auto usages = InputMapping::FieldUsage::ScanMappingDirectory(dir, "btn_horn");
    ASSERT_EQ(usages.size(), 2u);
    EXPECT_EQ(usages[0].profileName, "Alpha");
    EXPECT_EQ(usages[1].profileName, "Bravo");
    ASSERT_EQ(usages[0].sections.size(), 1u);
    EXPECT_EQ(usages[0].sections[0], "axis source");
    ASSERT_EQ(usages[1].sections.size(), 1u);
    EXPECT_EQ(usages[1].sections[0], "digital mapping");

    fs::remove_all(dir, ec);
}
