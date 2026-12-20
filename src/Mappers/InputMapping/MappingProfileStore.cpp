#include "MappingProfileStore.h"
#include "ConstantOutputs.h"
#include "ProfileDevices.h"
#include "InputSourceJson.h"
#include "ProfileBundle.h"
#include "ProfileJson.h"

#include "App/Log.h"
#include "Devices/DeviceManager.h"
#include "Devices/Wiimote/WiimoteVirtualBridge.h"
#include "Devices/SpaceMouse/SpaceMouseVirtualBridge.h"
#include "Mappers/OutputMapper.h"
#include "Network/OSCServer.h"
#include "Network/WebSocketServer.h"
#include "Preferences/Preferences.h"
#include "Protocols/ProtocolManager.h"
#include "Protocols/ProtocolRegistry.h"
#include "Utils/XdgDirs.h"

#include <SDL3/SDL.h>
#include <SDL3/SDL_filesystem.h>
#include <filesystem>
#include <fstream>
#include <map>
#include <nlohmann/json.hpp>

static constexpr const char* kTag = "InputMapper";

using json = nlohmann::json;

namespace InputMapping {

namespace {

// Installs the protocol definitions that travel inside an exported profile file and
// points the profile at the ids they were installed under.
void InstallBundledDefinitions(const json& data, MappingProfile& profile) {
    const auto bundled = data.find(kBundledDefinitionsKey);
    if (bundled == data.end() || !bundled->is_array()) return;

    std::map<std::string, std::string> installedAs;
    for (const json& definition : *bundled) {
        if (!definition.is_object() || !definition.contains("id") || !definition["id"].is_string()) continue;
        const std::string original = definition["id"].get<std::string>();
        const std::string installed = ProtocolRegistry::GetInstance().InstallBundledDefinition(definition.dump());
        if (installed.empty()) {
            LOG_ERROR(kTag, "Could not install the protocol definition '%s' from the profile file", original.c_str());
            continue;
        }
        if (installed != original) installedAs[original] = installed;
    }
    RemapProtocolIds(profile, installedAs);
}

// Copies an older profile (a lower "profile_version", or none) aside once,
// before the first save of this version overwrites it. Lives in mappings/backups/
// so LoadProfiles() (top-level *.json only) never reads it back.
void BackupPreVersionProfile(const std::filesystem::path& path) {
    std::error_code ec;
    if (!std::filesystem::exists(path, ec)) return;
    std::ifstream in(path);
    if (!in) return;
    json existing;
    try {
        existing = json::parse(in);
    } catch (const std::exception&) {
        return; // unreadable file: save it as-is rather than refuse to write
    }
    // Older files are copied aside once, before this version first rewrites them.
    if (existing.value("profile_version", 1) >= kProfileVersion) return;

    auto backupDir = path.parent_path() / "backups";
    std::filesystem::create_directories(backupDir, ec);
    if (ec) {
        LOG_WARN(kTag, "Could not create profile backup folder %s: %s", backupDir.string().c_str(), ec.message().c_str());
        return;
    }
    auto backup = backupDir / (path.stem().string() + ".pre-v" + std::to_string(kProfileVersion) + ".json");
    if (std::filesystem::exists(backup, ec)) return;
    std::filesystem::copy_file(path, backup, ec);
    if (ec) LOG_WARN(kTag, "Failed to back up profile %s: %s", path.string().c_str(), ec.message().c_str());
    else LOG_INFO(kTag, "Backed up an older profile to %s", backup.string().c_str());
}

// Seeds bundled preset profiles from the read-only install directory into
// the writable data dir on first run, skipping files that already exist.
// SDL_GetBasePath() points to the read-only squashfs mount inside an
// AppImage, which is exactly where the installed mappings/ dir lives.
void SeedBundledPresets(const std::filesystem::path& dir) {
    const char* base = SDL_GetBasePath();
    if (!base) return;

    auto installDir = std::filesystem::path(base) / "mappings";
    if (!std::filesystem::exists(installDir)) return;

    for (const auto& e : std::filesystem::directory_iterator(installDir)) {
        if (!e.is_regular_file() || e.path().extension() != ".json") continue;
        auto dst = dir / e.path().filename();
        if (std::filesystem::exists(dst)) continue;
        std::error_code ec;
        std::filesystem::copy_file(e.path(), dst, std::filesystem::copy_options::skip_existing, ec);
        if (ec)
            LOG_ERROR(kTag, "Failed to seed preset profile %s: %s",
                      e.path().filename().string().c_str(), ec.message().c_str());
    }
}

// Resolves the live ProtocolDefinition currently driving OSC output when no
// id has been explicitly selected. Profiles created before per-profile
// protocol-definition ids existed have an empty oscOutputProtocolId and
// instead rely on OSCServer's older protocol-name selector, so that name
// still needs to map onto something. SteamLink/Project Babble now ship as
// plain JSON definitions (see protocols/definitions/) rather than C++
// classes, so resolve by their stable ids instead of constructing a
// class-based default.
const ProtocolDefinition* ResolveOscFallbackDefinition(std::string_view protocol) {
    if (protocol == "SteamLink OSC") return ProtocolRegistry::GetInstance().FindById("steamlink");
    if (protocol == "Project Babble OSC") return ProtocolRegistry::GetInstance().FindById("projectbabble");
    return nullptr;
}

} // namespace

MappingProfileStore::MappingProfileStore(const DeviceManager& deviceManager)
    : m_DeviceManager(deviceManager) {}

std::filesystem::path MappingProfileStore::GetMappingsDirectory() {
    // Mapping profiles are user data - they belong in
    // $XDG_DATA_HOME/InputBridge/mappings/ per the XDG Base Directory
    // Specification (fallback: ~/.local/share/InputBridge/mappings/).
    return std::filesystem::path(XdgDirs::dataDir()) / "mappings";
}

void MappingProfileStore::LoadProfiles() {
    ++m_Revision;
    m_Profiles.clear();
    try {
        auto dir = GetMappingsDirectory();
        if (!std::filesystem::exists(dir)) std::filesystem::create_directories(dir);

        SeedBundledPresets(dir);

        for (const auto& e : std::filesystem::directory_iterator(dir)) {
            if (!e.is_regular_file() || e.path().extension() != ".json") continue;
            std::ifstream f(e.path());
            if (!f) continue;
            try {
                m_Profiles.push_back(ParseProfile(json::parse(f)));
            } catch (const std::exception& ex) {
                LOG_ERROR(kTag, "Failed to parse profile %s: %s", e.path().string().c_str(), ex.what());
            }
        }
    } catch (const std::exception& ex) {
        LOG_ERROR(kTag, "Failed to load profiles: %s", ex.what());
    }
}

void MappingProfileStore::SaveProfile(const MappingProfile& profile) const {
    try {
        auto dir = GetMappingsDirectory();
        if (!std::filesystem::exists(dir)) std::filesystem::create_directories(dir);
        auto path = dir / (profile.name + ".json");
        BackupPreVersionProfile(path);
        std::ofstream o(path);
        if (o) o << SerializeProfile(profile).dump(4);
    } catch (const std::exception& ex) {
        LOG_ERROR(kTag, "Failed to save profile: %s", ex.what());
    }
}

std::string MappingProfileStore::EditState(const MappingProfile& profile) const {
    return EditStateOf(profile);
}

void MappingProfileStore::RestoreEditState(const std::string& state) {
    MappingProfile* profile = CurrentProfile();
    if (!profile) return;
    try {
        // Close open haptic devices before the targets are replaced.
        OutputMapper::GetInstance().SetActiveHapticTargets(nullptr);
        const EditRestoreResult restored = ApplyEditState(*profile, state);
        if (restored.protocolsChanged) {
            // Keep the live hosts, ports and switches; only the protocols step back.
            SnapshotServerSettings(*profile);
            profile->oscOutputProtocolId = restored.oscOutputProtocolId;
            profile->oscInputProtocolId  = restored.oscInputProtocolId;
            profile->wsOutputProtocolId  = restored.wsOutputProtocolId;
            profile->wsInputProtocolId   = restored.wsInputProtocolId;
            UpdateActiveProtocols();
        }
        HandleDeviceConnectionChange();
        OutputMapper::GetInstance().SetActiveHapticTargets(&profile->hapticTargets);
        SaveProfile(*profile);
    } catch (const std::exception& ex) {
        // The profile is untouched when parsing fails: hand its haptic targets back.
        OutputMapper::GetInstance().SetActiveHapticTargets(&profile->hapticTargets);
        LOG_ERROR(kTag, "Failed to restore an undo state: %s", ex.what());
    }
}

void MappingProfileStore::SaveCurrentProfile() {
    if (m_SelectedProfileIndex < 0 || m_SelectedProfileIndex >= (int)m_Profiles.size()) return;
    auto& profile = m_Profiles[m_SelectedProfileIndex];
    SnapshotServerSettings(profile);
    SaveProfile(profile);
}

void MappingProfileStore::LoadConfig(const PreferencesManager& prefs) {
    // Null the OutputMapper pointer before LoadProfiles() calls m_Profiles.clear()
    // followed by many push_backs. Any of those reallocations would leave the
    // OutputMapper holding a dangling pointer into the old buffer.
    OutputMapper::GetInstance().SetActiveHapticTargets(nullptr);
    LoadProfiles();
    std::string last = prefs.GetString("InputMapper", "LastProfile", "");
    int restoredIdx = -1;
    for (int i = 0; i < (int)m_Profiles.size(); ++i)
        if (m_Profiles[i].name == last) { restoredIdx = i; break; }
    if (restoredIdx == -1) {
        m_SelectedProtocolView = prefs.GetInt("InputMapper", "SelectedProtocolView", 0);
    }
    ActivateProfile(restoredIdx);
    HandleDeviceConnectionChange();
}

void MappingProfileStore::SaveConfig(const PreferencesManager& prefs) const {
    // The PreferencesManager setters mutate internal state and are only
    // exposed as non-const methods; SaveConfig() is intentionally const in
    // the public API, so cast away the constness at this call site.
    // This is required by the API contract and cannot be avoided without
    // widening the public signature.
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-const-cast)
    auto& writablePrefs = const_cast<PreferencesManager&>(prefs);
    writablePrefs.SetString("InputMapper", "LastProfile",
        m_SelectedProfileIndex >= 0 && m_SelectedProfileIndex < (int)m_Profiles.size()
            ? m_Profiles[m_SelectedProfileIndex].name : "");
    writablePrefs.SetInt("InputMapper", "SelectedProtocolView", m_SelectedProtocolView);
}

