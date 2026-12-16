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
