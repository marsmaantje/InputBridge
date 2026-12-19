#include "InputMapperUI.h"

#include "ConstantOutputs.h"
#include "ProfileChangeLabel.h"
#include "ProfileDevices.h"
#include <SDL3/SDL_dialog.h>
#include <mutex>
#include "InputSignalProcessing.h"
#include "MappingProfileStore.h"
#include "OutputRange.h"
#include "OutputRuntimeUpdater.h"
#include "ProtocolFieldUtils.h"

#include "Devices/DeviceManager.h"
#include "Devices/SpaceMouse/SpaceMouseVirtualBridge.h"
#include "Network/OSCServer.h"
#include "Network/WebSocketServer.h"
#include "Protocols/ProtocolDefinition.h"
#include "Protocols/ProtocolRegistry.h"
#include "UI/EditableSlider.h"
#include "UI/InputDisplayStyle.h"
#include "UI/InputDisplayWidgets.h"
#include "UI/InputLabelProvider.h"

#include "imgui.h"

#include <algorithm>
#include <cfloat>
#include <cstdio>
#include <cstring>
#include <string_view>
#include <unordered_set>
#include <utility>

namespace InputMapping {

namespace {

using SC = InputSource::SensorChannel;

// Axis/button text for the source pickers. Only the 3Dconnexion bridge has
// real names; every other device keeps the plain numbered label.
std::string AxisDisplayName(const DeviceState& dev, int axis) {
    if (InputBridge::SpaceMouse::IsBridgeDeviceName(dev.name))
        if (const char* n = InputBridge::SpaceMouse::BridgeAxisName(axis))
            return n;
    const InputLabel lbl = InputLabelProvider::GetAxisLabel(dev, axis);
    return InputDisplay::AxisText(InputDisplay::CurrentStyle(), lbl.name, axis, lbl.sdlName);
}

// Axis tooltip: the other names plus the fields the axis feeds.
std::string AxisDisplayTooltip(const DeviceState& dev, int axis) {
    const InputLabel lbl = InputLabelProvider::GetAxisLabel(dev, axis);
    return InputDisplay::WithMappedFields(
        InputDisplay::AxisTooltip(InputDisplay::CurrentStyle(), lbl.name, axis, lbl.sdlName),
        dev.instance_id, InputDisplay::InputKind::Axis, axis);
}

// Button text for combos and the preview, following the user's input display
// style (Settings). Bridge devices keep their own names.
std::string ButtonDisplayName(const DeviceState& dev, int button) {
    if (InputBridge::SpaceMouse::IsBridgeDeviceName(dev.name))
        return InputBridge::SpaceMouse::BridgeButtonName(dev.name, button);
    const InputLabel lbl = InputLabelProvider::GetButtonLabel(dev, button);
    return InputDisplay::ButtonText(InputDisplay::CurrentStyle(), lbl.name, button, lbl.sdlName);
}

// Tooltip with the other forms of the same button (mapping name, SDL name)
// and the fields it feeds.
std::string ButtonDisplayTooltip(const DeviceState& dev, int button) {
    const InputLabel lbl = InputLabelProvider::GetButtonLabel(dev, button);
    return InputDisplay::WithMappedFields(
        InputDisplay::ButtonTooltip(InputDisplay::CurrentStyle(), lbl.name, button, lbl.sdlName),
        dev.instance_id, InputDisplay::InputKind::Button, button);
}

struct SensorEntry {
    SC channel;
    const char* label;
};
const SensorEntry kSensorEntries[] = {
    {SC::GyroX, "Gyro X (pitch)"},
    {SC::GyroY, "Gyro Y (yaw)"},
    {SC::GyroZ, "Gyro Z (roll)"},
    {SC::AccelX, "Accel X (lateral)"},
    {SC::AccelY, "Accel Y (vertical)"},
    {SC::AccelZ, "Accel Z (fore/aft)"},
    {SC::GyroLX, "Gyro L - X  (Left Joy-Con / L half)"},
    {SC::GyroLY, "Gyro L - Y  (Left Joy-Con / L half)"},
    {SC::GyroLZ, "Gyro L - Z  (Left Joy-Con / L half)"},
    {SC::AccelLX, "Accel L - X  (Left Joy-Con / L half)"},
    {SC::AccelLY, "Accel L - Y  (Left Joy-Con / L half)"},
    {SC::AccelLZ, "Accel L - Z  (Left Joy-Con / L half)"},
    {SC::GyroRX, "Gyro R - X  (Right Joy-Con / R half)"},
    {SC::GyroRY, "Gyro R - Y  (Right Joy-Con / R half)"},
    {SC::GyroRZ, "Gyro R - Z  (Right Joy-Con / R half)"},
    {SC::AccelRX, "Accel R - X  (Right Joy-Con / R half)"},
    {SC::AccelRY, "Accel R - Y  (Right Joy-Con / R half)"},
    {SC::AccelRZ, "Accel R - Z  (Right Joy-Con / R half)"},
    {SC::TouchX, "Touch X"},
    {SC::TouchY, "Touch Y"},
    {SC::TouchPressure, "Touch Pressure"},
    {SC::Touch2X, "Touch 2 X"},
    {SC::Touch2Y, "Touch 2 Y"},
    {SC::Touch2Pressure, "Touch 2 Pressure"},
    {SC::LeftStickTouch, "Left Stick Touch"},
    {SC::RightStickTouch, "Right Stick Touch"},
    {SC::LeftGripTouch, "Left Grip Touch"},
    {SC::RightGripTouch, "Right Grip Touch"},
    {SC::BatteryLevel, "Battery Level"},
    {SC::BatteryCharging, "Battery Charging"},
};

const char* SensorChannelName(SC ch) {
    for (const auto& e : kSensorEntries)
        if (e.channel == ch) return e.label;
    return nullptr;
}

} // namespace

InputMapperUI::InputMapperUI(const DeviceManager& deviceManager, MappingProfileStore& store,
                              InputBindingListener& listener, OutputRuntimeUpdater& updater)
    : m_DeviceManager(deviceManager), m_Store(store), m_Listener(listener), m_Updater(updater) {}

void InputMapperUI::DrawContent() {
    ImGui::Begin("Input Mapper");
    DrawProfileSelector(); // calls HandleDeviceConnectionChange + listener update
    DrawProfileManagement();
    DrawMappingContent();
    ImGui::End();
}

// Draws a "pick a protocol definition" combo for one
// transport/direction and reports whether the selection changed.
bool InputMapperUI::DrawProtocolDefinitionCombo(const char* label, std::string& currentId,
                                                 ProtocolTransport transport, ProtocolDirection dir, float width) {
    bool changed = false;
    std::string preview = "None";
    if (!currentId.empty()) {
        if (auto* def = ProtocolRegistry::GetInstance().FindById(currentId)) preview = def->name;
        else preview = "Unknown (" + currentId + ")";
    }
    if (width > 0.f) ImGui::SetNextItemWidth(width);
    if (ImGui::BeginCombo(label, preview.c_str())) {
        if (ImGui::Selectable("None", currentId.empty())) {
            currentId = "";
            changed = true;
            m_Store.UpdateActiveProtocols(); // or the next save reads the old id back
        }
        for (const auto& def : ProtocolRegistry::GetInstance().GetDefinitions()) {
            if (def.transport != transport || def.direction != dir) continue;
            if (ImGui::Selectable(def.name.c_str(), def.id == currentId)) {
                currentId = def.id;
                changed = true;
                m_Store.UpdateActiveProtocols();
            }
        }
        ImGui::EndCombo();
    }
    return changed;
}

// The OSC / WebSocket tab switcher plus "(Active)" / "[Running]"/"[Stopped]" indicators.
void InputMapperUI::DrawProtocolViewSelector(const char* comboId, bool oscActive, bool wsActive, bool oscRunning,
                                              bool wsRunning, const char* tooltip, bool& changed) {
    ImGui::SetNextItemWidth(120);
    int oldView = m_Store.SelectedProtocolView();
    if (ImGui::BeginCombo(comboId, oldView == 0 ? "OSC" : "WebSocket")) {
        if (ImGui::Selectable("OSC", m_Store.SelectedProtocolView() == 0)) m_Store.SetSelectedProtocolView(0);
        if (oscActive) {
            ImGui::SameLine();
            ImGui::TextColored(ImVec4(0, 1, 0, 1), "(Active)");
        }
        if (ImGui::Selectable("WebSocket", m_Store.SelectedProtocolView() == 1)) m_Store.SetSelectedProtocolView(1);
        if (wsActive) {
            ImGui::SameLine();
            ImGui::TextColored(ImVec4(0, 1, 0, 1), "(Active)");
        }
        ImGui::EndCombo();
    }
    if (oldView != m_Store.SelectedProtocolView()) {
        if (auto* profile = m_Store.CurrentProfile()) {
            profile->selectedProtocolView = m_Store.SelectedProtocolView();
            changed = true;
        }
    }

    ImGui::SameLine();
    bool isRunning = (m_Store.SelectedProtocolView() == 0) ? oscRunning : wsRunning;
    if (isRunning) ImGui::TextColored(ImVec4(0.2f, 1.0f, 0.2f, 1.0f), "[Running]");
    else ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f), "[Stopped]");
    ImGui::SameLine();
    ImGui::TextDisabled("(?)");
    if (ImGui::IsItemHovered()) ImGui::SetItemTooltip("%s", tooltip);
}

namespace {

// File dialogs answer from SDL's side, maybe on another thread: park the result
// here and pick it up in the next frame.
std::mutex g_dialogMutex;
std::string g_exportPath, g_importPath;

void SDLCALL OnExportChosen(void*, const char* const* files, int) {
    std::lock_guard<std::mutex> lock(g_dialogMutex);
    if (files && files[0]) g_exportPath = files[0];
}
void SDLCALL OnImportChosen(void*, const char* const* files, int) {
    std::lock_guard<std::mutex> lock(g_dialogMutex);
    if (files && files[0]) g_importPath = files[0];
}

const SDL_DialogFileFilter kJsonFilter[] = {{"Mapping profile (*.json)", "json"}};

ImVec4 MatchColor(MatchLevel level) {
    switch (level) {
    case MatchLevel::Exact:  return ImVec4(0.45f, 0.85f, 0.45f, 1.f);
    case MatchLevel::None:   return ImVec4(1.f, 0.45f, 0.35f, 1.f);
    default:                 return ImVec4(1.f, 0.8f, 0.3f, 1.f);
    }
}

// A binding that remembers a device which is not connected (stage 9 badge on unbound rows).
// The device combo shows "Not found: <saved label>" in red instead of a plain "None".
bool IsUnbound(const std::string& guid, SDL_JoystickID instance) { return !guid.empty() && instance == 0; }

// Lights up the current table row while the physical button behind it is held,
// so a press shows which rows it feeds. RowBg1 wins over the striped RowBg
// colour. Call right after TableNextRow().
void HighlightRowIfPressed(bool pressed) {
    if (pressed) ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg1, IM_COL32(60, 180, 100, 110));
}
std::string UnboundLabel(const std::string& guid) { return "Not found: " + DeviceLabel(ParseDeviceGuid(guid)); }
constexpr const char* kUnboundTip =
    "The device this binding was made with is not connected, so it does nothing.\n"
    "Plug it in, or use Re-point in 'Devices in this profile' to move it to another device.";

std::string HatDirections(int mask) {
    std::string out;
    if (mask & SDL_HAT_UP) out += " Up";
    if (mask & SDL_HAT_DOWN) out += " Down";
    if (mask & SDL_HAT_LEFT) out += " Left";
    if (mask & SDL_HAT_RIGHT) out += " Right";
    return out;
}

// The input as saved: numbers only, because the old device may not be connected.
std::string SavedInputText(const BindingPreview& r) {
    switch (r.kind) {
    case BindingPreview::Kind::Axis:   return "Axis " + std::to_string(r.index);
    case BindingPreview::Kind::Button: return "Button " + std::to_string(r.index);
    case BindingPreview::Kind::Hat:    return "Hat " + std::to_string(r.index) + HatDirections(r.hatMask);
    case BindingPreview::Kind::Sensor: return r.sensor;
    case BindingPreview::Kind::Haptic: return "Haptic output";
    }
    return {};
}