int MappingProfileStore::CreateProfile(std::string_view name) {
    ++m_Revision;
    MappingProfile p;
    p.name = std::string(name);
    SnapshotServerSettings(p);
    // Null the pointer BEFORE push_back: if the vector reallocates its
    // buffer, SetActiveHapticTargets would otherwise iterate through the old
    // (now freed) memory when closing the previous targets.
    OutputMapper::GetInstance().SetActiveHapticTargets(nullptr);
    m_Profiles.push_back(p);
    int newIdx = (int)m_Profiles.size() - 1;
    SaveProfile(p);
    ActivateProfile(newIdx);
    return newIdx;
}

bool MappingProfileStore::RenameProfile(int index, const std::string& newName) {
    if (index < 0 || index >= (int)m_Profiles.size() || newName.empty()) return false;
    const std::string oldName = m_Profiles[index].name;
    if (newName == oldName) return true;

    auto dir = GetMappingsDirectory();
    auto oldPath = dir / (oldName + ".json");
    auto newPath = dir / (newName + ".json");

    ++m_Revision;
    m_Profiles[index].name = newName;
    SaveProfile(m_Profiles[index]);

    std::error_code ec;
    if (std::filesystem::exists(oldPath, ec)) {
        if (!std::filesystem::exists(newPath, ec) || !std::filesystem::equivalent(oldPath, newPath, ec))
            std::filesystem::remove(oldPath, ec);
    }
    return true;
}

