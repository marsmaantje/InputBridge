# InputBridge

[![Build Status](https://github.com/marsmaantje/InputBridge/actions/workflows/build.yml/badge.svg)](https://github.com/marsmaantje/InputBridge/actions/workflows/build.yml)

InputBridge reads joystick, gamepad, steering wheel, and flight stick input and streams it over **OSC** and **WebSocket** to any receiving application. It also accepts haptic commands back - rumble, force feedback, adaptive triggers - and dispatches them to connected devices in real time.

![InputBridge screenshot](docs/0.12.0_InputBridge_device_screen_merged.png)

---

## Supported Devices

| Device                      | Input Features                                                            | Haptic Features                                                                    |
| --------------------------- | ------------------------------------------------------------------------- | ---------------------------------------------------------------------------------- |
| Generic Gamepad             | Axes, buttons, gyro, accelerometer, touchpad                              | Rumble (low / high frequency)                                                      |
| Steam Controller (V1 & V2)  | Axes, buttons, dual touchpads, gyro, accelerometer, capacitive grip/stick | Touchpad haptics (raw HID), rumble                                                 |
| Nintendo Joy-Con (L/R pair) | Axes, buttons, independent per-side gyro & accelerometer                  | Rumble                                                                             |
| Sony DualSense (PS5)        | Axes, buttons, touchpad (2-finger), gyro, accelerometer                   | Rumble, LED control - USB & Bluetooth                                              |
| Wii Remote / Remote Plus, Balance Board | Buttons, accelerometer, 4-point IR camera, Nunchuk & Classic Controller extension inputs, Balance Board per-sensor and total weight with center of gravity, battery | Rumble (in-app test panel; not yet dispatched over OSC/WebSocket) |
| 3Dconnexion SpaceMouse / SpaceNavigator | 6-DOF translation + rotation axes, buttons, battery (wireless) | None (read-only; coexists with 3DxWare / spacenavd) |
| Steering Wheel              | Axes, buttons                                                             | Constant force, periodic, condition effects (Spring / Damper / Inertia / Friction) |
| Flight Stick / Throttle     | Axes, buttons                                                             | Constant force, periodic, condition on both pitch and roll axes                    |

---

## Quick Start

1. **Download** the latest build for your platform from [Releases](../../releases). Windows, Ubuntu, Fedora, AppImage and Flatpak builds come in x86_64 and arm64 (the `-arm64` files); the macOS build is Apple Silicon (arm64).
2. **Connect** your controller - it appears in the **Devices** tab automatically with matching hardware icons and optional controller-specific input labels.
3. **Create a protocol** in the **Protocols** tab (or import a template from `protocols/templates/`).
4. **Configure inputs** in the **Input** tab - map analog, digital, sensor, analog-to-digital, and channel-mixed inputs to protocol fields.
5. **Start the server** in the **Network** tab and select your output protocol.

See the [Wiki](../../wiki) for a full step-by-step guide and reference documentation.

> **Linux + Wii Remote/Balance Board (Bluetooth dongle) or 3Dconnexion devices:** if the device doesn't show up or fails to open, InputBridge will show a **Fix permissions** button that runs the udev install script for you through a polkit prompt, no terminal needed. To do it manually instead, run `sudo ./packaging/linux/install-udev-rules.sh` for Wii devices, or `sudo ./packaging/linux/install-udev-rules.sh --3dconnexion` for SpaceMouse/SpaceNavigator devices (or use the copy under `share/inputbridge/udev/` if you installed a package), then replug the device if it isn't picked up within a few seconds. The two rules are installed independently. See [`packaging/linux/README.md`](packaging/linux/README.md) for details.

---

## Features

* **Analog-to-Digital Mapping** - Experimental mapping editor allows converting analog inputs into digital button outputs using configurable thresholds. Includes live threshold progress previews, protocol integration, OSC output support, field usage validation, and profile persistence.
* **Advanced Channel Mixing** - Experimental analog channel mixing system supporting full-range and half-range inputs, live output previews, protocol preview integration, and real-time value visualization.
* **Constant Outputs** - send a fixed number or a fixed 0/1 value for any field that has no device input, or a live connection flag (`server_running`, `client_seen`). A constant is the field's base value, so real input overrides it and it comes back when the input is released.
* **Enhanced Deadzone Controls** - Deadzone limit expanded to `1.0` with dedicated deadzone indicator markers, improved analog value visualization, and separate dual-direction and single-direction value bars where appropriate.
* **Kenney Input Prompts Integration** - Integrated Kenney Input Prompts icon font (v1.5) provides controller-aware device, button, axis, and input icons throughout the UI. Includes configurable toggles for device icons and icon-based input labels.
* **Gyro, Accelerometer & Touchpad Mapping** - map gyroscope rates, accelerometer axes, and touchpad position/pressure directly to output protocol fields, just like regular axes. Split L/R sensors on Joy-Con and Steam Controller are each independently mappable.
* **Battery Level Output** - battery percentage and charging state are available as mappable analog sources for any connected device, including separate Left Joy-Con battery for split pairs and wireless 3Dconnexion devices.
* **Wii Remote & Balance Board Support** - talks to Wii Remotes, Wii Remote Plus, Nunchuk, Classic Controller, and Balance Boards directly over raw HID rather than SDL's built-in Wii driver, so IR camera data, extension controller inputs, and full Balance Board weight sensing all show up as regular mappable inputs alongside your other devices. Pair via your OS's Bluetooth settings; on Linux, InputBridge offers a one-click hidraw permission fix if the device doesn't open.
* **System Tray** - Settings has **Close to tray** (the close button hides the window to the tray) and **Start minimized**. The tray menu has Show/Hide, ☑/☐ entries for the OSC and WebSocket servers, a status line and Quit (a click closes the menu, the system tray API cannot keep it open). While the tray icon exists, a desktop notification tells you when a compatible device connects or disconnects (Settings: `Notify when devices connect or disconnect`, on by default; Linux needs `gdbus` or `notify-send`, Windows shows it as a toast through the notification area, macOS has none yet). Mappings and servers keep running while the window is hidden. If the desktop has no tray (GNOME needs the AppIndicator extension), the options report it and InputBridge closes and starts as usual.
* **3Dconnexion Support** - SpaceNavigator, SpaceExplorer, SpaceMouse and other 6-DOF devices are read passively over shared HID and bridged to mappable virtual joysticks. Never writes to or exclusively opens the device, so an installed 3DxWare/spacenavd keeps working. Toggle in Settings (**3Dconnexion Device Support**). On Linux, InputBridge offers a one-click hidraw permission fix for these devices too. See [`src/Devices/SpaceMouse/README.md`](src/Devices/SpaceMouse/README.md).
* **Protocol Editor** - define exactly which fields to send, with custom OSC paths and WebSocket keys. Import, export, duplicate, and version-control protocol files.
* **Mapping Profiles** - multiple named profiles, each with independent analog mappings, digital mappings, analog-to-digital mappings, channel mixes, constant outputs, server settings, and protocol selections.
* **Virtual Devices** - create simulated joysticks to test protocols without real hardware.
* **Undo / Redo** - 50 steps for mapping profiles and for protocol editing (`Ctrl+Z`, `Ctrl+Y` or `Ctrl+Shift+Z`; `Cmd` on macOS). Creating, renaming, deleting and importing profiles cannot be undone.
* **Backup Manager** - automatic timestamped backups before every destructive change.
* **Debug Log** - built-in SDL log viewer with level filtering and auto-scroll, accessible from the sidebar.
* **Themes** - VRChat, Resonite, Cyberpunk 2077, and custom JSON themes.

---

## Network

### OSC Server

Sends analog, digital, sensor, battery, analog-to-digital, channel-mixed and constant data over UDP. Defaults: send `127.0.0.1:9066`, receive `9068`.

Incoming haptic commands (default paths; each can be changed in the Protocols editor). The first argument is always the virtual device id, and the `slot` argument is required wherever it is listed:

```text
/haptic/rumble          iiffi      id, slot, low_freq, high_freq, duration_ms
/haptic/constant        iifi       id, slot, strength, duration_ms
/haptic/periodic        iiififfii  id, slot, wave_type, strength, period, magnitude, offset, phase, duration_ms
/haptic/condition       iiiffffffi id, slot, ctype, right_sat, left_sat, right_coeff, left_coeff, deadband, center, duration_ms
/haptic/gain            ii         id, gain (0-100)
/haptic/xbox/trigger    iiii       id, left_intensity, right_intensity, duration_ms
```

Subchannel paths (`/haptic/rumble/0`, `/haptic/rumble/1`, ... for rumble, constant, periodic and condition) give each slot its own path for hosts like Resonite that allow only one message per path per frame. The arguments are the same as on the fixed path, including `slot`, which is the value that is used. `/haptic/gain` has no subchannel form.

DualSense adaptive triggers use `/haptic/dualsense/trigger/{left|right}/{feedback|weapon|vibration|slope_feedback|multi_position_feedback|multi_position_vibration|bow|galloping|machine|off}`, each with its own argument list.

The complete list, with argument names and the WebSocket `effect` names, is in [docs/Haptic_Reference.md](docs/Haptic_Reference.md). It is generated from `src/Network/HapticFieldTable.h`, and the same table is shown in the Output pane.

### WebSocket Server

Accepts JSON haptic commands on port `4269` (default):

```json
{ "device": 1, "type": "gamepad", "effect": "rumble",
  "params": { "large_magnitude": 0.8, "small_magnitude": 0.2, "duration_ms": 500 } }
```

Supported types: `gamepad` (rumble, dualsense_trigger), `steering_wheel` / `flight_stick` (constant, periodic, condition, gain), `wheel` (led_rpm).

---

## Sharing a Mapping

A mapping profile is one `.json` file. On the **Profiles** page, **Export...** writes the whole profile (every mapping, channel mix, constant, haptic target and server setting) and **Import...** adds one from a file. **Make portable** (on by default when exporting) marks the copy portable and leaves out what belongs to one PC: the Wii Remote hash in a device ID and the OSC host.

A binding stores the ID of the device it was made with. A portable profile can also use another device of the same model (a PS4 pad over USB or Bluetooth, on any PC), or, as a last step, of the same family (PS4, PS5, Xbox, Switch). Profiles made before this feature are not portable and only find the exact device. On the **Profiles** page, **Auto-map to compatible devices** turns the same fallback on for one profile without exporting it (off by default). **Re-point...** shows a preview first: every binding that would move, the input it reads on the new device, and any input the new device does not have.

After importing, open **Devices in this profile** under the profile controls. Each device is shown as *matched exactly*, *matched by model*, *matched by family* or *not found*, with the connected device it uses.

* **Not found:** connect the device, or use **Re-point...** to move every binding of that device to another connected one.
* **Matched by model or family:** the buttons and axes are used exactly as saved, and the same model can number them differently on another system. Check a few before relying on it.
* **Two identical pads:** the first one connected is used; **Use device** picks another.

When you share a mapping, tell the team which model it was made for and whether it was USB or Bluetooth.

## Protocol System

Protocols are JSON files in `protocols/definitions/` (on Linux, in the XDG config directory). Each one specifies a transport (`osc` / `websocket`), a direction (`output` / `input`), and a list of fields with their OSC paths or WebSocket keys.

```json
{
  "name": "Sim Racing OSC Output",
  "transport": "osc",
  "direction": "output",
  "osc": { "host": "127.0.0.1", "sendPort": 9066, "recvPort": 9068 },
  "fields": [
    { "fieldId": "axis_steering", "oscPath": "/input/steering", "enabled": true },
    { "fieldId": "axis_throttle", "oscPath": "/input/throttle", "enabled": true },
    { "fieldId": "axis_brake",    "oscPath": "/input/brake",    "enabled": true },
    { "fieldId": "sensor_gyro_x", "oscPath": "/sensor/gyro/x",  "enabled": true },
    { "fieldId": "trigger_pressed", "oscPath": "/input/trigger", "enabled": true }
  ]
}
```

Protocol fields support analog inputs, digital inputs, gyroscope data, accelerometer data, touchpad values, capacitive-touch sensors, battery status, analog-to-digital mappings, and channel-mixed outputs.

The bundled Steam Link definition (`protocols/definitions/steamlink.json`) uses Steam Link's native OSC paths and covers 85 face and eye tracking fields. Mappings created against the older Steam Link definition need to be re-bound.

Protocol previews display the currently resolved output values, including analog-to-digital mappings and channel-mixed outputs, making it easier to validate configurations before transmitting data.

The built-in field catalog ships as `protocols/builtin_fields.json`; the compiled table inside the app is the fallback when it is missing. Custom fields and changes to shipped fields go in `protocols/input_fields.json` (an entry with `"override": true` replaces a shipped field by id), so an app update can refresh the defaults without losing your changes. Both appear in the Protocol Editor field picker; reload at runtime via **Protocols → Reload Fields**.

---

## Building

**Requirements:** CMake 3.16+, C++20 compiler, Git (for submodules).

```bash
git clone --recursive https://github.com/marsmaantje/InputBridge.git
cd InputBridge
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

**CMake options:**

| Option                   | Default | Description         |
| ------------------------ | ------- | ------------------- |
| `ENABLE_EXCLUSIVE_INPUT` | ON      | Device-hide support |
| `ENABLE_WEBSOCKETS`      | ON      | WebSocket server    |
| `ENABLE_OSC`             | ON      | OSC server          |
| `BUILD_TESTS`            | OFF     | Google Test suite   |
| `ENABLE_COVERAGE`        | OFF     | Test coverage (GCC/Clang, needs `BUILD_TESTS`) |

**Tests and coverage:** run the tests with `cmake -B build -DBUILD_TESTS=ON && cmake --build build && ctest --test-dir build`. For a coverage report, install [gcovr](https://gcovr.com) (`pipx install gcovr`, or your distro's package), configure with `-DBUILD_TESTS=ON -DENABLE_COVERAGE=ON -DCMAKE_BUILD_TYPE=Debug`, build, then run `cmake --build build --target coverage`. The reports are written to `build/coverage/`: `html/index.html`, `sonarqube.xml` (SonarQube generic format) and `cobertura.xml` (for sonar-cxx). `sonar-project.properties` points at them.

In VS Code, run the task **Coverage: run tests and write reports** (Terminal > Run Task). It uses its own `build-cov` directory, so the normal build is untouched, and writes `build-cov/coverage/`. **Coverage: open HTML report** opens the result, and the recommended Coverage Gutters extension shows covered lines in the editor. On GitHub, the `run-tests` job runs the tests with coverage on every pull request and every push to `main` or `master`, and uploads the reports as the `coverage-report` artifact (Linux x64).

Platform-specific dependency lists and packaging instructions are in the [Building from Source](../../wiki/Building-from-Source) wiki page.
