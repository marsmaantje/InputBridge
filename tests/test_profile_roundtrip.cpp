// Profile file round trip, export and import (stage 9 and stage 10).
//
// MappingProfileStore::ExportProfile writes SerializeProfile(copy) after an
// optional MakePortable, and ImportProfile reads the file back with
// ParseProfile. Both live in ProfileJson.h, which is engine-free, so the data
// path of export then import is tested here without the device manager, the
// servers or the file dialog. What stays untested is the store's own folder
// handling (name clashes, activation), which needs the whole engine.

#include "Mappers/InputMapping/DeviceMatcher.h"
#include "Mappers/InputMapping/ProfileJson.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <set>
#include <string>

using namespace InputMapping;

namespace {

const std::string kXboxUsb       = "030000005e0400008e02000014010000";
const std::string kXboxBluetooth = "050000005e040000fd02000030110000";
const std::string kDualSenseUsb  = "030000004c050000e60c000011810000";
const std::string kDualSenseBt   = "050000004c050000e60c000000010000";
const std::string kWiiBase       = "0300000057696920526d6f7465000000";
const std::string kWiiHash       = "a1b2c3d4";
const std::string kWiiOnThisPc   = kWiiBase + kWiiHash;

InputSource Axis(const std::string& guid, int axis) {
    InputSource s;
    s.deviceGuid = guid;
    s.axisIndex = axis;
    return s;
}

// A profile with something in every section the file format carries.
MappingProfile FullProfile() {
    MappingProfile p;
    p.name = "Round Trip";

    InputSource steer = Axis(kXboxUsb, 0);
    steer.invert = true;
    steer.deadzone = 0.12f;
    steer.outputRange = 5;
    steer.customRangeMin = 0.f;
    steer.customRangeMax = -1.f;
    p.outputToInput["steer"] = steer;
    InputSource gyro = Axis(kDualSenseUsb, -1);
    gyro.sensorChannel = InputSource::SensorChannel::GyroX;
    p.outputToInput["gyro_x"] = gyro;

    ButtonToAnalogMapping ba;
    ba.device_guid = kXboxUsb;
    ba.button_index = 3;
    ba.target_output_name = "boost";
    ba.on_value = 0.75f;
    ba.off_value = -0.25f;
    p.buttonMappings.push_back(ba);

    ButtonToDigitalMapping bd;
    bd.device_guid = kXboxUsb;
    bd.button_index = 7;
    bd.target_field_id = "btn_horn";
    bd.mode = ButtonToDigitalMapping::Mode::Toggle;
    p.digitalMappings.push_back(bd);
    ButtonToDigitalMapping hat;
    hat.device_guid = kWiiOnThisPc;
    hat.hat_index = 0;
    hat.hat_mask = SDL_HAT_UP;
    hat.target_field_id = "dpad_up";
    hat.mode = ButtonToDigitalMapping::Mode::SetOn;
    p.digitalMappings.push_back(hat);

    AnalogToDigitalMapping ad;
    ad.source = Axis(kXboxUsb, 5);
    ad.target_field_id = "btn_fire";
    ad.threshold = 0.4f;
    ad.invert_threshold = true;
    ad.mode = AnalogToDigitalMapping::Mode::SetOff;
    p.analogToDigitalMappings.push_back(ad);

    ChannelMix mix;
    mix.target_field_id = "throttle";
    mix.clamp_output = false;
    mix.sources.push_back({Axis(kXboxUsb, 5), 1.0f});
    mix.sources.push_back({Axis(kXboxUsb, 4), -0.5f});
    p.channelMixes.push_back(mix);

    ConstantMapping ca;
    ca.target_field_id = "gear";
    ca.kind = ConstantMapping::Kind::Analog;
    ca.analog_value = 0.5f;
    p.constantMappings.push_back(ca);
    ConstantMapping cd;
    cd.target_field_id = "lights";
    cd.kind = ConstantMapping::Kind::Digital;
    cd.digital_value = true;
    p.constantMappings.push_back(cd);
    ConstantMapping cs;
    cs.target_field_id = "connection_established";
    cs.kind = ConstantMapping::Kind::System;
    cs.system_source = SystemConstantSource::ClientSeen;
    p.constantMappings.push_back(cs);

    HapticTarget ht;
    ht.virtual_id = 2;
    ht.name = "Rumble pad";
    ht.device_guid = kDualSenseUsb;
    ht.enable_periodic = false;
    ht.enable_xbox_trigger = false;
    p.hapticTargets.push_back(ht);

    p.digitalToggleStates["btn_horn"] = true;

    p.oscOutputProtocolId = "6144e2a87b5bac50";
    p.oscInputProtocolId = "f6516c813e6edd00";
    p.wsOutputProtocolId = "ws_out";
    p.wsInputProtocolId = "ws_in";
    p.selectedProtocolView = 2;
    p.oscSendHost = "192.168.1.40";
    p.oscSendPort = 9100;
    p.oscRecvPort = 9101;
    p.oscOutputEnabled = false;
    p.oscInputEnabled = true;
    p.wsPort = 4300;
    p.wsOutputEnabled = false;
    p.wsInputEnabled = true;
    p.autoMap = true;
    return p;
}

MappingProfile Reload(const json& data) { return ParseProfile(json::parse(data.dump(4))); }

std::set<std::string> ProfileGuids(const MappingProfile& p) {
    std::set<std::string> guids;
    for (const auto& [id, s] : p.outputToInput) guids.insert(s.deviceGuid);
    for (const auto& m : p.buttonMappings) guids.insert(m.device_guid);
    for (const auto& m : p.digitalMappings) guids.insert(m.device_guid);
    for (const auto& m : p.analogToDigitalMappings) guids.insert(m.source.deviceGuid);
    for (const auto& mix : p.channelMixes)
        for (const auto& ms : mix.sources) guids.insert(ms.source.deviceGuid);
    for (const auto& t : p.hapticTargets) guids.insert(t.device_guid);
    guids.erase("");
    return guids;
}

std::filesystem::path TempDir(const std::string& name) {
    auto dir = std::filesystem::temp_directory_path() / ("inputbridge_" + name);
    std::error_code ec; // a leftover folder must not fail the test before it starts
    std::filesystem::remove_all(dir, ec);
    std::filesystem::create_directories(dir);
    return dir;
}

} // namespace

