#pragma once

class InputMapper;

/// "Diagnostics" sidebar page. Holds the outbound output preview (what the active
/// profile would send right now), moved here from the bottom of the Input page.
namespace DiagnosticsPanel {
void Draw(InputMapper& inputMapper);
}
