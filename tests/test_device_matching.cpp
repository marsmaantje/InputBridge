#include "Mappers/InputMapping/DeviceMatcher.h"
#include "Mappers/InputMapping/ProfileDevices.h"

#include <gtest/gtest.h>

using namespace InputMapping;

namespace {
// Real layouts: bus, crc, vendor, 0, product, 0, version, driver bytes.
const std::string kXboxUsb       = "030000005e0400008e02000014010000";
const std::string kXboxBluetooth = "050000005e040000fd02000030110000";
const std::string kDualSenseUsb  = "030000004c050000e60c000011810000";
const std::string kDualSenseBt   = "050000004c050000e60c000000010000";
const std::string kDualShock4Usb = "030000004c050000cc09000000010000";
const std::string kDualShock4Bt  = "050000004c050000cc09000000010000";
// A virtual device: a name instead of vendor and product, plus a machine hash.
const std::string kWiiBase       = "0300000057696920526d6f7465000000";
const std::string kWiiOnThisPc   = kWiiBase + "a1b2c3d4";

DeviceCandidate Dev(uint32_t id, const std::string& guid, int order) { return {id, guid, order, "dev"}; }
}

TEST(DeviceIdentity, ParsesUsbAndBluetooth) {
    const auto usb = ParseDeviceGuid(kDualSenseUsb);
    ASSERT_TRUE(usb.valid);
    EXPECT_EQ(usb.vendor, 0x054c);
    EXPECT_EQ(usb.product, 0x0ce6);
    EXPECT_EQ(usb.bus, 3);
    const auto bt = ParseDeviceGuid(kDualSenseBt);
    EXPECT_EQ(bt.bus, 5);
    EXPECT_EQ(bt.vendor, usb.vendor);
    EXPECT_EQ(bt.product, usb.product);
}

TEST(DeviceIdentity, XboxAndFamilies) {
    const auto x = ParseDeviceGuid(kXboxUsb);
    EXPECT_EQ(x.vendor, 0x045e);
    EXPECT_EQ(x.product, 0x028e);
    EXPECT_EQ(x.version, 0x0114);
    EXPECT_EQ(FamilyFromIds(x.vendor, x.product), "xbox");
    EXPECT_EQ(FamilyFromIds(0x054c, 0x0ce6), "ps5");
    EXPECT_EQ(FamilyFromIds(0x054c, 0x09cc), "ps4");
    EXPECT_EQ(FamilyFromIds(0x1234, 0x5678), "");
}

TEST(DeviceIdentity, SuffixAndVirtualDevices) {
    const auto wii = ParseDeviceGuid(kWiiOnThisPc);
    ASSERT_TRUE(wii.valid);
    EXPECT_EQ(wii.base, kWiiBase);
    EXPECT_EQ(wii.suffix, "a1b2c3d4");
    EXPECT_FALSE(wii.hasModel());
}

TEST(DeviceIdentity, MalformedStrings) {
    EXPECT_FALSE(ParseDeviceGuid("").valid);
    EXPECT_FALSE(ParseDeviceGuid("0300").valid);
    EXPECT_FALSE(ParseDeviceGuid(std::string(32, 'z')).valid);
    EXPECT_EQ(DeviceLabel(ParseDeviceGuid("nonsense")), "Unknown device");
    EXPECT_EQ(DeviceLabel(ParseDeviceGuid(kDualShock4Usb)), "PS4 controller");
}

TEST(DeviceMatcher, ExactComesFirstAndNeedsNoPortableFlag) {
    const auto m = MatchDevice(kDualSenseUsb, 0, false, {Dev(7, kDualSenseBt, 0), Dev(8, kDualSenseUsb, 1)});
    EXPECT_EQ(m.level, MatchLevel::Exact);
    EXPECT_EQ(m.id, 8u);
}

TEST(DeviceMatcher, NotPortableMeansExactOnly) {
    const auto m = MatchDevice(kDualSenseUsb, 0, false, {Dev(7, kDualSenseBt, 0)});
    EXPECT_EQ(m.level, MatchLevel::None);
    EXPECT_EQ(m.id, 0u);
}

TEST(DeviceMatcher, ModelMatchIgnoresBusAndOperatingSystem) {
    const auto m = MatchDevice(kDualSenseUsb, 0, true, {Dev(7, kDualSenseBt, 0)});
    EXPECT_EQ(m.level, MatchLevel::Model);
    EXPECT_EQ(m.id, 7u);
}