// -- Load and save -------------------------------------------------------------

TEST(ProfileRoundTrip, EverySectionSurvivesSaveAndLoad) {
    const MappingProfile original = FullProfile();
    const MappingProfile loaded = Reload(SerializeProfile(original));

    EXPECT_EQ(loaded.name, "Round Trip");

    ASSERT_EQ(loaded.outputToInput.size(), 2u);
    const InputSource& steer = loaded.outputToInput.at("steer");
    EXPECT_EQ(steer.deviceGuid, kXboxUsb);
    EXPECT_EQ(steer.axisIndex, 0);
    EXPECT_TRUE(steer.invert);
    EXPECT_FLOAT_EQ(steer.deadzone, 0.12f);
    EXPECT_EQ(steer.outputRange, 5);
    EXPECT_FLOAT_EQ(steer.customRangeMin, 0.f);
    EXPECT_FLOAT_EQ(steer.customRangeMax, -1.f); // an inverted custom range stays inverted
    EXPECT_EQ(loaded.outputToInput.at("gyro_x").sensorChannel, InputSource::SensorChannel::GyroX);

    ASSERT_EQ(loaded.buttonMappings.size(), 1u);
    EXPECT_EQ(loaded.buttonMappings[0].button_index, 3);
    EXPECT_EQ(loaded.buttonMappings[0].target_output_name, "boost");
    EXPECT_FLOAT_EQ(loaded.buttonMappings[0].on_value, 0.75f);
    EXPECT_FLOAT_EQ(loaded.buttonMappings[0].off_value, -0.25f);

    ASSERT_EQ(loaded.digitalMappings.size(), 2u);
    EXPECT_EQ(loaded.digitalMappings[0].mode, ButtonToDigitalMapping::Mode::Toggle);
    EXPECT_EQ(loaded.digitalMappings[1].hat_index, 0);
    EXPECT_EQ(loaded.digitalMappings[1].hat_mask, (int)SDL_HAT_UP);
    EXPECT_EQ(loaded.digitalMappings[1].mode, ButtonToDigitalMapping::Mode::SetOn);

    ASSERT_EQ(loaded.analogToDigitalMappings.size(), 1u);
    EXPECT_EQ(loaded.analogToDigitalMappings[0].source.axisIndex, 5);
    EXPECT_FLOAT_EQ(loaded.analogToDigitalMappings[0].threshold, 0.4f);
    EXPECT_TRUE(loaded.analogToDigitalMappings[0].invert_threshold);
    EXPECT_EQ(loaded.analogToDigitalMappings[0].mode, AnalogToDigitalMapping::Mode::SetOff);

    ASSERT_EQ(loaded.channelMixes.size(), 1u);
    EXPECT_FALSE(loaded.channelMixes[0].clamp_output);
    ASSERT_EQ(loaded.channelMixes[0].sources.size(), 2u);
    EXPECT_FLOAT_EQ(loaded.channelMixes[0].sources[1].weight, -0.5f);

    ASSERT_EQ(loaded.constantMappings.size(), 3u);
    EXPECT_EQ(loaded.constantMappings[0].kind, ConstantMapping::Kind::Analog);
    EXPECT_FLOAT_EQ(loaded.constantMappings[0].analog_value, 0.5f);
    EXPECT_EQ(loaded.constantMappings[1].kind, ConstantMapping::Kind::Digital);
    EXPECT_TRUE(loaded.constantMappings[1].digital_value);
    EXPECT_EQ(loaded.constantMappings[2].kind, ConstantMapping::Kind::System);
    EXPECT_EQ(loaded.constantMappings[2].system_source, SystemConstantSource::ClientSeen);

    ASSERT_EQ(loaded.hapticTargets.size(), 1u);
    EXPECT_EQ(loaded.hapticTargets[0].virtual_id, 2);
    EXPECT_EQ(loaded.hapticTargets[0].device_guid, kDualSenseUsb);
    EXPECT_FALSE(loaded.hapticTargets[0].enable_periodic);
    EXPECT_FALSE(loaded.hapticTargets[0].enable_xbox_trigger);
    EXPECT_TRUE(loaded.hapticTargets[0].enable_rumble);

    EXPECT_TRUE(loaded.digitalToggleStates.at("btn_horn"));
    EXPECT_EQ(loaded.oscOutputProtocolId, "6144e2a87b5bac50");
    EXPECT_EQ(loaded.oscInputProtocolId, "f6516c813e6edd00");
    EXPECT_EQ(loaded.wsOutputProtocolId, "ws_out");
    EXPECT_EQ(loaded.wsInputProtocolId, "ws_in");
    EXPECT_EQ(loaded.selectedProtocolView, 2);
    EXPECT_EQ(loaded.oscSendHost, "192.168.1.40");
    EXPECT_EQ(loaded.oscSendPort, 9100);
    EXPECT_EQ(loaded.oscRecvPort, 9101);
    EXPECT_FALSE(loaded.oscOutputEnabled);
    EXPECT_EQ(loaded.wsPort, 4300);
    EXPECT_FALSE(loaded.wsOutputEnabled);
    EXPECT_TRUE(loaded.autoMap);
    EXPECT_FALSE(loaded.portable);
}