// The same input on the new device, by the name that device gives it.
std::string NewInputText(const BindingPreview& r, const DeviceState* to) {
    if (!to || r.kind == BindingPreview::Kind::Sensor || r.kind == BindingPreview::Kind::Haptic) return SavedInputText(r);
    switch (r.kind) {
    case BindingPreview::Kind::Axis:   return InputLabelProvider::GetAxisLabel(*to, r.index).name;
    case BindingPreview::Kind::Button: return InputLabelProvider::GetButtonLabel(*to, r.index).name;
    default:                           return SavedInputText(r);
    }
}

// Live reading of the input on the new device. `valid` is false when it cannot be read
// (sensor and haptic rows, devices the app has not opened, an input that does not exist).
struct PreviewValue {
    bool valid = false;
    float value = 0.f;   // axis -1..1, button and hat direction 0 or 1, whole hat = SDL_HAT_* bits
    std::string text;
};

PreviewValue ReadPreviewValue(const BindingPreview& r, const DeviceState* to, InputFit fit) {
    PreviewValue out;
    if (!to || !to->joystick || fit != InputFit::Fits) return out;
    char buf[32];
    switch (r.kind) {
    case BindingPreview::Kind::Axis: {
        const float v = std::clamp(static_cast<float>(SDL_GetJoystickAxis(to->joystick, r.index)) / 32767.f, -1.f, 1.f);
        std::snprintf(buf, sizeof(buf), "%.3f", v);
        out = {true, v, buf};
        break;
    }
    case BindingPreview::Kind::Button: {
        const bool down = SDL_GetJoystickButton(to->joystick, r.index);
        out = {true, down ? 1.f : 0.f, down ? "true" : "false"};
        break;
    }
    case BindingPreview::Kind::Hat: {
        const int hat = SDL_GetJoystickHat(to->joystick, r.index);
        if (r.hatMask) {
            const bool on = (hat & r.hatMask) == r.hatMask;
            out = {true, on ? 1.f : 0.f, on ? "true" : "false"};
        } else {
            out = {true, static_cast<float>(hat), std::to_string(hat)};
        }
        break;
    }
    default: break;
    }
    return out;
}

} // namespace

void InputMapperUI::DrawProfileFiles() {
    MappingProfile* profile = m_Store.CurrentProfile();

    // Results of the file dialogs from earlier frames.
    std::string exportPath, importPath;
    {
        std::lock_guard<std::mutex> lock(g_dialogMutex);
        exportPath.swap(g_exportPath);
        importPath.swap(g_importPath);
    }
    if (!exportPath.empty() && profile) {
        std::filesystem::path path = exportPath;
        if (path.extension() != ".json") path += ".json";
        std::string error;
        m_FileMessageIsError = !m_Store.ExportProfile(*profile, path, m_ExportPortable, &error);
        m_FileMessage = m_FileMessageIsError ? "Export failed: " + error : "Exported to " + path.string();
    }
    if (!importPath.empty()) {
        std::string error;
        const std::string name = MappingProfileStore::ReadProfileName(importPath, &error);
        if (name.empty()) {
            m_FileMessageIsError = true;
            m_FileMessage = "Import failed: " + (error.empty() ? std::string("no profile name in the file") : error);
        } else if (m_Store.ProfileExists(name)) {
            m_ImportPath = importPath;
            m_ImportName = name;
            m_OpenImportClash = true;
        } else if (m_Store.ImportProfile(importPath, MappingProfileStore::ImportConflict::KeepBoth, &error) >= 0) {
            m_FileMessageIsError = false;
            m_FileMessage = "Imported '" + name + "'. Check the device list below.";
        } else {
            m_FileMessageIsError = true;
            m_FileMessage = "Import failed: " + error;
        }
    }

    if (ImGui::Button("Import...")) {
        const std::string dir = MappingProfileStore::GetMappingsDirectory().string();
        SDL_ShowOpenFileDialog(OnImportChosen, nullptr, nullptr, kJsonFilter, 1, dir.c_str(), false);
    }
    ImGui::SetItemTooltip("Add a mapping profile from a file. The file is copied into your mappings folder,\nand the protocol definitions inside it are added to your Protocols.");
    if (profile) {
        ImGui::SameLine();
        if (ImGui::Button("Export...")) {
            const std::string suggested = (MappingProfileStore::GetMappingsDirectory() / (profile->name + ".json")).string();
            SDL_ShowSaveFileDialog(OnExportChosen, nullptr, nullptr, kJsonFilter, 1, suggested.c_str());
        }
        ImGui::SetItemTooltip("Write this whole profile (every mapping, mix, constant, haptic target and server\nsetting, plus the protocol definitions it uses) to one file you can share.");
        ImGui::SameLine();
        ImGui::Checkbox("Make portable", &m_ExportPortable);
        ImGui::SetItemTooltip("Mark the copy so it also binds to another device of the same model, and leave out\nwhat is specific to this PC (the Wii Remote hash and the OSC host).");
    }
    if (!m_FileMessage.empty())
        ImGui::TextColored(m_FileMessageIsError ? ImVec4(1.f, 0.45f, 0.35f, 1.f) : ImVec4(0.45f, 0.85f, 0.45f, 1.f),
                           "%s", m_FileMessage.c_str());

    if (m_OpenImportClash) {
        ImGui::OpenPopup("Import Profile##clash");
        m_OpenImportClash = false;
    }
    if (ImGui::BeginPopupModal("Import Profile##clash", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::Text("A profile named '%s' already exists.", m_ImportName.c_str());
        ImGui::Separator();
        std::string error;
        const auto finish = [&](MappingProfileStore::ImportConflict how) {
            if (m_Store.ImportProfile(m_ImportPath, how, &error) >= 0) {
                m_FileMessageIsError = false;
                m_FileMessage = "Imported '" + m_ImportName + "'. Check the device list below.";
            } else {
                m_FileMessageIsError = true;
                m_FileMessage = "Import failed: " + error;
            }
            ImGui::CloseCurrentPopup();
        };
        if (ImGui::Button("Replace it", ImVec2(120, 0))) finish(MappingProfileStore::ImportConflict::Replace);
        ImGui::SameLine();
        if (ImGui::Button("Keep both", ImVec2(120, 0))) finish(MappingProfileStore::ImportConflict::KeepBoth);
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(120, 0))) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
}

void InputMapperUI::DrawDeviceReport(MappingProfile& profile) {
    bool autoMap = profile.autoMap;
    if (ImGui::Checkbox("Auto-map to compatible devices", &autoMap)) m_Store.SetAutoMap(profile, autoMap);
    ImGui::SetItemTooltip("Off: a binding only finds the exact device it was made with.\n"
                          "On: when that device is not connected, the profile uses a connected device of the\n"
                          "same model, or of the same type (PS4, PS5, Xbox, Switch). Button and axis numbers\n"
                          "are used as saved. Use Re-point to check them first.");

    const auto rows = m_Store.DeviceReport(profile);
    if (rows.empty()) return;

    int missing = 0, loose = 0;
    for (const auto& r : rows) {
        if (r.match.level == MatchLevel::None) ++missing;
        else if (r.match.level != MatchLevel::Exact) ++loose;
    }
    char title[96];
    std::snprintf(title, sizeof title, "Devices in this profile (%d)%s###profile_devices", (int)rows.size(),
                  missing ? (", some not found") : "");
    if (missing) ImGui::PushStyleColor(ImGuiCol_Text, MatchColor(MatchLevel::None));
    ImGui::SetNextItemOpen(missing > 0 || loose > 0, ImGuiCond_Appearing);
    const bool open = ImGui::CollapsingHeader(title);
    if (missing) ImGui::PopStyleColor();
    if (!open) return;

    bool portable = profile.portable;
    if (ImGui::Checkbox("Portable", &portable)) m_Store.SetPortable(profile, portable);
    ImGui::SetItemTooltip("Marks the profile as made to be shared. Like Auto-map, it lets a binding use another\n"
                          "device of the same model (USB or Bluetooth, any PC) or of the same type.");

    const auto devices = m_Store.CollectDeviceCandidates();
    for (size_t i = 0; i < rows.size(); ++i) {
        const auto& r = rows[i];
        ImGui::PushID(static_cast<int>(i));
        ImGui::Text("%s", r.label.c_str());
        ImGui::SameLine();
        ImGui::TextColored(MatchColor(r.match.level), "%s", MatchLevelLabel(r.match.level));
        if (r.match.level != MatchLevel::None) {
            ImGui::SameLine();
            ImGui::TextDisabled("(%s)", r.match.name.c_str());
        }
        ImGui::SameLine();
        ImGui::TextDisabled("- %d binding%s", r.bindings, r.bindings == 1 ? "" : "s");

        if (r.match.count > 1) {
            // Several connected devices match: pick which one this entry uses.
            int slot = std::min(r.slot, r.match.count - 1);
            ImGui::SetNextItemWidth(ImGui::GetFontSize() * 9.f);
            if (ImGui::SliderInt("Use device", &slot, 0, r.match.count - 1, "%d")) m_Store.SetDeviceSlot(profile, r.guid, slot);
            ImGui::SetItemTooltip("%d connected devices match. 0 is the first one connected.", r.match.count);
        }
        if (r.match.level == MatchLevel::Model || r.match.level == MatchLevel::Family)
            ImGui::TextWrapped("Button and axis numbers are used as saved. Check that they are the same on this device.");

        if (ImGui::SmallButton("Re-point...")) {
            m_RepointFrom = r.guid;
            m_RepointChoice = 0;
            m_OpenRepoint = true;
        }
        ImGui::SetItemTooltip("Move every binding of this device to another connected device.");
        ImGui::PopID();
    }

    if (m_OpenRepoint) {
        ImGui::OpenPopup("Re-point device##popup");
        m_OpenRepoint = false;
    }
    // The dialog follows the size of the window it opens in. Only the preview table
    // scrolls; everything else is sized to the dialog (wrapped text, full-width combo).
    {
        const ImVec2 vp = ImGui::GetMainViewport()->Size;
        const float fs = ImGui::GetFontSize();
        ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
        ImGui::SetNextWindowSize(ImVec2(std::min(vp.x * 0.8f, fs * 70.f), std::min(vp.y * 0.7f, fs * 32.f)),
                                 ImGuiCond_Appearing);
        ImGui::SetNextWindowSizeConstraints(ImVec2(std::min(vp.x * 0.95f, fs * 28.f), std::min(vp.y * 0.95f, fs * 16.f)),
                                            ImVec2(vp.x * 0.95f, vp.y * 0.95f));
    }
    if (ImGui::BeginPopupModal("Re-point device##popup", nullptr,
                               ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
        const SavedDevice* from = FindSavedDevice(profile, m_RepointFrom);
        ImGui::TextWrapped("Move every binding of '%s' to:", from ? from->label.c_str() : "this device");
        if (devices.empty()) {
            ImGui::TextDisabled("No devices are connected.");
        } else {
            m_RepointChoice = std::min(m_RepointChoice, (int)devices.size() - 1);
            ImGui::SetNextItemWidth(-FLT_MIN);
            if (ImGui::BeginCombo("##repointto", devices[m_RepointChoice].name.c_str())) {
                for (int i = 0; i < (int)devices.size(); ++i)
                    if (ImGui::Selectable((devices[i].name + "##" + std::to_string(i)).c_str(), i == m_RepointChoice))
                        m_RepointChoice = i;
                ImGui::EndCombo();
            }
            DrawRepointPreview(profile, devices[m_RepointChoice]);
        }
        ImGui::Separator();
        ImGui::BeginDisabled(devices.empty());
        if (ImGui::Button("Re-point", ImVec2(120, 0))) {
            m_Store.RepointDevice(profile, m_RepointFrom, devices[m_RepointChoice].guid);
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(120, 0))) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
}

void InputMapperUI::DrawRepointPreview(const MappingProfile& profile, const DeviceCandidate& target) {
    const auto rows = PreviewRepoint(profile, m_RepointFrom, [](SC ch) { return std::string(SensorChannelName(ch)); });
    if (rows.empty()) {
        ImGui::TextDisabled("Nothing in this profile uses that device.");
        return;
    }

    // Only a device the app has opened can be checked (Wii Remote and 3Dconnexion
    // bridge joysticks are not in the device list).
    const DeviceState* to = nullptr;
    for (const auto& d : m_DeviceManager.GetDevices())
        if (d.instance_id == target.id) to = &d;
    InputCounts counts;
    if (to) counts = {true, to->num_axes, to->num_buttons, to->num_hats};

    int fits = 0, missing = 0;
    for (const auto& r : rows) {
        const InputFit fit = CheckFit(r, counts);
        if (fit == InputFit::Fits) ++fits;
        else if (fit == InputFit::Missing) ++missing;
    }

    ImGui::Spacing();
    ImGui::TextWrapped("Preview: %d binding%s will move", (int)rows.size(), rows.size() == 1 ? "" : "s");
    {
        // TextColored and TextDisabled do not wrap, so the colour is pushed around TextWrapped.
        const auto wrapped = [](const ImVec4& col, const char* fmt, auto... args) {
            ImGui::PushStyleColor(ImGuiCol_Text, col);
            ImGui::TextWrapped(fmt, args...);
            ImGui::PopStyleColor();
        };
        const ImVec4 disabled = ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled);
        if (!counts.known)
            wrapped(disabled, "This device's inputs cannot be read, so they are not checked.");
        else if (missing)
            wrapped(MatchColor(MatchLevel::None), "%d of them read an input this device does not have.", missing);
        else
            wrapped(MatchColor(MatchLevel::Exact), "All %d checkable inputs exist on this device.", fits);
        wrapped(disabled, "Button and axis numbers are kept as saved; only the device changes.");
    }

    // The table takes the room that is left in the dialog above the Separator and the
    // buttons. Columns start at the width of their content and the user can drag the
    // header borders to change them. The Result column takes whatever width is left, so
    // the table fills the dialog. A scrollbar appears only when the columns are wider than
    // the dialog (or the rows taller than the table); otherwise nothing scrolls.
    const float footer = ImGui::GetFrameHeight() + ImGui::GetStyle().ItemSpacing.y * 3.f + 1.f;
    const float height = std::max(ImGui::GetContentRegionAvail().y - footer, ImGui::GetTextLineHeightWithSpacing() * 4.f);
    if (ImGui::BeginTable("##repointpreview", 5,
                          ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_Resizable |
                              ImGuiTableFlags_ScrollX | ImGuiTableFlags_ScrollY | ImGuiTableFlags_SizingFixedFit,
                          ImVec2(-FLT_MIN, height))) {
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableSetupColumn("Output",        ImGuiTableColumnFlags_WidthFixed);
        ImGui::TableSetupColumn("Saved input",   ImGuiTableColumnFlags_WidthFixed);
        ImGui::TableSetupColumn("On new device", ImGuiTableColumnFlags_WidthFixed);
        // The value changes every frame, so it gets room for "-1.000" instead of fitting to
        // whatever the first frame happened to show.
        ImGui::TableSetupColumn("Value",         ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 5.f);
        ImGui::TableSetupColumn("Result",        ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableHeadersRow();
        for (std::size_t i = 0; i < rows.size(); ++i) {
            const auto& r = rows[i];
            const InputFit fit = CheckFit(r, counts);
            const PreviewValue live = ReadPreviewValue(r, to, fit);
            ImGui::PushID(static_cast<int>(i));
            ImGui::TableNextRow();
            ImGui::TableNextColumn(); ImGui::TextUnformatted(r.output.c_str());
            ImGui::TableNextColumn(); ImGui::TextUnformatted(SavedInputText(r).c_str());
            ImGui::TableNextColumn();
            if (fit == InputFit::Missing) ImGui::TextDisabled("-");
            else ImGui::TextUnformatted(NewInputText(r, to).c_str());
            ImGui::TableNextColumn();
            if (live.valid) ImGui::TextUnformatted(live.text.c_str());
            else            ImGui::TextDisabled("-");
            ImGui::TableNextColumn();
            if (fit == InputFit::Fits)         ImGui::TextColored(MatchColor(MatchLevel::Exact), "OK");
            else if (fit == InputFit::Missing) ImGui::TextColored(MatchColor(MatchLevel::None), "No such input");
            else                               ImGui::TextDisabled("Not checked");
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
}

void InputMapperUI::DrawUndoControls() {
    MappingProfile* profile = m_Store.CurrentProfile();
    const std::string document =
        profile ? std::to_string(m_Store.Revision()) + "/" + profile->name : std::string();
    const bool busy = ImGui::IsAnyItemActive();
    m_History.Observe(document, profile ? m_Store.EditState(*profile) : std::string(), busy,
                      DescribeProfileChange);
    if (!profile) return;

    // A held widget (a text box above all) keeps Ctrl+Z for itself.
    bool undo = !busy && ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_Z, ImGuiInputFlags_RouteGlobal);
    bool redo = !busy && (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_Y, ImGuiInputFlags_RouteGlobal) ||
                          ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_Z, ImGuiInputFlags_RouteGlobal));
    const char* mod = ImGui::GetIO().ConfigMacOSXBehaviors ? "Cmd" : "Ctrl";

    ImGui::BeginDisabled(!m_History.CanUndo());
    if (ImGui::Button("Undo")) undo = true;
    ImGui::EndDisabled();
    if (m_History.CanUndo()) ImGui::SetItemTooltip("Undo: %s (%s+Z)", m_History.UndoLabel().c_str(), mod);
    ImGui::SameLine();
    ImGui::BeginDisabled(!m_History.CanRedo());
    if (ImGui::Button("Redo")) redo = true;
    ImGui::EndDisabled();
    if (m_History.CanRedo())
        ImGui::SetItemTooltip("Redo: %s (%s+Y or %s+Shift+Z)", m_History.RedoLabel().c_str(), mod, mod);

    const auto state = undo ? m_History.Undo() : redo ? m_History.Redo() : std::nullopt;
    if (state) {
        m_Listener.CancelListening();
        m_Store.RestoreEditState(*state);
    }
}