TEST(DeviceMatcher, FamilyIsTheLastStep) {
    // A DualShock 4 profile on a machine that only has another PS4 model.
    const std::string otherPs4 = "030000004c050000a00b000000010000"; // 0x0ba0, the DS4 dongle
    const auto m = MatchDevice(kDualShock4Usb, 0, true, {Dev(3, otherPs4, 0), Dev(4, kXboxUsb, 1)});
    EXPECT_EQ(m.level, MatchLevel::Family);
    EXPECT_EQ(m.id, 3u);
    // A PS5 pad is a different family from the PS4 entry.
    EXPECT_EQ(MatchDevice(kDualShock4Usb, 0, true, {Dev(5, kDualSenseUsb, 0)}).level, MatchLevel::None);
    // Unknown models have no family step.
    EXPECT_EQ(MatchDevice("03000000123400007856000000000000", 0, true, {Dev(5, kXboxUsb, 0)}).level, MatchLevel::None);
}

TEST(DeviceMatcher, ModelBeatsFamily) {
    const auto m = MatchDevice(kDualShock4Usb, 0, true,
                               {Dev(1, "030000004c050000a00b000000010000", 0), Dev(2, kDualShock4Bt, 1)});
    EXPECT_EQ(m.level, MatchLevel::Model);
    EXPECT_EQ(m.id, 2u);
}

TEST(DeviceMatcher, TwoIdenticalPadsAreStableAndPickable) {
    // Connected in this order; the list order given to the matcher is shuffled.
    std::vector<DeviceCandidate> pads{Dev(20, kDualSenseUsb, 2), Dev(10, kDualSenseUsb, 1)};
    EXPECT_EQ(MatchDevice(kDualSenseUsb, 0, false, pads).id, 10u);
    EXPECT_EQ(MatchDevice(kDualSenseUsb, 1, false, pads).id, 20u);
    EXPECT_EQ(MatchDevice(kDualSenseUsb, 5, false, pads).id, 20u); // beyond the end: the last
    EXPECT_EQ(MatchDevice(kDualSenseUsb, 0, false, pads).count, 2);
}

TEST(DeviceMatcher, WiiRemoteMatchesByKindWhenPortable) {
    const std::vector<DeviceCandidate> here{Dev(9, kWiiBase + "ffff0000", 0)};
    EXPECT_EQ(MatchDevice(kWiiOnThisPc, 0, false, here).level, MatchLevel::None);
    const auto m = MatchDevice(kWiiOnThisPc, 0, true, here);
    EXPECT_EQ(m.level, MatchLevel::Model);
    EXPECT_EQ(m.id, 9u);
}

TEST(ProfileDevices, TableIsDerivedFromTheGuids) {
    MappingProfile p;
    p.outputToInput["steer"].deviceGuid = kDualSenseUsb;
    p.digitalMappings.push_back({});
    p.digitalMappings[0].device_guid = kXboxUsb;
    RefreshDeviceTable(p);
    ASSERT_EQ(p.devices.size(), 2u);
    const SavedDevice* ds = FindSavedDevice(p, kDualSenseUsb);
    ASSERT_NE(ds, nullptr);
    EXPECT_EQ(ds->vendor_id, 0x054cu);
    EXPECT_EQ(ds->family, "ps5");
    EXPECT_EQ(ds->label, "PS5 controller");
}

TEST(ProfileDevices, RepointChangesEverySixPlacesAndNothingElse) {
    MappingProfile p;
    p.outputToInput["a"].deviceGuid = kDualSenseUsb;
    p.outputToInput["b"].deviceGuid = kXboxUsb; // another device: must stay
    p.hapticTargets.push_back({});
    p.hapticTargets[0].device_guid = kDualSenseUsb;
    p.buttonMappings.push_back({});
    p.buttonMappings[0].device_guid = kDualSenseUsb;
    p.digitalMappings.push_back({});
    p.digitalMappings[0].device_guid = kDualSenseUsb;
    p.analogToDigitalMappings.push_back({});
    p.analogToDigitalMappings[0].source.deviceGuid = kDualSenseUsb;
    ChannelMix mix;
    mix.sources.push_back({});
    mix.sources[0].source.deviceGuid = kDualSenseUsb;
    p.channelMixes.push_back(mix);
    p.outputToInput["a"].axisIndex = 3; // not a guid: must stay
    p.oscSendPort = 1234;

    EXPECT_EQ(RepointDevice(p, kDualSenseUsb, kDualShock4Usb), 6);
    EXPECT_EQ(p.outputToInput["a"].deviceGuid, kDualShock4Usb);
    EXPECT_EQ(p.hapticTargets[0].device_guid, kDualShock4Usb);
    EXPECT_EQ(p.buttonMappings[0].device_guid, kDualShock4Usb);
    EXPECT_EQ(p.digitalMappings[0].device_guid, kDualShock4Usb);
    EXPECT_EQ(p.analogToDigitalMappings[0].source.deviceGuid, kDualShock4Usb);
    EXPECT_EQ(p.channelMixes[0].sources[0].source.deviceGuid, kDualShock4Usb);
    EXPECT_EQ(p.outputToInput["b"].deviceGuid, kXboxUsb);
    EXPECT_EQ(p.outputToInput["a"].axisIndex, 3);
    EXPECT_EQ(p.oscSendPort, 1234);
    EXPECT_EQ(DistinctDeviceGuids(p).size(), 2u);
    EXPECT_EQ(RepointDevice(p, kDualSenseUsb, kXboxUsb), 0); // nothing refers to it any more
}