void MappingProfileStore::DeleteProfile(int index) {
    if (index < 0 || index >= (int)m_Profiles.size()) return;
    ++m_Revision;
    try {
        auto p = GetMappingsDirectory() / (m_Profiles[index].name + ".json");
        if (std::filesystem::exists(p)) std::filesystem::remove(p);
    } catch (...) {}
    // Null the pointer BEFORE erase: erase invalidates all iterators and
    // pointers into the vector, so SetActiveHapticTargets must not
    // dereference the old pointer when closing haptic devices on the
    // deleted profile.
    OutputMapper::GetInstance().SetActiveHapticTargets(nullptr);
    m_Profiles.erase(m_Profiles.begin() + index);
    ActivateProfile(-1);
}

void MappingProfileStore::ActivateProfile(int index) {
    // Guard against out-of-range indices.
    if (index != -1 && (index < 0 || index >= (int)m_Profiles.size())) return;

    m_SelectedProfileIndex = index;

    // Haptic targets use the same match ladder as the bindings (stage 9); the
    // profile says whether it is portable and which of several identical
    // devices a GUID uses.
    OutputMapper::GetInstance().SetMatchPolicy([this](const std::string& guid) -> std::pair<bool, int> {
        const MappingProfile* active = CurrentProfile();
        if (!active) return {false, 0};
        const SavedDevice* saved = FindSavedDevice(*active, guid);
        return {active->AllowsLooseMatch(), saved ? saved->slot : 0};
    });

    // --- Atomic profile swap ------------------------------------------------
    // All subsystems are updated together so no frame can observe a mixed state
    // (e.g. haptic targets from profile A with axis mappings from profile B).
    //
    // 1. Hand the new haptic targets to OutputMapper immediately - it may be
    //    playing effects from the old profile and must stop them before the
    //    pointer changes.
    OutputMapper::GetInstance().SetActiveHapticTargets(
        index != -1 ? &m_Profiles[index].hapticTargets : nullptr);

    // 2. Restore per-profile UI state.
    if (index != -1) m_SelectedProtocolView = m_Profiles[index].selectedProtocolView;

    // Remap hardware IDs immediately on activation so the first Update() tick is valid.
    HandleDeviceConnectionChange();

    // 3. Push the new protocol IDs and server settings to both servers.
    UpdateActiveProtocols();
}

