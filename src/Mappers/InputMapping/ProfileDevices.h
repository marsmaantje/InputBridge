#pragma once

// -----------------------------------------------------------------------------
// The devices a profile refers to (stage 9). Engine-free.
// -----------------------------------------------------------------------------

#include "DeviceIdentity.h"
#include "MappingTypes.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <functional>
#include <set>
#include <string>
#include <vector>

namespace InputMapping {

// Calls `fn` with every stored device GUID. These are all the places that hold a
// `device_guid`. Works on a const profile (fn gets const strings) or a mutable
// one (fn may change them), without copying anything.
template <class Profile, class Fn>
void ForEachDeviceGuid(Profile& p, Fn&& fn) {
    const auto visit = [&](auto& guid) { if (!guid.empty()) fn(guid); };
    for (auto& entry : p.outputToInput) visit(entry.second.deviceGuid);
    for (auto& t : p.hapticTargets) visit(t.device_guid);
    for (auto& b : p.buttonMappings) visit(b.device_guid);
    for (auto& d : p.digitalMappings) visit(d.device_guid);
    for (auto& a : p.analogToDigitalMappings) visit(a.source.deviceGuid);
    for (auto& mix : p.channelMixes)
        for (auto& s : mix.sources) visit(s.source.deviceGuid);
}

inline std::vector<std::string> DistinctDeviceGuids(const MappingProfile& profile) {
    std::set<std::string> guids;
    ForEachDeviceGuid(profile, [&](const std::string& g) { guids.insert(g); });
    return {guids.begin(), guids.end()};
}

inline SavedDevice* FindSavedDevice(MappingProfile& p, const std::string& guid) {
    for (auto& d : p.devices)
        if (d.guid == guid) return &d;
    return nullptr;
}
inline const SavedDevice* FindSavedDevice(const MappingProfile& p, const std::string& guid) {
    for (const auto& d : p.devices)
        if (d.guid == guid) return &d;
    return nullptr;
}

// The device table for the GUIDs now in use: new ones are derived, known ones
// keep their label and slot, unused ones are left out.
inline std::vector<SavedDevice> BuildDeviceTable(const MappingProfile& p) {
    std::vector<SavedDevice> table;
    for (const auto& guid : DistinctDeviceGuids(p)) {
        if (const SavedDevice* known = FindSavedDevice(p, guid)) {
            table.push_back(*known);
            continue;
        }
        const DeviceIdentity id = ParseDeviceGuid(guid);
        SavedDevice d;
        d.guid = guid;
        d.vendor_id = id.vendor;
        d.product_id = id.product;
        d.family = FamilyFromIds(id.vendor, id.product);
        d.label = DeviceLabel(id);
        table.push_back(d);
    }
    return table;
}

inline void RefreshDeviceTable(MappingProfile& p) { p.devices = BuildDeviceTable(p); }

// Every place that refers to `from` now refers to `to`, and nothing else
// changes. Returns how many bindings were changed.
inline int RepointDevice(MappingProfile& p, const std::string& from, const std::string& to) {
    if (from.empty() || to.empty() || from == to) return 0;
    int changed = 0;
    ForEachDeviceGuid(p, [&](std::string& g) {
        if (g == from) { g = to; ++changed; }
    });
    if (changed) {
        // The old table entry (and its slot) belongs to the old device.
        std::erase_if(p.devices, [&](const SavedDevice& d) { return d.guid == from || d.guid == to; });
        RefreshDeviceTable(p);
    }
    return changed;
}

// -- Re-point preview ---------------------------------------------------------
// What a re-point would move, one row per binding of the device, and whether the
// new device has the input the binding reads. Nothing is changed.

struct BindingPreview {
    enum class Kind { Axis, Button, Hat, Sensor, Haptic };
    std::string output; // the field id or target the input feeds
    Kind kind = Kind::Axis;
    int  index = -1;    // axis, button or hat number
    int  hatMask = 0;   // SDL_HAT_* bits of a hat direction (0 = whole hat)
    std::string sensor; // the sensor channel of a Sensor row
};

enum class InputFit { Fits, Missing, Unknown };

// How many inputs a device has. `known` is false when they cannot be read.
struct InputCounts {
    bool known = false;
    int axes = 0, buttons = 0, hats = 0;
};

inline InputFit CheckFit(const BindingPreview& row, const InputCounts& to) {
    if (row.kind == BindingPreview::Kind::Sensor || row.kind == BindingPreview::Kind::Haptic || !to.known)
        return InputFit::Unknown;
    const int have = row.kind == BindingPreview::Kind::Axis ? to.axes
                   : row.kind == BindingPreview::Kind::Button ? to.buttons : to.hats;
    return row.index >= 0 && row.index < have ? InputFit::Fits : InputFit::Missing;
}

// `sensorName` turns a sensor channel into text (the caller owns the names).
template <class SensorName>
std::vector<BindingPreview> PreviewRepoint(const MappingProfile& p, const std::string& from, SensorName&& sensorName) {
    using Kind = BindingPreview::Kind;
    std::vector<BindingPreview> rows;
    const auto fromSource = [&](const std::string& output, const InputSource& s) {
        if (s.deviceGuid != from) return;
        BindingPreview r;
        r.output = output;
        if (s.sensorChannel != InputSource::SensorChannel::None) {
            r.kind = Kind::Sensor;
            r.sensor = sensorName(s.sensorChannel);
        } else {
            r.index = s.axisIndex;
        }
        rows.push_back(std::move(r));
    };
    const auto fromButton = [&](const std::string& output, const std::string& guid, int button, int hat, int mask,
                                InputSource::SensorChannel sensor) {
        if (guid != from) return;
        BindingPreview r;
        r.output = output;
        if (sensor != InputSource::SensorChannel::None) { r.kind = Kind::Sensor; r.sensor = sensorName(sensor); }
        else if (hat >= 0)                              { r.kind = Kind::Hat; r.index = hat; r.hatMask = mask; }
        else                                            { r.kind = Kind::Button; r.index = button; }
        rows.push_back(std::move(r));
    };
    for (const auto& [field, src] : p.outputToInput) fromSource(field, src);
    for (const auto& b : p.buttonMappings)
        fromButton(b.target_output_name, b.device_guid, b.button_index, b.hat_index, b.hat_mask, b.sensor_channel);
    for (const auto& d : p.digitalMappings)
        fromButton(d.target_field_id, d.device_guid, d.button_index, d.hat_index, d.hat_mask, d.sensor_channel);
    for (const auto& a : p.analogToDigitalMappings) fromSource(a.target_field_id, a.source);
    for (const auto& mix : p.channelMixes)
        for (const auto& ms : mix.sources) fromSource(mix.target_field_id, ms.source);
    for (const auto& t : p.hapticTargets)
        if (t.device_guid == from) {
            BindingPreview r;
            r.output = t.name.empty() ? "Haptic target " + std::to_string(t.virtual_id) : t.name;
            r.kind = Kind::Haptic;
            rows.push_back(std::move(r));
        }
    return rows;
}

// Prepares a profile for sharing: marks it portable, drops what is specific to
// this machine (the hash suffix of a Wii Remote bridge GUID, and the host the
// OSC messages are sent to).
inline void MakePortable(MappingProfile& p) {
    ForEachDeviceGuid(p, [](std::string& g) {
        const DeviceIdentity id = ParseDeviceGuid(g);
        if (id.valid && !id.suffix.empty()) g = id.base;
    });
    p.devices.clear();
    RefreshDeviceTable(p);
    p.portable = true;
    p.oscSendHost = "127.0.0.1";
}

// -- JSON ---------------------------------------------------------------------
// "portable" and "device_match" (additive: older files have neither).

inline void SerializeDevices(const MappingProfile& profile, nlohmann::json& data) {
    data["portable"] = profile.portable;
    data["auto_map"] = profile.autoMap;
    data["device_match"] = nlohmann::json::array();
    for (const auto& d : BuildDeviceTable(profile)) {
        nlohmann::json j = {{"guid", d.guid}, {"vendor_id", d.vendor_id}, {"product_id", d.product_id},
                            {"family", d.family}, {"label", d.label}};
        if (d.slot != 0) j["slot"] = d.slot;
        data["device_match"].push_back(j);
    }
}

inline void ParseDevices(const nlohmann::json& data, MappingProfile& p) {
    p.portable = data.value("portable", false);
    p.autoMap = data.value("auto_map", false);
    if (data.contains("device_match") && data["device_match"].is_array()) {
        for (const auto& item : data["device_match"]) {
            if (!item.is_object() || !item.contains("guid") || !item["guid"].is_string()) continue;
            SavedDevice d;
            d.guid = item["guid"].get<std::string>();
            d.vendor_id = item.value("vendor_id", 0u);
            d.product_id = item.value("product_id", 0u);
            d.family = item.value("family", "");
            d.label = item.value("label", "");
            d.slot = item.value("slot", 0);
            p.devices.push_back(d);
        }
    }
}

} // namespace InputMapping
