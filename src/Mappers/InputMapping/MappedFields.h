#pragma once

// -----------------------------------------------------------------------------
// Reverse lookup: which output fields does a device input feed? Used by the
// input tooltips. Pure function over the profile data, so it is unit tested.
// -----------------------------------------------------------------------------

#include "MappingTypes.h"
#include "UI/InputDisplayStyle.h"

#include <algorithm>
#include <string>
#include <vector>

namespace InputMapping {

// Field ids fed by the input, without duplicates. For hats, `hatMask` is the
// direction.
inline std::vector<std::string> FindMappedFields(const MappingProfile& profile, SDL_JoystickID instanceId,
                                                 InputDisplay::InputKind kind, int index, int hatMask) {
    using Kind = InputDisplay::InputKind;
    std::vector<std::string> ids;
    if (instanceId == 0 || index < 0) return ids;

    auto add = [&](const std::string& id) {
        if (!id.empty() && std::find(ids.begin(), ids.end(), id) == ids.end()) ids.push_back(id);
    };
    auto usesAxis = [&](const InputSource& s) {
        return kind == Kind::Axis && s.instance_id == instanceId && s.axisIndex == index &&
               s.sensorChannel == InputSource::SensorChannel::None;
    };
    // Works for both button mapping types.
    auto usesButton = [&](const auto& m) {
        if (m.instance_id != instanceId || m.sensor_channel != InputSource::SensorChannel::None) return false;
        if (kind == Kind::Button) return m.button_index == index;
        return kind == Kind::Hat && m.button_index == -1 && m.hat_index == index && m.hat_mask == hatMask;
    };

    for (const auto& [id, source] : profile.outputToInput)
        if (usesAxis(source)) add(id);
    for (const auto& mix : profile.channelMixes)
        for (const auto& s : mix.sources)
            if (usesAxis(s.source)) add(mix.target_field_id);
    for (const auto& m : profile.analogToDigitalMappings)
        if (usesAxis(m.source)) add(m.target_field_id);
    for (const auto& m : profile.buttonMappings)
        if (usesButton(m)) add(m.target_output_name);
    for (const auto& m : profile.digitalMappings)
        if (usesButton(m)) add(m.target_field_id);
    return ids;
}

} // namespace InputMapping
