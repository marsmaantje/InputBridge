#pragma once
#include "CategoryCatalog.h"
#include "ProtocolDefinition.h"
#include <vector>
#include <string>

/**
 * ProtocolRegistry
 *
 * Owns the master catalog of available field descriptors (loaded from
 * "protocols/input_fields.json" next to the executable, with an internal
 * hard-coded fallback) and the list of user-defined protocol definitions
 * (one JSON file per definition inside "protocols/definitions/").
 *
 * Call LoadAll() once at startup and SaveAll() / SaveDefinition() as needed.
 */
struct FieldPreset {
    struct Entry {
        std::string fieldId;
        std::string oscPath;
        std::string wsKey;
    };
    std::string name;
    std::string        filePath;
    std::vector<Entry> entries;
};

class ProtocolRegistry {
public:
    static ProtocolRegistry& GetInstance();

    // -- Lifecycle ------------------------------------------------------------
    void LoadAll();   // load field catalog + all definition files
    void SaveAll();   // persist every dirty definition to disk

    // -- Field catalog --------------------------------------------------------
    const std::vector<FieldDescriptor>& GetOutputFields() const;  // input data → sent to client
    const std::vector<FieldDescriptor>& GetInputFields()  const;  // haptic/rumble ← received from client
    void ReloadFieldCatalog(); // re-read input_fields.json without touching definitions

    void AddOutputField(const FieldDescriptor& fd);
    void AddInputField(const FieldDescriptor& fd);
    void UpdateOutputField(const std::string& originalId, const FieldDescriptor& fd);
    void UpdateInputField(const std::string& originalId, const FieldDescriptor& fd);
    void DeleteOutputField(const std::string& id);
    void DeleteInputField(const std::string& id);
    void SaveFieldCatalog();

    // -- Undo support (stage 7b) ----------------------------------------------
    // Everything the editor can change. `key` is what states are compared by.
    struct Snapshot {
        std::string key;
        std::vector<FieldDescriptor>    outputFields, inputFields;
        std::vector<FieldCategory>      outputCategories, inputCategories;
        std::vector<ProtocolDefinition> definitions;
        bool operator==(const Snapshot& other) const { return key == other.key; }
    };
    Snapshot TakeSnapshot() const;
    void RestoreSnapshot(const Snapshot& snapshot); // writes the files too
    unsigned EditCount() const { return m_EditCount; }    // saves and deletes
    unsigned LoadCount() const { return m_LoadCount; }    // reloads from disk

    // -- Categories -----------------------------------------------------------
    // Sorted names for one catalog, including empty created categories.
    std::vector<std::string> GetCategoryNames(bool inputCatalog) const;
    std::vector<std::string> GetAllCategoryNames() const; // both catalogs
    // Returns an empty string on success, otherwise the reason.
    std::string CreateCategory(const std::string& name, bool inputCatalog);
    // Renames in both catalogs and in each protocol's hidden categories.
    void RenameCategory(const std::string& from, const std::string& to);
    // Moves every field of `from` into `to` and removes `from`.
    void MergeCategory(const std::string& from, const std::string& to);
    void RemoveEmptyCategory(const std::string& name);
    // Order numbers (see FieldOrdering.h). Categories are numbered 1..n in the
    // order given.
    void SetFieldOrders(const std::vector<std::pair<std::string, int>>& orders, bool inputCatalog);
    void SetCategoryOrder(const std::vector<std::string>& names, bool inputCatalog);
    // For undo: the stored (created) categories of both catalogs.
    std::pair<std::vector<FieldCategory>, std::vector<FieldCategory>> GetStoredCategories() const;
    void SetStoredCategories(const std::pair<std::vector<FieldCategory>, std::vector<FieldCategory>>& stored);

    // Restores a shipped field to its built-in values (removes the user
    // override). Returns false when the id is not a built-in field.
    bool RestoreFieldDefault(const std::string& id);
    // True when a built-in field's values differ from the shipped defaults.
    bool IsFieldOverridden(const std::string& id) const;

