#pragma once

// -----------------------------------------------------------------------------
// Owns the list of mapping profiles, which one is active, persistence
// (load/save JSON files), and pushing the active profile's settings out to
// the OSC/WebSocket servers and ProtocolManager.
// -----------------------------------------------------------------------------

#include "DeviceMatcher.h"
#include "MappingTypes.h"
#include <filesystem>
#include <string>
#include <vector>

class DeviceManager;
class PreferencesManager;
struct ProtocolDefinition;

namespace InputMapping {

class MappingProfileStore {
  public:
    explicit MappingProfileStore(const DeviceManager& deviceManager);

    // -- Persistence ------------------------------------------------------
    void LoadProfiles();
    void SaveProfile(const MappingProfile& profile) const;
    void SaveCurrentProfile();

    void LoadConfig(const PreferencesManager& prefs);
    void SaveConfig(const PreferencesManager& prefs) const;

    // -- Undo support -----------------------------------------------------
    // The editable mappings of a profile (not server settings or live state).
    std::string EditState(const MappingProfile& profile) const;
    // Puts an EditState() back into the current profile and saves it. Devices
    // that are not connected come back unbound and rebind when plugged in.
    void RestoreEditState(const std::string& state);
    // Changes when profiles are loaded, created, renamed or deleted.
    unsigned Revision() const { return m_Revision; }

    // -- Profile lifecycle ------------------------------------------------
    // Creates a new profile named `name`, snapshots current server settings
    // into it, persists it, and activates it. Returns its index.
    int CreateProfile(std::string_view name);
    // Renames the given profile on disk and in memory. No-op if newName is
    // empty, unchanged, or index is out of range.
    bool RenameProfile(int index, const std::string& newName);
    // Removes the profile's JSON file and erases it from memory. Deactivates
    // the active profile afterwards (matching the original UI behaviour).
    void DeleteProfile(int index);

    // Atomically switches the active profile (or deactivates with index -1).
    // See the original InputMapper::ActivateProfile doc comment: this keeps
    // OutputMapper's haptic targets, the OSC/WS servers' protocol selection,
    // and the per-profile UI state all in sync.
    void ActivateProfile(int index);

    // Remaps every profile's stored device GUIDs to the current session's
    // SDL_JoystickIDs (which change across reconnects/relaunches).
    void HandleDeviceConnectionChange();

    // -- Device matching (stage 9) --------------------------------------
    // The connected devices, in the order they were found.
    std::vector<DeviceCandidate> CollectDeviceCandidates() const;
    // Which connected device a saved GUID resolves to for `profile`.
    DeviceMatch ResolveDevice(const MappingProfile& profile, const std::string& guid) const;

    struct DeviceReportRow {
        std::string guid;
        std::string label;       // "PS4 controller"
        DeviceMatch match;
        int         slot = 0;
        int         bindings = 0; // how many places use this device
    };
    std::vector<DeviceReportRow> DeviceReport(const MappingProfile& profile) const;

    // Every place using `from` now uses `to`. Saves and remaps. Returns the count.
    int  RepointDevice(MappingProfile& profile, const std::string& from, const std::string& to);
    void SetDeviceSlot(MappingProfile& profile, const std::string& guid, int slot);
    void SetPortable(MappingProfile& profile, bool portable);

    // Whole-profile files. Export writes every section; `makePortable` marks the
    // copy portable and drops machine specific data. Import reads a file.
    bool ExportProfile(const MappingProfile& profile, const std::filesystem::path& path, bool makePortable,
                       std::string* error = nullptr) const;
    // The profile name inside an import file, or an empty string if unreadable.
    static std::string ReadProfileName(const std::filesystem::path& path, std::string* error = nullptr);
    enum class ImportConflict { Replace, KeepBoth };
    // Adds the profile to the mappings folder and activates it. Returns its index, or -1.
    int ImportProfile(const std::filesystem::path& path, ImportConflict onClash, std::string* error = nullptr);
    bool ProfileExists(const std::string& name) const;

    // Pushes the active profile's protocol IDs and server settings out to
    // the OSC/WebSocket servers and ProtocolManager.
    void UpdateActiveProtocols();

    // Reads the OSC/WS servers' *current* settings back into `profile`
    // (used right before saving, and when creating a new profile so it
    // inherits the currently-running server configuration).
    void SnapshotServerSettings(MappingProfile& profile) const;

    // -- Accessors --------------------------------------------------------
    std::vector<MappingProfile>&       Profiles()       { return m_Profiles; }
    const std::vector<MappingProfile>& Profiles() const { return m_Profiles; }

    int SelectedIndex() const { return m_SelectedProfileIndex; }

    MappingProfile*       CurrentProfile();
    const MappingProfile* CurrentProfile() const;

    int  SelectedProtocolView() const { return m_SelectedProtocolView; }
    void SetSelectedProtocolView(int view) { m_SelectedProtocolView = view; }

    // Returns the active profile's haptic target list, or nullptr if no
    // profile is active. Ownership stays with the profile/this store.
    std::vector<::HapticTarget>* GetCurrentHapticTargets();

    // Resolves which ProtocolDefinition is currently being edited/previewed
    // for the active profile + selected protocol view (OSC vs WebSocket).
    const ProtocolDefinition* GetActiveOutputDefinition() const;

    // The folder mapping profile .json files are stored in
    // ($XDG_DATA_HOME/InputBridge/mappings/, with platform fallbacks - see
    // XdgDirs). Exposed publicly so other code (e.g. the Settings page's
    // "open folder" buttons) doesn't need to duplicate this path logic.
    static std::filesystem::path GetMappingsDirectory();

    // True if `address` (an OSC path or WebSocket key) is bound to a device
    // input anywhere in the active profile.
    bool IsOutputAddressBound(std::string_view address) const;

  private:
    const DeviceManager& m_DeviceManager;
    std::vector<MappingProfile> m_Profiles;
    int m_SelectedProfileIndex = -1;
    int m_SelectedProtocolView = 0; // 0: OSC, 1: WebSocket
    unsigned m_Revision = 0;
};

} // namespace InputMapping