void InputMapperUI::DrawProfileSelector() {
    m_Store.HandleDeviceConnectionChange();
    if (auto* profile = m_Store.CurrentProfile()) {
        if (m_Listener.Update(*profile, m_DeviceManager)) m_Store.SaveCurrentProfile();
    } else if (m_Listener.IsActive()) {
        m_Listener.CancelListening();
    }

    auto& profiles = m_Store.Profiles();
    int selectedIndex = m_Store.SelectedIndex();
    int newIndex = selectedIndex;
    const char* cur = selectedIndex != -1 ? profiles[selectedIndex].name.c_str() : "None";
    if (ImGui::BeginCombo("Active Profile", cur)) {
        if (ImGui::Selectable("None", selectedIndex == -1)) newIndex = -2; // sentinel to trigger swap
        for (int i = 0; i < (int)profiles.size(); ++i) {
            if (ImGui::Selectable(profiles[i].name.c_str(), selectedIndex == i)) newIndex = i;
            if (selectedIndex == i) ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
    }
    // Route all activation through ActivateProfile() so the swap is always atomic:
    // haptic targets, protocol IDs, and server settings all change together.
    if (newIndex == -2) m_Store.ActivateProfile(-1);
    else if (newIndex != selectedIndex && newIndex >= 0) m_Store.ActivateProfile(newIndex);
}

void InputMapperUI::DrawProfileManagement() {
    ImGui::Text("Mapping Profiles");
    ImGui::Separator();
    DrawUndoControls();

    auto& profiles = m_Store.Profiles();
    const int selectedIndex = m_Store.SelectedIndex();
    float avail = ImGui::GetContentRegionAvail().x;
    float spc = ImGui::GetStyle().ItemSpacing.x;
    float cw = ImGui::CalcTextSize("Create New").x + ImGui::GetStyle().FramePadding.x * 2;
    float renw = ImGui::CalcTextSize("Rename").x + ImGui::GetStyle().FramePadding.x * 2;
    float dw = ImGui::CalcTextSize("Delete").x + ImGui::GetStyle().FramePadding.x * 2;
    float iw = avail - cw - spc - (selectedIndex != -1 ? dw + spc + renw + spc : 0);
    ImGui::SetNextItemWidth(std::max(1.f, iw));
    ImGui::InputTextWithHint("##npn", "New Profile Name", m_NewProfileName, sizeof(m_NewProfileName));
    ImGui::SameLine();
    if (ImGui::Button("Create New") && strlen(m_NewProfileName) > 0) {
        m_Store.CreateProfile(m_NewProfileName);
        m_NewProfileName[0] = '\0';
    }

    if (selectedIndex == -1) {
        DrawProfileFiles();
        return;
    }

    ImGui::SameLine();
    if (ImGui::Button("Rename")) {
        std::strncpy(m_RenameProfileName, profiles[selectedIndex].name.c_str(), sizeof(m_RenameProfileName));
        m_RenameProfileName[sizeof(m_RenameProfileName) - 1] = '\0';
        ImGui::OpenPopup("Rename Profile");
    }
    if (ImGui::BeginPopupModal("Rename Profile", NULL, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::InputText("New Name", m_RenameProfileName, sizeof(m_RenameProfileName));
        if (ImGui::Button("Save", ImVec2(120, 0))) {
            m_Store.RenameProfile(selectedIndex, m_RenameProfileName);
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(120, 0))) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    ImGui::SameLine();
    if (ImGui::Button("Delete")) ImGui::OpenPopup("Delete Profile?");
    if (ImGui::BeginPopupModal("Delete Profile?", NULL, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::Text("Delete '%s'?", profiles[selectedIndex].name.c_str());
        ImGui::Separator();
        if (ImGui::Button("Yes", ImVec2(120, 0))) {
            m_Store.DeleteProfile(selectedIndex);
            ImGui::CloseCurrentPopup();
        }
        ImGui::SetItemDefaultFocus();
        ImGui::SameLine();
        if (ImGui::Button("No", ImVec2(120, 0))) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }

    DrawProfileFiles();
    if (auto* active = m_Store.CurrentProfile()) DrawDeviceReport(*active);
}

void InputMapperUI::DrawOutputProtocolSelector() {
    auto* profile = m_Store.CurrentProfile();
    if (!profile) return;
    bool changed = false;

    if (m_Store.SelectedProtocolView() == 0) {
        changed |= DrawProtocolDefinitionCombo("OSC Send##out", profile->oscOutputProtocolId,
                                                ProtocolTransport::OSC, ProtocolDirection::Send, 200.f);
    } else {
#ifdef ENABLE_WEBSOCKETS
        changed |= DrawProtocolDefinitionCombo("WS Send##out", profile->wsOutputProtocolId,
                                                ProtocolTransport::WebSocket, ProtocolDirection::Send, 200.f);
#else
        ImGui::TextDisabled("WebSockets disabled.");
#endif
    }
    if (changed) m_Store.SaveProfile(*profile);
}

void InputMapperUI::DrawInputProtocolSelector() {
    auto* profile = m_Store.CurrentProfile();
    if (!profile) return;
    bool changed = false;

    // -- Active Protocol Selection ---------------------------------------------
    bool oscActive = !OSCServer::GetInstance().GetInputDefinitionId().empty();
    bool oscRunning = OSCServer::GetInstance().IsRunning();
#ifdef ENABLE_WEBSOCKETS
    bool wsActive = !WebSocketServer::GetInstance().GetInputDefinitionId().empty();
    bool wsRunning = WebSocketServer::GetInstance().IsRunning();
#else
    bool wsActive = false;
    bool wsRunning = false;
#endif
    DrawProtocolViewSelector("##protoview_in", oscActive, wsActive, oscRunning, wsRunning,
                             "Select which protocol definition to use for incoming data.\nOnly one definition "
                             "drives the output mapping at a time.",
                             changed);

    if (m_Store.SelectedProtocolView() == 0) {
        changed |= DrawProtocolDefinitionCombo("OSC Receive", profile->oscInputProtocolId, ProtocolTransport::OSC,
                                                ProtocolDirection::Receive);
    } else {
#ifdef ENABLE_WEBSOCKETS
        changed |= DrawProtocolDefinitionCombo("WebSocket Receive", profile->wsInputProtocolId,
                                                ProtocolTransport::WebSocket, ProtocolDirection::Receive);
#else
        ImGui::TextDisabled("WebSockets are disabled in this build.");
#endif
    }

    if (changed) m_Store.SaveProfile(*profile);
}

namespace {
// Continues the current line with the next item if `need` more pixels fit in
// the current cell or window, otherwise lets the next item start a new line.
// Used for option rows that would otherwise run past a narrow table column.
void SameLineIfFits(float need) {
    const float cellRight = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
    const float lastRight = ImGui::GetItemRectMax().x;
    if (cellRight - lastRight >= need + ImGui::GetStyle().ItemSpacing.x)
        ImGui::SameLine();
}

// Starts a table that keeps at least `minWidth` pixels. In a pane narrower than
// that the table scrolls sideways, so its columns are not crushed until the
// Device column and the Bind and Delete buttons are unreadable.
bool BeginTableMinWidth(const char* id, int columns, ImGuiTableFlags flags, float minWidth, bool& scrolled) {
    scrolled = ImGui::GetContentRegionAvail().x < minWidth;
    if (scrolled) {
        // A child as wide as the table needs, with its own horizontal scrollbar. Its height follows the
        // table, so the rows stay in the page's normal vertical scroll.
        ImGui::SetNextWindowContentSize(ImVec2(minWidth, 0.f));
        ImGui::BeginChild((std::string("##mw_") + id).c_str(), ImVec2(0.f, 0.f), ImGuiChildFlags_AutoResizeY,
                          ImGuiWindowFlags_HorizontalScrollbar);
    }
    const bool open = ImGui::BeginTable(id, columns, flags);
    if (!open && scrolled) ImGui::EndChild();
    return open;
}

void EndTableMinWidth(bool scrolled) {
    ImGui::EndTable();
    if (scrolled) ImGui::EndChild();
}

std::pair<float, float> GetOutputRangeBounds(const InputSource& src) {
    return InputMapping::OutputRangeBounds(src.outputRange, src.customRangeMin, src.customRangeMax);
}
} // namespace

// Draws a dual-direction live value bar (centred at zero) for an analog
// source. Shows the post-deadzone, post-range processed output value.
void InputMapperUI::DrawAnalogLiveBar(const InputSource& src) {
    if (src.instance_id == 0 || (src.axisIndex == -1 && src.sensorChannel == SC::None)) return;

    float val = ReadInputSourceValue(src, m_DeviceManager);

    float barW = ImGui::GetContentRegionAvail().x;
    float bH = ImGui::GetFrameHeight() * 0.6f;
    ImVec2 bPos = ImGui::GetCursorScreenPos();
    ImDrawList* dl = ImGui::GetWindowDrawList();

    // Background track
    dl->AddRectFilled(bPos, ImVec2(bPos.x + barW, bPos.y + bH), IM_COL32(50, 50, 50, 180), 3.f);

    // Center line
    float cx = bPos.x + barW * 0.5f;
    dl->AddLine(ImVec2(cx, bPos.y), ImVec2(cx, bPos.y + bH), IM_COL32(120, 120, 120, 180), 1.f);

    // Fill from centre to current value. `val` is scaled into [0, 1] using
    // the source's configured output bounds (not a hardcoded -1..1) so
    // custom ranges - including ones well outside -1..1 - still render
    // sensibly instead of clipping to the bar's edges.
    auto [lo, hi] = GetOutputRangeBounds(src);
    float frac = (hi > lo) ? std::clamp((val - lo) / (hi - lo), 0.f, 1.f) : 0.5f;
    float fillX = bPos.x + barW * frac;
    ImU32 fillCol = IM_COL32(60, 180, 100, 200);
    if (fillX > cx) dl->AddRectFilled(ImVec2(cx, bPos.y + 1), ImVec2(fillX, bPos.y + bH - 1), fillCol, 2.f);
    else dl->AddRectFilled(ImVec2(fillX, bPos.y + 1), ImVec2(cx, bPos.y + bH - 1), fillCol, 2.f);

    // Deadzone boundary lines: two symmetric orange markers at ±deadzone
    // mapped from [-1..1] space onto the bar width.
    if (src.deadzone > 0.f) {
        ImU32 dzCol = IM_COL32(255, 180, 50, 230);
        float dzFracPos = std::clamp((src.deadzone + 1.f) * 0.5f, 0.f, 1.f);
        float dzFracNeg = std::clamp((-src.deadzone + 1.f) * 0.5f, 0.f, 1.f);
        float dzXPos = bPos.x + barW * dzFracPos;
        float dzXNeg = bPos.x + barW * dzFracNeg;
        dl->AddLine(ImVec2(dzXPos, bPos.y), ImVec2(dzXPos, bPos.y + bH), dzCol, 2.f);
        dl->AddLine(ImVec2(dzXNeg, bPos.y), ImVec2(dzXNeg, bPos.y + bH), dzCol, 2.f);
    }

    // Advance cursor and show numeric value beside the bar
    ImGui::Dummy(ImVec2(barW, bH));
    ImGui::SameLine();
    ImGui::Text("%.3f", val);
}

void InputMapperUI::DrawAxisCombo(const std::string& id, InputSource& src, const char* comboId, float colW,
                                   bool& changed, bool showBind) {
    // Build preview string: sensor name takes priority over axis index.
    std::string preview = "None";
    if (src.sensorChannel != SC::None) {
        for (const auto& d : m_DeviceManager.GetDevices())
            if (d.instance_id == src.instance_id) {
                const char* sn = SensorChannelName(src.sensorChannel);
                preview = d.name + " - " + (sn ? sn : "Sensor");
                break;
            }
    } else if (src.instance_id != 0) {
        for (const auto& d : m_DeviceManager.GetDevices())
            if (d.instance_id == src.instance_id) {
                preview = d.name + " - " + AxisDisplayName(d, src.axisIndex);
                break;
            }
    }

    ImGuiStyle& style = ImGui::GetStyle();
    float sp = style.ItemSpacing.x;
    float bindW = ImGui::CalcTextSize("Bind").x + style.FramePadding.x * 2;

    float dw = 80.f, rw = 0.f;
    bool hasSrc = (src.axisIndex != -1) || (src.sensorChannel != SC::None);
    if (hasSrc) {
        dw = 180.f;
        rw = 110.f;
    }

    ImGui::SetNextItemWidth(std::max(1.0f, colW - sp - (showBind ? bindW + sp : 0.f)));

    const bool unbound = IsUnbound(src.deviceGuid, src.instance_id) && hasSrc;
    if (unbound) preview = UnboundLabel(src.deviceGuid);
    if (unbound) ImGui::PushStyleColor(ImGuiCol_Text, MatchColor(MatchLevel::None));
    const bool comboOpen = ImGui::BeginCombo(comboId, preview.c_str());
    if (unbound) { ImGui::PopStyleColor(); ImGui::SetItemTooltip("%s", kUnboundTip); }
    if (comboOpen) {
        if (ImGui::Selectable("None", !hasSrc)) {
            src = {};
            changed = true;
        }

        // -- Regular device axes -----------------------------------------
        for (const auto& dev : m_DeviceManager.GetDevices())
            for (int i = 0; i < dev.num_axes; ++i) {
                std::string lbl = dev.name + " - " + AxisDisplayName(dev, i);
                bool sel = src.sensorChannel == SC::None && src.instance_id == dev.instance_id && src.axisIndex == i;
                const InputLabel axisLabel = InputLabelProvider::GetAxisLabel(dev, i);
                const bool axisPicked = InputDisplay::SelectableWithIcon(lbl, &axisLabel.icon, sel, dev.instance_id * 1000 + i);
                ImGui::SetItemTooltip("%s", AxisDisplayTooltip(dev, i).c_str());
                if (axisPicked) {
                    src.deviceGuid = DeviceManager::GetDeviceGUIDString(dev);
                    src.instance_id = dev.instance_id;
                    src.axisIndex = i;
                    src.sensorChannel = SC::None;
                    changed = true;
                }
            }

        // -- Sensor channels (DualSense / Steam Controller) --------------
        for (const auto& dev : m_DeviceManager.GetDevices()) {
            if (!dev.gamepad) continue;
            bool hasGyro = SDL_GamepadHasSensor(dev.gamepad, SDL_SENSOR_GYRO);
            bool hasAccel = SDL_GamepadHasSensor(dev.gamepad, SDL_SENSOR_ACCEL);
            bool hasTouch = SDL_GetNumGamepadTouchpads(dev.gamepad) > 0;
            bool hasGyroLR = SDL_GamepadHasSensor(dev.gamepad, SDL_SENSOR_GYRO_L) ||
                              SDL_GamepadHasSensor(dev.gamepad, SDL_SENSOR_GYRO_R);
            bool hasAccelLR = SDL_GamepadHasSensor(dev.gamepad, SDL_SENSOR_ACCEL_L) ||
                               SDL_GamepadHasSensor(dev.gamepad, SDL_SENSOR_ACCEL_R);
            bool hasBattery = (dev.battery_state != SDL_POWERSTATE_UNKNOWN || dev.battery_percent >= 0);
            if (!hasGyro && !hasAccel && !hasGyroLR && !hasAccelLR && !hasTouch && !hasBattery) continue;

            ImGui::Separator();
            ImGui::TextDisabled("%s  [Sensors/Battery]", dev.name.c_str());

            for (const auto& entry : kSensorEntries) {
                // Cap-sense (stick/grip touch) and BatteryCharging are boolean
                // signals - they belong in the digital combo only, not here.
                bool isCap = (entry.channel == SC::LeftStickTouch || entry.channel == SC::RightStickTouch ||
                              entry.channel == SC::LeftGripTouch || entry.channel == SC::RightGripTouch);
                if (isCap || entry.channel == SC::BatteryCharging) continue;

                bool isGyro = (entry.channel >= SC::GyroX && entry.channel <= SC::GyroZ);
                bool isAccel = (entry.channel >= SC::AccelX && entry.channel <= SC::AccelZ);
                bool isGyroL = (entry.channel >= SC::GyroLX && entry.channel <= SC::GyroLZ);
                bool isAccelL = (entry.channel >= SC::AccelLX && entry.channel <= SC::AccelLZ);
                bool isGyroR = (entry.channel >= SC::GyroRX && entry.channel <= SC::GyroRZ);
                bool isAccelR = (entry.channel >= SC::AccelRX && entry.channel <= SC::AccelRZ);
                bool isTouch = (entry.channel >= SC::TouchX && entry.channel <= SC::Touch2Pressure);
                bool isBattery = (entry.channel == SC::BatteryLevel);

                // Hide combined sensors if split (L/R) sensors are available, to avoid redundancy.
                if (isGyro && (hasGyroLR || !hasGyro)) continue;
                if (isAccel && (hasAccelLR || !hasAccel)) continue;
                if (isGyroL && !SDL_GamepadHasSensor(dev.gamepad, SDL_SENSOR_GYRO_L)) continue;
                if (isAccelL && !SDL_GamepadHasSensor(dev.gamepad, SDL_SENSOR_ACCEL_L)) continue;
                if (isGyroR && !SDL_GamepadHasSensor(dev.gamepad, SDL_SENSOR_GYRO_R)) continue;
                if (isAccelR && !SDL_GamepadHasSensor(dev.gamepad, SDL_SENSOR_ACCEL_R)) continue;
                if (isTouch && !hasTouch) continue;
                if (isBattery && !hasBattery) continue;

                std::string lbl = std::string("  ") + entry.label;
                bool sel = src.instance_id == dev.instance_id && src.sensorChannel == entry.channel;
                if (ImGui::Selectable(lbl.c_str(), sel)) {
                    src.deviceGuid = DeviceManager::GetDeviceGUIDString(dev);
                    src.instance_id = dev.instance_id;
                    src.axisIndex = -1;
                    src.sensorChannel = entry.channel;
                    changed = true;
                }
            }
        }
        ImGui::EndCombo();
    }

    ImGui::SameLine();
    bool isListening = m_Listener.IsListeningFor(InputBindingListener::Type::Axis, id);
    if (showBind) {
        if (isListening) {
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.8f, 0.4f, 0.4f, 1.0f));
            if (ImGui::Button("Waiting...")) m_Listener.CancelListening();
            ImGui::PopStyleColor();
            ImGui::SetItemTooltip("Waiting for input... Click to cancel.");
        } else {
            if (ImGui::Button("Bind")) m_Listener.StartListening(InputBindingListener::Type::Axis, id, -1, m_DeviceManager);
            ImGui::SetItemTooltip("Click to bind an axis.");
        }
    }

    // Live value bar - drawn after the device/axis dropdown and Bind button,
    // before the Inv/DZ/Range options row.
    DrawAnalogLiveBar(src);

    if (hasSrc) {
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.6f, 0.2f, 0.2f, 1.0f));
        if (ImGui::Button("X")) {
            src = {};
            changed = true;
        }
        ImGui::PopStyleColor();
        ImGui::SetItemTooltip("Clear");
        // Each following item wraps to a new line when it does not fit in
        // the column instead of running past the column edge.
        const float frameH = ImGui::GetFrameHeight();
        SameLineIfFits(frameH + ImGui::GetStyle().ItemInnerSpacing.x + ImGui::CalcTextSize("Inv").x);
        if (ImGui::Checkbox("Inv", &src.invert)) changed = true;
        ImGui::SetItemTooltip("Invert");
        SameLineIfFits(dw + ImGui::GetStyle().ItemInnerSpacing.x + ImGui::CalcTextSize("DZ").x +
                       (UI::GetSliderEditButtonsEnabled() ? frameH + ImGui::GetStyle().ItemSpacing.x : 0.f));
        ImGui::SetNextItemWidth(dw);
        if (UI::SliderFloat("DZ", &src.deadzone, 0.f, 1.0f, "%.3f",
                             "Deadzone: axis input below this absolute value is zeroed out.\nOrange lines on the "
                             "value bar show the deadzone boundary on each side of centre.")) changed = true;
        SameLineIfFits((rw > 0.f ? rw : 110.f) + ImGui::GetStyle().ItemInnerSpacing.x +
                       ImGui::CalcTextSize("Range").x);
        ImGui::SetNextItemWidth(rw);
        // Display order differs from the stored ids (ids are saved in
        // profiles and only ever appended, see OutputRange.h).
        static const int   kRangeOrder[]  = {0, 1, 2, 6, 7, 3, 4, 5};
        static const char* kRangeNames[]  = {"-1..1", "0..1", "-1..0", "0..-1", "1..-1",
                                             "+half (0..1)", "-half (0..1)", "Custom..."};
        int shownIdx = 0;
        for (int i = 0; i < IM_ARRAYSIZE(kRangeOrder); ++i)
            if (kRangeOrder[i] == src.outputRange) { shownIdx = i; break; }
        if (ImGui::Combo("Range", &shownIdx, kRangeNames, IM_ARRAYSIZE(kRangeNames))) {
            src.outputRange = kRangeOrder[shownIdx];
            changed = true;
        }
        ImGui::SetItemTooltip("Maps the axis onto this range.\nReverse the values (e.g. 0..-1) to invert.");

        if (src.outputRange == InputMapping::kRangeCustom) {
            SameLineIfFits(dw * 0.5f);
            ImGui::SetNextItemWidth(dw * 0.5f);
            if (ImGui::DragFloat("##rangeMin", &src.customRangeMin, 0.01f, -1000.f, 1000.f, "Min %.3f")) changed = true;
            ImGui::SetItemTooltip("Output at minimum input.");
            SameLineIfFits(dw * 0.5f);
            ImGui::SetNextItemWidth(dw * 0.5f);
            if (ImGui::DragFloat("##rangeMax", &src.customRangeMax, 0.01f, -1000.f, 1000.f, "Max %.3f")) changed = true;
            ImGui::SetItemTooltip("Output at maximum input.");
            if (src.customRangeMin > src.customRangeMax) {
                ImGui::SameLine();
                ImGui::TextColored(ImVec4(1.f, 0.75f, 0.2f, 1.f), "inverted");
                ImGui::SetItemTooltip("Min > Max: output is inverted.");
            }
        }
    }
}

