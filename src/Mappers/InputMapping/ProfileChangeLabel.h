#pragma once

// -----------------------------------------------------------------------------
// Names the difference between two profile edit states, for undo tooltips,
// e.g. "Channel mix, axis_throttle".
// -----------------------------------------------------------------------------

#include <nlohmann/json.hpp>

#include <set>
#include <string>

namespace InputMapping {

inline std::string DescribeProfileChange(const std::string& before, const std::string& after) {
    const auto a = nlohmann::json::parse(before, nullptr, false);
    const auto b = nlohmann::json::parse(after, nullptr, false);
    if (!a.is_object() || !b.is_object()) return "Profile edit";

    static const std::pair<const char*, const char*> kSections[] = {
        {"mappings", "Axis mapping"},
        {"channel_mixes", "Channel mix"},
        {"button_mappings", "Button to axis"},
        {"digital_mappings", "Button mapping"},
        {"analog_to_digital_mappings", "Analog to digital"},
        {"constant_mappings", "Constant output"},
        {"haptic_targets", "Haptic target"},
        {"osc_output_protocol_id", "OSC send protocol"},
        {"osc_input_protocol_id", "OSC receive protocol"},
        {"ws_output_protocol_id", "WebSocket send protocol"},
        {"ws_input_protocol_id", "WebSocket receive protocol"},
    };
    std::string label;
    for (const auto& [key, name] : kSections) {
        const nlohmann::json x = a.value(key, nlohmann::json()), y = b.value(key, nlohmann::json());
        if (x == y) continue;
        if (!label.empty()) return "Several edits";
        label = name;

        // Add the field when exactly one is involved.
        std::set<std::string> fields;
        if (x.is_object() && y.is_object()) {
            for (const auto& [id, v] : x.items())
                if (!y.contains(id) || y[id] != v) fields.insert(id);
            for (const auto& [id, v] : y.items())
                if (!x.contains(id)) fields.insert(id);
        } else if (x.is_array() && y.is_array()) {
            const auto collect = [&](const nlohmann::json& from, const nlohmann::json& other) {
                for (const auto& item : from) {
                    bool same = false;
                    for (const auto& o : other) same = same || o == item;
                    if (!same && item.contains("target_field_id")) fields.insert(item.value("target_field_id", ""));
                }
            };
            collect(x, y);
            collect(y, x);
        }
        if (fields.size() == 1 && !fields.begin()->empty()) label += ", " + *fields.begin();
    }
    return label.empty() ? "Profile edit" : label;
}

} // namespace InputMapping
