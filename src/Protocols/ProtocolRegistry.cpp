#include "App/Log.h"
#include "BuiltinFieldCatalog.h"
#include "FieldCatalogJson.h"
#include "ProtocolRegistry.h"
#include "DefinitionId.h"
#include "Network/OSCServer.h"
#include "Utils/XdgDirs.h"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <fstream>
#include <iostream>
#include <sstream>
#include <filesystem>
#include <chrono>
#include <iomanip>
#include <random>
#include <SDL3/SDL_filesystem.h>

static constexpr const char* kTag = "ProtocolRegistry";

namespace fs = std::filesystem;
using json = nlohmann::json;

// --- Singleton ---------------------------------------------------------------

ProtocolRegistry& ProtocolRegistry::GetInstance() {
    static ProtocolRegistry instance;
    return instance;
}

ProtocolRegistry::ProtocolRegistry() {
    EnsureDirectories();
    LoadBuiltinCatalog();
}

// --- Public API --------------------------------------------------------------

void ProtocolRegistry::LoadAll() {
    ++m_LoadCount;
    EnsureDirectories();
    LoadFieldCatalog();
    // Re-save immediately so any stale entries that were blocked by the
    // updated exists-check are purged from input_fields.json on disk.
    SaveFieldCatalog();
    LoadPresets();
    LoadDefinitionFiles();
}

void ProtocolRegistry::SaveAll() {
    for (const auto& def : m_definitions) {
        SaveDefinition(def);
    }
}

const std::vector<FieldDescriptor>& ProtocolRegistry::GetOutputFields() const {
    return m_outputFields;
}

const std::vector<FieldDescriptor>& ProtocolRegistry::GetInputFields() const {
    return m_inputFields;
}

void ProtocolRegistry::ReloadFieldCatalog() {
    ++m_LoadCount;
    LoadBuiltinCatalog();
    LoadFieldCatalog();
}

namespace {

void AddFieldTo(std::vector<FieldDescriptor>& catalog,
                const std::vector<FieldDescriptor>& otherCatalog,
                const FieldDescriptor& fd) {
    if (fd.id.empty()) return;
    if (FieldCatalogJson::Contains(catalog, fd.id) ||
        FieldCatalogJson::Contains(otherCatalog, fd.id)) return; // Already exists

    FieldDescriptor added = fd;
    added.isBuiltIn = false;
    added.isSystem  = false;
    catalog.push_back(std::move(added));
}

json DefinitionToJson(const ProtocolDefinition& def, const std::vector<FieldDescriptor>& outputFields,
                      const std::vector<FieldDescriptor>& inputFields) {
    json j;
    j["id"]        = def.id;
    j["name"]      = def.name;
    j["transport"] = (def.transport == ProtocolTransport::OSC) ? "osc" : "websocket";
    j["direction"] = (def.direction == ProtocolDirection::Send) ? "send" : "receive";
    j["active"]    = def.active;

    j["osc"]["host"]     = def.oscHost;
    j["osc"]["sendPort"] = def.oscSendPort;
    j["osc"]["recvPort"] = def.oscRecvPort;
    j["ws"]["port"]      = def.wssPort;

    json fieldsArr = json::array();
    for (const auto& f : def.fields) {
        json fj;
        fj["fieldId"] = f.fieldId;
        fj["oscPath"] = f.oscPath;
        fj["wsKey"]   = f.wsKey;
        if (f.order > 0) fj["order"] = f.order;
        fj["enabled"] = f.enabled;

        // Embed inline field definition for non-built-in fields so that the
        // stored definition file is self-describing.
        const FieldDescriptor* desc = nullptr;
        for (const auto& fd : outputFields) if (fd.id == f.fieldId) { desc = &fd; break; }
        if (!desc) for (const auto& fd : inputFields) if (fd.id == f.fieldId) { desc = &fd; break; }
        if (desc && !desc->isBuiltIn) {
            fj["label"]    = desc->label;
            fj["category"] = desc->category;
            fj["type"]     = (desc->type == FieldType::DigitalButton) ? "digital" : "analog";
        } else if (!desc && f.hasInlineDef) {
            // Not in the catalog (yet) but the field carries its own metadata.
            fj["label"]    = f.inlineLabel;
            fj["category"] = f.inlineCategory;
            fj["type"]     = (f.inlineType == FieldType::DigitalButton) ? "digital" : "analog";
        }

        fieldsArr.push_back(fj);
    }
    j["fields"] = fieldsArr;

    // Per-protocol exclusions, only write the keys when non-empty so that
    // the vast majority of definition files stay clean.
    if (!def.excludedFieldIds.empty()) {
        json arr = json::array();
        for (const auto& s : def.excludedFieldIds) arr.push_back(s);
        j["excluded_fields"] = arr;
    }
    if (!def.excludedCategories.empty()) {
        json arr = json::array();
        for (const auto& s : def.excludedCategories) arr.push_back(s);
        j["excluded_categories"] = arr;
    }
    return j;
}

bool UpdateFieldIn(std::vector<FieldDescriptor>& catalog,
                   const std::string& originalId,
                   const FieldDescriptor& fd) {
    FieldDescriptor* existing = FieldCatalogJson::FindById(catalog, originalId);
    if (!existing) return false;
    *existing = FieldCatalogJson::MergeEdit(*existing, fd);
    return true;
}

} // namespace

void ProtocolRegistry::AddOutputField(const FieldDescriptor& fd) {
    const size_t before = m_outputFields.size();
    AddFieldTo(m_outputFields, m_inputFields, fd);
    if (m_outputFields.size() != before) SaveFieldCatalog();
}

void ProtocolRegistry::AddInputField(const FieldDescriptor& fd) {
    const size_t before = m_inputFields.size();
    AddFieldTo(m_inputFields, m_outputFields, fd);
    if (m_inputFields.size() != before) SaveFieldCatalog();
}

void ProtocolRegistry::UpdateOutputField(const std::string& originalId, const FieldDescriptor& fd) {
    if (UpdateFieldIn(m_outputFields, originalId, fd)) SaveFieldCatalog();
}