void InputMapperUI::DrawButtonInputCombo(const char* comboId, SDL_JoystickID instance_id, int& button_index,
                                          int* hat_index, int* hat_mask, InputSource::SensorChannel* sensor_channel,
                                          bool& changed) {
    std::string preview = "None";
    DeviceIcon previewIcon;
    if (instance_id != 0) {
        if (button_index != -1) {
            preview = InputDisplay::SdlButtonName(button_index);
            for (const auto& d : m_DeviceManager.GetDevices())
                if (d.instance_id == instance_id) {
                    preview = ButtonDisplayName(d, button_index);
                    previewIcon = InputLabelProvider::GetButtonLabel(d, button_index).icon;
                    break;
                }
        } else if (hat_index && *hat_index != -1 && hat_mask) {
            preview = "Hat " + std::to_string(*hat_index);
            if (*hat_mask & SDL_HAT_UP) preview += " Up";
            if (*hat_mask & SDL_HAT_DOWN) preview += " Down";
            if (*hat_mask & SDL_HAT_LEFT) preview += " Left";
            if (*hat_mask & SDL_HAT_RIGHT) preview += " Right";
            if (*hat_mask == SDL_HAT_CENTERED) preview += " Centered";
        } else if (sensor_channel && *sensor_channel != SC::None) {
            const char* sn = SensorChannelName(*sensor_channel);
            preview = (sn ? sn : "Sensor");
        }
    }

    ImGui::SetNextItemWidth(-FLT_MIN);
    if (InputDisplay::BeginComboWithIcon(comboId, preview, &previewIcon)) {
        if (ImGui::Selectable("None", button_index == -1 && (!hat_index || *hat_index == -1) &&
                                           (!sensor_channel || *sensor_channel == SC::None))) {
            button_index = -1;
            if (hat_index) *hat_index = -1;
            if (hat_mask) *hat_mask = 0;
            if (sensor_channel) *sensor_channel = SC::None;
            changed = true;
        }
        if (instance_id != 0) {
            const DeviceState* dev = nullptr;
            for (const auto& d : m_DeviceManager.GetDevices())
                if (d.instance_id == instance_id) { dev = &d; break; }
            if (dev && dev->joystick) {
                for (int i = 0; i < dev->num_buttons; ++i) {
                    bool sel = (button_index == i);
                    const InputLabel btnLabel = InputLabelProvider::GetButtonLabel(*dev, i);
                    const bool picked = InputDisplay::SelectableWithIcon(ButtonDisplayName(*dev, i), &btnLabel.icon, sel, i);
                    ImGui::SetItemTooltip("%s", ButtonDisplayTooltip(*dev, i).c_str());
                    if (picked) {
                        button_index = i;
                        if (hat_index) *hat_index = -1;
                        if (hat_mask) *hat_mask = 0;
                        if (sensor_channel) *sensor_channel = SC::None;
                        changed = true;
                    }
                }
                if (hat_index && hat_mask) {
                    for (int i = 0; i < dev->num_hats; ++i) {
                        struct {
                            int mask;
                            const char* name;
                        } dirs[] = {{SDL_HAT_UP, "Up"}, {SDL_HAT_DOWN, "Down"}, {SDL_HAT_LEFT, "Left"}, {SDL_HAT_RIGHT, "Right"}};
                        for (auto& d : dirs) {
                            bool sel = (*hat_index == i && *hat_mask == d.mask);
                            const InputLabel hatLabel = InputLabelProvider::GetHatLabel(*dev, i, static_cast<uint8_t>(d.mask));
                            const bool hatPicked = InputDisplay::SelectableWithIcon(
                                InputDisplay::HatText(InputDisplay::CurrentStyle(), hatLabel.name, i, d.name, hatLabel.sdlName),
                                &hatLabel.icon, sel, 100000 + i * 16 + d.mask);
                            ImGui::SetItemTooltip("%s", InputDisplay::WithMappedFields(
                                InputDisplay::HatTooltip(InputDisplay::CurrentStyle(), hatLabel.name, i, d.name,
                                                         hatLabel.sdlName),
                                dev->instance_id, InputDisplay::InputKind::Hat, i, d.mask).c_str());
                            if (hatPicked) {
                                button_index = -1;
                                *hat_index = i;
                                *hat_mask = d.mask;
                                if (sensor_channel) *sensor_channel = SC::None;
                                changed = true;
                            }
                        }
                    }
                }
                if (sensor_channel && dev->gamepad) {
                    ImGui::Separator();
                    for (const auto& entry : kSensorEntries) {
                        // Only expose boolean sensor channels as digital inputs:
                        // cap-sense touch pads and battery charging state. Gyro,
                        // accel, touchpad position/pressure, and battery level
                        // are all continuous/analog and must not appear here.
                        bool isCap = (entry.channel == SC::LeftStickTouch || entry.channel == SC::RightStickTouch ||
                                      entry.channel == SC::LeftGripTouch || entry.channel == SC::RightGripTouch);
                        bool isCharge = (entry.channel == SC::BatteryCharging);
                        if (!isCap && !isCharge) continue;

                        SDL_GamepadCapSenseType ct = SDL_GAMEPAD_CAPSENSE_LEFT_STICK;
                        if (entry.channel == SC::RightStickTouch) ct = SDL_GAMEPAD_CAPSENSE_RIGHT_STICK;
                        else if (entry.channel == SC::LeftGripTouch) ct = SDL_GAMEPAD_CAPSENSE_LEFT_GRIP;
                        else if (entry.channel == SC::RightGripTouch) ct = SDL_GAMEPAD_CAPSENSE_RIGHT_GRIP;
                        if (isCap && !SDL_GamepadHasCapSense(dev->gamepad, ct)) continue;

                        bool sel = (*sensor_channel == entry.channel);
                        if (ImGui::Selectable(entry.label, sel)) {
                            button_index = -1;
                            if (hat_index) *hat_index = -1;
                            if (hat_mask) *hat_mask = 0;
                            *sensor_channel = entry.channel;
                            changed = true;
                        }
                    }
                }
            }
        } else {
            ImGui::TextDisabled("Select a device first");
        }
        ImGui::EndCombo();
    }
}