std::vector<DeviceCandidate> MappingProfileStore::CollectDeviceCandidates() const {
    std::vector<DeviceCandidate> out;
    int order = 0;
    for (const auto& d : m_DeviceManager.GetDevices())
        out.push_back({d.instance_id, DeviceManager::GetDeviceGUIDString(d), order++, d.name});

    // Wiimotes are never present in DeviceManager::GetDevices() (see the
    // comment on DeviceManager::ScanWiimotes()/m_Wiimotes) - they're only
    // reachable as SDL joysticks through WiimoteVirtualBridge's virtual
    // joysticks. Fold those in too, or every saved Wiimote binding/haptic
    // target/mapping GUID would fail to remap to a live instance_id and
    // silently appear unbound after every profile activation, device
    // (re)connect, or app relaunch.
    for (SDL_JoystickID id : InputBridge::Wiimote::WiimoteVirtualBridge::GetInstance().GetAllJoystickIds()) {
        DeviceState fake;
        fake.instance_id = id;
        out.push_back({id, DeviceManager::GetDeviceGUIDString(fake), order++, "Wii Remote"});
    }

    // Same for 3Dconnexion bridge joysticks (never in GetDevices()).
    for (SDL_JoystickID id : InputBridge::SpaceMouse::SpaceMouseVirtualBridge::GetInstance().GetAllJoystickIds()) {
        DeviceState fake;
        fake.instance_id = id;
        out.push_back({id, DeviceManager::GetDeviceGUIDString(fake), order++, "3Dconnexion device"});
    }
    return out;
}