void ProtocolRegistry::UpdateInputField(const std::string& originalId, const FieldDescriptor& fd) {
    if (UpdateFieldIn(m_inputFields, originalId, fd)) SaveFieldCatalog();
}

void ProtocolRegistry::DeleteOutputField(const std::string& id) {
    auto it = std::remove_if(m_outputFields.begin(), m_outputFields.end(),
                             [&](const FieldDescriptor& fd) {
                                 return fd.id == id && !fd.isBuiltIn && !fd.isSystem;
                             });
    if (it != m_outputFields.end()) {
        m_outputFields.erase(it, m_outputFields.end());
        SaveFieldCatalog();
    }
}

void ProtocolRegistry::DeleteInputField(const std::string& id) {
    auto it = std::remove_if(m_inputFields.begin(), m_inputFields.end(),
                             [&](const FieldDescriptor& fd) {
                                 return fd.id == id && !fd.isBuiltIn && !fd.isSystem;
                             });
    if (it != m_inputFields.end()) {
        m_inputFields.erase(it, m_inputFields.end());
        SaveFieldCatalog();
    }
}

void ProtocolRegistry::SaveFieldCatalog() {
    ++m_EditCount;
    json j;

    // Writes one catalog section: custom fields as themselves, built-ins only
    // when they differ from the shipped defaults, and never a field that is
    // already registered on the other side.
    auto writeSection = [&](const char* key,
                            const std::vector<FieldDescriptor>& catalog,
                            const std::vector<FieldDescriptor>& defaults,
                            const std::vector<FieldDescriptor>& otherCatalog) {
        json arr = json::array();
        for (const auto& fd : catalog) {
            if (fd.id.empty()) continue;
            if (fd.isBuiltIn) {
                const FieldDescriptor* def = FieldCatalogJson::FindById(defaults, fd.id);
                if (!def || FieldCatalogJson::SameAsDefault(fd, *def)) continue;
                arr.push_back(FieldCatalogJson::SerializeOverride(fd, *def));
            } else {
                if (FieldCatalogJson::Contains(otherCatalog, fd.id)) continue;
                arr.push_back(FieldCatalogJson::SerializeField(fd, false));
            }
        }
        j[key] = std::move(arr);
    };

    writeSection("output_fields", m_outputFields, m_defaultOutputFields, m_inputFields);
    writeSection("input_fields",  m_inputFields,  m_defaultInputFields,  m_outputFields);

    j["output_categories"] = CategoryCatalog::Serialize(m_outputCategories);
    j["input_categories"]  = CategoryCatalog::Serialize(m_inputCategories);

    std::string path = GetProtocolsDir() + "input_fields.json";
    std::ofstream ofs(path);
    if (ofs) ofs << j.dump(4);
}

ProtocolRegistry::Snapshot ProtocolRegistry::TakeSnapshot() const {
    Snapshot snap{"", m_outputFields, m_inputFields, m_outputCategories, m_inputCategories, m_definitions};
    json key;
    for (const auto& f : m_outputFields) key["output"].push_back(FieldCatalogJson::SerializeField(f, true));
    for (const auto& f : m_inputFields) key["input"].push_back(FieldCatalogJson::SerializeField(f, true));
    key["output_categories"] = CategoryCatalog::Serialize(m_outputCategories);
    key["input_categories"]  = CategoryCatalog::Serialize(m_inputCategories);
    for (const auto& def : m_definitions) {
        json j = DefinitionToJson(def, m_outputFields, m_inputFields);
        j.erase("active"); // running state is not an edit
        key["definitions"][def.id] = std::move(j);
    }
    snap.key = key.dump();
    return snap;
}

void ProtocolRegistry::RestoreSnapshot(const Snapshot& snapshot) {
    const auto before = TakeSnapshot();
    const auto oldKey = json::parse(before.key), newKey = json::parse(snapshot.key);

    m_outputFields     = snapshot.outputFields;
    m_inputFields      = snapshot.inputFields;
    m_outputCategories = snapshot.outputCategories;
    m_inputCategories  = snapshot.inputCategories;
    SaveFieldCatalog(); // first: definitions embed custom fields from it

    for (const auto& old : before.definitions) {
        const bool kept = std::any_of(snapshot.definitions.begin(), snapshot.definitions.end(),
                                      [&](const ProtocolDefinition& d) { return d.id == old.id; });
        if (!kept) DeleteDefinition(old.id);
    }
    m_definitions = snapshot.definitions;
    for (auto& def : m_definitions) {
        for (const auto& old : before.definitions)
            if (old.id == def.id) def.active = old.active;
        const auto pointer = json::json_pointer("/definitions") / def.id;
        if (!oldKey.contains(pointer) || oldKey.at(pointer) != newKey.at(pointer)) SaveDefinition(def);
    }
}

std::vector<std::string> ProtocolRegistry::GetCategoryNames(bool inputCatalog) const {
    return inputCatalog ? CategoryCatalog::Names(m_inputCategories, m_inputFields)
                        : CategoryCatalog::Names(m_outputCategories, m_outputFields);
}

std::vector<std::string> ProtocolRegistry::GetAllCategoryNames() const {
    auto names = GetCategoryNames(false);
    for (auto& n : GetCategoryNames(true)) names.push_back(std::move(n));
    std::sort(names.begin(), names.end());
    names.erase(std::unique(names.begin(), names.end()), names.end());
    return names;
}

std::string ProtocolRegistry::CreateCategory(const std::string& name, bool inputCatalog) {
    std::string error = CategoryCatalog::NameError(name, GetAllCategoryNames());
    if (!error.empty()) return error;
    auto& stored = inputCatalog ? m_inputCategories : m_outputCategories;
    stored.push_back({CategoryCatalog::Trim(name)});
    SaveFieldCatalog();
    return "";
}

