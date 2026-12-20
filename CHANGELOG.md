# Changelog

## 0.14.0 (2026-12-20)

### Added
- Undo and redo for mappings, haptic targets, protocol selection and the protocol editor (`Ctrl+Z`, `Ctrl+Y` or `Ctrl+Shift+Z`; `Cmd` on macOS).
- Portable mapping profiles, with profile import and export, `Auto-map`, `Re-point` and a `Not found` label for missing devices.
- Constant outputs, including live connection flags.
- Editable field and category catalog, with ordering and reset to defaults.
- Haptic command reference, and a Diagnostics page for OSC and WebSocket.
- Input display styles (Icon, Mapping name, SDL name) with tooltips.
- Application icon.
- Test coverage reports for SonarQube (`ENABLE_COVERAGE` and the `coverage` target, with `sonar-project.properties` pointing at the reports).
- Close to tray and Start minimized, with tray switches for the OSC and WebSocket servers.
- Tray notification when a compatible device connects or disconnects, with a Settings toggle (Linux and Windows; macOS has no backend yet).
- `Resonite OSC Gamepad` protocol and template, and four portable example mappings for it (Xbox, Steam Controller, HID guitar, Legacy guitar), converted from 0.9.0.
- The rows of the Digital Output and Button to Analog tables on the Input page light up while their button is held, so a press shows which mappings it feeds.
- arm64 builds: Linux (Ubuntu and Fedora tarballs, AppImage, Flatpak) and Windows. The macOS build is Apple Silicon. Arch Linux stays x86_64 only (no official arm64 image). The Windows arm64 build is experimental until it has built successfully once.
- The haptic command reference notes that Wii rumble is faked by rapidly switching it on and off, so Bluetooth timing makes it inconsistent.

### Changed
- The Settings page is grouped under headings (Appearance, Window and tray, Devices and input, Files and folders), then Performance and (on Linux) Troubleshooting.
- The tray's OSC and WebSocket entries are checkbox glyphs (☑ ☐) that line up with the other entries.

### Fixed
- An exported profile now carries the protocol definitions it uses, and importing it installs them and points the profile at them. Before, the file only named them, so a profile shared to another PC pointed at protocols that did not exist there. An imported definition never overwrites one you already have: the same definition is reused, a different one under the same id is added as a renamed copy.
- Showing the window from the tray no longer resets it: a maximized (or fullscreen) window comes back maximized (or fullscreen), a normal window keeps its size and position. `SDL_RestoreWindow` was called on every show, which un-maximizes a maximized window; it is now only called for a minimized one.
- Choosing `None` as a protocol now reaches the server, so a later save no longer restores the old one.

### Limits
- 0.13.0 can open profiles saved by 0.14.0, but saving them there drops the new settings (constant outputs, portable, auto-map and device match data).
- Creating, renaming, deleting and importing profiles cannot be undone.
- Network settings, application settings, templates, presets and backups have no undo.
- The tray menu closes after a click on a server checkbox, SDL's tray cannot keep a menu open. The device notification has no macOS backend yet.
- The narrow window and UI scale check of the Input page moved to the next version.

Entries below are condensed from the [GitHub releases](https://github.com/marsmaantje/InputBridge/releases), with their publication dates.

## 0.13.0 (2026-11-07)

### Added
- 3Dconnexion 6-DOF devices (SpaceMouse, SpaceNavigator and others), with a Settings toggle, device icon and Linux permission fix.

### Changed
- **Breaking:** `steamlink.json` now uses Steam Link's native OSC paths and grew from 22 to 85 fields. Mappings to the old fields need re-binding.
- Battery polling moved to `BatteryMonitor`, which replaces the battery interval functions on `DeviceManager`.

### Fixed
- The 3Dconnexion setting was ignored at startup.
- Linux udev installer errors: false "cancelled" message, lost exec bit, missing `plugdev` group.
- Theme tab colors, and reading of device GUID strings.

## 0.12.0 (2026-09-16)

### Added
- Wii Remote and Remote Plus, Nunchuk, Classic Controller, Guitar Hero controllers and Balance Board over raw HID.
- Linux permission fix and diagnostics for Wii devices.
- Editable slider control and per-device Wii Remote settings.

### Changed
- uWebSockets and its bundled dependency pinned to tested versions.

### Removed
- **Breaking:** the steering wheel RPM LED subsystem.

## 0.11.0 (2026-07-11)

### Added
- DualSense adaptive triggers and Xbox impulse triggers over OSC and WebSocket.
- Customizable OSC paths, and OSC message logging options.

### Changed
- **Breaking:** Input/Output protocol terms renamed to Send/Receive, and OSC paths restructured. Custom protocol definitions may need migration.
- Protocol editor controls, protocol import and export, and dependencies.

### Fixed
- Protocol export field names, OSC server restart after profile changes, and adaptive trigger and editor issues.

## 0.10.1 (2026-07-04)

### Added
- Project Babble and Steam Link protocol definitions, custom ranges for analog outputs, and category titles on the Input page.

### Changed
- Presets and templates merged, VRChat definitions expanded, Resonite theme borders made clearer.
- Flatpak runtime 25.08, macOS resource bundling and CI smoke tests.

### Fixed
- Crash when opening the Input page.
- OSC server restart button, with automatic restart on profile change.

## 0.10.0 (2026-06-27)

### Added
- Experimental analog-to-digital mapping and channel mixing.
- Controller-aware icons and input labels (Kenney Input Prompts).
- Buttons in Settings to open configuration folders.

### Changed
- Deadzone limit raised from 0.5 to 1.0, with indicators.
- `InputMapper` split into smaller, testable parts.

### Fixed
- Digital mappings sticking after a device disconnected.

## 0.9.2 (2026-06-14)

### Added
- Experimental haptics keep-alive, live updates in the haptic test UI, and steering wheel rumble there.

### Changed
- OSC path layout and validation, device names and logging.

### Fixed
- Binding of analog inputs.

## 0.9.1 (2026-06-06)

### Added
- Hiding of fields and categories, custom field editing and duplication, and experimental undo and redo in the protocol editor.

### Changed
- Protocol import validation and editor layout.

### Fixed
- Window resize crash at small widths, custom field import and export, and duplicate catalog entries.

## 0.9.0 (2026-06-03)

### Added
- Gyro and accelerometer support with a manual reset button.
- Steam Controller rumble.

### Changed
- Battery level handling and sensor display updates.

## 0.8.3 (2026-05-24)

### Fixed
- Hat input to analog mapping.

## 0.8.2 (2026-05-16)

### Added
- Experimental haptics dispatcher.

### Changed
- SDL, Dear ImGui, nlohmann/json and uWebSockets updated.

### Fixed
- Background handling of haptic tasks, and possible deadlocks.

## 0.8.1 (2026-05-07)

### Changed
- Haptic effect handling.

### Fixed
- Button binding.

## 0.8.0 (2026-03-21)

- First public beta.