namespace {
// Garbage-collects unused toggle states: if a field no longer has any
// mappings in a state-managing mode (Toggle/SetOn/SetOff), its persistent
// state entry is removed to keep the profile clean and prevent ghosting.
void GarbageCollectToggleStates(MappingProfile& profile) {
    std::unordered_set<std::string_view> activeFields;
    for (const auto& dm : profile.digitalMappings)
        if (!dm.target_field_id.empty() && dm.mode != ButtonToDigitalMapping::Mode::Momentary)
            activeFields.insert(dm.target_field_id);
    for (const auto& am : profile.analogToDigitalMappings)
        if (!am.target_field_id.empty() && am.mode != AnalogToDigitalMapping::Mode::Momentary)
            activeFields.insert(am.target_field_id);

    for (auto it = profile.digitalToggleStates.begin(); it != profile.digitalToggleStates.end();) {
        if (activeFields.find(it->first) == activeFields.end()) it = profile.digitalToggleStates.erase(it);
        else ++it;
    }
}
} // namespace

void InputMapperUI::DrawMappingContent() {
    DrawUndoControls();
    ImGui::Separator();
    auto* profilePtr = m_Store.CurrentProfile();
    if (!profilePtr) {
        ImGui::TextDisabled("Select or create a profile above.");
        return;
    }
    MappingProfile& profile = *profilePtr;
    bool changed = false;

    // How inputs are named in the lists below (same setting as in Settings).
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Input names");
    ImGui::SameLine();
    InputDisplay::DrawStyleSwitch("##inputNamesInputPane");

    // -- Active Protocol Selection (top of page) -------------------------------
    bool oscActive = !OSCServer::GetInstance().GetOutputDefinitionId().empty();
    bool oscRunning = OSCServer::GetInstance().IsRunning();
#ifdef ENABLE_WEBSOCKETS
    bool wsActive = !WebSocketServer::GetInstance().GetOutputDefinitionId().empty();
    bool wsRunning = WebSocketServer::GetInstance().IsRunning();
#else
    bool wsActive = false;
    bool wsRunning = false;
#endif
    DrawProtocolViewSelector("##protoview", oscActive, wsActive, oscRunning, wsRunning,
                             "Select which protocol definition to use for mapping and preview.\nOnly one "
                             "definition drives the input mapping at a time.",
                             changed);

    if (m_Store.SelectedProtocolView() == 0) {
        changed |= DrawProtocolDefinitionCombo("OSC Send", profile.oscOutputProtocolId, ProtocolTransport::OSC,
                                                ProtocolDirection::Send);
    } else {
#ifdef ENABLE_WEBSOCKETS
        changed |= DrawProtocolDefinitionCombo("WebSocket Send", profile.wsOutputProtocolId,
                                                ProtocolTransport::WebSocket, ProtocolDirection::Send);
#else
        ImGui::TextDisabled("WebSockets are disabled in this build.");
#endif
    }

    ImGui::Separator();
    ImGui::Text("'%s' Mappings", profile.name.c_str());

    const ProtocolDefinition* outDef = m_Store.GetActiveOutputDefinition();

    ImGui::Spacing();
    DrawAnalogOutputSection(profile, outDef, changed);
    DrawConstantOutputSection(profile, outDef, changed);
    DrawDigitalOutputSection(profile, outDef, changed);
    DrawButtonToAnalogSection(profile, outDef, changed);
    DrawChannelMixSection(profile, outDef, changed);
    DrawAnalogToDigitalSection(profile, outDef, changed);

    ImGui::Spacing();
    ImGui::Separator();

    if (changed) {
        GarbageCollectToggleStates(profile);
        m_Store.SaveProfile(profile);
    }
}