void ProtocolRegistry::RenameCategory(const std::string& from, const std::string& to) {
    CategoryCatalog::MoveFields(m_outputFields, from, to);
    CategoryCatalog::MoveFields(m_inputFields, from, to);
    CategoryCatalog::Rename(m_outputCategories, from, to);
    CategoryCatalog::Rename(m_inputCategories, from, to);
    for (auto& def : m_definitions) {
        if (std::find(def.excludedCategories.begin(), def.excludedCategories.end(), from) ==
            def.excludedCategories.end())
            continue;
        std::replace(def.excludedCategories.begin(), def.excludedCategories.end(), from, to);
        SaveDefinition(def);
    }
    SaveFieldCatalog();
}

void ProtocolRegistry::MergeCategory(const std::string& from, const std::string& to) {
    CategoryCatalog::MoveFields(m_outputFields, from, to);
    CategoryCatalog::MoveFields(m_inputFields, from, to);
    CategoryCatalog::Remove(m_outputCategories, from);
    CategoryCatalog::Remove(m_inputCategories, from);
    SaveFieldCatalog();
}

void ProtocolRegistry::RemoveEmptyCategory(const std::string& name) {
    CategoryCatalog::Remove(m_outputCategories, name);
    CategoryCatalog::Remove(m_inputCategories, name);
    SaveFieldCatalog();
}

std::pair<std::vector<FieldCategory>, std::vector<FieldCategory>> ProtocolRegistry::GetStoredCategories() const {
    return {m_outputCategories, m_inputCategories};
}

void ProtocolRegistry::SetStoredCategories(
    const std::pair<std::vector<FieldCategory>, std::vector<FieldCategory>>& stored) {
    m_outputCategories = stored.first;
    m_inputCategories  = stored.second;
    SaveFieldCatalog();
}

void ProtocolRegistry::SetFieldOrders(const std::vector<std::pair<std::string, int>>& orders, bool inputCatalog) {
    auto& catalog = inputCatalog ? m_inputFields : m_outputFields;
    for (const auto& [id, order] : orders)
        if (auto* fd = FieldCatalogJson::FindById(catalog, id)) fd->order = order;
    SaveFieldCatalog();
}

void ProtocolRegistry::SetCategoryOrder(const std::vector<std::string>& names, bool inputCatalog) {
    CategoryCatalog::SetOrder(inputCatalog ? m_inputCategories : m_outputCategories, names);
    SaveFieldCatalog();
}

bool ProtocolRegistry::RestoreFieldDefault(const std::string& id) {
    if (auto* fd = FieldCatalogJson::FindById(m_outputFields, id)) {
        const FieldDescriptor* def = FieldCatalogJson::FindById(m_defaultOutputFields, id);
        if (fd->isBuiltIn && def) {
            *fd = *def;
            SaveFieldCatalog();
            return true;
        }
        return false;
    }
    if (auto* fd = FieldCatalogJson::FindById(m_inputFields, id)) {
        const FieldDescriptor* def = FieldCatalogJson::FindById(m_defaultInputFields, id);
        if (fd->isBuiltIn && def) {
            *fd = *def;
            SaveFieldCatalog();
            return true;
        }
    }
    return false;
}

bool ProtocolRegistry::IsFieldOverridden(const std::string& id) const {
    if (const auto* fd = FieldCatalogJson::FindById(m_outputFields, id)) {
        const FieldDescriptor* def = FieldCatalogJson::FindById(m_defaultOutputFields, id);
        return fd->isBuiltIn && def && !FieldCatalogJson::SameAsDefault(*fd, *def);
    }
    if (const auto* fd = FieldCatalogJson::FindById(m_inputFields, id)) {
        const FieldDescriptor* def = FieldCatalogJson::FindById(m_defaultInputFields, id);
        return fd->isBuiltIn && def && !FieldCatalogJson::SameAsDefault(*fd, *def);
    }
    return false;
}

const std::vector<FieldPreset>& ProtocolRegistry::GetPresets() const {
    return m_presets;
}



void ProtocolRegistry::DeletePreset(const std::string& name) {
    // Remove the backing template file and the in-memory entry.
    m_presets.erase(
        std::remove_if(m_presets.begin(), m_presets.end(),
                       [&](const FieldPreset& p) {
                           if (p.name != name) return false;
                           std::error_code ec;
                           fs::remove(p.filePath, ec);
                           return true;
                       }),
        m_presets.end());
}

void ProtocolRegistry::SavePreset(const std::string&, const std::vector<std::string>&) {
    // Superseded by SaveTemplate; kept so existing call sites still compile.
}

std::vector<ProtocolDefinition>& ProtocolRegistry::GetDefinitions() {
    return m_definitions;
}

const std::vector<ProtocolDefinition>& ProtocolRegistry::GetDefinitions() const {
    return m_definitions;
}

ProtocolDefinition* ProtocolRegistry::FindById(const std::string& id) {
    for (auto& d : m_definitions)
        if (d.id == id) return &d;
    return nullptr;
}

const ProtocolDefinition* ProtocolRegistry::FindById(const std::string& id) const {
    for (const auto& d : m_definitions)
        if (d.id == id) return &d;
    return nullptr;
}

std::string ProtocolRegistry::CreateDefinition(const std::string& name,
                                                ProtocolTransport  transport,
                                                ProtocolDirection  direction) {
    ProtocolDefinition def;
    def.id        = GenerateId();
    def.name      = name;
    def.transport = transport;
    def.direction = direction;
    m_definitions.push_back(def);
    SaveDefinition(m_definitions.back());
    return def.id;
}

std::string ProtocolRegistry::DuplicateDefinition(const std::string& srcId, const std::string& newName, ProtocolTransport newTransport) {
    ProtocolDefinition* src = FindById(srcId);
    if (!src) return "";

    // Copy by value BEFORE any mutation of m_definitions. push_back below may
    // reallocate the vector's buffer, which would leave src dangling.
    ProtocolDefinition def = *src;
    src = nullptr; // prevent accidental use after the push_back below

    def.id = GenerateId();
    def.name = newName;
    def.transport = newTransport;
    def.active = false; // Don't activate duplicate immediately

    m_definitions.push_back(def);
    SaveDefinition(m_definitions.back());
    return def.id;
}