    // -- Presets --------------------------------------------------------------
    const std::vector<FieldPreset>& GetPresets() const;
    // Re-scans protocols/templates/ and rebuilds m_presets.  Call after saving
    // a new template so the "New Protocol" combo reflects it immediately.
    void LoadPresets();
    void SavePreset(const std::string& name, const std::vector<std::string>& fieldIds);
    void DeletePreset(const std::string& name);

    // -- Protocol definitions -------------------------------------------------
    std::vector<ProtocolDefinition>&       GetDefinitions();
    const std::vector<ProtocolDefinition>& GetDefinitions() const;

    ProtocolDefinition*       FindById(const std::string& id);
    const ProtocolDefinition* FindById(const std::string& id) const;

    /** Create a new blank definition, persist it, return its id. */
    std::string CreateDefinition(const std::string& name,
                                 ProtocolTransport  transport,
                                 ProtocolDirection  direction);

    std::string DuplicateDefinition(const std::string& srcId, const std::string& newName, ProtocolTransport newTransport);

    bool ExportDefinition(const std::string& id, const std::string& path);
    std::string ImportDefinition(const std::string& path);

    // Profile files carry the definitions they use (see ProfileBundle.h).
    // The definition as JSON text for embedding, or "" for an unknown id. `portable` resets the
    // OSC host, which belongs to the exporting PC.
    std::string DefinitionBundleText(const std::string& id, bool portable) const;
    // Installs a definition taken from a profile file and returns the id to use for it, or ""
    // when the text is not a usable definition. The same id with the same content is reused;
    // a new id is kept; an id that exists with other content is installed as a renamed copy
    // under a new id, so nothing the user already has is overwritten.
    std::string InstallBundledDefinition(const std::string& jsonText);

    /** Remove a definition and delete its file from disk. */
    void DeleteDefinition(const std::string& id);

    /** Persist a single definition (call after editing). */
    void SaveDefinition(const ProtocolDefinition& def);

    // -- Utility --------------------------------------------------------------
    static std::string GetProtocolsDir();   // writable pref dir / "protocols/"
    static std::string GetDefsDir();        // writable pref dir / "protocols/definitions/"

    static const char* TransportLabel(ProtocolTransport t);
    static const char* DirectionLabel(ProtocolDirection d);

private:
    ProtocolRegistry();
    ~ProtocolRegistry() = default;
    ProtocolRegistry(const ProtocolRegistry&) = delete;
    ProtocolRegistry& operator=(const ProtocolRegistry&) = delete;

    void LoadFieldCatalog();
    void LoadDefinitionFiles();
    // ImportDefinition's parser. `forcedId` empty generates a new id.
    std::string ImportDefinitionText(const std::string& jsonText, const std::string& forcedId);

    void EnsureDirectories();
    void WriteDefaultFieldCatalog();
    // Populates m_outputFields/m_inputFields from the compiled table, then
    // replaces it with "protocols/builtin_fields.json" when that shipped file
    // is present and valid. m_default* keeps the result for override compare
    // and "Restore default".
    void LoadBuiltinCatalog();
    bool LoadShippedBuiltinCatalog();

    static std::string GenerateId();

    std::vector<FieldDescriptor> m_outputFields; // data the server can send out
    std::vector<FieldDescriptor> m_inputFields;  // haptic / rumble data the server can receive
    std::vector<FieldDescriptor> m_defaultOutputFields; // built-in values, for overrides
    std::vector<FieldDescriptor> m_defaultInputFields;
    unsigned m_EditCount = 0;
    unsigned m_LoadCount = 0;
    std::vector<FieldCategory> m_outputCategories; // created by the user
    std::vector<FieldCategory> m_inputCategories;
    std::vector<ProtocolDefinition> m_definitions;
    std::vector<FieldPreset> m_presets;
};
