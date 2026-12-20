#include "Network/NetworkDebugIndex.h"
#include "Network/HapticFieldTable.h"
#include "Protocols/ProtocolRegistry.h"

namespace NetDebug {

namespace {

IndexedPath Info(bool active, bool haptic, std::string reason) {
    IndexedPath p;
    p.active = active;
    p.haptic = haptic;
    p.reason = std::move(reason);
    return p;
}

const ProtocolField* FindField(const ProtocolDefinition* def, const char* fieldId) {
    if (!def) return nullptr;
    for (const auto& f : def->fields)
        if (f.fieldId == fieldId) return &f;
    return nullptr;
}

std::string DefLabel(const ProtocolDefinition& d) {
    return "definition \"" + d.name + "\"";
}

// Same rule as OSCServer::RebuildInputHandlersFor: the definition's path and
// enabled flag win; a field the definition does not mention keeps the default.
void AddOscHaptics(PathIndex& idx, const ProtocolDefinition* def) {
    for (const auto& e : HapticFieldTable::kEntries) {
        std::string path = e.path;
        bool enabled = true;
        const ProtocolField* f = FindField(def, e.fieldId);
        if (f) {
            enabled = f->enabled;
            if (!f->oscPath.empty()) path = f->oscPath;
        }
        const std::string what = std::string("haptic ") + e.fieldId + (e.legacy ? " (legacy layout)" : "");
        if (enabled) {
            idx.Add(Transport::Osc, path, Info(true, true, what));
            if (path != e.path)
                idx.Add(Transport::Osc, e.path,
                        Info(false, true, std::string("default path of ") + what + ", replaced by " + path +
                                              " in " + DefLabel(*def)));
        } else {
            idx.Add(Transport::Osc, path, Info(false, true, what + " is disabled in " + DefLabel(*def)));
        }
    }
}

void AddWsHaptics(PathIndex& idx) {
    for (const auto& e : HapticFieldTable::kEntries) {
        std::string key = e.wsEffect;
        if (e.wsEffectType) key += std::string("/") + e.wsEffectType;
        idx.Add(Transport::WebSocket, key, Info(true, true, std::string("haptic ") + e.wsEffect +
                                                               (e.wsEffectType ? std::string(" ") + e.wsEffectType : "")));
    }
}

} // namespace

PathIndex BuildPathIndex(const std::string& oscInputDefinitionId,
                         const std::string& wsInputDefinitionId,
                         const std::vector<int>& hapticTargetIds) {
    PathIndex idx;
    idx.SetHapticTargets(std::set<int>(hapticTargetIds.begin(), hapticTargetIds.end()));

    ProtocolRegistry& reg = ProtocolRegistry::GetInstance();
    const ProtocolDefinition* oscDef = oscInputDefinitionId.empty() ? nullptr : reg.FindById(oscInputDefinitionId);

    AddOscHaptics(idx, oscDef);
    AddWsHaptics(idx);

    // Fields of the active receive definitions are handled; fields of every other
    // saved definition are known but not in use.
    for (const ProtocolDefinition& d : reg.GetDefinitions()) {
        const bool isOsc = (d.transport == ProtocolTransport::OSC);
        const bool activeIn = isOsc ? (d.id == oscInputDefinitionId) : (d.id == wsInputDefinitionId);
        for (const ProtocolField& f : d.fields) {
            const std::string& name = isOsc ? f.oscPath : f.wsKey;
            if (name.empty()) continue;
            std::string reason = "field " + f.fieldId + " of " + DefLabel(d);
            bool active = activeIn && f.enabled && d.direction == ProtocolDirection::Receive;
            if (!active) {
                if (activeIn && !f.enabled)                      reason += ", disabled";
                else if (d.direction == ProtocolDirection::Send) reason += ", an output path (sent, not received)";
                else                                              reason += ", not active";
            }
            idx.Add(isOsc ? Transport::Osc : Transport::WebSocket, name, Info(active, false, std::move(reason)));
        }
    }

    // Catalog defaults the active definition does not enable.
    for (const FieldDescriptor& fd : reg.GetInputFields()) {
        if (!fd.defaultOscPath.empty())
            idx.Add(Transport::Osc, fd.defaultOscPath, Info(false, false, "catalog field " + fd.id + ", not enabled"));
        if (!fd.defaultWsKey.empty())
            idx.Add(Transport::WebSocket, fd.defaultWsKey, Info(false, false, "catalog field " + fd.id + ", not enabled"));
    }
    return idx;
}

} // namespace NetDebug