bool ProtocolRegistry::ExportDefinition(const std::string& id, const std::string& path) {
    const ProtocolDefinition* def = FindById(id);
    if (!def) return false;

    json j;
    j["id"]        = def->id;
    j["name"]      = def->name;
    j["transport"] = (def->transport == ProtocolTransport::OSC) ? "osc" : "websocket";
    j["direction"] = (def->direction == ProtocolDirection::Send) ? "send" : "receive";
    j["active"]    = false; // Don't activate exported protocols by default

    j["osc"]["host"]     = def->oscHost;
    j["osc"]["sendPort"] = def->oscSendPort;
    j["osc"]["recvPort"] = def->oscRecvPort;
    j["ws"]["port"]      = def->wssPort;

    json fieldsArr = json::array();
    const auto& outFields = m_outputFields;
    const auto& inFields  = m_inputFields;
    for (const auto& f : def->fields) {
        json fj;
        fj["fieldId"] = f.fieldId;
        fj["oscPath"] = f.oscPath;
        fj["wsKey"]   = f.wsKey;
        if (f.order > 0) fj["order"] = f.order;
        fj["enabled"] = f.enabled;

        // Embed inline field definition for any field that is not a built-in.
        // This makes exported files self-describing so recipients can import
        // them without pre-populating their own input_fields.json.
        const FieldDescriptor* desc = nullptr;
        for (const auto& fd : outFields) if (fd.id == f.fieldId) { desc = &fd; break; }
        if (!desc) for (const auto& fd : inFields) if (fd.id == f.fieldId) { desc = &fd; break; }
        if (desc && !desc->isBuiltIn) {
            fj["label"]    = desc->label;
            fj["category"] = desc->category;
            fj["type"]     = (desc->type == FieldType::DigitalButton) ? "digital" : "analog";
        } else if (!desc && f.hasInlineDef) {
            // Catalog entry absent (e.g. field not yet persisted) but the
            // ProtocolField still carries its own inline metadata,
            // use it so the exported file stays self-describing.
            fj["label"]    = f.inlineLabel;
            fj["category"] = f.inlineCategory;
            fj["type"]     = (f.inlineType == FieldType::DigitalButton) ? "digital" : "analog";
        }

        fieldsArr.push_back(fj);
    }
    j["fields"] = fieldsArr;

    std::ofstream ofs(path);
    if (!ofs) return false;
    ofs << j.dump(4);
    return true;
}

std::string ProtocolRegistry::ImportDefinition(const std::string& path) {
    std::ifstream ifs(path);
    if (!ifs.is_open()) return "";
    std::stringstream buffer;
    buffer << ifs.rdbuf();
    return ImportDefinitionText(buffer.str(), "");
}

std::string ProtocolRegistry::ImportDefinitionText(const std::string& jsonText, const std::string& forcedId) {
    try {
        json j = json::parse(jsonText);
        ProtocolDefinition def;
        // A new id by default, to avoid conflicts. Profile files keep theirs (see InstallBundledDefinition).
        def.id = forcedId.empty() ? GenerateId() : forcedId;
        def.name = j.value("name", "Imported Protocol");

        std::string ts = j.value("transport", "osc");
        def.transport = (ts == "websocket") ? ProtocolTransport::WebSocket : ProtocolTransport::OSC;

        def.active = false;

        // Accept both the current "send"/"receive" terms and the legacy
        // "output"/"input" terms so protocol files exported by older builds
        // still import correctly.
        std::string dir_s = j.value("direction", "send");
        def.direction = (dir_s == "receive" || dir_s == "input")
                            ? ProtocolDirection::Receive : ProtocolDirection::Send;

        if (j.contains("osc")) {
            def.oscHost     = j["osc"].value("host",     "127.0.0.1");
            def.oscSendPort = j["osc"].value("sendPort", 9066);
            def.oscRecvPort = j["osc"].value("recvPort", 9068);
        }
        if (j.contains("ws")) {
            def.wssPort = j["ws"].value("port", 4269);
        }
        if (j.contains("fields") && j["fields"].is_array()) {
            for (const auto& fj : j["fields"]) {
                ProtocolField f;
                f.fieldId = fj.value("fieldId", "");
                f.oscPath = fj.value("oscPath",  "");
                f.wsKey   = fj.value("wsKey",    "");
                f.order   = fj.value("order",    0);
                f.enabled = fj.value("enabled",  true);
                if (f.fieldId.empty())
                    continue;

                // Read optional inline field definition.
                // These keys are written by ExportDefinition for any field that
                // is not a built-in, so the file is self-describing.
                bool hasInline = fj.contains("label") || fj.contains("category") || fj.contains("type");
                if (hasInline) {
                    f.hasInlineDef   = true;
                    f.inlineLabel    = fj.value("label",    f.fieldId);
                    f.inlineCategory = fj.value("category", "Custom");
                    std::string typeStr = fj.value("type", "digital");
                    f.inlineType = (typeStr == "analog") ? FieldType::AnalogAxis : FieldType::DigitalButton;
                }

                def.fields.push_back(f);

                // Auto-register the field in the catalog when it is unknown so
                // that the editor can display and manipulate it without requiring
                // a matching entry in input_fields.json.
                auto& catalog = (def.direction == ProtocolDirection::Send)
                                 ? m_outputFields : m_inputFields;

                // Check both catalogs: a field may legitimately live in the
                // opposite catalog (e.g. a sensor/button field referenced by an
                // output-direction definition). Registering it a second time in
                // the wrong catalog would create a duplicate "Custom (imported)"
                // entry and break the category grouping in the editor.
                bool knownInCatalog = false;
                for (const auto& desc : m_outputFields)
                    if (desc.id == f.fieldId) { knownInCatalog = true; break; }
                if (!knownInCatalog)
                    for (const auto& desc : m_inputFields)
                        if (desc.id == f.fieldId) { knownInCatalog = true; break; }

                if (!knownInCatalog) {
                    FieldDescriptor fd;
                    fd.id          = f.fieldId;
                    fd.isBuiltIn   = false;
                    if (f.hasInlineDef) {
                        fd.label          = f.inlineLabel;
                        fd.category       = f.inlineCategory;
                        fd.type           = f.inlineType;
                    } else {
                        // No inline metadata, synthesise sensible defaults so
                        // the field at least appears in the editor.
                        fd.label    = f.fieldId;
                        fd.category = "Custom (imported)";
                        fd.type     = FieldType::DigitalButton;
                    }
                    fd.defaultOscPath = f.oscPath.empty() ? ("/" + f.fieldId) : f.oscPath;
                    fd.defaultWsKey   = f.wsKey.empty()   ? f.fieldId         : f.wsKey;
                    catalog.push_back(fd);
                    // Persist so the field survives across restarts.
                    SaveFieldCatalog();
                }
            }
        }
        // Load per-protocol exclusion lists.
        if (j.contains("excluded_fields") && j["excluded_fields"].is_array())
            for (const auto& v : j["excluded_fields"])
                if (v.is_string()) def.excludedFieldIds.push_back(v.get<std::string>());
        if (j.contains("excluded_categories") && j["excluded_categories"].is_array())
            for (const auto& v : j["excluded_categories"])
                if (v.is_string()) def.excludedCategories.push_back(v.get<std::string>());

        m_definitions.push_back(def);
        SaveDefinition(def);
        return def.id;
    } catch (...) { return ""; }
}

