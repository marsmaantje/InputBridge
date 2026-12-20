#pragma once

// -----------------------------------------------------------------------------
// All of InputMapper's ImGui rendering.
// -----------------------------------------------------------------------------

#include "InputBindingListener.h"
#include "Core/SnapshotHistory.h"
#include "DeviceMatcher.h"
#include "MappingTypes.h"
#include <SDL3/SDL.h>
#include <string>
#include <vector>

class DeviceManager;
struct ProtocolDefinition;
enum class ProtocolTransport;
enum class ProtocolDirection;

namespace InputMapping {

class MappingProfileStore;
class OutputRuntimeUpdater;

class InputMapperUI {
  public:
    InputMapperUI(const DeviceManager& deviceManager, MappingProfileStore& store, InputBindingListener& listener,
                  OutputRuntimeUpdater& updater);

    void DrawContent();
    void DrawProfileSelector();        // Active Profile combo and per-frame updates (no Begin/End)
    void DrawProfileManagement();      // Profiles page content (no Begin/End)
    void DrawMappingContent();         // Mapping content only (no Begin/End)
    void DrawOutputProtocolSelector(); // Output protocol combo for the active profile
    void DrawInputProtocolSelector();  // Input protocol combo for the active profile
    void DrawDeviceReport(MappingProfile& profile);   // devices the profile uses, how each matched
    void DrawProfileFiles();           // Export and Import
    void DrawRepointPreview(const MappingProfile& profile, const DeviceCandidate& target); // what Re-point would do
    void DrawUndoControls();           // Undo/Redo buttons and shortcuts for the profile

  private:
    SnapshotHistory m_History;

    // Device report, Re-point and profile files (stage 9)
    std::string m_RepointFrom;          // the saved device being re-pointed
    int         m_RepointChoice = 0;    // index into the connected devices
    bool        m_OpenRepoint = false;
    bool        m_ExportPortable = true;
    std::string m_ImportPath;           // waiting for the user to resolve a name clash
    std::string m_ImportName;
    bool        m_OpenImportClash = false;
    std::string m_FileMessage;          // last export or import result
    bool        m_FileMessageIsError = false;
    const DeviceManager& m_DeviceManager;
    MappingProfileStore& m_Store;
    InputBindingListener& m_Listener;
    OutputRuntimeUpdater& m_Updater;

    char m_NewProfileName[128] = "";
    char m_RenameProfileName[128] = "";

    // -- Shared sub-widgets (previously duplicated lambdas) -----------------

    // The "pick a protocol definition" combo. Was a copy-pasted lambda in
    // DrawOutputProtocolSelector, DrawInputProtocolSelector, and
    // DrawMappingContent. Returns true if the selection changed; calls
    // UpdateActiveProtocols() itself on a non-"None" selection, matching all
    // three original copies. `width` matches DrawOutputProtocolSelector's
    // original copy, which fixed the combo to 200px - the other two copies
    // left it unset (auto-width), so default `width` to 0 (= don't set it).
    bool DrawProtocolDefinitionCombo(const char* label, std::string& currentId, ProtocolTransport transport,
                                      ProtocolDirection dir, float width = 0.f);

    // The OSC/WebSocket tab switcher + "(Active)"/"[Running]" indicators. Was
    // duplicated between DrawMappingContent (querying output definition ids)
    // and DrawInputProtocolSelector (querying input definition ids).
    void DrawProtocolViewSelector(const char* comboId, bool oscActive, bool wsActive, bool oscRunning,
                                   bool wsRunning, const char* tooltip, bool& changed);

    void DrawAnalogLiveBar(const InputSource& src);
    void DrawAxisCombo(const std::string& id, InputSource& src, const char* comboId, float colW, bool& changed,
                        bool showBind = true);
    void DrawButtonInputCombo(const char* comboId, SDL_JoystickID instance_id, int& button_index, int* hat_index,
                               int* hat_mask, InputSource::SensorChannel* sensor_channel, bool& changed);

    // -- DrawMappingContent's sections ---------------------------------------
    void DrawAnalogOutputSection(MappingProfile& profile, const ProtocolDefinition* outDef, bool& changed);
    void DrawConstantOutputSection(MappingProfile& profile, const ProtocolDefinition* outDef, bool& changed);
    void DrawDigitalOutputSection(MappingProfile& profile, const ProtocolDefinition* outDef, bool& changed);
    void DrawButtonToAnalogSection(MappingProfile& profile, const ProtocolDefinition* outDef, bool& changed);
    void DrawChannelMixSection(MappingProfile& profile, const ProtocolDefinition* outDef, bool& changed);
    void DrawAnalogToDigitalSection(MappingProfile& profile, const ProtocolDefinition* outDef, bool& changed);
};

} // namespace InputMapping