DeviceMatch MappingProfileStore::ResolveDevice(const MappingProfile& profile, const std::string& guid) const {
    const SavedDevice* saved = FindSavedDevice(profile, guid);
    return MatchDevice(guid, saved ? saved->slot : 0, profile.AllowsLooseMatch(), CollectDeviceCandidates());
}

void MappingProfileStore::HandleDeviceConnectionChange() {
    const auto candidates = CollectDeviceCandidates();

    for (auto& p : m_Profiles) {
        // One match per distinct GUID, so every binding of a device agrees.
        std::map<std::string, SDL_JoystickID> resolved;
        auto remap = [&](const std::string& guid) -> SDL_JoystickID {
            auto it = resolved.find(guid);
            if (it == resolved.end()) {
                const SavedDevice* saved = FindSavedDevice(p, guid);
                it = resolved.emplace(guid, MatchDevice(guid, saved ? saved->slot : 0, p.AllowsLooseMatch(), candidates).id).first;
            }
            return it->second;
        };

        for (auto& [k, src] : p.outputToInput) src.instance_id = remap(src.deviceGuid);
        for (auto& t : p.hapticTargets)
            if (!t.device_guid.empty()) t.instance_id = remap(t.device_guid);
        for (auto& bm : p.buttonMappings)
            if (!bm.device_guid.empty()) bm.instance_id = remap(bm.device_guid);
        for (auto& dm : p.digitalMappings)
            if (!dm.device_guid.empty()) dm.instance_id = remap(dm.device_guid);
        for (auto& am : p.analogToDigitalMappings)
            if (!am.source.deviceGuid.empty()) am.source.instance_id = remap(am.source.deviceGuid);
        for (auto& mix : p.channelMixes)
            for (auto& ms : mix.sources)
                if (!ms.source.deviceGuid.empty()) ms.source.instance_id = remap(ms.source.deviceGuid);
    }
}

std::vector<MappingProfileStore::DeviceReportRow> MappingProfileStore::DeviceReport(const MappingProfile& profile) const {
    const auto candidates = CollectDeviceCandidates();
    std::map<std::string, int> uses;
    ForEachDeviceGuid(profile, [&](const std::string& g) { ++uses[g]; });

    std::vector<DeviceReportRow> rows;
    for (const auto& [guid, count] : uses) {
        DeviceReportRow row;
        row.guid = guid;
        const SavedDevice* saved = FindSavedDevice(profile, guid);
        row.slot = saved ? saved->slot : 0;
        row.label = saved && !saved->label.empty() ? saved->label : DeviceLabel(ParseDeviceGuid(guid));
        row.match = MatchDevice(guid, row.slot, profile.AllowsLooseMatch(), candidates);
        row.bindings = count;
        rows.push_back(std::move(row));
    }
    return rows;
}

int MappingProfileStore::RepointDevice(MappingProfile& profile, const std::string& from, const std::string& to) {
    const int changed = InputMapping::RepointDevice(profile, from, to);
    if (changed) {
        HandleDeviceConnectionChange();
        SaveProfile(profile);
    }
    return changed;
}

void MappingProfileStore::SetDeviceSlot(MappingProfile& profile, const std::string& guid, int slot) {
    RefreshDeviceTable(profile);
    if (SavedDevice* d = FindSavedDevice(profile, guid)) d->slot = std::max(slot, 0);
    HandleDeviceConnectionChange();
    SaveProfile(profile);
}

void MappingProfileStore::SetAutoMap(MappingProfile& profile, bool autoMap) {
    profile.autoMap = autoMap;
    HandleDeviceConnectionChange();
    SaveProfile(profile);
}

void MappingProfileStore::SetPortable(MappingProfile& profile, bool portable) {
    profile.portable = portable;
    HandleDeviceConnectionChange();
    SaveProfile(profile);
}

bool MappingProfileStore::ProfileExists(const std::string& name) const {
    return std::any_of(m_Profiles.begin(), m_Profiles.end(), [&](const MappingProfile& p) { return p.name == name; });
}