std::string ProtocolRegistry::DefinitionBundleText(const std::string& id, bool portable) const {
    const ProtocolDefinition* def = FindById(id);
    if (!def) return "";
    ProtocolDefinition copy = *def;
    copy.active = false; // an imported definition never starts running by itself
    if (portable) copy.oscHost = ProtocolDefinition{}.oscHost;
    return DefinitionToJson(copy, m_outputFields, m_inputFields).dump();
}

std::string ProtocolRegistry::InstallBundledDefinition(const std::string& jsonText) {
    try {
        json j = json::parse(jsonText);
        if (!j.is_object()) return "";
        const std::string id   = j.value("id", "");
        const std::string name = j.value("name", "Imported Protocol");
        // The id becomes a file name, and this text came from a file somebody sent.
        if (!ProtocolDefinitionId::IsSafe(id)) return "";
        j["active"] = false;

        const auto nameTaken = [&](const std::string& candidate) {
            return std::any_of(m_definitions.begin(), m_definitions.end(),
                               [&](const ProtocolDefinition& d) { return d.name == candidate; });
        };
        // The loader skips a definition whose name is already in use, so a copy needs its own name.
        const auto uniqueName = [&]() {
            std::string candidate = name + " (imported)";
            for (int n = 2; nameTaken(candidate); ++n) candidate = name + " (imported " + std::to_string(n) + ")";
            return candidate;
        };

        if (const ProtocolDefinition* existing = FindById(id)) {
            ProtocolDefinition probe = *existing;
            probe.active = false;
            if (DefinitionToJson(probe, m_outputFields, m_inputFields) == j) return id; // already here
            j["name"] = uniqueName();
            return ImportDefinitionText(j.dump(), ""); // other content under the same id: keep both
        }
        if (nameTaken(name)) j["name"] = uniqueName();
        return ImportDefinitionText(j.dump(), id);
    } catch (...) {
        return "";
    }
}

void ProtocolRegistry::DeleteDefinition(const std::string& id) {
    ++m_EditCount;
    // Remove file
    std::string path = GetDefsDir() + id + ".json";
    fs::remove(path);

    // Remove from list
    m_definitions.erase(
        std::remove_if(m_definitions.begin(), m_definitions.end(),
                       [&](const ProtocolDefinition& d){ return d.id == id; }),
        m_definitions.end());
}

void ProtocolRegistry::SaveDefinition(const ProtocolDefinition& def) {
    EnsureDirectories();
    std::string path = GetDefsDir() + def.id + ".json";

    ++m_EditCount;
    const json j = DefinitionToJson(def, m_outputFields, m_inputFields);

    std::ofstream ofs(path);
    if (ofs) {
        ofs << j.dump(4);
    } else {
    LOG_ERROR(kTag, "Failed to write %s", path.c_str());
    }

    // If this is the definition currently selected as OSCServer's active
    // *input* protocol, re-point its dynamic OSC receive handlers at the
    // (possibly just-edited) field paths immediately. No-op if the server
    // isn't running or def isn't the active input definition - see
    // OSCServer::RebuildInputHandlers().
    if (!OSCServer::IsDestroyed()) {
        OSCServer::GetInstance().OnDefinitionSaved(def.id);
    }
}

// --- Paths -------------------------------------------------------------------

std::string ProtocolRegistry::GetProtocolsDir() {
    // Protocol definitions, field catalogs, and templates are user data -
    // they belong in $XDG_DATA_HOME/InputBridge/protocols/ per the XDG Base
    // Directory Specification (fallback: ~/.local/share/InputBridge/protocols/).
    // AppImage Portable Mode remaps $XDG_DATA_HOME automatically when the user
    // places a .home directory next to the .AppImage file.
    return XdgDirs::dataDir() + "protocols/";
}

// Returns the read-only asset directory bundled with the executable.
// Used exclusively for seeding default files into the pref dir on first run.
static std::string GetInstallProtocolsDir() {
    const char* base = SDL_GetBasePath();
    std::string dir = base ? std::string(base) : "./";
    return dir + "protocols/";
}

std::string ProtocolRegistry::GetDefsDir() {
    return GetProtocolsDir() + "definitions/";
}

const char* ProtocolRegistry::TransportLabel(ProtocolTransport t) {
    return t == ProtocolTransport::OSC ? "OSC" : "WebSocket";
}

