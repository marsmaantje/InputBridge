#pragma once

#include <vector>

class PreferencesManager;

/// "Diagnostics" sidebar page: every OSC and WebSocket message the app sends or
/// receives, one row per (client, path) with the values updating in place, in
/// four tabs: OSC send, OSC receive, WebSocket send and WebSocket receive.
/// Received rows are marked active / inactive / unknown (colour AND a text badge).
namespace DiagnosticsPanel {

/// Call once per frame from the sidebar, with whether the page is on screen.
/// Switches the capture on while the page is visible (and in the background when
/// the "keep capturing" option is set) so that sending costs nothing otherwise.
void Tick(bool pageVisible, PreferencesManager& prefs);

/// Draws the page. hapticTargetIds are the virtual ids of the configured targets.
void Draw(PreferencesManager& prefs, const std::vector<int>& hapticTargetIds);

} // namespace DiagnosticsPanel
