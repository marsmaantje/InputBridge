#pragma once
#include <nlohmann/json.hpp>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

/**
 * FieldUsage
 *
 * Finds the places that refer to a field id, so changing a field's type can
 * warn about what it affects. Two sources are covered:
 *
 *  - a mapping profile file (`outputToInput` keys, the target of each mapping
 *    list, the toggle-state cache);
 *  - the protocol definitions, via ProtocolEditorWindow.
 *
 * Engine-free (no SDL, no ImGui) so the Protocol Editor and the tests share
 * one definition of "in use".
 */
namespace InputMapping::FieldUsage {

// Short labels for the sections of one profile that refer to `fieldId`.
// The order is stable: axis source, button mapping, digital mapping,
// analog-to-digital mapping, channel mix, constant, toggle state.
inline std::vector<std::string> SectionsInProfile(const nlohmann::json& profile,
                                                  std::string_view fieldId) {
    std::vector<std::string> sections;
    if (!profile.is_object()) return sections;

    auto add = [&sections](const char* label) {
        if (std::find(sections.begin(), sections.end(), label) == sections.end())
            sections.emplace_back(label);
    };

    // outputToInput: an object keyed by field id (and the legacy names).
    const std::string id(fieldId);
    if (profile.contains("mappings") && profile["mappings"].is_object() &&
        profile["mappings"].contains(id))
        add("axis source");

    // Each list names its target as a string member.
    struct Target {
        const char* key;
        const char* member;
        const char* label;
    };
    const Target targets[] = {
        {"button_mappings",              "target_output_name", "button mapping"},
        {"digital_mappings",             "target_field_id",    "digital mapping"},
        {"analog_to_digital_mappings",   "target_field_id",    "analog-to-digital mapping"},
        {"channel_mixes",                "target_field_id",    "channel mix"},
        {"constant_mappings",            "target_field_id",    "constant"},
    };
    for (const auto& t : targets) {
        if (!profile.contains(t.key) || !profile[t.key].is_array()) continue;
        for (const auto& item : profile[t.key]) {
            if (!item.is_object()) continue;
            if (item.value(t.member, std::string{}) == id) {
                add(t.label);
                break;
            }
        }
    }

    if (profile.contains("digital_toggle_states") &&
        profile["digital_toggle_states"].is_object() &&
        profile["digital_toggle_states"].contains(id))
        add("toggle state");

    return sections;
}

struct ProfileUsage {
    std::string              profileName;
    std::vector<std::string> sections;
};

// Scans every *.json profile in `dir` for `fieldId`. A malformed file is
// skipped; the profile store reports those separately. Results are sorted by
// profile name so the warning reads the same on every run.
inline std::vector<ProfileUsage> ScanMappingDirectory(const std::filesystem::path& dir,
                                                      std::string_view fieldId) {
    std::vector<ProfileUsage> result;

    std::error_code ec;
    if (!std::filesystem::is_directory(dir, ec)) return result;

    for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
        if (ec) break;
        if (!entry.is_regular_file() || entry.path().extension() != ".json") continue;

        std::ifstream in(entry.path());
        if (!in) continue;
        try {
            nlohmann::json profile;
            in >> profile;
            auto sections = SectionsInProfile(profile, fieldId);
            if (sections.empty()) continue;

            ProfileUsage usage;
            usage.profileName = profile.value("name", entry.path().stem().string());
            usage.sections    = std::move(sections);
            result.push_back(std::move(usage));
        } catch (const std::exception&) {
            // Ignore a file that is not a profile; loading reports it.
        }
    }

    std::sort(result.begin(), result.end(),
              [](const ProfileUsage& a, const ProfileUsage& b) {
                  return a.profileName < b.profileName;
              });
    return result;
}

} // namespace InputMapping::FieldUsage