const char* ProtocolRegistry::DirectionLabel(ProtocolDirection d) {
    return d == ProtocolDirection::Send ? "Send (server → client)" : "Receive (client → server)";
}

// --- Private helpers ---------------------------------------------------------

// Copies seed files from the read-only install directory into the writable
// pref directory, but only when a file is absent (never overwrites).
// This is needed for AppImage / Flatpak where SDL_GetBasePath() returns a
// read-only squashfs mount, while GetProtocolsDir() now points to the pref dir.
static void BootstrapFromInstallDir(const std::string& prefProtocolsDir) {
    const std::string srcDir       = GetInstallProtocolsDir();
    const std::string srcDefs      = srcDir + "definitions/";
    const std::string srcTemplates = srcDir + "templates/";
    const std::string dstDefs      = prefProtocolsDir + "definitions/";
    const std::string dstTemplates = prefProtocolsDir + "templates/";

    // Ensure all destination directories exist.
    fs::create_directories(prefProtocolsDir);
    fs::create_directories(dstDefs);
    fs::create_directories(dstTemplates);

    // Helper: copy every *.json from src -> dst, skipping files that already exist.
    auto seedDir = [](const std::string& src, const std::string& dst) {
        if (!fs::exists(src)) return;
        for (const auto& entry : fs::directory_iterator(src)) {
            if (!entry.is_regular_file()) continue;
            if (entry.path().extension() != ".json") continue;
            // The built-in catalog is read from the install directory directly,
            // so a copy in the writable protocols dir would only go stale.
            if (entry.path().filename() == "builtin_fields.json") continue;
            fs::path dstFile = fs::path(dst) / entry.path().filename();
            if (!fs::exists(dstFile)) {
                std::error_code ec;
                fs::copy_file(entry.path(), dstFile,
                              fs::copy_options::skip_existing, ec);
                if (ec)
                    LOG_ERROR(kTag, "Bootstrap copy failed for %s: %s",
                              entry.path().string().c_str(), ec.message().c_str());
            }
        }
    };

    // Seed top-level JSON files (input_fields.json, …).
    seedDir(srcDir, prefProtocolsDir);

    // Seed built-in protocol definitions, these populate the OSC/WS output
    // dropdown via LoadDefinitionFiles(). This was the missing step that caused
    // the dropdown to appear empty on first run under AppImage.
    seedDir(srcDefs, dstDefs);

    // Seed protocol templates (used by the Protocol Editor "new from template").
    seedDir(srcTemplates, dstTemplates);
}

void ProtocolRegistry::EnsureDirectories() {
    const std::string protocolsDir = GetProtocolsDir();
    BootstrapFromInstallDir(protocolsDir);
    fs::create_directories(GetDefsDir());
}

void ProtocolRegistry::LoadFieldCatalog() {
    m_outputCategories.clear();
    m_inputCategories.clear();
    std::string path = GetProtocolsDir() + "input_fields.json";
    std::ifstream ifs(path);
    if (!ifs.is_open()) {
        // First run: write out the default catalog so users can extend it.
        WriteDefaultFieldCatalog();
        return;
    }

    try {
        json j = json::parse(ifs);

        // A user entry is either a custom field or, with "override": true, a
        // replacement for a shipped field. Entries without the flag that
        // happen to carry a built-in id are stale copies written by older
        // builds; they are ignored so an app update can change the defaults.
        auto loadSection = [&](const char* key, std::vector<FieldDescriptor>& catalog,
                               const std::vector<FieldDescriptor>& otherCatalog) {
            if (!j.contains(key) || !j[key].is_array()) return;
            for (const auto& item : j[key]) {
                FieldDescriptor fd = FieldCatalogJson::ParseField(item, false);
                if (fd.id.empty()) continue;

                if (item.value("override", false)) {
                    const FieldDescriptor* def = FieldCatalogJson::FindById(catalog, fd.id);
                    if (!def) {
                        LOG_WARN(kTag, "Ignoring override for unknown field '%s'", fd.id.c_str());
                        continue;
                    }
                    FieldCatalogJson::ApplyOverride(
                        catalog, FieldCatalogJson::ParseOverride(item, *def));
                    continue;
                }

                if (FieldCatalogJson::Contains(catalog, fd.id)) continue;
                // A field is registered on exactly one side of the catalog.
                if (FieldCatalogJson::Contains(otherCatalog, fd.id)) continue;

                fd.isBuiltIn = false;
                fd.isSystem  = false;
                catalog.push_back(std::move(fd));
            }
        };

        m_outputCategories = CategoryCatalog::Parse(j, "output_categories");
        m_inputCategories  = CategoryCatalog::Parse(j, "input_categories");
        loadSection("output_fields", m_outputFields, m_inputFields);
        loadSection("input_fields",  m_inputFields,  m_outputFields);
    } catch (const std::exception& e) {
    LOG_ERROR(kTag, "Failed to parse input_fields.json: %s", e.what());
    }
}

void ProtocolRegistry::LoadPresets() {
    // Presets and templates are the same thing: every .json file in the
    // templates/ directory is a saved protocol export.  We scan that folder
    // here so that the "New Protocol" template combo always reflects whatever
    // the user has saved via "Save as Template".
    m_presets.clear();
    std::string templatesDir = GetProtocolsDir() + "templates";
    std::error_code ec;
    if (!fs::is_directory(templatesDir, ec)) return;

    for (const auto& entry : fs::directory_iterator(templatesDir, ec)) {
        if (!entry.is_regular_file()) continue;
        if (entry.path().extension() != ".json") continue;
        try {
            std::ifstream f(entry.path());
            json j;
            f >> j;

            FieldPreset p;
            p.name     = j.value("template_name", entry.path().stem().string());
            p.filePath = entry.path().string();

            for (const auto& fj : j.value("fields", json::array())) {
                FieldPreset::Entry e;
                e.fieldId = fj.value("fieldId", "");
                e.oscPath = fj.value("oscPath", "");
                e.wsKey   = fj.value("wsKey",   "");
                if (!e.fieldId.empty())
                    p.entries.push_back(std::move(e));
            }
            m_presets.push_back(std::move(p));
        } catch (...) {}
    }
}

