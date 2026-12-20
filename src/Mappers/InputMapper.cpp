#include "InputMapper.h"

#include "InputMapping/MappedFields.h"
#include "Network/OSCServer.h"
#include "Network/WebSocketServer.h"
#include "Protocols/ProtocolDefinition.h"
#include "UI/InputDisplayStyle.h"

std::unique_ptr<InputMapper> InputMapper::s_Instance;

InputMapper& InputMapper::GetInstance() { return *s_Instance; }

void InputMapper::Init(const DeviceManager& deviceManager) {
    if (!s_Instance) s_Instance.reset(new InputMapper(deviceManager));
}

void InputMapper::Shutdown() { s_Instance.reset(); }

InputMapper::InputMapper(const DeviceManager& dm)
    : m_DeviceManager(dm), m_Store(dm), m_UI(dm, m_Store, m_Listener, m_Updater) {
    // Input tooltips list the fields of the active protocol that an input feeds.
    InputDisplay::MappedFieldsHook() = [this](unsigned instanceId, InputDisplay::InputKind kind, int index,
                                              int hatMask) {
        std::string lines;
        const auto* profile = m_Store.CurrentProfile();
        if (!profile) return lines;
        const auto* outDef = m_Store.GetActiveOutputDefinition();
        for (const auto& id :
             InputMapping::FindMappedFields(*profile, instanceId, kind, index, hatMask)) {
            std::string name = id; // legacy mapping: the output name itself
            if (outDef) {
                name.clear(); // ids left over from other protocols are not sent
                for (const auto& f : outDef->fields)
                    if (f.fieldId == id && f.enabled)
                        name = m_Store.SelectedProtocolView() == 0 ? f.oscPath : f.wsKey;
            }
            if (name.empty()) continue;
            if (!lines.empty()) lines += "\n";
            lines += name;
        }
        return lines;
    };

    auto stopping = [this](bool webSocket) {
        if (const auto* profile = m_Store.CurrentProfile()) m_Updater.SendServerStopping(*profile, webSocket);
    };
    OSCServer::GetInstance().SetStoppingHook([stopping] { stopping(false); });
#ifdef ENABLE_WEBSOCKETS
    WebSocketServer::GetInstance().SetStoppingHook([stopping] { stopping(true); });
#endif
}

InputMapper::~InputMapper() {
    InputDisplay::MappedFieldsHook() = nullptr;
    OSCServer::GetInstance().SetStoppingHook(nullptr);
#ifdef ENABLE_WEBSOCKETS
    WebSocketServer::GetInstance().SetStoppingHook(nullptr);
#endif
}

bool InputMapper::Update(bool dynamic_rate) {
    auto* profile = m_Store.CurrentProfile();
    if (!profile) return false;

    // Ensure mappings reflect the current hardware session instance IDs.
    m_Store.HandleDeviceConnectionChange();

    const auto* outDef = m_Store.GetActiveOutputDefinition();
    return m_Updater.Update(*profile, outDef, m_Store.SelectedProtocolView(), m_DeviceManager, kGenericOutputs,
                             dynamic_rate);
}

std::string InputMapper::GetOutputPreview() {
    const auto* profile = m_Store.CurrentProfile();
    if (!profile) return "No active profile selected.";

    const auto* outDef = m_Store.GetActiveOutputDefinition();
    return m_Updater.GetOutputPreview(*profile, outDef, m_Store.SelectedProtocolView(), m_DeviceManager,
                                       kGenericOutputs);
}
