#pragma once

// -----------------------------------------------------------------------------
// Constant outputs (stage 5): the engine-free half of the feature.
//
// A ConstantMapping sends a fixed number, a fixed bool, or a live connection
// flag for a field that has no device input. It is the *base* value of the
// field: axis, button, channel-mix and analog-to-digital mappings write over
// it, so a constant is a default or a fallback rather than an override.
//
// This header holds the data rules only (resolution, "does this field have a
// constant", shadowing, JSON). The runtime in OutputRuntimeUpdater applies
// them; the UI in InputMapperUI edits them.
// -----------------------------------------------------------------------------

#include "MappingTypes.h"

#include <nlohmann/json.hpp>
#include <string>
#include <string_view>

namespace InputMapping {

// Live state of the System sources, filled in once per frame by the runtime.
struct SystemSourceState {
    bool server_running = false; // an OSC or WebSocket server is bound and serving
    bool client_seen = false;    // a client has been heard from recently
};

inline const char* ConstantKindName(ConstantMapping::Kind kind) {
    switch (kind) {
        case ConstantMapping::Kind::Digital: return "digital";
        case ConstantMapping::Kind::System:  return "system";
        case ConstantMapping::Kind::Analog:
        default:                             return "analog";
    }
}

inline const char* SystemSourceName(SystemConstantSource source) {
    switch (source) {
        case SystemConstantSource::ClientSeen: return "client_seen";
        case SystemConstantSource::ServerRunning:
        default:                               return "server_running";
    }
}

inline const char* SystemSourceLabel(SystemConstantSource source) {
    switch (source) {
        case SystemConstantSource::ClientSeen: return "Client seen";
        case SystemConstantSource::ServerRunning:
        default:                               return "Server running";
    }
}

inline bool ResolveSystemSource(SystemConstantSource source, const SystemSourceState& state) {
    switch (source) {
        case SystemConstantSource::ClientSeen: return state.client_seen;
        case SystemConstantSource::ServerRunning:
        default:                               return state.server_running;
    }
}

// The number sent for one constant. Digital and System constants resolve to
// 1/0 so they can also drive an analog field (a "connected" flag as 0/1).
inline float ResolveConstantAnalogValue(const ConstantMapping& c, const SystemSourceState& state) {
    switch (c.kind) {
        case ConstantMapping::Kind::Digital: return c.digital_value ? 1.f : 0.f;
        case ConstantMapping::Kind::System:  return ResolveSystemSource(c.system_source, state) ? 1.f : 0.f;
        case ConstantMapping::Kind::Analog:
        default:                             return c.analog_value;
    }
}

// The value sent for one constant on a digital field. An analog constant is
// treated as "on" from 0.5 upwards (the UI pairs kinds with field types, so
// this only matters for hand-edited profiles).
inline bool ResolveConstantDigitalValue(const ConstantMapping& c, const SystemSourceState& state) {
    return ResolveConstantAnalogValue(c, state) >= 0.5f;
}

// First constant that targets `fieldId`, or nullptr. Later duplicates are
// ignored; the editor warns about them.
inline const ConstantMapping* FindConstant(const MappingProfile& profile, std::string_view fieldId) {
    for (const auto& c : profile.constantMappings)
        if (c.target_field_id == fieldId) return &c;
    return nullptr;
}

inline bool HasConstant(const MappingProfile& profile, std::string_view fieldId) {
    return FindConstant(profile, fieldId) != nullptr;
}

// -- Device-driven inputs (the constant's shadowing set) ---------------------
inline bool MixHasConnectedSource(const ChannelMix& mix) {
    for (const auto& s : mix.sources)
        if (s.source.instance_id != 0) return true;
    return false;
}

// These mirror HasAnalogFieldSource/HasDigitalFieldSource in
// OutputRuntimeUpdater.cpp without the constant check.

inline bool HasBoundAnalogInput(const MappingProfile& profile, const std::string& fieldId) {
    auto it = profile.outputToInput.find(fieldId);
    if (it != profile.outputToInput.end() && it->second.instance_id != 0) return true;
    for (const auto& bm : profile.buttonMappings)
        if (bm.instance_id != 0 && bm.target_output_name == fieldId) return true;
    for (const auto& mix : profile.channelMixes)
        if (mix.target_field_id == fieldId && MixHasConnectedSource(mix)) return true;
    return false;
}

inline bool HasBoundDigitalInput(const MappingProfile& profile, const std::string& fieldId) {
    for (const auto& dm : profile.digitalMappings)
        if (dm.instance_id != 0 && dm.target_field_id == fieldId) return true;
    for (const auto& am : profile.analogToDigitalMappings)
        if (am.source.instance_id != 0 && am.target_field_id == fieldId) return true;
    return false;
}

// True when real input writes over the constant at some point, so the editor
// can show "overridden by input" instead of letting the user wonder.
inline bool ConstantIsShadowed(const MappingProfile& profile, const std::string& fieldId) {
    return HasConstant(profile, fieldId) &&
           (HasBoundAnalogInput(profile, fieldId) || HasBoundDigitalInput(profile, fieldId));
}

// -- JSON -------------------------------------------------------------------
// `constant_mappings` is additive: a profile without the key loads unchanged
// and an older build ignores the key.

inline nlohmann::json SerializeConstantMapping(const ConstantMapping& c) {
    nlohmann::json j = {
        {"target_field_id", c.target_field_id},
        {"kind", ConstantKindName(c.kind)},
    };
    switch (c.kind) {
        case ConstantMapping::Kind::Digital: j["value"] = c.digital_value; break;
        case ConstantMapping::Kind::System:  j["source"] = SystemSourceName(c.system_source); break;
        case ConstantMapping::Kind::Analog:
        default:                             j["value"] = c.analog_value; break;
    }
    return j;
}

inline ConstantMapping ParseConstantMapping(const nlohmann::json& j) {
    ConstantMapping c;
    c.target_field_id = j.value("target_field_id", std::string());

    const std::string kind = j.value("kind", std::string("analog"));
    if (kind == "digital") c.kind = ConstantMapping::Kind::Digital;
    else if (kind == "system") c.kind = ConstantMapping::Kind::System;
    else c.kind = ConstantMapping::Kind::Analog;

    // Accept a number or a bool in "value", so a hand-edited profile cannot
    // throw and drop the whole profile.
    if (j.contains("value")) {
        if (j["value"].is_boolean()) c.digital_value = j["value"].get<bool>();
        else if (j["value"].is_number()) c.analog_value = j["value"].get<float>();
    }

    c.system_source = j.value("source", std::string("server_running")) == "client_seen"
                          ? SystemConstantSource::ClientSeen
                          : SystemConstantSource::ServerRunning;
    return c;
}

} // namespace InputMapping