void ProtocolRegistry::LoadDefinitionFiles() {
    m_definitions.clear();
    std::string dir = GetDefsDir();
    if (!fs::exists(dir)) return;

    for (const auto& entry : fs::directory_iterator(dir)) {
        if (entry.path().extension() != ".json") continue;
        std::ifstream ifs(entry.path());
        if (!ifs) continue;

        try {
            json j = json::parse(ifs);
            ProtocolDefinition def;
            def.id   = j.value("id",   "");
            def.name = j.value("name", "Unnamed");
            if (def.id.empty()) continue;

            // Guard against two files on disk carrying the same "id" (e.g. a
            // stray manual copy of a definition file). Loading both would give
            // the editor list two rows with an identical ImGui id, which trips
            // a "conflicting ID" assertion. Keep whichever file is encountered
            // first and skip the rest.
            if (FindById(def.id)) {
                LOG_ERROR(kTag, "Skipping %s: duplicate protocol id '%s' already loaded",
                          entry.path().string().c_str(), def.id.c_str());
                continue;
            }

            // Guard against two files carrying *different* ids but the same
            // display name (e.g. a leftover auto-generated definition from an
            // older build, sitting alongside its replacement). The id-only
            // check above doesn't catch this, but the editor list row's
            // ImGui id is still derived from "name##id" and renders two
            // visually-identical rows, which is just as confusing and can
            // still trip the same conflicting-ID assertion in edge cases.
            // Keep whichever file is encountered first and skip the rest.
            bool nameAlreadyLoaded = false;
            for (const auto& loaded : m_definitions) {
                if (loaded.name == def.name) { nameAlreadyLoaded = true; break; }
            }
            if (nameAlreadyLoaded) {
                LOG_ERROR(kTag, "Skipping %s: duplicate protocol name '%s' (id '%s') already loaded",
                          entry.path().string().c_str(), def.name.c_str(), def.id.c_str());
                continue;
            }

            std::string ts = j.value("transport", "osc");
            def.transport = (ts == "websocket") ? ProtocolTransport::WebSocket : ProtocolTransport::OSC;

            // Accept both "send"/"receive" (current) and "output"/"input"
            // (legacy) so definition files saved by older builds still load
            // with the correct direction.
            std::string dir_s = j.value("direction", "send");
            def.direction = (dir_s == "receive" || dir_s == "input")
                                ? ProtocolDirection::Receive : ProtocolDirection::Send;

            def.active = j.value("active", false);

            if (j.contains("osc")) {
                def.oscHost     = j["osc"].value("host",     "127.0.0.1");
                def.oscSendPort = j["osc"].value("sendPort", 9066);
                def.oscRecvPort = j["osc"].value("recvPort", 9068);
            }
            if (j.contains("ws")) {
                def.wssPort = j["ws"].value("port", 4269);
            }
            if (j.contains("fields") && j["fields"].is_array()) {
                for (const auto& fj : j["fields"]) {
                    ProtocolField f;
                    f.fieldId = fj.value("fieldId", "");
                    f.oscPath = fj.value("oscPath",  "");
                    f.wsKey   = fj.value("wsKey",    "");
                    f.order   = fj.value("order",    0);
                    f.enabled = fj.value("enabled",  true);
                    if (f.fieldId.empty())
                        continue;

                    bool hasInline = fj.contains("label") || fj.contains("category") || fj.contains("type");
                    if (hasInline) {
                        f.hasInlineDef   = true;
                        f.inlineLabel    = fj.value("label",    f.fieldId);
                        f.inlineCategory = fj.value("category", "Custom");
                        std::string typeStr = fj.value("type", "digital");
                        f.inlineType = (typeStr == "analog") ? FieldType::AnalogAxis : FieldType::DigitalButton;
                    }

                    def.fields.push_back(f);

                    // Auto-register unknown fields so the editor shows them.
                    auto& catalog = (def.direction == ProtocolDirection::Send)
                                     ? m_outputFields : m_inputFields;
                    // Check both catalogs before synthesising an entry; the
                    // field may already be registered on the opposite side.
                    bool known = false;
                    for (const auto& fd : m_outputFields) if (fd.id == f.fieldId) { known = true; break; }
                    if (!known)
                        for (const auto& fd : m_inputFields) if (fd.id == f.fieldId) { known = true; break; }

                    // Sanitise stale entries written by older code paths. If
                    // the field resolves to a real descriptor in either catalog,
                    // evict every duplicate from both catalogs so the correct
                    // category is always shown after a restart.
                    if (known) {
                        const FieldDescriptor* real = nullptr;
                        for (const auto& fd : m_outputFields) if (fd.id == f.fieldId) { real = &fd; break; }
                        if (!real)
                            for (const auto& fd : m_inputFields) if (fd.id == f.fieldId) { real = &fd; break; }

                        // Count total occurrences across both catalogs.
                        int count = 0;
                        for (const auto& fd : m_outputFields) if (fd.id == f.fieldId) count++;
                        for (const auto& fd : m_inputFields)  if (fd.id == f.fieldId) count++;

                        if (count > 1) {
                            // More than one entry for this ID, keep only the
                            // first real (non-stale) one and remove the rest.
                            bool kept = false;
                            auto dedup = [&](std::vector<FieldDescriptor>& cat) {
                                cat.erase(std::remove_if(cat.begin(), cat.end(),
                                    [&](const FieldDescriptor& d) {
                                        if (d.id != f.fieldId) return false;
                                        if (!kept) { kept = true; return false; }
                                        return true;
                                    }), cat.end());
                            };
                            dedup(m_outputFields);
                            dedup(m_inputFields);
                            known = false; // fall through to re-register correctly below
                        }
                    }

                    if (!known) {
                        // An unknown field with no inline definition is a
                        // mapping to a field this build does not ship. Keep
                        // the entry so the editor can show it as missing and
                        // offer a one-click remove; do not invent a catalog
                        // entry that hides the problem.
                        if (!f.hasInlineDef) {
                            LOG_WARN(kTag, "Protocol '%s' refers to unknown field '%s'; keeping the entry as missing",
                                     def.name.c_str(), f.fieldId.c_str());
                        } else {
                            FieldDescriptor fd;
                            fd.id        = f.fieldId;
                            fd.isBuiltIn = false;
                            fd.label     = f.inlineLabel;
                            fd.category  = f.inlineCategory;
                            fd.type      = f.inlineType;
                            fd.defaultOscPath = f.oscPath.empty() ? ("/" + f.fieldId) : f.oscPath;
                            fd.defaultWsKey   = f.wsKey.empty()   ? f.fieldId         : f.wsKey;
                            catalog.push_back(fd);
                        }
                    }
                }
            }
            // Load per-protocol exclusion lists.
            if (j.contains("excluded_fields") && j["excluded_fields"].is_array())
                for (const auto& v : j["excluded_fields"])
                    if (v.is_string()) def.excludedFieldIds.push_back(v.get<std::string>());
            if (j.contains("excluded_categories") && j["excluded_categories"].is_array())
                for (const auto& v : j["excluded_categories"])
                    if (v.is_string()) def.excludedCategories.push_back(v.get<std::string>());

            m_definitions.push_back(def);
        } catch (const std::exception& e) {
            LOG_ERROR(kTag, "Failed to parse %s: %s",
                      entry.path().string().c_str(), e.what());
        }
    }
}

