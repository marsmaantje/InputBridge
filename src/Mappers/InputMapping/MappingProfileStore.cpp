#include "MappingProfileStore.h"
#include "ConstantOutputs.h"
#include "ProfileDevices.h"
#include "InputSourceJson.h"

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
#include <nlohmann/json.hpp>

static constexpr const char* kTag = "InputMapper";

// Profile file version. Version 2 added "constant_mappings"; a file without
// the key is a version 1 profile and loads unchanged. The version is written
// on the first save, after the original file has been copied aside.
static constexpr int kProfileVersion = 3; // 3: device_match and portable

using json = nlohmann::json;

namespace InputMapping {

// NOTE: these macros MUST live inside namespace InputMapping. nlohmann's
// json::value<T>()/get<T>() find the macro-generated to_json/from_json
// overloads via ADL, which only searches namespaces associated with T.
// Declaring them at global scope (as before) made them invisible to ADL
// for InputMapping::ButtonToDigitalMapping::Mode /
// InputMapping::AnalogToDigitalMapping::Mode, silently falling back to
// nlohmann's default "treat enum as its underlying int" handling - which
// throws type_error.302 the moment it hits a "mode": "momentary" string.
NLOHMANN_JSON_SERIALIZE_ENUM(ButtonToDigitalMapping::Mode, {
    {ButtonToDigitalMapping::Mode::Momentary, "momentary"},
    {ButtonToDigitalMapping::Mode::Toggle,    "toggle"},
    {ButtonToDigitalMapping::Mode::SetOn,     "set_on"},
    {ButtonToDigitalMapping::Mode::SetOff,    "set_off"},
})

NLOHMANN_JSON_SERIALIZE_ENUM(AnalogToDigitalMapping::Mode, {
    {AnalogToDigitalMapping::Mode::Momentary, "momentary"},
    {AnalogToDigitalMapping::Mode::Toggle,    "toggle"},
    {AnalogToDigitalMapping::Mode::SetOn,     "set_on"},
    {AnalogToDigitalMapping::Mode::SetOff,    "set_off"},
})

namespace {

// -- JSON ⇄ InputSource ------------------------------------------------------
// All three places an InputSource is embedded in the profile JSON (the
// top-level "mappings" map, an analog→digital mapping's "source", and a
// channel-mix source) use the exact same key names, so one pair of
// converters covers everything.

// -- JSON ⇄ MappingProfile, one collection at a time ------------------------

void ParseOutputMappings(const json& data, MappingProfile& p) {
    if (!data.contains("mappings")) return;
    for (auto& [key, val] : data["mappings"].items())
        p.outputToInput[key] = ParseInputSource(val);
}

void ParseHapticTargets(const json& data, MappingProfile& p) {
    if (!data.contains("haptic_targets")) return;
    for (const auto& item : data["haptic_targets"]) {
        HapticTarget t;
        t.virtual_id = item.value("virtual_id", 0);
        t.name = item.value("name", "Target");
        t.device_guid = item.value("device_guid", "");
        t.enable_rumble = item.value("enable_rumble", true);
        t.enable_constant = item.value("enable_constant", true);
        t.enable_periodic = item.value("enable_periodic", true);
        t.enable_condition = item.value("enable_condition", true);
        t.enable_dualsense_trigger = item.value("enable_dualsense_trigger", true);
        t.enable_xbox_trigger = item.value("enable_xbox_trigger", true);
        p.hapticTargets.push_back(t);
    }
}

void ParseButtonMappings(const json& data, MappingProfile& p) {
    if (!data.contains("button_mappings")) return;
    for (const auto& item : data["button_mappings"]) {
        ButtonToAnalogMapping bm;
        bm.device_guid = item.value("device_guid", "");
        bm.button_index = item.value("button_index", -1);
        bm.hat_index = item.value("hat_index", -1);
        bm.hat_mask = item.value("hat_mask", 0);
        bm.target_output_name = item.value("target_output_name", "");
        bm.sensor_channel = static_cast<InputSource::SensorChannel>(
            item.value("sensor_channel", static_cast<int>(InputSource::SensorChannel::None)));
        bm.on_value = item.value("on_value", 1.f);
        bm.off_value = item.value("off_value", 0.f);
        p.buttonMappings.push_back(bm);
    }
}

void ParseDigitalMappings(const json& data, MappingProfile& p) {
    if (!data.contains("digital_mappings")) return;
    for (const auto& item : data["digital_mappings"]) {
        ButtonToDigitalMapping dm;
        dm.device_guid = item.value("device_guid", "");
        dm.button_index = item.value("button_index", -1);
        dm.hat_index = item.value("hat_index", -1);
        dm.hat_mask = item.value("hat_mask", 0);
        dm.sensor_channel = static_cast<InputSource::SensorChannel>(
            item.value("sensor_channel", static_cast<int>(InputSource::SensorChannel::None)));
        dm.target_field_id = item.value("target_field_id", "");
        if (item.contains("mode")) {
            dm.mode = item.value("mode", ButtonToDigitalMapping::Mode::Momentary);
        } else if (item.value("is_toggle", false)) {
            dm.mode = ButtonToDigitalMapping::Mode::Toggle;
        }
        p.digitalMappings.push_back(dm);
    }
}

void ParseAnalogToDigitalMappings(const json& data, MappingProfile& p) {
    if (!data.contains("analog_to_digital_mappings")) return;
    for (const auto& item : data["analog_to_digital_mappings"]) {
        AnalogToDigitalMapping am;
        am.source = ParseInputSource(item);
        am.target_field_id = item.value("target_field_id", "");
        am.threshold = item.value("threshold", 0.5f);
        am.invert_threshold = item.value("invert_threshold", false);
        am.mode = item.value("mode", AnalogToDigitalMapping::Mode::Momentary);
        p.analogToDigitalMappings.push_back(am);
    }
}

void ParseChannelMixes(const json& data, MappingProfile& p) {
    if (!data.contains("channel_mixes")) return;
    for (const auto& item : data["channel_mixes"]) {
        ChannelMix mix;
        mix.target_field_id = item.value("target_field_id", "");
        mix.clamp_output = item.value("clamp_output", true);
        if (item.contains("sources")) {
            for (const auto& s : item["sources"]) {
                ChannelMix::MixSource ms;
                ms.source = ParseInputSource(s);
                ms.weight = s.value("weight", 1.0f);
                mix.sources.push_back(ms);
            }
        }
        p.channelMixes.push_back(mix);
    }
}

void ParseConstantMappings(const json& data, MappingProfile& p) {
    if (!data.contains("constant_mappings") || !data["constant_mappings"].is_array()) return;
    for (const auto& item : data["constant_mappings"]) p.constantMappings.push_back(ParseConstantMapping(item));
}

void ParseServerSettings(const json& data, MappingProfile& p) {
    if (data.contains("digital_toggle_states")) {
        for (const auto& [key, val] : data["digital_toggle_states"].items())
            if (val.is_boolean()) p.digitalToggleStates[key] = val.get<bool>();
    }

    p.oscOutputProtocolId = data.value("osc_output_protocol_id", "");
    p.oscInputProtocolId = data.value("osc_input_protocol_id", "");
    p.wsOutputProtocolId = data.value("ws_output_protocol_id", "");
    p.wsInputProtocolId = data.value("ws_input_protocol_id", "");
    p.selectedProtocolView = data.value("selected_protocol_view", 0);

    p.oscSendHost = data.value("osc_send_host", "127.0.0.1");
    p.oscSendPort = data.value("osc_send_port", 9066);
    p.oscRecvPort = data.value("osc_recv_port", 9068);
    p.oscOutputEnabled = data.value("osc_output_enabled", true);
    p.oscInputEnabled = data.value("osc_input_enabled", true);

    p.wsPort = data.value("ws_port", 4269);
    p.wsOutputEnabled = data.value("ws_output_enabled", true);
    p.wsInputEnabled = data.value("ws_input_enabled", true);
}

// Parses one profile JSON document. Throws on malformed/missing "name",
// matching the original LoadProfiles' "skip this file" behaviour via the
// caller's try/catch.
MappingProfile ParseProfile(const json& data) {
    if (!data.contains("name") || !data["name"].is_string() || data["name"].get<std::string>().empty())
        throw std::runtime_error("profile JSON missing a non-empty \"name\"");

    MappingProfile p;
    p.name = data["name"];
    ParseOutputMappings(data, p);
    ParseHapticTargets(data, p);
    ParseButtonMappings(data, p);
    ParseDigitalMappings(data, p);
    ParseAnalogToDigitalMappings(data, p);
    ParseChannelMixes(data, p);
    ParseConstantMappings(data, p);
    ParseDevices(data, p);
    ParseServerSettings(data, p);
    return p;
}

void SerializeOutputMappings(const MappingProfile& profile, json& data) {
    data["mappings"] = json::object();
    for (const auto& [k, v] : profile.outputToInput) {
        bool hasSensor = (v.sensorChannel != InputSource::SensorChannel::None);
        if (v.axisIndex != -1 || hasSensor) data["mappings"][k] = SerializeInputSource(v);
    }
}

void SerializeHapticTargets(const MappingProfile& profile, json& data) {
    data["haptic_targets"] = json::array();
    for (const auto& t : profile.hapticTargets) {
        data["haptic_targets"].push_back({
            {"virtual_id", t.virtual_id}, {"name", t.name}, {"device_guid", t.device_guid},
            {"enable_rumble", t.enable_rumble}, {"enable_constant", t.enable_constant},
            {"enable_periodic", t.enable_periodic}, {"enable_condition", t.enable_condition},
            {"enable_dualsense_trigger", t.enable_dualsense_trigger},
            {"enable_xbox_trigger", t.enable_xbox_trigger},
        });
    }
}

void SerializeButtonMappings(const MappingProfile& profile, json& data) {
    data["button_mappings"] = json::array();
    for (const auto& bm : profile.buttonMappings) {
        json j = {
            {"device_guid", bm.device_guid}, {"target_output_name", bm.target_output_name},
            {"on_value", bm.on_value}, {"off_value", bm.off_value},
        };
        if (bm.hat_index != -1) { j["hat_index"] = bm.hat_index; j["hat_mask"] = bm.hat_mask; }
        else if (bm.button_index != -1) { j["button_index"] = bm.button_index; }
        if (bm.sensor_channel != InputSource::SensorChannel::None)
            j["sensor_channel"] = static_cast<int>(bm.sensor_channel);
        data["button_mappings"].push_back(j);
    }
}

void SerializeDigitalMappings(const MappingProfile& profile, json& data) {
    data["digital_mappings"] = json::array();
    for (const auto& dm : profile.digitalMappings) {
        json j = {
            {"device_guid", dm.device_guid}, {"target_field_id", dm.target_field_id}, {"mode", dm.mode},
        };
        if (dm.hat_index != -1) { j["hat_index"] = dm.hat_index; j["hat_mask"] = dm.hat_mask; }
        else if (dm.button_index != -1) { j["button_index"] = dm.button_index; }
        if (dm.sensor_channel != InputSource::SensorChannel::None)
            j["sensor_channel"] = static_cast<int>(dm.sensor_channel);
        data["digital_mappings"].push_back(j);
    }
}

void SerializeAnalogToDigitalMappings(const MappingProfile& profile, json& data) {
    data["analog_to_digital_mappings"] = json::array();
    for (const auto& am : profile.analogToDigitalMappings) {
        json j = SerializeInputSource(am.source);
        j["target_field_id"] = am.target_field_id;
        j["threshold"] = am.threshold;
        j["invert_threshold"] = am.invert_threshold;
        j["mode"] = am.mode;
        data["analog_to_digital_mappings"].push_back(j);
    }
}

void SerializeChannelMixes(const MappingProfile& profile, json& data, bool keepEmpty = false) {
    data["channel_mixes"] = json::array();
    for (const auto& mix : profile.channelMixes) {
        if (!keepEmpty && (mix.target_field_id.empty() || mix.sources.empty())) continue;
        json srcs = json::array();
        for (const auto& ms : mix.sources) {
            json j = SerializeInputSource(ms.source);
            j["weight"] = ms.weight;
            srcs.push_back(j);
        }
        data["channel_mixes"].push_back({
            {"target_field_id", mix.target_field_id},
            {"clamp_output", mix.clamp_output},
            {"sources", srcs},
        });
    }
}

void SerializeConstantMappings(const MappingProfile& profile, json& data) {
    data["constant_mappings"] = json::array();
    for (const auto& c : profile.constantMappings) {
        if (c.target_field_id.empty()) continue;
        data["constant_mappings"].push_back(SerializeConstantMapping(c));
    }
}

void SerializeServerSettings(const MappingProfile& profile, json& data) {
    data["digital_toggle_states"] = profile.digitalToggleStates;

    data["osc_output_protocol_id"] = profile.oscOutputProtocolId;
    data["osc_input_protocol_id"] = profile.oscInputProtocolId;
    data["ws_output_protocol_id"] = profile.wsOutputProtocolId;
    data["ws_input_protocol_id"] = profile.wsInputProtocolId;
    data["selected_protocol_view"] = profile.selectedProtocolView;

    data["osc_send_host"] = profile.oscSendHost;
    data["osc_send_port"] = profile.oscSendPort;
    data["osc_recv_port"] = profile.oscRecvPort;
    data["osc_output_enabled"] = profile.oscOutputEnabled;
    data["osc_input_enabled"] = profile.oscInputEnabled;

    data["ws_port"] = profile.wsPort;
    data["ws_output_enabled"] = profile.wsOutputEnabled;
    data["ws_input_enabled"] = profile.wsInputEnabled;
}

json SerializeProfile(const MappingProfile& profile) {
    json data;
    data["name"] = profile.name;
    data["profile_version"] = kProfileVersion;
    SerializeOutputMappings(profile, data);
    SerializeHapticTargets(profile, data);
    SerializeButtonMappings(profile, data);
    SerializeDigitalMappings(profile, data);
    SerializeAnalogToDigitalMappings(profile, data);
    SerializeChannelMixes(profile, data);
    SerializeConstantMappings(profile, data);
    SerializeDevices(profile, data);
    SerializeServerSettings(profile, data);
    return data;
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
    json data;
    data["name"] = profile.name;
    SerializeOutputMappings(profile, data);
    SerializeHapticTargets(profile, data);
    SerializeButtonMappings(profile, data);
    SerializeDigitalMappings(profile, data);
    SerializeAnalogToDigitalMappings(profile, data);
    SerializeChannelMixes(profile, data, /*keepEmpty=*/true);
    SerializeConstantMappings(profile, data);
    SerializeDevices(profile, data); // portable flag and device slots are edits too
    data["osc_output_protocol_id"] = profile.oscOutputProtocolId;
    data["osc_input_protocol_id"] = profile.oscInputProtocolId;
    data["ws_output_protocol_id"] = profile.wsOutputProtocolId;
    data["ws_input_protocol_id"] = profile.wsInputProtocolId;
    return data.dump();
}

void MappingProfileStore::RestoreEditState(const std::string& state) {
    MappingProfile* profile = CurrentProfile();
    if (!profile) return;
    try {
        MappingProfile restored = ParseProfile(json::parse(state));
        // Close open haptic devices before the targets are replaced.
        OutputMapper::GetInstance().SetActiveHapticTargets(nullptr);
        profile->outputToInput            = std::move(restored.outputToInput);
        profile->hapticTargets            = std::move(restored.hapticTargets);
        profile->buttonMappings           = std::move(restored.buttonMappings);
        profile->digitalMappings          = std::move(restored.digitalMappings);
        profile->analogToDigitalMappings  = std::move(restored.analogToDigitalMappings);
        profile->channelMixes             = std::move(restored.channelMixes);
        profile->constantMappings         = std::move(restored.constantMappings);
        profile->portable                 = restored.portable;
        profile->autoMap                  = restored.autoMap;
        profile->devices                  = std::move(restored.devices);
        if (profile->oscOutputProtocolId != restored.oscOutputProtocolId ||
            profile->oscInputProtocolId != restored.oscInputProtocolId ||
            profile->wsOutputProtocolId != restored.wsOutputProtocolId ||
            profile->wsInputProtocolId != restored.wsInputProtocolId) {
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
        std::ofstream out(path);
        if (!out) throw std::runtime_error("cannot write " + path.string());
        out << SerializeProfile(copy).dump(4);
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
        MappingProfile p = ParseProfile(json::parse(in));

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