bool MappingProfileStore::ExportProfile(const MappingProfile& profile, const std::filesystem::path& path,
                                        bool makePortable, std::string* error) const {
    try {
        MappingProfile copy = profile;
        if (makePortable) MakePortable(copy);
        json data = SerializeProfile(copy);
        // The protocol definitions the profile points at are separate files on this PC; without them
        // the copy would name protocols that do not exist where it is imported.
        json definitions = json::array();
        for (const std::string& id : ReferencedProtocolIds(copy)) {
            const std::string text = ProtocolRegistry::GetInstance().DefinitionBundleText(id, makePortable);
            if (!text.empty()) definitions.push_back(json::parse(text));
        }
        if (!definitions.empty()) data[kBundledDefinitionsKey] = std::move(definitions);

        std::ofstream out(path);
        if (!out) throw std::runtime_error("cannot write " + path.string());
        out << data.dump(4);
        return true;
    } catch (const std::exception& ex) {
        if (error) *error = ex.what();
        LOG_ERROR(kTag, "Failed to export profile: %s", ex.what());
        return false;
    }
}

std::string MappingProfileStore::ReadProfileName(const std::filesystem::path& path, std::string* error) {
    try {
        std::ifstream in(path);
        if (!in) throw std::runtime_error("cannot read " + path.string());
        return ParseProfile(json::parse(in)).name;
    } catch (const std::exception& ex) {
        if (error) *error = ex.what();
        return "";
    }
}

int MappingProfileStore::ImportProfile(const std::filesystem::path& path, ImportConflict onClash, std::string* error) {
    try {
        std::ifstream in(path);
        if (!in) throw std::runtime_error("cannot read " + path.string());
        const json data = json::parse(in);
        MappingProfile p = ParseProfile(data);
        InstallBundledDefinitions(data, p);

        // File names come from profile names, so keep them safe on every system.
        for (char& c : p.name)
            if (std::string("<>:\"/\\|?*").find(c) != std::string::npos) c = '_';

        if (ProfileExists(p.name)) {
            if (onClash == ImportConflict::KeepBoth) {
                const std::string base = p.name;
                for (int n = 2; ProfileExists(p.name); ++n) p.name = base + " (" + std::to_string(n) + ")";
            } else {
                for (int i = 0; i < (int)m_Profiles.size(); ++i)
                    if (m_Profiles[i].name == p.name) {
                        if (m_SelectedProfileIndex == i) ActivateProfile(-1);
                        m_Profiles.erase(m_Profiles.begin() + i);
                        break;
                    }
            }
        }

        ++m_Revision;
        // Null the pointer BEFORE push_back (see CreateProfile).
        OutputMapper::GetInstance().SetActiveHapticTargets(nullptr);
        m_Profiles.push_back(std::move(p));
        const int index = (int)m_Profiles.size() - 1;
        SaveProfile(m_Profiles[index]);
        ActivateProfile(index);
        return index;
    } catch (const std::exception& ex) {
        if (error) *error = ex.what();
        LOG_ERROR(kTag, "Failed to import profile: %s", ex.what());
        return -1;
    }
}

