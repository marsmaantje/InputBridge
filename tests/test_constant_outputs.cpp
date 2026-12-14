// test_constant_outputs.cpp
//
// Stage 5, constant outputs. Tests the engine-free rules in
// Mappers/InputMapping/ConstantOutputs.h: resolving analog/digital/system
// constants, the "does anything else write this field" shadow rule that
// decides precedence, and the additive profile JSON.
//
// The runtime wiring (OutputRuntimeUpdater) and the editor section
// (InputMapperUI) are not reachable without SDL singletons, so the pipeline
// shape is asserted here through the same helpers the runtime uses.

#include <gtest/gtest.h>

#include "Mappers/InputMapping/ConstantOutputs.h"

#include <vector>

using namespace InputMapping;
using Kind = ConstantMapping::Kind;

namespace {

ConstantMapping Analog(std::string fieldId, float value) {
    ConstantMapping c;
    c.target_field_id = std::move(fieldId);
    c.kind = Kind::Analog;
    c.analog_value = value;
    return c;
}

ConstantMapping Digital(std::string fieldId, bool value) {
    ConstantMapping c;
    c.target_field_id = std::move(fieldId);
    c.kind = Kind::Digital;
    c.digital_value = value;
    return c;
}

ConstantMapping System(std::string fieldId, SystemConstantSource source) {
    ConstantMapping c;
    c.target_field_id = std::move(fieldId);
    c.kind = Kind::System;
    c.system_source = source;
    return c;
}

} // namespace

// -----------------------------------------------------------------------------
// Resolution
// -----------------------------------------------------------------------------

TEST(ConstantOutputs, AnalogConstantKeepsItsNumber) {
    const ConstantMapping c = Analog("axis_pitch", -0.25f);
    EXPECT_FLOAT_EQ(ResolveConstantAnalogValue(c, {}), -0.25f);
}

TEST(ConstantOutputs, DigitalConstantResolvesToOneOrZero) {
    EXPECT_FLOAT_EQ(ResolveConstantAnalogValue(Digital("btn", true), {}), 1.f);
    EXPECT_FLOAT_EQ(ResolveConstantAnalogValue(Digital("btn", false), {}), 0.f);
}

TEST(ConstantOutputs, DigitalConstantResolvesForDigitalFields) {
    EXPECT_TRUE(ResolveConstantDigitalValue(Digital("btn", true), {}));
    EXPECT_FALSE(ResolveConstantDigitalValue(Digital("btn", false), {}));
}

TEST(ConstantOutputs, SystemServerRunningFollowsTheServerState) {
    const ConstantMapping c = System("connection_established", SystemConstantSource::ServerRunning);
    EXPECT_FALSE(ResolveConstantDigitalValue(c, {false, false}));
    EXPECT_FALSE(ResolveConstantDigitalValue(c, {false, true}));
    EXPECT_TRUE(ResolveConstantDigitalValue(c, {true, false}));
    EXPECT_TRUE(ResolveConstantDigitalValue(c, {true, true}));
    EXPECT_FLOAT_EQ(ResolveConstantAnalogValue(c, {true, false}), 1.f);
    EXPECT_FLOAT_EQ(ResolveConstantAnalogValue(c, {false, true}), 0.f);
}

TEST(ConstantOutputs, SystemClientSeenFollowsTheClientState) {
    const ConstantMapping c = System("connection_established", SystemConstantSource::ClientSeen);
    EXPECT_FALSE(ResolveConstantDigitalValue(c, {true, false}));
    EXPECT_TRUE(ResolveConstantDigitalValue(c, {false, true}));
    EXPECT_TRUE(ResolveConstantDigitalValue(c, {true, true}));
}

TEST(ConstantOutputs, AnalogConstantOnADigitalFieldSwitchesAtHalf) {
    EXPECT_FALSE(ResolveConstantDigitalValue(Analog("field", 0.49f), {}));
    EXPECT_TRUE(ResolveConstantDigitalValue(Analog("field", 0.5f), {}));
    EXPECT_TRUE(ResolveConstantDigitalValue(Analog("field", 1.f), {}));
}

// -----------------------------------------------------------------------------
// Lookup
// -----------------------------------------------------------------------------

TEST(ConstantOutputs, EmptyProfileHasNoConstants) {
    const MappingProfile profile;
    EXPECT_TRUE(profile.constantMappings.empty());
    EXPECT_FALSE(HasConstant(profile, "axis_pitch"));
    EXPECT_FALSE(ConstantIsShadowed(profile, "axis_pitch"));
}

TEST(ConstantOutputs, HasConstantMatchesOnlyTheTargetField) {
    MappingProfile profile;
    profile.constantMappings.push_back(Analog("axis_pitch", 0.5f));
    EXPECT_TRUE(HasConstant(profile, "axis_pitch"));
    EXPECT_FALSE(HasConstant(profile, "axis_roll"));
    EXPECT_FALSE(HasConstant(profile, ""));
}

