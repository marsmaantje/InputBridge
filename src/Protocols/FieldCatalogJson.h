#pragma once
#include "ProtocolDefinition.h"

#include <nlohmann/json.hpp>

#include <string>
#include <string_view>
#include <utility>
#include <vector>

/**
 * FieldCatalogJson
 *
 * The catalog's JSON shape, shared by `ProtocolRegistry` and the tests.
 * Engine-free: no SDL, no ImGui.
 *
 * Two kinds of entries live in the user catalog (`input_fields.json`):
 *  - a plain entry adds a custom field;
 *  - an entry carrying `"override": true` replaces the matching built-in by id.
 *
 * A built-in's path, key, label, category and order are editable through an
 * override. Its id, type and system flag are taken from the built-in, so a
 * hand-edited file cannot break code that dispatches by id.
 */
namespace FieldCatalogJson {

inline const FieldDescriptor* FindById(const std::vector<FieldDescriptor>& fields, std::string_view id) {
    for (const auto& fd : fields)
        if (fd.id == id) return &fd;
    return nullptr;
}

inline FieldDescriptor* FindById(std::vector<FieldDescriptor>& fields, std::string_view id) {
    for (auto& fd : fields)
        if (fd.id == id) return &fd;
    return nullptr;
}

inline bool Contains(const std::vector<FieldDescriptor>& fields, std::string_view id) {
    for (const auto& fd : fields)
        if (fd.id == id) return true;
    return false;
}

inline FieldDescriptor ParseField(const nlohmann::json& item, bool isBuiltIn) {
    FieldDescriptor fd;
    fd.id             = item.value("id",       "");
    fd.label          = item.value("label",    fd.id);
    fd.category       = item.value("category", "Custom");
    const std::string type = item.value("type", "analog");
    fd.type           = (type == "digital") ? FieldType::DigitalButton : FieldType::AnalogAxis;
    fd.defaultOscPath = item.value("oscPath",  "/" + fd.id);
    fd.defaultWsKey   = item.value("wsKey",    fd.id);
    fd.order          = item.value("order",    0);
    fd.isBuiltIn      = isBuiltIn;
    fd.isSystem       = item.value("system",   false);
    return fd;
}

inline nlohmann::json SerializeField(const FieldDescriptor& fd, bool asOverride) {
    nlohmann::json item;
    item["id"]       = fd.id;
    item["label"]    = fd.label;
    item["category"] = fd.category;
    item["type"]     = (fd.type == FieldType::DigitalButton) ? "digital" : "analog";
    item["oscPath"]  = fd.defaultOscPath;
    item["wsKey"]    = fd.defaultWsKey;
    if (fd.order > 0) item["order"] = fd.order;
    if (asOverride)   item["override"] = true;
    return item;
}

// An override that states only what differs from the shipped field, so an app
// update can still change everything else.
inline nlohmann::json SerializeOverride(const FieldDescriptor& fd, const FieldDescriptor& def) {
    nlohmann::json item = {{"id", fd.id}, {"override", true}};
    if (fd.label != def.label)                   item["label"]    = fd.label;
    if (fd.category != def.category)             item["category"] = fd.category;
    if (fd.type != def.type)                     item["type"]     = fd.type == FieldType::DigitalButton ? "digital" : "analog";
    if (fd.defaultOscPath != def.defaultOscPath) item["oscPath"]  = fd.defaultOscPath;
    if (fd.defaultWsKey != def.defaultWsKey)     item["wsKey"]    = fd.defaultWsKey;
    if (fd.order != def.order)                   item["order"]    = fd.order;
    return item;
}

// Reads one override entry on top of the shipped field it replaces. Only the
// keys present in `item` are applied, so an override states what changed and
// keeps every other shipped value. A system field keeps its type.
inline FieldDescriptor ParseOverride(const nlohmann::json& item, const FieldDescriptor& def) {
    FieldDescriptor fd = def;
    if (item.contains("label"))    fd.label          = item["label"].get<std::string>();
    if (item.contains("category")) fd.category       = item["category"].get<std::string>();
    if (item.contains("type")) {
        const std::string type = item["type"].get<std::string>();
        fd.type = (type == "digital") ? FieldType::DigitalButton : FieldType::AnalogAxis;
    }
    if (item.contains("oscPath"))  fd.defaultOscPath = item["oscPath"].get<std::string>();
    if (item.contains("wsKey"))    fd.defaultWsKey   = item["wsKey"].get<std::string>();
    if (item.contains("order"))    fd.order          = item["order"].get<int>();
    if (def.isSystem)              fd.type           = def.type;
    return fd;
}

// Applies a descriptor edited in the field modal onto an existing catalog
// entry. A shipped field keeps its id; a system field keeps its type; the
// built-in and system flags are never taken from the editor.
inline FieldDescriptor MergeEdit(const FieldDescriptor& existing, const FieldDescriptor& edited) {
    FieldDescriptor updated = edited;
    if (edited.order <= 0) updated.order = existing.order; // the editor modal has no order box
    if (existing.isBuiltIn) updated.id = existing.id;
    updated.isBuiltIn = existing.isBuiltIn;
    updated.isSystem  = existing.isSystem;
    if (existing.isSystem) updated.type = existing.type;
    return updated;
}

// Everything a user can change on a shipped field. The id is the key, and the
// system flag is not part of the comparison, so a default field is never
// written back as its own override.
inline bool SameAsDefault(const FieldDescriptor& fd, const FieldDescriptor& def) {
    return fd.label == def.label &&
           fd.category == def.category &&
           fd.type == def.type &&
           fd.defaultOscPath == def.defaultOscPath &&
           fd.defaultWsKey == def.defaultWsKey &&
           fd.order == def.order;
}

// Replaces the matching built-in in `fields` with `override`, which is
// expected to come from ParseOverride or SerializeField. Returns false when
// the id is not a built-in. A system field keeps its type; the rest comes
// from the override.
inline bool ApplyOverride(std::vector<FieldDescriptor>& fields, const FieldDescriptor& override) {
    for (auto& fd : fields) {
        if (fd.id != override.id) continue;
        if (!fd.isBuiltIn) return false;

        FieldDescriptor merged = override;
        merged.isBuiltIn = true;
        merged.isSystem  = fd.isSystem;
        if (fd.isSystem) merged.type = fd.type;
        fd = std::move(merged);
        return true;
    }
    return false;
}

} // namespace FieldCatalogJson