void MappingProfileStore::UpdateActiveProtocols() {
    if (m_SelectedProfileIndex < 0 || m_SelectedProfileIndex >= (int)m_Profiles.size()) {
        ProtocolManager::GetInstance().SetActiveInputProtocolId("");
        return;
    }

    const auto& p = m_Profiles[m_SelectedProfileIndex];
    ProtocolManager::GetInstance().SetActiveInputProtocolId(p.oscInputProtocolId);

    // -- OSC server ------------------------------------------------------------
    auto& osc = OSCServer::GetInstance();

    // Snapshot what the server is actually running on *before* touching the
    // protocol definitions below. SetOutputDefinition()/SetInputDefinition()
    // apply that definition's own host/port as a side effect (when it
    // specifies one), overwriting the very fields GetSendHost()/GetSendPort()/
    // GetReceivePort() read, so computing portChanged from those getters
    // afterwards would compare the new profile's definition-port against the
    // new profile's saved port (almost always equal, since the latter is
    // usually derived from the former) instead of against what the server
    // was actually still bound to. That silently skipped the restart
    // whenever the old and new profile used different ports/host.
    const std::string prevSendHost = osc.GetSendHost();
    const int prevSendPort = osc.GetSendPort();
    const int prevRecvPort = osc.GetReceivePort();

    osc.SetOutputDefinition(p.oscOutputProtocolId);
    osc.SetInputDefinition(p.oscInputProtocolId);

    // Apply enable flags and port settings.  If the server is already running
    // and the new profile specifies different ports/host, restart it
    // automatically so the caller never observes a running server on the wrong
    // port after a profile switch.
    osc.SetOutputEnabled(p.oscOutputEnabled);
    osc.SetInputEnabled(p.oscInputEnabled);
    const bool portChanged = (prevSendPort != p.oscSendPort  ||
                              prevRecvPort != p.oscRecvPort  ||
                              prevSendHost != p.oscSendHost);
    if (osc.IsRunning() && portChanged) {
        osc.Stop();
        // Block until the detached liblo cleanup thread releases the old port
        // before we try to bind the new one.
        osc.WaitStopped();
        osc.SetPortsFromProfile(p.oscSendHost, p.oscSendPort, p.oscRecvPort);
        osc.Start(p.oscSendHost, p.oscSendPort, p.oscRecvPort);
    } else {
        osc.SetPortsFromProfile(p.oscSendHost, p.oscSendPort, p.oscRecvPort);
    }

#ifdef ENABLE_WEBSOCKETS
    // -- WebSocket server ------------------------------------------------------
    auto& ws = WebSocketServer::GetInstance();
    ws.SetOutputDefinition(p.wsOutputProtocolId);
    ws.SetInputDefinition(p.wsInputProtocolId);
    ws.SetOutputEnabled(p.wsOutputEnabled);
    ws.SetInputEnabled(p.wsInputEnabled);
    ws.SetPortFromProfile(p.wsPort);
#endif
}

void MappingProfileStore::SnapshotServerSettings(MappingProfile& profile) const {
    auto& osc = OSCServer::GetInstance();
    profile.oscOutputProtocolId = osc.GetOutputDefinitionId();
    profile.oscInputProtocolId  = osc.GetInputDefinitionId();
    profile.oscSendHost         = osc.GetSendHost();
    profile.oscSendPort         = osc.GetSendPort();
    profile.oscRecvPort         = osc.GetReceivePort();
    profile.oscOutputEnabled    = osc.IsOutputEnabled();
    profile.oscInputEnabled     = osc.IsInputEnabled();

#ifdef ENABLE_WEBSOCKETS
    const auto& ws = WebSocketServer::GetInstance();
    profile.wsOutputProtocolId = ws.GetOutputDefinitionId();
    profile.wsInputProtocolId  = ws.GetInputDefinitionId();
    profile.wsPort             = ws.GetPort();
    profile.wsOutputEnabled    = ws.IsOutputEnabled();
    profile.wsInputEnabled     = ws.IsInputEnabled();
#endif
}

MappingProfile* MappingProfileStore::CurrentProfile() {
    if (m_SelectedProfileIndex < 0 || m_SelectedProfileIndex >= (int)m_Profiles.size()) return nullptr;
    return &m_Profiles[m_SelectedProfileIndex];
}

const MappingProfile* MappingProfileStore::CurrentProfile() const {
    if (m_SelectedProfileIndex < 0 || m_SelectedProfileIndex >= (int)m_Profiles.size()) return nullptr;
    return &m_Profiles[m_SelectedProfileIndex];
}

std::vector<::HapticTarget>* MappingProfileStore::GetCurrentHapticTargets() {
    auto* p = CurrentProfile();
    return p ? &p->hapticTargets : nullptr;
}