TEST(ConstantOutputs, FindConstantReturnsTheFirstDuplicate) {
    MappingProfile profile;
    profile.constantMappings.push_back(Analog("axis_pitch", 0.25f));
    profile.constantMappings.push_back(Analog("axis_pitch", 0.75f));
    const ConstantMapping* c = FindConstant(profile, "axis_pitch");
    ASSERT_NE(c, nullptr);
    EXPECT_FLOAT_EQ(c->analog_value, 0.25f);
}

// -----------------------------------------------------------------------------
// Precedence: what counts as a real input over the constant's base value
// -----------------------------------------------------------------------------

TEST(ConstantOutputs, BoundAxisShadowsAConstant) {
    MappingProfile profile;
    profile.constantMappings.push_back(Analog("axis_pitch", 0.f));
    EXPECT_FALSE(HasBoundAnalogInput(profile, "axis_pitch"));

    profile.outputToInput["axis_pitch"].instance_id = 7;
    EXPECT_TRUE(HasBoundAnalogInput(profile, "axis_pitch"));
    EXPECT_TRUE(ConstantIsShadowed(profile, "axis_pitch"));
}

TEST(ConstantOutputs, UnboundAxisEntryDoesNotShadow) {
    MappingProfile profile;
    profile.constantMappings.push_back(Analog("axis_pitch", 0.f));
    profile.outputToInput["axis_pitch"]; // default: instance_id 0, no axis
    EXPECT_FALSE(HasBoundAnalogInput(profile, "axis_pitch"));
    EXPECT_FALSE(ConstantIsShadowed(profile, "axis_pitch"));
}

TEST(ConstantOutputs, ButtonToAnalogShadowsAConstant) {
    MappingProfile profile;
    profile.constantMappings.push_back(Analog("axis_brake", 0.f));
    ButtonToAnalogMapping bm;
    bm.instance_id = 3;
    bm.target_output_name = "axis_brake";
    profile.buttonMappings.push_back(bm);
    EXPECT_TRUE(HasBoundAnalogInput(profile, "axis_brake"));
    EXPECT_TRUE(ConstantIsShadowed(profile, "axis_brake"));
}

TEST(ConstantOutputs, ChannelMixShadowsAConstant) {
    MappingProfile profile;
    profile.constantMappings.push_back(Analog("axis_steering", 0.f));
    ChannelMix mix;
    mix.target_field_id = "axis_steering";
    mix.sources.push_back({});
    profile.channelMixes.push_back(mix);
    // Unplugged: the constant stays.
    EXPECT_FALSE(HasBoundAnalogInput(profile, "axis_steering"));
    profile.channelMixes[0].sources[0].source.instance_id = 1;
    EXPECT_TRUE(HasBoundAnalogInput(profile, "axis_steering"));
    EXPECT_TRUE(ConstantIsShadowed(profile, "axis_steering"));
}

TEST(ConstantOutputs, EmptyChannelMixDoesNotShadow) {
    MappingProfile profile;
    profile.constantMappings.push_back(Analog("axis_steering", 0.f));
    ChannelMix mix;
    mix.target_field_id = "axis_steering";
    profile.channelMixes.push_back(mix);
    EXPECT_FALSE(HasBoundAnalogInput(profile, "axis_steering"));
}

TEST(ConstantOutputs, DigitalButtonMappingShadowsAConstant) {
    MappingProfile profile;
    profile.constantMappings.push_back(Digital("btn_weapon", false));
    ButtonToDigitalMapping dm;
    dm.instance_id = 5;
    dm.target_field_id = "btn_weapon";
    profile.digitalMappings.push_back(dm);
    EXPECT_TRUE(HasBoundDigitalInput(profile, "btn_weapon"));
    EXPECT_TRUE(ConstantIsShadowed(profile, "btn_weapon"));
}

TEST(ConstantOutputs, AnalogToDigitalMappingShadowsAConstant) {
    MappingProfile profile;
    profile.constantMappings.push_back(Digital("btn_weapon", false));
    AnalogToDigitalMapping am;
    am.source.instance_id = 9;
    am.target_field_id = "btn_weapon";
    profile.analogToDigitalMappings.push_back(am);
    EXPECT_TRUE(HasBoundDigitalInput(profile, "btn_weapon"));
    EXPECT_TRUE(ConstantIsShadowed(profile, "btn_weapon"));
}

TEST(ConstantOutputs, ShadowNeedsAConstantOnTheSameField) {
    MappingProfile profile;
    profile.constantMappings.push_back(Analog("axis_pitch", 0.f));
    profile.outputToInput["axis_roll"].instance_id = 7;
    EXPECT_TRUE(HasBoundAnalogInput(profile, "axis_roll"));
    EXPECT_FALSE(ConstantIsShadowed(profile, "axis_roll"));
}