void InputMapperUI::DrawAnalogOutputSection(MappingProfile& profile, const ProtocolDefinition* outDef,
                                             bool& changed) {
    if (outDef) {
        auto analogFields = GetEnabledFields(*outDef, FieldType::AnalogAxis);
        ImGui::TextColored(ImVec4(0.4f, 0.8f, 1.f, 1.f), "Analog Output Channels  (%s)", outDef->name.c_str());
        if (analogFields.empty()) {
            ImGui::TextDisabled("No enabled analog fields in this protocol.");
            return;
        }
        if (ImGui::BeginTable("t_analog", 2,
                              ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg |
                              ImGuiTableFlags_Resizable)) {
            ImGui::TableSetupColumn("Field", ImGuiTableColumnFlags_WidthFixed, 170.f);
            ImGui::TableSetupColumn("Device Axis", ImGuiTableColumnFlags_WidthStretch);
            ImGui::TableHeadersRow();
            std::string currentCategory;
            for (auto& [pf, fd] : analogFields) {
                // Emit a full-width category header row whenever the category changes.
                if (fd->category != currentCategory) {
                    currentCategory = fd->category;
                    ImGui::TableNextRow();
                    ImGui::TableSetColumnIndex(0);
                    ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg0,
                                          ImGui::GetColorU32(ImVec4(0.2f, 0.2f, 0.2f, 1.f)));
                    ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg1,
                                          ImGui::GetColorU32(ImVec4(0.2f, 0.2f, 0.2f, 1.f)));
                    ImGui::TableSetColumnIndex(0);
                    ImGui::TextColored(ImVec4(0.7f, 0.7f, 0.7f, 1.f), "%s", currentCategory.c_str());
                    // Leave column 1 blank - the category label spans visually via the row colour.
                }
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::PushTextWrapPos(0.0f); // wrap at the right edge of this column
                ImGui::Text("%s", fd->label.c_str());
                ImGui::PopTextWrapPos();
                ImGui::SetItemTooltip("OSC: %s\nWS:  %s", pf->oscPath.c_str(), pf->wsKey.c_str());
                ImGui::TableSetColumnIndex(1);
                ImGui::PushID(("a_" + pf->fieldId).c_str());
                DrawAxisCombo(pf->fieldId, profile.outputToInput[pf->fieldId], "##ax",
                              ImGui::GetContentRegionAvail().x, changed);
                ImGui::PopID();
            }
            ImGui::EndTable();
        }
        return;
    }

    ImGui::TextColored(ImVec4(0.8f, 0.8f, 0.4f, 1.f), "Analog Output Channels  (legacy – no protocol selected)");
    if (ImGui::BeginTable("t_legacy", 2,
                          ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg |
                          ImGuiTableFlags_Resizable)) {
        ImGui::TableSetupColumn("Output", ImGuiTableColumnFlags_WidthFixed, 120.f);
        ImGui::TableSetupColumn("Device Axis", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableHeadersRow();
        for (const auto& name : kGenericOutputs) {
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::PushTextWrapPos(0.0f);
            ImGui::Text("%s", name.c_str());
            ImGui::PopTextWrapPos();
            ImGui::TableSetColumnIndex(1);
            ImGui::PushID(name.c_str());
            DrawAxisCombo(name, profile.outputToInput[name], "##ax", ImGui::GetContentRegionAvail().x, changed);
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
}

void InputMapperUI::DrawConstantOutputSection(MappingProfile& profile, const ProtocolDefinition* outDef,
                                               bool& changed) {
    if (!outDef) return; // constants are defined against the active protocol's fields
    auto analogFields = GetEnabledFields(*outDef, FieldType::AnalogAxis);
    auto digitalFields = GetEnabledFields(*outDef, FieldType::DigitalButton);
    if (analogFields.empty() && digitalFields.empty()) return;

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::TextColored(ImVec4(1.f, 0.8f, 0.3f, 1.f), "Constant Outputs  (%s)", outDef->name.c_str());
    ImGui::TextWrapped("Send a fixed value, or a live server/client flag, for a field that has no device input. A "
                       "constant is the base value of the field: axis, button, channel mix and analog-to-digital "
                       "mappings override it.");
    if (ImGui::Button("Add Constant")) {
        profile.constantMappings.push_back({});
        changed = true;
    }

    int toDelete = -1;
    if (ImGui::BeginTable("t_constants", 4, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_Resizable)) {
        // Fixed columns scale with the font, so the System header is never cut off and
        // the Field column keeps most of the width in a narrow window.
        const float fontH = ImGui::GetFontSize();
        ImGui::TableSetupColumn("Field", ImGuiTableColumnFlags_WidthStretch, 4.f);
        ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthFixed, fontH * 6.5f);
        ImGui::TableSetupColumn("System", ImGuiTableColumnFlags_WidthFixed, fontH * 3.6f);
        ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthStretch, 2.2f);
        ImGui::TableHeadersRow();

        for (int i = 0; i < (int)profile.constantMappings.size(); ++i) {
            auto& c = profile.constantMappings[i];
            bool rc = false;
            ImGui::PushID(9000 + i);
            ImGui::TableNextRow();

            // -- Target field: analog and digital fields of the active definition
            ImGui::TableSetColumnIndex(0);
            const FieldDescriptor* targetFd = nullptr;
            std::string targetLabel = c.target_field_id.empty() ? "None" : c.target_field_id;
            for (auto& [pf2, fd2] : analogFields)
                if (pf2->fieldId == c.target_field_id) { targetFd = fd2; targetLabel = fd2->label + "  (analog)"; break; }
            for (auto& [pf2, fd2] : digitalFields)
                if (pf2->fieldId == c.target_field_id) { targetFd = fd2; targetLabel = fd2->label + "  (digital)"; break; }

            ImGui::SetNextItemWidth(-FLT_MIN);
            if (ImGui::BeginCombo("##ctarget", targetLabel.c_str())) {
                if (ImGui::Selectable("None", c.target_field_id.empty())) {
                    c.target_field_id.clear();
                    rc = true;
                }
                if (!analogFields.empty()) {
                    ImGui::SeparatorText("Analog");
                    for (auto& [pf2, fd2] : analogFields) {
                        bool s = c.target_field_id == pf2->fieldId;
                        if (ImGui::Selectable((fd2->label + "##cta" + pf2->fieldId).c_str(), s)) {
                            c.target_field_id = pf2->fieldId;
                            rc = true;
                        }
                        if (s) ImGui::SetItemDefaultFocus();
                    }
                }
                if (!digitalFields.empty()) {
                    ImGui::SeparatorText("Digital");
                    for (auto& [pf2, fd2] : digitalFields) {
                        bool s = c.target_field_id == pf2->fieldId;
                        if (ImGui::Selectable((fd2->label + "##ctd" + pf2->fieldId).c_str(), s)) {
                            c.target_field_id = pf2->fieldId;
                            rc = true;
                        }
                        if (s) ImGui::SetItemDefaultFocus();
                    }
                }
                ImGui::EndCombo();
            }
            ImGui::SetItemTooltip("Output field this constant writes to. Must be enabled in the active definition.");

            // The stored kind follows the field type unless the user chose a
            // System source; this also repairs a hand-edited mismatch.
            const bool targetIsAnalog = targetFd && targetFd->type == FieldType::AnalogAxis;
            const bool targetIsDigital = targetFd && targetFd->type == FieldType::DigitalButton;
            if (targetFd && c.kind != ConstantMapping::Kind::System)
                c.kind = targetIsAnalog ? ConstantMapping::Kind::Analog : ConstantMapping::Kind::Digital;

            // -- Value (or system source)
            ImGui::TableSetColumnIndex(1);
            if (c.kind == ConstantMapping::Kind::System) {
                int sourceIdx = c.system_source == SystemConstantSource::ClientSeen ? 1 : 0;
                const char* sourceNames[] = {"Server running", "Client seen"};
                ImGui::SetNextItemWidth(-FLT_MIN);
                if (ImGui::Combo("##csrc", &sourceIdx, sourceNames, IM_ARRAYSIZE(sourceNames))) {
                    c.system_source = sourceIdx == 1 ? SystemConstantSource::ClientSeen
                                                     : SystemConstantSource::ServerRunning;
                    rc = true;
                }
                ImGui::SetItemTooltip("Server running: true while the OSC or WebSocket server is listening.\n"
                                      "Client seen: true while a client has been heard from recently (cleared by "
                                      "the existing client timeout).\nNeither promises that the host received "
                                      "anything: a UDP sender cannot know.");
            } else if (targetIsDigital) {
                if (ImGui::Checkbox("##cbool", &c.digital_value)) rc = true;
                ImGui::SetItemTooltip("The 0/1 value sent while no device input drives this field.");
            } else {
                ImGui::SetNextItemWidth(-FLT_MIN);
                if (ImGui::DragFloat("##cvalue", &c.analog_value, 0.01f, 0.f, 0.f, "%.4f")) rc = true;
                ImGui::SetItemTooltip("The number sent while no device input drives this field. Drag, or Ctrl+Click "
                                      "to type a value.");
            }

            // -- System flag
            ImGui::TableSetColumnIndex(2);
            bool isSystem = c.kind == ConstantMapping::Kind::System;
            if (ImGui::Checkbox("##csys", &isSystem)) {
                c.kind = isSystem ? ConstantMapping::Kind::System
                                  : (targetIsDigital ? ConstantMapping::Kind::Digital : ConstantMapping::Kind::Analog);
                rc = true;
            }
            ImGui::SetItemTooltip("Send a live connection flag instead of a fixed value.");

            // -- Warnings + delete
            ImGui::TableSetColumnIndex(3);
            bool warned = false;
            if (!c.target_field_id.empty() && !targetFd) {
                ImGui::TextColored(ImVec4(1.f, 0.4f, 0.4f, 1.f), "missing field");
                ImGui::SetItemTooltip("The field is not in the active definition. Pick another one or delete this "
                                      "constant.");
                warned = true;
            } else {
                bool duplicate = false;
                for (int j = 0; j < i && !duplicate; ++j)
                    duplicate = !c.target_field_id.empty() &&
                                profile.constantMappings[j].target_field_id == c.target_field_id;
                if (duplicate) {
                    ImGui::TextColored(ImVec4(1.f, 0.75f, 0.2f, 1.f), "duplicate");
                    ImGui::SetItemTooltip("An earlier constant already targets this field; this one is ignored.");
                    warned = true;
                } else if (ConstantIsShadowed(profile, c.target_field_id)) {
                    ImGui::TextColored(ImVec4(1.f, 0.75f, 0.2f, 1.f), "overridden");
                    ImGui::SetItemTooltip("A device input also writes this field, so the constant is only its base "
                                          "value: the input wins whenever it is active.");
                    warned = true;
                }
            }
            if (warned) SameLineIfFits(ImGui::CalcTextSize("Delete").x + ImGui::GetStyle().FramePadding.x * 2);
            if (ImGui::Button("Delete")) toDelete = i;

            if (rc) changed = true;
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    if (toDelete != -1) {
        profile.constantMappings.erase(profile.constantMappings.begin() + toDelete);
        changed = true;
    }
}

void InputMapperUI::DrawDigitalOutputSection(MappingProfile& profile, const ProtocolDefinition* outDef,
                                              bool& changed) {
    if (!outDef) return;
    auto digitalFields = GetEnabledFields(*outDef, FieldType::DigitalButton);
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::TextColored(ImVec4(0.4f, 1.f, 0.6f, 1.f), "Digital Output Channels  (%s)", outDef->name.c_str());

    if (digitalFields.empty()) {
        ImGui::TextDisabled("No enabled digital fields in this protocol.");
        return;
    }

    ImGui::TextWrapped("Bind device buttons to digital (0/1) output fields. A row lights up while its button is held.");
    if (ImGui::Button("Add Digital Mapping")) {
        profile.digitalMappings.push_back({});
        changed = true;
    }

    int toDelete = -1;
    const float fontH = ImGui::GetFontSize();
    bool tblScrolled = false;
    if (BeginTableMinWidth("t_digital", 5, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_Resizable,
                           fontH * 32.f, tblScrolled)) {
        ImGui::TableSetupColumn("Device", ImGuiTableColumnFlags_WidthStretch, 3.f);
        ImGui::TableSetupColumn("Input", ImGuiTableColumnFlags_WidthFixed, fontH * 4.5f);
        ImGui::TableSetupColumn("Digital Field", ImGuiTableColumnFlags_WidthFixed, fontH * 7.5f);
        ImGui::TableSetupColumn("Mode", ImGuiTableColumnFlags_WidthFixed, fontH * 4.5f);
        ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthStretch, 2.f);
        ImGui::TableHeadersRow();

        for (int i = 0; i < (int)profile.digitalMappings.size(); ++i) {
            auto& dm = profile.digitalMappings[i];
            bool rc = false;
            ImGui::PushID(5000 + i);
            ImGui::TableNextRow();
            HighlightRowIfPressed(dm.instance_id != 0 && IsButtonMappingPressed(dm, m_DeviceManager));

            ImGui::TableSetColumnIndex(0);
            std::string dname = "None";
            for (const auto& d : m_DeviceManager.GetDevices())
                if (d.instance_id == dm.instance_id) { dname = d.name; break; }
            const bool ddUnbound = IsUnbound(dm.device_guid, dm.instance_id);
            if (ddUnbound) dname = UnboundLabel(dm.device_guid);
            ImGui::SetNextItemWidth(-FLT_MIN);
            if (ddUnbound) ImGui::PushStyleColor(ImGuiCol_Text, MatchColor(MatchLevel::None));
            const bool ddOpen = ImGui::BeginCombo("##dd", dname.c_str());
            if (ddUnbound) { ImGui::PopStyleColor(); ImGui::SetItemTooltip("%s", kUnboundTip); }
            if (ddOpen) {
                if (ImGui::Selectable("None", dm.instance_id == 0)) {
                    dm.device_guid = "";
                    dm.instance_id = 0;
                    rc = true;
                }
                for (const auto& d : m_DeviceManager.GetDevices())
                    if (ImGui::Selectable(d.name.c_str(), dm.instance_id == d.instance_id)) {
                        dm.device_guid = DeviceManager::GetDeviceGUIDString(d);
                        dm.instance_id = d.instance_id;
                        rc = true;
                    }
                ImGui::EndCombo();
            }
            ImGui::TableSetColumnIndex(1);
            DrawButtonInputCombo("##db", dm.instance_id, dm.button_index, &dm.hat_index, &dm.hat_mask,
                                 &dm.sensor_channel, rc);

            ImGui::TableSetColumnIndex(2);
            std::string flabel = dm.target_field_id.empty() ? "None" : dm.target_field_id;
            for (auto& [pf2, fd2] : digitalFields)
                if (pf2->fieldId == dm.target_field_id) { flabel = fd2->label; break; }
            ImGui::SetNextItemWidth(-FLT_MIN);
            if (ImGui::BeginCombo("##df", flabel.c_str())) {
                if (ImGui::Selectable("None", dm.target_field_id.empty())) {
                    dm.target_field_id = "";
                    rc = true;
                }
                for (auto& [pf2, fd2] : digitalFields) {
                    bool s = dm.target_field_id == pf2->fieldId;
                    if (ImGui::Selectable(fd2->label.c_str(), s)) {
                        dm.target_field_id = pf2->fieldId;
                        rc = true;
                    }
                    if (s) ImGui::SetItemDefaultFocus();
                }
                ImGui::EndCombo();
            }
            ImGui::TableSetColumnIndex(3);
            const char* modes[] = {"Momentary", "Toggle", "Set On", "Set Off"};
            ImGui::SetNextItemWidth(-FLT_MIN);
            if (ImGui::Combo("##mode", (int*)&dm.mode, modes, IM_ARRAYSIZE(modes))) changed = true;

            ImGui::TableSetColumnIndex(4);
            bool isListening = m_Listener.IsListeningFor(InputBindingListener::Type::Digital, "digital", i);
            if (isListening) {
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.8f, 0.4f, 0.4f, 1.0f));
                if (ImGui::Button("Waiting...")) m_Listener.CancelListening();
                ImGui::PopStyleColor();
                ImGui::SetItemTooltip("Waiting for input... Click to cancel.");
            } else {
                if (ImGui::Button("Bind"))
                    m_Listener.StartListening(InputBindingListener::Type::Digital, "digital", i, m_DeviceManager);
                ImGui::SetItemTooltip("Click to bind a button.");
            }
            SameLineIfFits(ImGui::CalcTextSize("Delete").x + ImGui::GetStyle().FramePadding.x * 2);
            if (ImGui::Button("Delete")) toDelete = i;
            if (rc) changed = true;
            ImGui::PopID();
        }
        EndTableMinWidth(tblScrolled);
    }
    if (toDelete != -1) {
        profile.digitalMappings.erase(profile.digitalMappings.begin() + toDelete);
        changed = true;
    }
}