const ProtocolDefinition* MappingProfileStore::GetActiveOutputDefinition() const {
    std::string oscId;
    std::string wsId;
    if (const auto* profile = CurrentProfile()) {
        oscId = profile->oscOutputProtocolId;
        wsId = profile->wsOutputProtocolId;
    }

    if (m_SelectedProtocolView == 0) { // OSC
        if (!oscId.empty()) return ProtocolRegistry::GetInstance().FindById(oscId);
        return ResolveOscFallbackDefinition(OSCServer::GetInstance().GetProtocol());
    }
    // WebSocket
    if (!wsId.empty()) return ProtocolRegistry::GetInstance().FindById(wsId);
    return nullptr;
}

bool MappingProfileStore::IsOutputAddressBound(std::string_view address) const {
    const auto* profile = CurrentProfile();
    if (!profile) return false;

    const auto findFieldId = [address](const ProtocolDefinition* definition, bool oscPath) {
        if (!definition) return std::string{};
        const auto field = std::ranges::find_if(definition->fields,
            [address, oscPath](const auto& candidate) {
                return (oscPath ? candidate.oscPath : candidate.wsKey) == address;
            });
        return field == definition->fields.end() ? std::string{} : field->fieldId;
    };
    const auto& registry = ProtocolRegistry::GetInstance();
    const auto lookup = [&registry, &findFieldId](const std::string& id, bool oscPath) {
        return id.empty() ? std::string{} : findFieldId(registry.FindById(id), oscPath);
    };

    std::string fieldId = lookup(profile->oscOutputProtocolId, true);
    if (fieldId.empty()) fieldId = lookup(profile->wsOutputProtocolId, false);
    if (fieldId.empty()) {
        static constexpr std::array<std::pair<std::string_view, std::string_view>, 14> legacyFields{{
            {"/wheel/steer", "Steering"}, {"wheel", "Steering"},
            {"/wheel/throttle", "Throttle"}, {"throttle", "Throttle"},
            {"/wheel/brake", "Brake"}, {"brake", "Brake"},
            {"/wheel/clutch", "Clutch"}, {"clutch", "Clutch"},
            {"/wheel/handbrake", "Handbrake"}, {"handbrake", "Handbrake"},
            {"/wheel/pitch", "Pitch"}, {"pitch", "Pitch"},
            {"/wheel/roll", "Roll"}, {"roll", "Roll"}
        }};
        const auto legacy = std::ranges::find_if(legacyFields,
            [address](const auto& entry) { return entry.first == address; });
        if (legacy != std::end(legacyFields)) fieldId = legacy->second;
    }
    if (fieldId.empty()) return false;

    const auto isSourceBound = [](const InputSource& source) {
        return source.axisIndex != -1 || source.sensorChannel != InputSource::SensorChannel::None;
    };
    const auto hasDigitalInput = [](const auto& mapping) {
        return mapping.button_index != -1 || mapping.hat_index != -1 ||
               mapping.sensor_channel != InputSource::SensorChannel::None;
    };
    const auto hasTargetMapping = [&fieldId, &hasDigitalInput](const auto& mappings, const auto& targetId) {
        return std::ranges::any_of(mappings, [&](const auto& mapping) {
            return targetId(mapping) == fieldId && hasDigitalInput(mapping);
        });
    };

    const auto output = profile->outputToInput.find(fieldId);
    return (output != profile->outputToInput.end() && isSourceBound(output->second)) ||
        hasTargetMapping(profile->buttonMappings, [](const auto& mapping) -> const auto& { return mapping.target_output_name; }) ||
        hasTargetMapping(profile->digitalMappings, [](const auto& mapping) -> const auto& { return mapping.target_field_id; }) ||
        std::ranges::any_of(profile->analogToDigitalMappings,
            [&](const auto& mapping) { return mapping.target_field_id == fieldId && isSourceBound(mapping.source); }) ||
        std::ranges::any_of(profile->channelMixes, [&](const auto& mix) {
            return mix.target_field_id == fieldId && std::ranges::any_of(mix.sources,
                [&](const auto& source) { return isSourceBound(source.source); });
        }) ||
        std::ranges::any_of(profile->constantMappings,
            [&](const auto& constant) { return constant.target_field_id == fieldId; });
}

} // namespace InputMapping