TEST(ProfileRoundTrip, SecondSaveIsIdenticalToTheFirst) {
    const json first = SerializeProfile(FullProfile());
    const json second = SerializeProfile(Reload(first));
    EXPECT_EQ(first, second);
}

TEST(ProfileRoundTrip, WritesTheCurrentVersion) {
    EXPECT_EQ(SerializeProfile(FullProfile())["profile_version"], kProfileVersion);
}

TEST(ProfileRoundTrip, SurvivesAFileOnDisk) {
    const auto dir = TempDir("roundtrip");
    const auto path = dir / "Round Trip.json";
    const json written = SerializeProfile(FullProfile());
    {
        std::ofstream out(path);
        out << written.dump(4);
    }
    json read;
    {
        // Closed before the folder is removed: Windows cannot delete an open file.
        std::ifstream in(path);
        ASSERT_TRUE(in.good());
        read = json::parse(in);
    }
    EXPECT_EQ(SerializeProfile(ParseProfile(read)), written);
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
}

// -- Older and damaged files ------------------------------------------------------

TEST(ProfileRoundTrip, VersionOneFileLoadsUnchangedAndNotPortable) {
    // What 0.13.0 wrote: no profile_version, no constants, no device_match, no portable.
    const json v1 = {
        {"name", "Old"},
        {"mappings", {{"steer", {{"device_guid", kXboxUsb}, {"axis", 2}, {"deadzone", 0.2}}}}},
        {"digital_mappings", {{{"device_guid", kXboxUsb}, {"button_index", 4}, {"target_field_id", "btn_a"},
                               {"is_toggle", true}}}},
    };
    const MappingProfile p = ParseProfile(v1);
    EXPECT_EQ(p.name, "Old");
    EXPECT_FALSE(p.portable);
    EXPECT_FALSE(p.autoMap);
    EXPECT_TRUE(p.devices.empty());
    EXPECT_TRUE(p.constantMappings.empty());
    EXPECT_EQ(p.outputToInput.at("steer").axisIndex, 2);
    EXPECT_FLOAT_EQ(p.outputToInput.at("steer").deadzone, 0.2f);
    ASSERT_EQ(p.digitalMappings.size(), 1u);
    EXPECT_EQ(p.digitalMappings[0].mode, ButtonToDigitalMapping::Mode::Toggle); // legacy is_toggle
    EXPECT_EQ(p.digitalMappings[0].button_index, 4);

    // Defaults for the server settings a version 1 file does not carry.
    EXPECT_EQ(p.oscSendHost, "127.0.0.1");
    EXPECT_EQ(p.oscSendPort, 9066);
    EXPECT_EQ(p.oscRecvPort, 9068);
    EXPECT_EQ(p.wsPort, 4269);

    // The first save upgrades it, and the bindings are untouched.
    const json saved = SerializeProfile(p);
    EXPECT_EQ(saved["profile_version"], kProfileVersion);
    EXPECT_EQ(ParseProfile(saved).outputToInput.at("steer").axisIndex, 2);
}

