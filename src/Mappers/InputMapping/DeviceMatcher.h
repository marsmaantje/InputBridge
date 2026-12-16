#pragma once

// -----------------------------------------------------------------------------
// Finds the connected device a saved GUID refers to (stage 9). Engine-free.
//
// The ladder, stopping at the first step that finds something:
//   1. Exact:  the same GUID string.
//   2. Model:  the same vendor and product id (USB and Bluetooth, and other
//              operating systems, still match). A device with no vendor and
//              product (a virtual joystick such as a Wii Remote bridge) matches
//              on the 32 character base GUID, ignoring the machine specific
//              suffix.
//   3. Family: the same controller family (PS4, PS5, Xbox, Switch).
// Steps 2 and 3 only run for a portable profile, so nothing changes for a
// profile that was not made to be shared.
//
// Several devices can match one entry. They are put in a stable order (the
// order they were connected, then the GUID) and `slot` picks one; a slot beyond
// the end takes the last.
// -----------------------------------------------------------------------------

#include "DeviceIdentity.h"

#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

namespace InputMapping {

enum class MatchLevel { None, Exact, Model, Family };

inline const char* MatchLevelLabel(MatchLevel level) {
    switch (level) {
    case MatchLevel::Exact:  return "matched exactly";
    case MatchLevel::Model:  return "matched by model";
    case MatchLevel::Family: return "matched by family";
    case MatchLevel::None:   break;
    }
    return "not found";
}

struct DeviceCandidate {
    uint32_t id = 0;     // the SDL joystick instance id
    std::string guid;
    int order = 0;       // lower connected earlier
    std::string name;    // for the report only
};

struct DeviceMatch {
    MatchLevel level = MatchLevel::None;
    uint32_t id = 0;     // 0 when nothing matched
    int count = 0;       // how many devices matched at `level`
    std::string name;
    std::string guid;    // the matched device's GUID
};

inline DeviceMatch MatchDevice(const std::string& savedGuid, int slot, bool portable,
                               std::vector<DeviceCandidate> candidates) {
    if (savedGuid.empty()) return {};
    std::sort(candidates.begin(), candidates.end(), [](const DeviceCandidate& a, const DeviceCandidate& b) {
        return a.order != b.order ? a.order < b.order : a.guid < b.guid;
    });

    const auto pick = [&](MatchLevel level, const std::vector<const DeviceCandidate*>& hits) -> DeviceMatch {
        if (hits.empty()) return {};
        const size_t index = std::min<size_t>(slot < 0 ? 0 : static_cast<size_t>(slot), hits.size() - 1);
        return {level, hits[index]->id, static_cast<int>(hits.size()), hits[index]->name, hits[index]->guid};
    };

    std::vector<const DeviceCandidate*> hits;
    for (const auto& c : candidates)
        if (c.guid == savedGuid) hits.push_back(&c);
    if (!hits.empty()) return pick(MatchLevel::Exact, hits);
    if (!portable) return {};

    const DeviceIdentity saved = ParseDeviceGuid(savedGuid);
    if (!saved.valid) return {};

    for (const auto& c : candidates) {
        const DeviceIdentity other = ParseDeviceGuid(c.guid);
        if (!other.valid) continue;
        const bool sameModel = saved.hasModel() ? (other.vendor == saved.vendor && other.product == saved.product)
                                                : (!other.hasModel() && other.base == saved.base);
        if (sameModel) hits.push_back(&c);
    }
    if (!hits.empty()) return pick(MatchLevel::Model, hits);

    const std::string family = FamilyFromIds(saved.vendor, saved.product);
    if (family.empty()) return {};
    for (const auto& c : candidates) {
        const DeviceIdentity other = ParseDeviceGuid(c.guid);
        if (other.valid && FamilyFromIds(other.vendor, other.product) == family) hits.push_back(&c);
    }
    return pick(MatchLevel::Family, hits);
}

} // namespace InputMapping