// -----------------------------------------------------------------------------
// JSON: additive, tolerant of hand edits
// -----------------------------------------------------------------------------

TEST(ConstantOutputs, SerializesKindNames) {
    EXPECT_STREQ(ConstantKindName(Kind::Analog), "analog");
    EXPECT_STREQ(ConstantKindName(Kind::Digital), "digital");
    EXPECT_STREQ(ConstantKindName(Kind::System), "system");
    EXPECT_STREQ(SystemSourceName(SystemConstantSource::ServerRunning), "server_running");
    EXPECT_STREQ(SystemSourceName(SystemConstantSource::ClientSeen), "client_seen");
}

TEST(ConstantOutputs, RoundTripsAllThreeKinds) {
    const std::vector<ConstantMapping> original = {
        Analog("axis_pitch", -0.125f),
        Digital("btn_weapon", true),
        System("connection_established", SystemConstantSource::ClientSeen),
    };

    nlohmann::json array = nlohmann::json::array();
    for (const auto& c : original) array.push_back(SerializeConstantMapping(c));

    ASSERT_EQ(array.size(), original.size());
    for (size_t i = 0; i < original.size(); ++i) {
        const ConstantMapping parsed = ParseConstantMapping(array[i]);
        EXPECT_EQ(parsed.target_field_id, original[i].target_field_id);
        EXPECT_EQ(parsed.kind, original[i].kind);
        EXPECT_FLOAT_EQ(parsed.analog_value, original[i].analog_value);
        EXPECT_EQ(parsed.digital_value, original[i].digital_value);
        EXPECT_EQ(parsed.system_source, original[i].system_source);
    }
}

TEST(ConstantOutputs, DigitalConstantIsWrittenAsABool) {
    const nlohmann::json j = SerializeConstantMapping(Digital("btn", true));
    EXPECT_EQ(j["kind"], "digital");
    ASSERT_TRUE(j.contains("value"));
    EXPECT_TRUE(j["value"].is_boolean());
    EXPECT_FALSE(j.contains("source"));
}

TEST(ConstantOutputs, SystemConstantIsWrittenAsASource) {
    const nlohmann::json j = SerializeConstantMapping(System("flag", SystemConstantSource::ClientSeen));
    EXPECT_EQ(j["kind"], "system");
    EXPECT_EQ(j["source"], "client_seen");
    EXPECT_FALSE(j.contains("value"));
}

TEST(ConstantOutputs, ParsesAMissingObjectAsDefaults) {
    const ConstantMapping c = ParseConstantMapping(nlohmann::json::object());
    EXPECT_TRUE(c.target_field_id.empty());
    EXPECT_EQ(c.kind, Kind::Analog);
    EXPECT_FLOAT_EQ(c.analog_value, 0.f);
    EXPECT_FALSE(c.digital_value);
    EXPECT_EQ(c.system_source, SystemConstantSource::ServerRunning);
}

TEST(ConstantOutputs, ParsesAnUnknownKindAsAnalog) {
    const ConstantMapping c = ParseConstantMapping({{"target_field_id", "x"}, {"kind", "nonsense"}, {"value", 2.5}});
    EXPECT_EQ(c.kind, Kind::Analog);
    EXPECT_FLOAT_EQ(c.analog_value, 2.5f);
}

TEST(ConstantOutputs, ParsesABoolValueForADigitalConstant) {
    const ConstantMapping c = ParseConstantMapping({{"target_field_id", "x"}, {"kind", "digital"}, {"value", true}});
    EXPECT_EQ(c.kind, Kind::Digital);
    EXPECT_TRUE(c.digital_value);
}

TEST(ConstantOutputs, ParsesANumberValueForAnAnalogConstant) {
    const ConstantMapping c = ParseConstantMapping({{"target_field_id", "x"}, {"kind", "analog"}, {"value", -3.5}});
    EXPECT_EQ(c.kind, Kind::Analog);
    EXPECT_FLOAT_EQ(c.analog_value, -3.5f);
}

TEST(ConstantOutputs, ParsesAnUnknownSystemSourceAsServerRunning) {
    const ConstantMapping c =
        ParseConstantMapping({{"target_field_id", "x"}, {"kind", "system"}, {"source", "nonsense"}});
    EXPECT_EQ(c.kind, Kind::System);
    EXPECT_EQ(c.system_source, SystemConstantSource::ServerRunning);
}

TEST(ConstantOutputs, ParsesClientSeenSource) {
    const ConstantMapping c =
        ParseConstantMapping({{"target_field_id", "x"}, {"kind", "system"}, {"source", "client_seen"}});
    EXPECT_EQ(c.system_source, SystemConstantSource::ClientSeen);
}