TEST(ProfileRoundTrip, KeysFromANewerVersionAreIgnored) {
    json data = SerializeProfile(FullProfile());
    data["added_in_a_later_version"] = {{"anything", 1}};
    data["mappings"]["steer"]["future_option"] = true;
    EXPECT_NO_THROW({
        const MappingProfile p = ParseProfile(data);
        EXPECT_EQ(p.outputToInput.at("steer").axisIndex, 0);
    });
}

TEST(ProfileRoundTrip, FileWithoutANameIsRejected) {
    EXPECT_THROW(ParseProfile(json{{"mappings", json::object()}}), std::exception);
    EXPECT_THROW(ParseProfile(json{{"name", ""}}), std::exception);
    EXPECT_THROW(ParseProfile(json{{"name", 5}}), std::exception);
}

// -- Export with "Make portable" ---------------------------------------------------

TEST(ProfileExport, PortableCopyDropsMachineSpecificData) {
    const MappingProfile original = FullProfile();
    MappingProfile exported = original;
    MakePortable(exported);
    const std::string text = SerializeProfile(exported).dump(4);

    EXPECT_EQ(text.find(kWiiHash), std::string::npos) << "the Wii Remote machine hash was exported";

    const MappingProfile imported = Reload(SerializeProfile(exported));
    EXPECT_TRUE(imported.portable);
    EXPECT_EQ(imported.oscSendHost, "127.0.0.1");
    EXPECT_EQ(imported.oscSendPort, 9100); // ports are kept
    EXPECT_EQ(imported.oscRecvPort, 9101);
    EXPECT_EQ(imported.wsPort, 4300);
    EXPECT_EQ(imported.digitalMappings[1].device_guid, kWiiBase);
}

TEST(ProfileExport, PortableCopyDoesNotChangeTheOriginal) {
    const MappingProfile original = FullProfile();
    MappingProfile exported = original;
    MakePortable(exported);
    EXPECT_FALSE(original.portable);
    EXPECT_EQ(original.oscSendHost, "192.168.1.40");
    EXPECT_EQ(original.digitalMappings[1].device_guid, kWiiOnThisPc);
}

