#pragma once

#include "Network/PathClassifier.h"
#include <string>
#include <vector>

namespace NetDebug {

/// Builds the lookup index for ClassifyReceived() from the haptic table and the
/// saved protocol definitions (ProtocolRegistry). Cheap enough to run every few
/// hundred milliseconds from the UI thread; the page rebuilds it on a timer.
/// @param oscInputDefinitionId id of the OSC receive definition the server uses ("" = built-in defaults)
/// @param wsInputDefinitionId  id of the WebSocket receive definition in use ("" = none)
/// @param hapticTargetIds      virtual ids of the configured haptic targets
PathIndex BuildPathIndex(const std::string& oscInputDefinitionId,
                         const std::string& wsInputDefinitionId,
                         const std::vector<int>& hapticTargetIds);

} // namespace NetDebug