void InputMapperUI::DrawButtonToAnalogSection(MappingProfile& profile, const ProtocolDefinition* outDef,
                                               bool& changed) {
    ImGui::Spacing();
    ImGui::Separator();
    if (outDef)
        ImGui::TextColored(ImVec4(0.4f, 0.8f, 1.f, 1.f), "Button to Analog Mappings  (%s)", outDef->name.c_str());
    else
        ImGui::TextColored(ImVec4(0.8f, 0.8f, 0.4f, 1.f), "Button to Analog Mappings  (legacy - no protocol selected)");
    ImGui::TextWrapped("Override an analog output with a fixed value when a button is held. A row lights up while its button is held.");
    if (ImGui::Button("Add Mapping")) {
        profile.buttonMappings.push_back({});
        changed = true;
    }

    int bToDelete = -1;
    const float fontH = ImGui::GetFontSize();
    bool tblScrolled = false;
    if (BeginTableMinWidth("t_btn_analog", 6, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_Resizable,
                           fontH * 33.f, tblScrolled)) {
        ImGui::TableSetupColumn("Device", ImGuiTableColumnFlags_WidthStretch, 3.f);
        ImGui::TableSetupColumn("Button", ImGuiTableColumnFlags_WidthFixed, fontH * 4.f);
        ImGui::TableSetupColumn("Target", ImGuiTableColumnFlags_WidthFixed, fontH * 7.5f);
        ImGui::TableSetupColumn("On Val", ImGuiTableColumnFlags_WidthFixed, fontH * 3.f);
        ImGui::TableSetupColumn("Off Val", ImGuiTableColumnFlags_WidthFixed, fontH * 3.f);
        ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthStretch, 2.f);
        ImGui::TableHeadersRow();

        for (int i = 0; i < (int)profile.buttonMappings.size(); ++i) {
            auto& bm = profile.buttonMappings[i];
            bool rc = false;
            ImGui::PushID(1000 + i);
            ImGui::TableNextRow();
            HighlightRowIfPressed(bm.instance_id != 0 && IsButtonMappingPressed(bm, m_DeviceManager));

            ImGui::TableSetColumnIndex(0);
            std::string dname = "None";
            for (const auto& d : m_DeviceManager.GetDevices())
                if (d.instance_id == bm.instance_id) { dname = d.name; break; }
            const bool bdUnbound = IsUnbound(bm.device_guid, bm.instance_id);
            if (bdUnbound) dname = UnboundLabel(bm.device_guid);
            ImGui::SetNextItemWidth(-FLT_MIN);
            if (bdUnbound) ImGui::PushStyleColor(ImGuiCol_Text, MatchColor(MatchLevel::None));
            const bool bdOpen = ImGui::BeginCombo("##bd", dname.c_str());
            if (bdUnbound) { ImGui::PopStyleColor(); ImGui::SetItemTooltip("%s", kUnboundTip); }
            if (bdOpen) {
                if (ImGui::Selectable("None", bm.instance_id == 0)) {
                    bm.device_guid = "";
                    bm.instance_id = 0;
                    rc = true;
                }
                for (const auto& d : m_DeviceManager.GetDevices())
                    if (ImGui::Selectable(d.name.c_str(), bm.instance_id == d.instance_id)) {
                        bm.device_guid = DeviceManager::GetDeviceGUIDString(d);
                        bm.instance_id = d.instance_id;
                        rc = true;
                    }
                ImGui::EndCombo();
            }

            ImGui::TableSetColumnIndex(1);
            DrawButtonInputCombo("##bb", bm.instance_id, bm.button_index, &bm.hat_index, &bm.hat_mask,
                                 &bm.sensor_channel, rc);

            ImGui::TableSetColumnIndex(2);
            std::string tlabel = bm.target_output_name.empty() ? "None" : bm.target_output_name;
            if (outDef)
                for (auto& [pf2, fd2] : GetEnabledFields(*outDef, FieldType::AnalogAxis))
                    if (pf2->fieldId == bm.target_output_name) { tlabel = fd2->label; break; }
            ImGui::SetNextItemWidth(-FLT_MIN);
            if (ImGui::BeginCombo("##bt", tlabel.c_str())) {
                if (ImGui::Selectable("None", bm.target_output_name.empty())) {
                    bm.target_output_name = "";
                    rc = true;
                }
                if (outDef) {
                    for (auto& [pf2, fd2] : GetEnabledFields(*outDef, FieldType::AnalogAxis)) {
                        bool s = bm.target_output_name == pf2->fieldId;
                        if (ImGui::Selectable(fd2->label.c_str(), s)) {
                            bm.target_output_name = pf2->fieldId;
                            rc = true;
                        }
                    }
                } else {
                    for (const auto& name : kGenericOutputs)
                        if (ImGui::Selectable(name.c_str(), bm.target_output_name == name)) {
                            bm.target_output_name = name;
                            rc = true;
                        }
                }
                ImGui::EndCombo();
            }

            ImGui::TableSetColumnIndex(3);
            ImGui::SetNextItemWidth(-FLT_MIN);
            if (ImGui::DragFloat("##bon", &bm.on_value, 0.01f, -1.f, 1.f)) rc = true;
            ImGui::TableSetColumnIndex(4);
            ImGui::SetNextItemWidth(-FLT_MIN);
            if (ImGui::DragFloat("##boff", &bm.off_value, 0.01f, -1.f, 1.f)) rc = true;
            ImGui::TableSetColumnIndex(5);
            bool isListening = m_Listener.IsListeningFor(InputBindingListener::Type::Digital, "button_analog", i);
            if (isListening) {
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.8f, 0.4f, 0.4f, 1.0f));
                if (ImGui::Button("Waiting...")) m_Listener.CancelListening();
                ImGui::PopStyleColor();
                ImGui::SetItemTooltip("Waiting for input... Click to cancel.");
            } else {
                if (ImGui::Button("Bind"))
                    m_Listener.StartListening(InputBindingListener::Type::Digital, "button_analog", i, m_DeviceManager);
                ImGui::SetItemTooltip("Click to bind a button.");
            }
            SameLineIfFits(ImGui::CalcTextSize("Delete").x + ImGui::GetStyle().FramePadding.x * 2);
            if (ImGui::Button("Delete")) bToDelete = i;
            if (rc) changed = true;
            ImGui::PopID();
        }
        EndTableMinWidth(tblScrolled);
    }
    if (bToDelete != -1) {
        profile.buttonMappings.erase(profile.buttonMappings.begin() + bToDelete);
        changed = true;
    }
}

