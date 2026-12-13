#include "UI/DiagnosticsPanel.h"
#include "Mappers/InputMapper.h"
#include "Network/OSCServer.h"
#include "Network/WebSocketServer.h"
#include "Protocols/ProtocolRegistry.h"

#include "imgui.h"
#include <string>

namespace {

std::string DefinitionName(const std::string& id) {
    if (id.empty()) return "built-in defaults";
    const ProtocolDefinition* d = ProtocolRegistry::GetInstance().FindById(id);
    return d ? d->name : "missing definition (" + id + ")";
}

} // namespace

void DiagnosticsPanel::Draw(InputMapper& inputMapper) {
    ImGui::TextUnformatted("Output preview");
    ImGui::TextWrapped("What the active mapping profile would send right now. Reading this page never changes toggle "
                       "or edge state, so it can stay open while you play.");
    ImGui::Spacing();

    const int view = inputMapper.GetSelectedProtocolView();
    const std::string outName = inputMapper.GetActiveOutputDefinitionName();

    ImGui::Text("Protocol view: %s", view == 0 ? "OSC" : "WebSocket");
    ImGui::SameLine();
    ImGui::TextDisabled("(change it with the protocol selector on the Input page)");
    ImGui::Text("Output definition: %s", outName.empty() ? "none selected" : outName.c_str());

    ImGui::Text("OSC server sends with: %s", DefinitionName(OSCServer::GetInstance().GetOutputDefinitionId()).c_str());
    ImGui::Text("WebSocket server sends with: %s",
                DefinitionName(WebSocketServer::GetInstance().GetOutputDefinitionId()).c_str());

    ImGui::Separator();
    ImGui::TextWrapped("%s", inputMapper.GetOutputPreview().c_str());
}
