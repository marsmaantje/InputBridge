#pragma once

#include <vector>

namespace HapticReferencePanel {

/// Draws the "Command reference" section of the Output pane: one row per OSC
/// haptic command from HapticFieldTable.h with path, type string, argument
/// names, WebSocket effect name and a button that copies an example message.
/// @param receivePort    port the OSC server listens on (used in the example)
/// @param virtualIds     virtual device ids of the configured haptic targets
///                       (the first argument of every command)
void Draw(int receivePort, const std::vector<int>& virtualIds);

} // namespace HapticReferencePanel
