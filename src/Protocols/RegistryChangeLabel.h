#pragma once

// -----------------------------------------------------------------------------
// Names the difference between two registry snapshot keys, for undo tooltips.
// -----------------------------------------------------------------------------

#include <nlohmann/json.hpp>

#include <map>
#include <string>

inline std::string DescribeRegistryChange(const std::string& before, const std::string& after) {
    using nlohmann::json;
    const json a = json::parse(before, nullptr, false), b = json::parse(after, nullptr, false);
    if (!a.is_object() || !b.is_object()) return "Edit";

    const auto fields = [](const json& key) {
        std::map<std::string, json> out;
        for (const char* side : {"output", "input"})
            for (const auto& f : key.value(side, json::array())) out[f.value("id", "")] = f;
        return out;
    };
    const auto definitions = [](const json& key) {
        std::map<std::string, json> out;
        const json all = key.value("definitions", json::object()); // items() needs it to outlive the loop
        for (const auto& [id, d] : all.items()) out[id] = d;
        return out;
    };

    const auto da = definitions(a), db = definitions(b);
    for (const auto& [id, d] : db)
        if (!da.count(id)) return "Create protocol " + d.value("name", id);
    for (const auto& [id, d] : da)
        if (!db.count(id)) return "Delete protocol " + d.value("name", id);

    // Field changes come first: deleting a field also changes definitions.
    const auto fa = fields(a), fb = fields(b);
    std::string label;
    int count = 0;
    for (const auto& [id, f] : fb) {
        if (!fa.count(id)) label = "Create field " + f.value("label", id), ++count;
        else if (fa.at(id) != f) label = "Edit field " + f.value("label", id), ++count;
    }
    for (const auto& [id, f] : fa)
        if (!fb.count(id)) label = "Delete field " + f.value("label", id), ++count;
    if (count == 1) return label;
    if (count > 1) return "Edit " + std::to_string(count) + " fields";

    for (const auto& [id, d] : db)
        if (da.at(id) != d) return "Edit protocol " + d.value("name", id);
    return "Edit categories";
}
