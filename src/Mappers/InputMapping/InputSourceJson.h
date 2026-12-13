#pragma once

#include "MappingTypes.h"
#include <nlohmann/json.hpp>
#include <string>

// Engine-free JSON conversion of an InputSource, shared by the profile store
// and the tests. All places that embed an InputSource in a profile use the
// same keys.
namespace InputMapping {
using json = nlohmann::json;

inline InputSource ParseInputSource(const json& val) {
    InputSource src;
    src.deviceGuid = val.value("device_guid", std::string());
    src.axisIndex = val.value("axis", -1);
    src.invert = val.value("invert", false);
    src.deadzone = val.value("deadzone", 0.05f);
    src.outputRange = val.value("range", 0);
    src.customRangeMin = val.value("range_min", -1.f);
    src.customRangeMax = val.value("range_max", 1.f);
    src.sensorChannel = static_cast<InputSource::SensorChannel>(
        val.value("sensor_channel", static_cast<int>(InputSource::SensorChannel::None)));
    return src;
}

inline json SerializeInputSource(const InputSource& src) {
    return {
        {"device_guid",    src.deviceGuid},
        {"axis",           src.axisIndex},
        {"invert",         src.invert},
        {"deadzone",       src.deadzone},
        {"range",          src.outputRange},
        {"range_min",      src.customRangeMin},
        {"range_max",      src.customRangeMax},
        {"sensor_channel", static_cast<int>(src.sensorChannel)},
    };
}

} // namespace InputMapping