void InputMapperUI::DrawChannelMixSection(MappingProfile& profile, const ProtocolDefinition* outDef,
                                           bool& changed) {
    if (!outDef) return;
    auto analogFields = GetEnabledFields(*outDef, FieldType::AnalogAxis);
    if (analogFields.empty()) return;

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::TextColored(ImVec4(0.4f, 1.f, 0.6f, 1.f), "Channel Mixes  (%s)", outDef->name.c_str());
    ImGui::TextWrapped("Combine multiple analog inputs (with individual weights) into a single analog output "
                        "field. Useful for mixing two pedal axes into one rudder output.");
    if (ImGui::Button("Add Channel Mix")) {
        profile.channelMixes.push_back({});
        changed = true;
    }

    int mixToDelete = -1;
    for (int mi = 0; mi < (int)profile.channelMixes.size(); ++mi) {
        auto& mix = profile.channelMixes[mi];
        bool rc = false;
        ImGui::PushID(8000 + mi);
        ImGui::Spacing();

        // -- Mix header: target field, clamp, delete ------------------
        std::string mixLabel = mix.target_field_id.empty() ? "None" : mix.target_field_id;
        for (auto& [pf2, fd2] : analogFields)
            if (pf2->fieldId == mix.target_field_id) { mixLabel = fd2->label; break; }

        ImGui::SetNextItemWidth(200.f);
        if (ImGui::BeginCombo("##mixField", mixLabel.c_str())) {
            if (ImGui::Selectable("None", mix.target_field_id.empty())) {
                mix.target_field_id = "";
                rc = true;
            }
            for (auto& [pf2, fd2] : analogFields) {
                bool s = mix.target_field_id == pf2->fieldId;
                if (ImGui::Selectable(fd2->label.c_str(), s)) {
                    mix.target_field_id = pf2->fieldId;
                    rc = true;
                }
                if (s) ImGui::SetItemDefaultFocus();
            }
            ImGui::EndCombo();
        }
        ImGui::SetItemTooltip("Output analog field this mix writes to.");
        SameLineIfFits(ImGui::GetFrameHeight() + ImGui::GetStyle().ItemInnerSpacing.x + ImGui::CalcTextSize("Clamp [-1..1]").x);
        if (ImGui::Checkbox("Clamp [-1..1]", &mix.clamp_output)) rc = true;
        ImGui::SetItemTooltip("Clamp the summed output to the [-1, 1] range.");
        SameLineIfFits(ImGui::CalcTextSize("Add Source").x + ImGui::GetStyle().FramePadding.x * 2);
        if (ImGui::Button("Add Source")) {
            mix.sources.push_back({});
            rc = true;
        }
        ImGui::SetItemTooltip("Add another analog source to this mix.");
        SameLineIfFits(ImGui::CalcTextSize("Delete Mix").x + ImGui::GetStyle().FramePadding.x * 2);
        if (ImGui::Button("Delete Mix")) mixToDelete = mi;

        // -- Sources table --------------------------------------------
        if (!mix.sources.empty()) {
            if (ImGui::BeginTable("t_mix_src", 3,
                                   ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_Resizable)) {
                ImGui::TableSetupColumn("Axis Source", ImGuiTableColumnFlags_WidthStretch);
                ImGui::TableSetupColumn("Weight", ImGuiTableColumnFlags_WidthFixed, 150.f);
                ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, 60.f);
                ImGui::TableHeadersRow();

                int srcToDelete = -1;
                for (int si = 0; si < (int)mix.sources.size(); ++si) {
                    auto& ms = mix.sources[si];
                    ImGui::PushID(si);
                    ImGui::TableNextRow();

                    ImGui::TableSetColumnIndex(0);
                    std::string mixSrcId = "__mix_" + std::to_string(mi) + "_" + std::to_string(si);
                    DrawAxisCombo(mixSrcId, ms.source, "##mixax", ImGui::GetContentRegionAvail().x, rc);

                    ImGui::TableSetColumnIndex(1);
                    ImGui::SetNextItemWidth(-FLT_MIN);
                    if (UI::SliderFloat("##mixw", &ms.weight, -2.f, 2.f, "%.2f",
                                         "Weight applied to this source before summing. -1 inverts the axis, 0 "
                                         "mutes it, 1 passes through.\nDrag for -2..2; use the pen button to type "
                                         "any value from -10 to 10.", -10.f, 10.f)) rc = true;

                    ImGui::TableSetColumnIndex(2);
                    if (ImGui::Button("Del")) srcToDelete = si;

                    ImGui::PopID();
                }
                ImGui::EndTable();
                if (srcToDelete != -1) {
                    mix.sources.erase(mix.sources.begin() + srcToDelete);
                    rc = true;
                }
            }

            // Live mix preview bar
            if (!mix.target_field_id.empty()) {
                float sum = 0.f;
                for (const auto& ms : mix.sources) sum += ReadInputSourceValue(ms.source, m_DeviceManager) * ms.weight;
                float clamped = mix.clamp_output ? std::clamp(sum, -1.f, 1.f) : sum;

                float barW = std::min(ImGui::GetContentRegionAvail().x, 400.f);
                ImVec2 bPos = ImGui::GetCursorScreenPos();
                float bH = ImGui::GetFrameHeight() * 0.6f;

                ImDrawList* dl = ImGui::GetWindowDrawList();
                dl->AddRectFilled(bPos, ImVec2(bPos.x + barW, bPos.y + bH), IM_COL32(50, 50, 50, 180), 3.f);

                float cx = bPos.x + barW * 0.5f;
                dl->AddLine(ImVec2(cx, bPos.y), ImVec2(cx, bPos.y + bH), IM_COL32(120, 120, 120, 180), 1.f);

                float frac = std::clamp((clamped + 1.f) * 0.5f, 0.f, 1.f);
                float fillX = bPos.x + barW * frac;
                bool over = !mix.clamp_output && (sum < -1.f || sum > 1.f);
                ImU32 fillCol = over ? IM_COL32(220, 80, 50, 200) : IM_COL32(60, 180, 100, 200);
                if (fillX > cx) dl->AddRectFilled(ImVec2(cx, bPos.y + 1), ImVec2(fillX, bPos.y + bH - 1), fillCol, 2.f);
                else dl->AddRectFilled(ImVec2(fillX, bPos.y + 1), ImVec2(cx, bPos.y + bH - 1), fillCol, 2.f);

                ImGui::Dummy(ImVec2(barW, bH));
                ImGui::SameLine();
                ImGui::SetNextItemWidth(60.f);
                ImGui::Text("%.3f", clamped);
                if (over) {
                    ImGui::SameLine();
                    ImGui::TextColored(ImVec4(1, 0.4f, 0.2f, 1), "(clipped)");
                }
            }
        }

        if (rc) changed = true;
        ImGui::PopID();
    }

    if (mixToDelete != -1) {
        profile.channelMixes.erase(profile.channelMixes.begin() + mixToDelete);
        changed = true;
    }
}

void InputMapperUI::DrawAnalogToDigitalSection(MappingProfile& profile, const ProtocolDefinition* outDef,
                                                bool& changed) {
    if (!outDef) return;
    auto digitalFields = GetEnabledFields(*outDef, FieldType::DigitalButton);
    if (digitalFields.empty()) return;

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Text("Analog to Digital Mappings");
    ImGui::TextWrapped("Drive a digital (0/1) output field from an analog axis or sensor when it crosses a threshold.");
    if (ImGui::Button("Add Analog->Digital Mapping")) {
        profile.analogToDigitalMappings.push_back({});
        changed = true;
    }

    int a2dToDelete = -1;
    const float fontH = ImGui::GetFontSize();
    bool tblScrolled = false;
    if (BeginTableMinWidth("t_a2d", 6, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_Resizable,
                           fontH * 37.f, tblScrolled)) {
        ImGui::TableSetupColumn("Axis Source", ImGuiTableColumnFlags_WidthStretch, 3.f);
        ImGui::TableSetupColumn("Digital Field", ImGuiTableColumnFlags_WidthFixed, fontH * 7.f);
        ImGui::TableSetupColumn("Threshold", ImGuiTableColumnFlags_WidthFixed, fontH * 8.f);
        ImGui::TableSetupColumn("Inv", ImGuiTableColumnFlags_WidthFixed, fontH * 1.8f);
        ImGui::TableSetupColumn("Mode", ImGuiTableColumnFlags_WidthFixed, fontH * 5.f);
        ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthStretch, 2.f);
        ImGui::TableHeadersRow();

        for (int i = 0; i < (int)profile.analogToDigitalMappings.size(); ++i) {
            auto& am = profile.analogToDigitalMappings[i];
            bool rc = false;
            ImGui::PushID(7000 + i);
            ImGui::TableNextRow();

            // Axis source column – DrawAxisCombo's internal Bind is suppressed here;
            // the standalone Bind/Delete column at the end handles binding for this row.
            ImGui::TableSetColumnIndex(0);
            std::string a2dId = "__a2d_" + std::to_string(i);
            DrawAxisCombo(a2dId, am.source, "##a2dax", ImGui::GetContentRegionAvail().x, rc, /*showBind=*/false);

            ImGui::TableSetColumnIndex(1);
            std::string flabel = am.target_field_id.empty() ? "None" : am.target_field_id;
            for (auto& [pf2, fd2] : digitalFields)
                if (pf2->fieldId == am.target_field_id) { flabel = fd2->label; break; }
            ImGui::SetNextItemWidth(-FLT_MIN);
            if (ImGui::BeginCombo("##a2df", flabel.c_str())) {
                if (ImGui::Selectable("None", am.target_field_id.empty())) {
                    am.target_field_id = "";
                    rc = true;
                }
                for (auto& [pf2, fd2] : digitalFields) {
                    bool s = am.target_field_id == pf2->fieldId;
                    if (ImGui::Selectable(fd2->label.c_str(), s)) {
                        am.target_field_id = pf2->fieldId;
                        rc = true;
                    }
                    if (s) ImGui::SetItemDefaultFocus();
                }
                ImGui::EndCombo();
            }

            // Threshold column: SliderFloat with live input bar + threshold marker on foreground draw list
            ImGui::TableSetColumnIndex(2);
            {
                bool hasSrc = (am.source.instance_id != 0) &&
                              (am.source.axisIndex != -1 || am.source.sensorChannel != SC::None);
                float liveVal = hasSrc ? ReadInputSourceValue(am.source, m_DeviceManager) : 0.f;

                ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
                // Deliberately left as a plain ImGui::SliderFloat rather than
                // UI::SliderFloat: the live-input bar and threshold marker
                // below are drawn directly onto this slider's rect via
                // GetItemRectMin()/Max(), which would instead capture the
                // pen button's (much smaller) rect if this went through the
                // wrapper. Ctrl+Click still works here for manual entry.
                if (ImGui::SliderFloat("##a2dthr", &am.threshold, -1.f, 1.f, "Thr: %.2f")) rc = true;
                ImGui::SetItemTooltip("Activates past this value.\nGreen bar = live input.");

                ImVec2 rMin = ImGui::GetItemRectMin();
                ImVec2 rMax = ImGui::GetItemRectMax();
                float w = rMax.x - rMin.x;
                ImDrawList* fg = ImGui::GetForegroundDrawList();

                float fillFrac = std::clamp((liveVal + 1.f) * 0.5f, 0.f, 1.f);
                ImU32 barCol = hasSrc ? IM_COL32(50, 200, 80, 110) : IM_COL32(80, 80, 80, 60);
                fg->AddRectFilled(rMin, ImVec2(rMin.x + w * fillFrac, rMax.y), barCol, 2.f);

                float thrFrac = std::clamp((am.threshold + 1.f) * 0.5f, 0.f, 1.f);
                float thrX = rMin.x + w * thrFrac;
                ImU32 thrCol = am.invert_threshold ? IM_COL32(255, 90, 60, 230) : IM_COL32(255, 220, 50, 230);
                fg->AddLine(ImVec2(thrX, rMin.y + 1.f), ImVec2(thrX, rMax.y - 1.f), thrCol, 2.f);
            }

            ImGui::TableSetColumnIndex(3);
            if (ImGui::Checkbox("##a2dinv", &am.invert_threshold)) rc = true;
            ImGui::SetItemTooltip("Active when value is BELOW threshold instead of above.");

            ImGui::TableSetColumnIndex(4);
            {
                const char* a2dModes[] = {"Momentary", "Toggle", "Set On", "Set Off"};
                ImGui::SetNextItemWidth(-FLT_MIN);
                if (ImGui::Combo("##a2dmode", (int*)&am.mode, a2dModes, IM_ARRAYSIZE(a2dModes))) rc = true;
            }

            ImGui::TableSetColumnIndex(5);
            {
                bool isListeningA2D = m_Listener.IsListeningFor(InputBindingListener::Type::Axis, a2dId);
                if (isListeningA2D) {
                    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.8f, 0.4f, 0.4f, 1.0f));
                    if (ImGui::Button("Waiting...")) m_Listener.CancelListening();
                    ImGui::PopStyleColor();
                    ImGui::SetItemTooltip("Waiting for input... Click to cancel.");
                } else {
                    if (ImGui::Button("Bind"))
                        m_Listener.StartListening(InputBindingListener::Type::Axis, a2dId, -1, m_DeviceManager);
                    ImGui::SetItemTooltip("Click to bind an analog axis.");
                }
                SameLineIfFits(ImGui::CalcTextSize("Delete").x + ImGui::GetStyle().FramePadding.x * 2);
                if (ImGui::Button("Delete")) a2dToDelete = i;
            }

            if (rc) changed = true;
            ImGui::PopID();
        }
        EndTableMinWidth(tblScrolled);
    }
    if (a2dToDelete != -1) {
        profile.analogToDigitalMappings.erase(profile.analogToDigitalMappings.begin() + a2dToDelete);
        changed = true;
    }
}

} // namespace InputMapping