TEST(ProfileDevices, MakePortableDropsMachineSpecificData) {
    MappingProfile p;
    p.outputToInput["a"].deviceGuid = kWiiOnThisPc;
    p.oscSendHost = "192.168.1.50";
    MakePortable(p);
    EXPECT_TRUE(p.portable);
    EXPECT_EQ(p.outputToInput["a"].deviceGuid, kWiiBase);
    EXPECT_EQ(p.oscSendHost, "127.0.0.1");
    ASSERT_EQ(p.devices.size(), 1u);
}

TEST(ProfileDevices, JsonRoundTripAndOldFiles) {
    MappingProfile p;
    p.outputToInput["a"].deviceGuid = kDualSenseUsb;
    p.portable = true;
    RefreshDeviceTable(p);
    p.devices[0].slot = 1;
    nlohmann::json data;
    SerializeDevices(p, data);
    MappingProfile loaded;
    ParseDevices(data, loaded);
    EXPECT_TRUE(loaded.portable);
    ASSERT_EQ(loaded.devices.size(), 1u);
    EXPECT_EQ(loaded.devices[0].slot, 1);
    EXPECT_EQ(loaded.devices[0].family, "ps5");

    MappingProfile old;
    ParseDevices(nlohmann::json::object(), old);
    EXPECT_FALSE(old.portable);
    EXPECT_TRUE(old.devices.empty());
}

TEST(ProfileDevices, PortableProfileBindsOnADifferentGuid) {
    // The whole point: made on a USB pad, loaded where only a Bluetooth pad exists.
    MappingProfile p;
    p.outputToInput["a"].deviceGuid = kDualSenseUsb;
    MakePortable(p);
    const auto match = MatchDevice(p.outputToInput["a"].deviceGuid, 0, p.portable, {Dev(4, kDualSenseBt, 0)});
    EXPECT_EQ(match.level, MatchLevel::Model);
    EXPECT_EQ(match.id, 4u);
}

// -- Auto-map flag and re-point preview ---------------------------------------

TEST(AutoMap, AllowsLooseMatchFromEitherFlag) {
    MappingProfile p;
    EXPECT_FALSE(p.AllowsLooseMatch());
    p.autoMap = true;
    EXPECT_TRUE(p.AllowsLooseMatch());
    p.autoMap = false;
    p.portable = true;
    EXPECT_TRUE(p.AllowsLooseMatch());
}

TEST(AutoMap, SameTypeDeviceIsUsedOnlyWhenOn) {
    // A saved DualShock 4 finds a connected DualShock 4 over Bluetooth only with the flag on.
    const std::vector<DeviceCandidate> devices = {Dev(7, kDualShock4Bt, 0)};
    MappingProfile p;
    EXPECT_EQ(MatchDevice(kDualShock4Usb, 0, p.AllowsLooseMatch(), devices).level, MatchLevel::None);
    p.autoMap = true;
    EXPECT_EQ(MatchDevice(kDualShock4Usb, 0, p.AllowsLooseMatch(), devices).level, MatchLevel::Model);
}

TEST(AutoMap, FlagSurvivesJsonAndOldFilesAreOff) {
    MappingProfile p;
    p.autoMap = true;
    nlohmann::json j;
    SerializeDevices(p, j);
    MappingProfile back;
    ParseDevices(j, back);
    EXPECT_TRUE(back.autoMap);
    MappingProfile old;
    ParseDevices(nlohmann::json::object(), old);
    EXPECT_FALSE(old.autoMap);
}

TEST(RepointPreview, ListsBindingsOfOneDeviceAndChecksFit) {
    MappingProfile p;
    p.outputToInput["steer"].deviceGuid = kXboxUsb;
    p.outputToInput["steer"].axisIndex = 0;
    p.outputToInput["throttle"].deviceGuid = kDualSenseUsb; // another device: not listed
    ButtonToDigitalMapping b;
    b.device_guid = kXboxUsb;
    b.button_index = 12;
    b.target_field_id = "horn";
    p.digitalMappings.push_back(b);

    const auto rows = PreviewRepoint(p, kXboxUsb, [](InputSource::SensorChannel) { return std::string("sensor"); });
    ASSERT_EQ(rows.size(), 2u);

    const InputCounts small{true, 2, 8, 1};
    int fits = 0, missing = 0;
    for (const auto& r : rows) {
        const InputFit f = CheckFit(r, small);
        fits += f == InputFit::Fits;
        missing += f == InputFit::Missing;
    }
    EXPECT_EQ(fits, 1);    // axis 0 exists
    EXPECT_EQ(missing, 1); // button 12 does not
    EXPECT_EQ(CheckFit(rows[0], InputCounts{}), InputFit::Unknown);
}
