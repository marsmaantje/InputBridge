#pragma once

// -----------------------------------------------------------------------------
// Categories as objects (stage 6c). Engine-free: no SDL, no ImGui.
//
// Fields still name their category as a string. A stored FieldCategory only
// records what the fields cannot: that a category exists while it is empty
// (and, for later stages, its order and hidden flag). The list shown is the
// stored categories plus every category a field names.
// -----------------------------------------------------------------------------

#include "FieldOrdering.h"
#include "ProtocolDefinition.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <string>
#include <vector>

struct FieldCategory {
    std::string name;
    int  order  = 0;     // 0 = sorted by name
    bool hidden = false; // stored only; per-protocol Hide/Show is separate
};

namespace CategoryCatalog {

inline std::string Trim(const std::string& s) {
    const auto first = s.find_first_not_of(" \t");
    if (first == std::string::npos) return "";
    return s.substr(first, s.find_last_not_of(" \t") - first + 1);
}

inline bool SameName(const std::string& a, const std::string& b) {
    return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](unsigned char x, unsigned char y) {
        return std::tolower(x) == std::tolower(y);
    });
}

// Without duplicates, numbered categories first (see FieldOrdering.h).
inline std::vector<std::string> Names(const std::vector<FieldCategory>& stored,
                                      const std::vector<FieldDescriptor>& fields) {
    std::vector<std::string> names;
    for (const auto& c : stored) names.push_back(c.name);
    for (const auto& f : fields) names.push_back(f.category);
    std::sort(names.begin(), names.end());
    names.erase(std::unique(names.begin(), names.end()), names.end());
    const auto orderOf = [&](const std::string& n) {
        for (const auto& c : stored)
            if (c.name == n) return c.order;
        return 0;
    };
    std::stable_sort(names.begin(), names.end(), [&](const std::string& a, const std::string& b) {
        return FieldOrdering::Before(orderOf(a), a, orderOf(b), b);
    });
    return names;
}

// Empty when `name` can be used, otherwise the reason. `renaming` is the
// category being renamed, so that a change of case only is allowed.
inline std::string NameError(const std::string& name, const std::vector<std::string>& existing,
                             const std::string& renaming = "") {
    const std::string trimmed = Trim(name);
    if (trimmed.empty()) return "Enter a name.";
    for (const auto& e : existing)
        if (e != renaming && SameName(e, trimmed)) return "A category with this name already exists.";
    return "";
}

inline void Remove(std::vector<FieldCategory>& stored, const std::string& name) {
    std::erase_if(stored, [&](const FieldCategory& c) { return c.name == name; });
}

inline void Rename(std::vector<FieldCategory>& stored, const std::string& from, const std::string& to) {
    for (auto& c : stored)
        if (c.name == from) c.name = to;
}

// Numbers `names` 1..n, storing any category that was only derived from fields.
inline void SetOrder(std::vector<FieldCategory>& stored, const std::vector<std::string>& names) {
    int order = 1;
    for (const auto& n : names) {
        auto it = std::find_if(stored.begin(), stored.end(), [&](const FieldCategory& c) { return c.name == n; });
        if (it == stored.end()) it = stored.insert(stored.end(), FieldCategory{n});
        it->order = order++;
    }
}

inline void MoveFields(std::vector<FieldDescriptor>& fields, const std::string& from, const std::string& to) {
    for (auto& f : fields)
        if (f.category == from) f.category = to;
}

inline nlohmann::json Serialize(const std::vector<FieldCategory>& stored) {
    nlohmann::json out = nlohmann::json::array();
    for (const auto& c : stored) {
        nlohmann::json item = {{"name", c.name}};
        if (c.order > 0) item["order"] = c.order;
        if (c.hidden) item["hidden"] = true;
        out.push_back(item);
    }
    return out;
}

// Skips anything malformed rather than failing the whole catalog.
inline std::vector<FieldCategory> Parse(const nlohmann::json& j, const char* key) {
    std::vector<FieldCategory> out;
    if (!j.contains(key) || !j[key].is_array()) return out;
    for (const auto& item : j[key]) {
        if (!item.is_object() || !item.contains("name") || !item["name"].is_string()) continue;
        FieldCategory c;
        c.name = item["name"].get<std::string>();
        if (item.contains("order") && item["order"].is_number_integer()) c.order = item["order"].get<int>();
        if (item.contains("hidden") && item["hidden"].is_boolean()) c.hidden = item["hidden"].get<bool>();
        if (!c.name.empty()) out.push_back(c);
    }
    return out;
}

} // namespace CategoryCatalog