TEST(ProfileExport, NeverChangesButtonOrAxisNumbers) {
    MappingProfile exported = FullProfile();
    MakePortable(exported);
    const MappingProfile imported = Reload(SerializeProfile(exported));
    const MappingProfile original = FullProfile();

    EXPECT_EQ(imported.outputToInput.at("steer").axisIndex, original.outputToInput.at("steer").axisIndex);
    EXPECT_EQ(imported.buttonMappings[0].button_index, original.buttonMappings[0].button_index);
    EXPECT_EQ(imported.digitalMappings[0].button_index, original.digitalMappings[0].button_index);
    EXPECT_EQ(imported.digitalMappings[1].hat_index, original.digitalMappings[1].hat_index);
    EXPECT_EQ(imported.digitalMappings[1].hat_mask, original.digitalMappings[1].hat_mask);
    EXPECT_EQ(imported.analogToDigitalMappings[0].source.axisIndex, 5);
    EXPECT_EQ(imported.channelMixes[0].sources[1].source.axisIndex, 4);
}

TEST(ProfileExport, DeviceTableNamesEveryDeviceOnce) {
    MappingProfile exported = FullProfile();
    MakePortable(exported);
    const MappingProfile imported = Reload(SerializeProfile(exported));

    std::set<std::string> listed;
    for (const auto& d : imported.devices) {
        EXPECT_TRUE(listed.insert(d.guid).second) << "device listed twice: " << d.guid;
        EXPECT_FALSE(d.label.empty());
    }
    // Every device the bindings use is in the table, and nothing else is.
    EXPECT_EQ(listed, ProfileGuids(imported));
    EXPECT_EQ(listed, (std::set<std::string>{kXboxUsb, kDualSenseUsb, kWiiBase}));

    for (const auto& d : imported.devices)
        if (d.guid == kXboxUsb) {
            EXPECT_EQ(d.vendor_id, 0x045eu);
            EXPECT_EQ(d.product_id, 0x028eu);
            EXPECT_EQ(d.family, "xbox");
        }
}

TEST(ProfileExport, ImportedPortableFileBindsOnAnotherConnectionType) {
    // Exported on a PC where the pads are on USB, imported where they are not.
    MappingProfile exported = FullProfile();
    MakePortable(exported);
    const MappingProfile imported = Reload(SerializeProfile(exported));

    // The same DualSense over Bluetooth: same vendor and product id, so by model.
    const std::string dualSense = imported.hapticTargets.at(0).device_guid;
    ASSERT_EQ(dualSense, kDualSenseUsb);
    const DeviceMatch byModel = MatchDevice(dualSense, 0, imported.portable, {{3, kDualSenseBt, 0, "DualSense"}});
    EXPECT_EQ(byModel.level, MatchLevel::Model);
    EXPECT_EQ(byModel.id, 3u);

    // A different Xbox pad (another product id): by family only.
    const std::string xbox = imported.outputToInput.at("steer").deviceGuid;
    ASSERT_EQ(xbox, kXboxUsb);
    const DeviceMatch byFamily = MatchDevice(xbox, 0, imported.portable, {{7, kXboxBluetooth, 0, "Xbox pad"}});
    EXPECT_EQ(byFamily.level, MatchLevel::Family);
    EXPECT_EQ(byFamily.id, 7u);
}

TEST(ProfileExport, UnsharedProfileStaysBoundToItsOwnDevice) {
    // The same file, exported without "Make portable": no loose matching.
    const MappingProfile imported = Reload(SerializeProfile(FullProfile()));
    const std::vector<DeviceCandidate> connected = {{7, kXboxBluetooth, 0, "Xbox pad"}};
    const DeviceMatch m = MatchDevice(imported.outputToInput.at("steer").deviceGuid, 0, imported.portable, connected);
    EXPECT_EQ(m.level, MatchLevel::None);
}

TEST(ProfileExport, ReExportOfAnImportedFileIsStable) {
    MappingProfile exported = FullProfile();
    MakePortable(exported);
    const json first = SerializeProfile(exported);
    MappingProfile again = Reload(first);
    MakePortable(again);
    EXPECT_EQ(SerializeProfile(again), first);
}

// -- Files shipped in mappings/ ----------------------------------------------------

