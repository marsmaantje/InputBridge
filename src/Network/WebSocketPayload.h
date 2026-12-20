#pragma once

#include <nlohmann/json.hpp>
#include <string>
#include <string_view>
#include <vector>

/**
 * @file WebSocketPayload.h
 *
 * Turns one WebSocket text payload into the (path, value) rows shown on the
 * Diagnostics page. Header only and engine free so it can be unit tested.
 *
 *  - A haptic command (`{"effect":"rumble", ...}`) becomes one row whose path is the
 *    effect name, with `/<effect_type>` appended for `dualsense_trigger`.
 *  - Any other JSON object becomes one row per top-level key.
 *  - Anything else (not JSON, a JSON array or scalar) becomes one row with the
 *    path "(text)" and the text cut to a short length.
 * A malformed payload never throws.
 */
namespace NetDebug {

struct PayloadRow {
    std::string path;
    std::string value;   ///< compact JSON text of the value, or the plain text
    std::string type;    ///< "bool", "number", "string", "array", "object", "null" or "text"
    bool        hasNumber = false;
    float       number = 0.f;
};

inline std::string CutText(std::string s, std::size_t n) {
    if (s.size() > n) { s.resize(n); s += "..."; }
    return s;
}

inline std::vector<PayloadRow> SplitWebSocketPayload(std::string_view payload, std::size_t maxValueChars = 200) {
    std::vector<PayloadRow> rows;
    nlohmann::json j = nlohmann::json::parse(payload.begin(), payload.end(), nullptr, /*allow_exceptions=*/false);

    if (j.is_discarded() || !j.is_object()) {
        PayloadRow r;
        r.path = "(text)";
        r.type = "text";
        r.value = CutText(std::string(payload), maxValueChars);
        rows.push_back(std::move(r));
        return rows;
    }

    // All JSON numbers are "number": many senders write 1.0 as 1, so telling
    // int from float would make the type change along with the value.
    auto typeName = [](const nlohmann::json& v) -> std::string {
        if (v.is_boolean()) return "bool";
        if (v.is_number())  return "number";
        return v.type_name(); // "string", "array", "object", "null"
    };

    auto number = [](const nlohmann::json& v, PayloadRow& r) {
        if (v.is_number()) { r.hasNumber = true; r.number = v.get<float>(); }
        else if (v.is_boolean()) { r.hasNumber = true; r.number = v.get<bool>() ? 1.f : 0.f; }
    };

    if (j.contains("effect") && j["effect"].is_string()) {
        PayloadRow r;
        r.path = j["effect"].get<std::string>();
        if (j.contains("effect_type") && j["effect_type"].is_string())
            r.path += "/" + j["effect_type"].get<std::string>();
        r.value = CutText(j.dump(), maxValueChars);
        r.type = "object";
        rows.push_back(std::move(r));
        return rows;
    }

    for (auto it = j.begin(); it != j.end(); ++it) {
        PayloadRow r;
        r.path = it.key();
        r.value = CutText(it.value().is_string() ? it.value().get<std::string>() : it.value().dump(), maxValueChars);
        r.type = typeName(it.value());
        number(it.value(), r);
        rows.push_back(std::move(r));
    }
    if (rows.empty()) {
        PayloadRow r; r.path = "(empty object)"; r.type = "object"; rows.push_back(std::move(r));
    }
    return rows;
}

} // namespace NetDebug