void ProtocolRegistry::WriteDefaultFieldCatalog() {
    EnsureDirectories();

    std::string path = GetProtocolsDir() + "input_fields.json";
    // Write a commented example so users know the format
    json j;
    j["_comment"] = "Add custom output and input fields here. Built-in fields are always available.";

    json outputArr = json::array();
    json outputEx;
    outputEx["id"]       = "custom_output_axis_1";
    outputEx["label"]    = "Custom Output Axis 1";
    outputEx["category"] = "Custom Output";
    outputEx["type"]     = "analog";
    outputEx["oscPath"]  = "/custom/output/axis1";
    outputEx["wsKey"]    = "custom_output_axis1";
    outputArr.push_back(outputEx);
    j["output_fields"] = outputArr;

    json inputArr = json::array();
    json inputEx;
    inputEx["id"]       = "custom_input_haptic_1";
    inputEx["label"]    = "Custom Input Haptic 1";
    inputEx["category"] = "Custom Haptic Input";
    inputEx["type"]     = "analog"; // Input fields are currently all analog for haptics
    inputEx["oscPath"]  = "/custom/input/haptic1";
    inputEx["wsKey"]    = "custom_input_haptic1";
    inputArr.push_back(inputEx);
    j["input_fields"] = inputArr;

    std::ofstream ofs(path);
    if (ofs) ofs << j.dump(4);
}

// --- Built-in field catalogs -------------------------------------------------

void ProtocolRegistry::LoadBuiltinCatalog() {
    m_outputFields = BuiltinFieldCatalog::BuildOutputFields();
    m_inputFields  = BuiltinFieldCatalog::BuildInputFields();
    LoadShippedBuiltinCatalog();
    // Keep the values the app shipped with. Overrides are compared against
    // these, and "Restore default" copies them back.
    m_defaultOutputFields = m_outputFields;
    m_defaultInputFields  = m_inputFields;
}

// Loads "protocols/builtin_fields.json" from the read-only install directory.
// The compiled table stays in place for a section the file does not provide,
// so a missing or truncated file can never start the app with an empty catalog.
bool ProtocolRegistry::LoadShippedBuiltinCatalog() {
    std::ifstream ifs(GetInstallProtocolsDir() + "builtin_fields.json");
    if (!ifs.is_open()) return false;

    try {
        json j = json::parse(ifs);

        auto readSection = [&](const char* key, std::vector<FieldDescriptor>& out) {
            if (!j.contains(key) || !j[key].is_array()) return false;
            std::vector<FieldDescriptor> parsed;
            for (const auto& item : j[key]) {
                FieldDescriptor fd = FieldCatalogJson::ParseField(item, true);
                if (fd.id.empty()) continue;
                if (FieldCatalogJson::Contains(parsed, fd.id)) {
                    LOG_WARN(kTag, "Duplicate field id '%s' in builtin_fields.json", fd.id.c_str());
                    continue;
                }
                // A hand-edited file cannot unlock a field that code dispatches
                // by id, even if the "system" flag is missing.
                if (!item.contains("system") && BuiltinFieldCatalog::IsSystemField(fd.id))
                    fd.isSystem = true;
                parsed.push_back(std::move(fd));
            }
            if (parsed.empty()) return false;
            std::stable_sort(parsed.begin(), parsed.end(),
                             [](const FieldDescriptor& a, const FieldDescriptor& b) {
                                 return a.order < b.order;
                             });
            out = std::move(parsed);
            return true;
        };

        const bool haveOutput = readSection("output_fields", m_outputFields);
        const bool haveInput  = readSection("input_fields",  m_inputFields);
        if (!haveOutput && !haveInput) {
            LOG_WARN(kTag, "builtin_fields.json has no usable fields; using the compiled catalog");
            return false;
        }
        return true;
    } catch (const std::exception& e) {
        LOG_WARN(kTag, "Failed to parse builtin_fields.json: %s; using the compiled catalog", e.what());
        return false;
    }
}

// --- ID generation -----------------------------------------------------------

std::string ProtocolRegistry::GenerateId() {
    // Short hex ID based on time + random bits
    auto now = std::chrono::high_resolution_clock::now().time_since_epoch().count();
    std::mt19937_64 rng(now);
    std::uniform_int_distribution<uint64_t> dist;
    uint64_t r = dist(rng);
    std::ostringstream ss;
    ss << std::hex << std::setfill('0') << std::setw(16) << r;
    return ss.str();
}