namespace {

std::filesystem::path SourceDir() { return std::filesystem::path(IB_SOURCE_DIR); }

json ReadJson(const std::filesystem::path& path) {
    std::ifstream in(path);
    EXPECT_TRUE(in.good()) << path;
    return json::parse(in);
}

std::set<std::string> TargetIds(const MappingProfile& p) {
    std::set<std::string> ids;
    for (const auto& [id, s] : p.outputToInput) ids.insert(id);
    for (const auto& m : p.buttonMappings) ids.insert(m.target_output_name);
    for (const auto& m : p.digitalMappings) ids.insert(m.target_field_id);
    for (const auto& m : p.analogToDigitalMappings) ids.insert(m.target_field_id);
    for (const auto& m : p.channelMixes) ids.insert(m.target_field_id);
    for (const auto& m : p.constantMappings) ids.insert(m.target_field_id);
    ids.erase("");
    return ids;
}

std::set<std::string> DefinitionFieldIds(const std::string& protocolId) {
    std::set<std::string> ids;
    const auto path = SourceDir() / "protocols" / "definitions" / (protocolId + ".json");
    if (!std::filesystem::exists(path)) return ids;
    const json definition = ReadJson(path); // a named object: iterating a temporary's member would dangle
    for (const auto& f : definition["fields"]) ids.insert(f.value("fieldId", ""));
    return ids;
}

} // namespace

TEST(ShippedMappings, EveryFileLoadsAndRoundTrips) {
    int count = 0;
    for (const auto& entry : std::filesystem::directory_iterator(SourceDir() / "mappings")) {
        if (entry.path().extension() != ".json") continue;
        ++count;
        SCOPED_TRACE(entry.path().filename().string());
        MappingProfile p;
        ASSERT_NO_THROW(p = ParseProfile(ReadJson(entry.path())));
        EXPECT_FALSE(p.name.empty());
        // Saving and loading again changes nothing, so a shipped file does not drift.
        const json saved = SerializeProfile(p);
        EXPECT_EQ(SerializeProfile(ParseProfile(saved)), saved);
    }
    EXPECT_GE(count, 8);
}

TEST(ShippedMappings, ResoniteGamepadMappingsArePortableVersionThree) {
    int count = 0;
    for (const auto& entry : std::filesystem::directory_iterator(SourceDir() / "mappings")) {
        const std::string file = entry.path().filename().string();
        if (file.rfind("Resonite OSC Gamepad - ", 0) != 0) continue;
        ++count;
        SCOPED_TRACE(file);
        const json raw = ReadJson(entry.path());
        EXPECT_EQ(raw.value("profile_version", 0), 3);
        const MappingProfile p = ParseProfile(raw);
        EXPECT_TRUE(p.portable);
        EXPECT_EQ(p.oscOutputProtocolId, "6144e2a87b5bac50");
        EXPECT_FALSE(p.devices.empty());
        for (const auto& d : p.devices) EXPECT_NE(d.vendor_id | d.product_id, 0u) << d.guid;
        // Every device a binding uses has an entry in device_match.
        std::set<std::string> listed;
        for (const auto& d : p.devices) listed.insert(d.guid);
        EXPECT_EQ(listed, ProfileGuids(p));
        EXPECT_EQ(p.oscSendHost, "127.0.0.1");
    }
    EXPECT_EQ(count, 4);
}

TEST(ShippedMappings, EveryTargetResolvesInItsProtocol) {
    for (const auto& entry : std::filesystem::directory_iterator(SourceDir() / "mappings")) {
        if (entry.path().extension() != ".json") continue;
        SCOPED_TRACE(entry.path().filename().string());
        const MappingProfile p = ParseProfile(ReadJson(entry.path()));
        if (p.oscOutputProtocolId.empty()) continue;
        const auto fields = DefinitionFieldIds(p.oscOutputProtocolId);
        ASSERT_FALSE(fields.empty()) << "protocol " << p.oscOutputProtocolId << " not found";
        for (const auto& id : TargetIds(p)) {
            const bool legacyName = std::find(kGenericOutputs.begin(), kGenericOutputs.end(), id) != kGenericOutputs.end();
            EXPECT_TRUE(fields.count(id) || legacyName) << "no field '" << id << "' in " << p.oscOutputProtocolId;
        }
    }
}
