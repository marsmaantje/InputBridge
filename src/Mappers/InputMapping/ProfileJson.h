#pragma once

// Engine-free JSON <-> MappingProfile conversion. Moved out of
// MappingProfileStore.cpp so that export, import and the load/save round trip
// can be unit tested without the device manager, the servers or SDL's runtime
// (MappingTypes.h only needs the SDL headers). MappingProfileStore uses
// these for every file it reads or writes.

#include "ConstantOutputs.h"
#include "InputSourceJson.h"
#include "MappingTypes.h"
#include "ProfileDevices.h"

#include <nlohmann/json.hpp>
#include <stdexcept>
#include <string>

namespace InputMapping {

using json = nlohmann::json;

// Profile file version. Version 2 added "constant_mappings"; a file without
// the key is a version 1 profile and loads unchanged. The version is written
// on the first save, after the original file has been copied aside.
inline constexpr int kProfileVersion = 3; // 3: device_match and portable

// NOTE: these macros MUST live inside namespace InputMapping. nlohmann's
// json::value<T>()/get<T>() find the macro-generated to_json/from_json
// overloads via ADL, which only searches namespaces associated with T.
// Declaring them at global scope (as before) made them invisible to ADL
// for InputMapping::ButtonToDigitalMapping::Mode /
// InputMapping::AnalogToDigitalMapping::Mode, silently falling back to
// nlohmann's default "treat enum as its underlying int" handling - which
// throws type_error.302 the moment it hits a "mode": "momentary" string.
NLOHMANN_JSON_SERIALIZE_ENUM(ButtonToDigitalMapping::Mode, {
    {ButtonToDigitalMapping::Mode::Momentary, "momentary"},
    {ButtonToDigitalMapping::Mode::Toggle,    "toggle"},
    {ButtonToDigitalMapping::Mode::SetOn,     "set_on"},
    {ButtonToDigitalMapping::Mode::SetOff,    "set_off"},
})

NLOHMANN_JSON_SERIALIZE_ENUM(AnalogToDigitalMapping::Mode, {
    {AnalogToDigitalMapping::Mode::Momentary, "momentary"},
    {AnalogToDigitalMapping::Mode::Toggle,    "toggle"},
    {AnalogToDigitalMapping::Mode::SetOn,     "set_on"},
    {AnalogToDigitalMapping::Mode::SetOff,    "set_off"},
})


// -- JSON ⇄ MappingProfile, one collection at a time ------------------------

inline void ParseOutputMappings(const json& data, MappingProfile& p) {
    if (!data.contains("mappings")) return;
    for (auto& [key, val] : data["mappings"].items())
        p.outputToInput[key] = ParseInputSource(val);
}

inline void ParseHapticTargets(const json& data, MappingProfile& p) {
    if (!data.contains("haptic_targets")) return;
    for (const auto& item : data["haptic_targets"]) {
        HapticTarget t;
        t.virtual_id = item.value("virtual_id", 0);
        t.name = item.value("name", "Target");
        t.device_guid = item.value("device_guid", "");
        t.enable_rumble = item.value("enable_rumble", true);
        t.enable_constant = item.value("enable_constant", true);
        t.enable_periodic = item.value("enable_periodic", true);
        t.enable_condition = item.value("enable_condition", true);
        t.enable_dualsense_trigger = item.value("enable_dualsense_trigger", true);
        t.enable_xbox_trigger = item.value("enable_xbox_trigger", true);
        p.hapticTargets.push_back(t);
    }
}

inline void ParseButtonMappings(const json& data, MappingProfile& p) {
    if (!data.contains("button_mappings")) return;
    for (const auto& item : data["button_mappings"]) {
        ButtonToAnalogMapping bm;
        bm.device_guid = item.value("device_guid", "");
        bm.button_index = item.value("button_index", -1);
        bm.hat_index = item.value("hat_index", -1);
        bm.hat_mask = item.value("hat_mask", 0);
        bm.target_output_name = item.value("target_output_name", "");
        bm.sensor_channel = static_cast<InputSource::SensorChannel>(
            item.value("sensor_channel", static_cast<int>(InputSource::SensorChannel::None)));
        bm.on_value = item.value("on_value", 1.f);
        bm.off_value = item.value("off_value", 0.f);
        p.buttonMappings.push_back(bm);
    }
}

inline void ParseDigitalMappings(const json& data, MappingProfile& p) {
    if (!data.contains("digital_mappings")) return;
    for (const auto& item : data["digital_mappings"]) {
        ButtonToDigitalMapping dm;
        dm.device_guid = item.value("device_guid", "");
        dm.button_index = item.value("button_index", -1);
        dm.hat_index = item.value("hat_index", -1);
        dm.hat_mask = item.value("hat_mask", 0);
        dm.sensor_channel = static_cast<InputSource::SensorChannel>(
            item.value("sensor_channel", static_cast<int>(InputSource::SensorChannel::None)));
        dm.target_field_id = item.value("target_field_id", "");
        if (item.contains("mode")) {
            dm.mode = item.value("mode", ButtonToDigitalMapping::Mode::Momentary);
        } else if (item.value("is_toggle", false)) {
            dm.mode = ButtonToDigitalMapping::Mode::Toggle;
        }
        p.digitalMappings.push_back(dm);
    }
}

inline void ParseAnalogToDigitalMappings(const json& data, MappingProfile& p) {
    if (!data.contains("analog_to_digital_mappings")) return;
    for (const auto& item : data["analog_to_digital_mappings"]) {
        AnalogToDigitalMapping am;
        am.source = ParseInputSource(item);
        am.target_field_id = item.value("target_field_id", "");
        am.threshold = item.value("threshold", 0.5f);
        am.invert_threshold = item.value("invert_threshold", false);
        am.mode = item.value("mode", AnalogToDigitalMapping::Mode::Momentary);
        p.analogToDigitalMappings.push_back(am);
    }
}

inline void ParseChannelMixes(const json& data, MappingProfile& p) {
    if (!data.contains("channel_mixes")) return;
    for (const auto& item : data["channel_mixes"]) {
        ChannelMix mix;
        mix.target_field_id = item.value("target_field_id", "");
        mix.clamp_output = item.value("clamp_output", true);
        if (item.contains("sources")) {
            for (const auto& s : item["sources"]) {
                ChannelMix::MixSource ms;
                ms.source = ParseInputSource(s);
                ms.weight = s.value("weight", 1.0f);
                mix.sources.push_back(ms);
            }
        }
        p.channelMixes.push_back(mix);
    }
}

inline void ParseConstantMappings(const json& data, MappingProfile& p) {
    if (!data.contains("constant_mappings") || !data["constant_mappings"].is_array()) return;
    for (const auto& item : data["constant_mappings"]) p.constantMappings.push_back(ParseConstantMapping(item));
}

inline void ParseServerSettings(const json& data, MappingProfile& p) {
    if (data.contains("digital_toggle_states")) {
        for (const auto& [key, val] : data["digital_toggle_states"].items())
            if (val.is_boolean()) p.digitalToggleStates[key] = val.get<bool>();
    }

    p.oscOutputProtocolId = data.value("osc_output_protocol_id", "");
    p.oscInputProtocolId = data.value("osc_input_protocol_id", "");
    p.wsOutputProtocolId = data.value("ws_output_protocol_id", "");
    p.wsInputProtocolId = data.value("ws_input_protocol_id", "");
    p.selectedProtocolView = data.value("selected_protocol_view", 0);

    p.oscSendHost = data.value("osc_send_host", "127.0.0.1");
    p.oscSendPort = data.value("osc_send_port", 9066);
    p.oscRecvPort = data.value("osc_recv_port", 9068);
    p.oscOutputEnabled = data.value("osc_output_enabled", true);
    p.oscInputEnabled = data.value("osc_input_enabled", true);

    p.wsPort = data.value("ws_port", 4269);
    p.wsOutputEnabled = data.value("ws_output_enabled", true);
    p.wsInputEnabled = data.value("ws_input_enabled", true);
}

// Parses one profile JSON document. Throws on malformed/missing "name",
// matching the original LoadProfiles' "skip this file" behaviour via the
// caller's try/catch.
inline MappingProfile ParseProfile(const json& data) {
    if (!data.contains("name") || !data["name"].is_string() || data["name"].get<std::string>().empty())
        throw std::runtime_error("profile JSON missing a non-empty \"name\"");

    MappingProfile p;
    p.name = data["name"];
    ParseOutputMappings(data, p);
    ParseHapticTargets(data, p);
    ParseButtonMappings(data, p);
    ParseDigitalMappings(data, p);
    ParseAnalogToDigitalMappings(data, p);
    ParseChannelMixes(data, p);
    ParseConstantMappings(data, p);
    ParseDevices(data, p);
    ParseServerSettings(data, p);
    return p;
}

inline void SerializeOutputMappings(const MappingProfile& profile, json& data) {
    data["mappings"] = json::object();
    for (const auto& [k, v] : profile.outputToInput) {
        bool hasSensor = (v.sensorChannel != InputSource::SensorChannel::None);
        if (v.axisIndex != -1 || hasSensor) data["mappings"][k] = SerializeInputSource(v);
    }
}

inline void SerializeHapticTargets(const MappingProfile& profile, json& data) {
    data["haptic_targets"] = json::array();
    for (const auto& t : profile.hapticTargets) {
        data["haptic_targets"].push_back({
            {"virtual_id", t.virtual_id}, {"name", t.name}, {"device_guid", t.device_guid},
            {"enable_rumble", t.enable_rumble}, {"enable_constant", t.enable_constant},
            {"enable_periodic", t.enable_periodic}, {"enable_condition", t.enable_condition},
            {"enable_dualsense_trigger", t.enable_dualsense_trigger},
            {"enable_xbox_trigger", t.enable_xbox_trigger},
        });
    }
}

inline void SerializeButtonMappings(const MappingProfile& profile, json& data) {
    data["button_mappings"] = json::array();
    for (const auto& bm : profile.buttonMappings) {
        json j = {
            {"device_guid", bm.device_guid}, {"target_output_name", bm.target_output_name},
            {"on_value", bm.on_value}, {"off_value", bm.off_value},
        };
        if (bm.hat_index != -1) { j["hat_index"] = bm.hat_index; j["hat_mask"] = bm.hat_mask; }
        else if (bm.button_index != -1) { j["button_index"] = bm.button_index; }
        if (bm.sensor_channel != InputSource::SensorChannel::None)
            j["sensor_channel"] = static_cast<int>(bm.sensor_channel);
        data["button_mappings"].push_back(j);
    }
}

inline void SerializeDigitalMappings(const MappingProfile& profile, json& data) {
    data["digital_mappings"] = json::array();
    for (const auto& dm : profile.digitalMappings) {
        json j = {
            {"device_guid", dm.device_guid}, {"target_field_id", dm.target_field_id}, {"mode", dm.mode},
        };
        if (dm.hat_index != -1) { j["hat_index"] = dm.hat_index; j["hat_mask"] = dm.hat_mask; }
        else if (dm.button_index != -1) { j["button_index"] = dm.button_index; }
        if (dm.sensor_channel != InputSource::SensorChannel::None)
            j["sensor_channel"] = static_cast<int>(dm.sensor_channel);
        data["digital_mappings"].push_back(j);
    }
}

inline void SerializeAnalogToDigitalMappings(const MappingProfile& profile, json& data) {
    data["analog_to_digital_mappings"] = json::array();
    for (const auto& am : profile.analogToDigitalMappings) {
        json j = SerializeInputSource(am.source);
        j["target_field_id"] = am.target_field_id;
        j["threshold"] = am.threshold;
        j["invert_threshold"] = am.invert_threshold;
        j["mode"] = am.mode;
        data["analog_to_digital_mappings"].push_back(j);
    }
}

inline void SerializeChannelMixes(const MappingProfile& profile, json& data, bool keepEmpty = false) {
    data["channel_mixes"] = json::array();
    for (const auto& mix : profile.channelMixes) {
        if (!keepEmpty && (mix.target_field_id.empty() || mix.sources.empty())) continue;
        json srcs = json::array();
        for (const auto& ms : mix.sources) {
            json j = SerializeInputSource(ms.source);
            j["weight"] = ms.weight;
            srcs.push_back(j);
        }
        data["channel_mixes"].push_back({
            {"target_field_id", mix.target_field_id},
            {"clamp_output", mix.clamp_output},
            {"sources", srcs},
        });
    }
}

inline void SerializeConstantMappings(const MappingProfile& profile, json& data) {
    data["constant_mappings"] = json::array();
    for (const auto& c : profile.constantMappings) {
        if (c.target_field_id.empty()) continue;
        data["constant_mappings"].push_back(SerializeConstantMapping(c));
    }
}

inline void SerializeServerSettings(const MappingProfile& profile, json& data) {
    data["digital_toggle_states"] = profile.digitalToggleStates;

    data["osc_output_protocol_id"] = profile.oscOutputProtocolId;
    data["osc_input_protocol_id"] = profile.oscInputProtocolId;
    data["ws_output_protocol_id"] = profile.wsOutputProtocolId;
    data["ws_input_protocol_id"] = profile.wsInputProtocolId;
    data["selected_protocol_view"] = profile.selectedProtocolView;

    data["osc_send_host"] = profile.oscSendHost;
    data["osc_send_port"] = profile.oscSendPort;
    data["osc_recv_port"] = profile.oscRecvPort;
    data["osc_output_enabled"] = profile.oscOutputEnabled;
    data["osc_input_enabled"] = profile.oscInputEnabled;

    data["ws_port"] = profile.wsPort;
    data["ws_output_enabled"] = profile.wsOutputEnabled;
    data["ws_input_enabled"] = profile.wsInputEnabled;
}

inline json SerializeProfile(const MappingProfile& profile) {
    json data;
    data["name"] = profile.name;
    data["profile_version"] = kProfileVersion;
    SerializeOutputMappings(profile, data);
    SerializeHapticTargets(profile, data);
    SerializeButtonMappings(profile, data);
    SerializeDigitalMappings(profile, data);
    SerializeAnalogToDigitalMappings(profile, data);
    SerializeChannelMixes(profile, data);
    SerializeConstantMappings(profile, data);
    SerializeDevices(profile, data);
    SerializeServerSettings(profile, data);
    return data;
}

// -- Undo/redo state (stage 7a) ------------------------------------------------
// The text the edit history stores for a profile: every section an edit can
// change, but not the server hosts, ports and switches (those are live state).
// Lives here, next to the file format, so the restore path can be tested
// without the engine.
inline std::string EditStateOf(const MappingProfile& profile) {
    json data;
    data["name"] = profile.name;
    SerializeOutputMappings(profile, data);
    SerializeHapticTargets(profile, data);
    SerializeButtonMappings(profile, data);
    SerializeDigitalMappings(profile, data);
    SerializeAnalogToDigitalMappings(profile, data);
    SerializeChannelMixes(profile, data, /*keepEmpty=*/true);
    SerializeConstantMappings(profile, data);
    SerializeDevices(profile, data); // portable flag and device slots are edits too
    data["osc_output_protocol_id"] = profile.oscOutputProtocolId;
    data["osc_input_protocol_id"]  = profile.oscInputProtocolId;
    data["ws_output_protocol_id"]  = profile.wsOutputProtocolId;
    data["ws_input_protocol_id"]   = profile.wsInputProtocolId;
    return data.dump();
}

// What ApplyEditState found in the state's protocol selection.
struct EditRestoreResult {
    bool        protocolsChanged = false; // differs from the profile's current selection
    std::string oscOutputProtocolId, oscInputProtocolId, wsOutputProtocolId, wsInputProtocolId;
};

// Parses a state from EditStateOf() and puts its sections into `profile`. The
// name, server settings and everything else not in the state stay as they are.
// The protocol ids are NOT written: they come back in the result, so the caller
// can snapshot the live server settings before it switches protocols.
// Throws on text that is not a profile state; `profile` is untouched then.
inline EditRestoreResult ApplyEditState(MappingProfile& profile, const std::string& state) {
    MappingProfile restored = ParseProfile(json::parse(state));
    EditRestoreResult result;
    result.oscOutputProtocolId = restored.oscOutputProtocolId;
    result.oscInputProtocolId  = restored.oscInputProtocolId;
    result.wsOutputProtocolId  = restored.wsOutputProtocolId;
    result.wsInputProtocolId   = restored.wsInputProtocolId;
    result.protocolsChanged = profile.oscOutputProtocolId != restored.oscOutputProtocolId ||
                              profile.oscInputProtocolId != restored.oscInputProtocolId ||
                              profile.wsOutputProtocolId != restored.wsOutputProtocolId ||
                              profile.wsInputProtocolId != restored.wsInputProtocolId;
    profile.outputToInput           = std::move(restored.outputToInput);
    profile.hapticTargets           = std::move(restored.hapticTargets);
    profile.buttonMappings          = std::move(restored.buttonMappings);
    profile.digitalMappings         = std::move(restored.digitalMappings);
    profile.analogToDigitalMappings = std::move(restored.analogToDigitalMappings);
    profile.channelMixes            = std::move(restored.channelMixes);
    profile.constantMappings        = std::move(restored.constantMappings);
    profile.portable                = restored.portable;
    profile.autoMap                 = restored.autoMap;
    profile.devices                 = std::move(restored.devices);
    return result;
}

} // namespace InputMapping
