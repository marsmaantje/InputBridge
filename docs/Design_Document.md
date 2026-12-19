# InputBridge: Usability Feedback, Haptic Reference and Editable Field Model

Design document · app version 0.14.0-beta · revision 38 (version is now 0.14.0-beta, Windows `ctest` passes, see 4ak), revision 37 (Settings page regrouped, see 4aj, stage 9 complete, Windows notification confirmed, tray restore keeps the window state, Windows test fix, Settings page tidy-up noted, see 4ai), revision 36 (tray notification also for disconnects, device icons and a Settings toggle, server entries aligned, see 4ah, revision 35: stage 1 narrow width check moved to the next version, stage 7 restore path tested, tray icon confirmed on KDE Plasma and Windows, tray notification for a connected device, server entries in the tray are plain checkboxes, see 4ag, revision 34: wiki updated for 0.14.0, errors in the haptic pages corrected, see 4ae, revision 33: profile JSON moved to `ProfileJson.h` and round trip tests added, see 4ad, revision 32: feedback item 21 from marsmaantje: Types, Value and Graph columns in the Re-point preview, coded, revision 31: stage 9 coded, revision 30: stage 8b coded, revision 29: question 16 answered: Close to tray and Start minimized as two Settings toggles, KDE first, stage 8b still not started, revision 28: feedback item 20, minimize to tray, added as stage 8b for 0.14.0, feedback item 18, arm64 builds for Windows and Linux, requested by GrandpaVape and recorded as a future feature, feedback item 19, import and export of whole profiles for 0.14.0, requested by Floofy and folded into stage 9, stage 6b, editing shipped fields, coded and tested on 14 December: 627 of 627 tests pass, stage 6a partly confirmed by the reporter on 14 December: 622 of 622 tests passed then, reset to defaults and editing a shipped field work, feedback item 17, undo and redo everywhere, added as stage 7 for 0.14.0, stage 6a, built-in catalog as data, coded, see 4l, stage 5, constant outputs, coded and tested, see 4k, MIDI send and receive noted as a potential future feature, new feedback item 16, side by side send and receive view on Diagnostics, added and coded, Diagnostics merged, see 4i, stage 4 coded, see 4h, stage 3 coded, see 4g, new feedback item 15, outline D-Pad icons, coded, compile fixes after the second upload, fourth pass of stage 2, checked against the uploaded `InputBridge_1.zip`, stage 2 code complete except the items listed in 4c, new feedback item 14, Virtual Devices collapsed by default, coded, stage 2 partly coded, new feedback item 12, portable controller mappings, added, debug tab request renumbered 13, stage 1 code written, see section 4, reporter answers on 1a, 2b, 10 folded in, new request 12, OSC and WebSocket debug tab, added, Diagnostics own sidebar entry, three-state colours) · status as of 14 December 2026 (stages 1 to 5 coded, stage 6a coded, tested and confirmed by the reporter for reset to defaults and editing shipped fields, see 4l, stage 6b coded and tested, see 4m, feedback 17 scheduled as stage 7, feedback 18 (arm64 builds) recorded as a future feature, feedback 19 (whole-profile import and export) folded into stage 9, Linux build and `ctest` run, Windows and macOS not built, what is missing to completion: section 4a)

## 1. Purpose and scope

InputBridge reads joystick, gamepad, steering wheel and flight stick input, streams it over OSC and WebSocket, and accepts haptic commands back. This document turns the user feedback received on 0.13.0 (twelve numbered items, 1a to 12, plus the later requests numbered 13 to 21) into stages with tasks for the 0.14.0 release, says what the source shows for each item, and gives the recommended order. It follows the layout of the Sledge2Resonite design documents.

**Goals**

- Make what the app already does discoverable: icons with their names, haptic paths and argument lists in the UI, previews where the work is done.
- Remove the two input blockers found in the mapping tables (typing a weight, an inverted output range).
- Replace the hardcoded field catalog with fields and categories the user can create, edit, delete and order.
- Allow constant outputs that need no device input.
- Keep new rules in engine-free classes that the existing GoogleTest suite can reach, so UI work does not need a window to be checked.

**Non-goals (for now)**

- New device families or new transports.
- Changing the OSC or WebSocket wire formats that hosts such as Resonite and VRChat already use. Every stage keeps existing paths, field ids and profile files working.
- Redesigning the visual theme.

## 2. Architecture

The parts of the app that the feedback touches:

| Layer | Location | Responsibility | Engine-free |
| --- | --- | --- | --- |
| UI shell | `src/UI/SidebarLayout.cpp` | Sidebar entries (Devices 0, Input 1, Output 2, Network 3, Protocols 4, Settings 5, About 6, Debug Log 7) and the content switch | No |
| Device panel and visualizers | `src/UI/DevicePanel.cpp`, `src/Visualizers/GenericVisualizer.cpp` | Device list, live buttons, axes, hats, icon mode or numbered `B0` mode (setting `show_named_inputs`) | No |
| Labels and icons | `src/UI/InputLabelProvider.cpp`, `DeviceIconProvider.cpp`, `KenneyIcons.h` | Raw axis, button and hat index to a name and a Kenney glyph, per controller family | Partly |
| Input mapper | `src/Mappers/InputMapping/` | Mapping UI (`InputMapperUI`), signal processing (`InputSignalProcessing`, includes `ApplyOutputRange` and the deadzone), runtime values and preview text (`OutputRuntimeUpdater`), profile store, field helpers (`ProtocolFieldUtils`) | Processing and runtime: yes, UI no |
| Output mapper | `src/Mappers/OutputMapper.cpp` | Haptic targets: virtual id to physical device, effect checkboxes, queued haptic commands | No |
| Network | `src/Network/` | `OSCServer` (liblo, table `kHapticFields` of path, type string and effect), `HapticDispatcher`, `HapticParser`, `WebSocketServer` | Dispatch and parsers: yes |
| Protocols | `src/Protocols/` | `ProtocolRegistry` (built-in field catalog in `LoadBuiltinCatalog`, external `protocols/input_fields.json`, definitions), `ProtocolEditorWindow` | Registry: yes, editor no |
| Packaging | `CMakeLists.txt`, `packaging/`, `resources/`, `org.inputbridge.InputBridge.yml` | Executable, Linux desktop file and icon, udev rules, install rules | n/a |
| Tests | `tests/` | About 500 `TEST` cases in 17 files (a count of the macros, not a run), built with `-DBUILD_TESTS=ON` | n/a |

**Design principles**

1. Rules live in engine-free classes next to the processing code (`ApplyOutputRange`, field helpers, the haptic table) so they are tested without ImGui or SDL devices. The UI only draws the result.
2. One source of truth per fact. The haptic path and argument list are written down once (today they are in `kHapticFields`, in two READMEs and in comments, and they disagree, see 3.3), the UI, the docs and the OSC registration read the same table.
3. A change to a stored format is additive and versioned. Old profiles and protocol definitions load unchanged, and the backup manager (`BackupManager`) copies them before the first rewrite.
4. A built-in is a shipped default, not a special kind of object. Only what is bound to code (haptic dispatch) stays fixed.

## 3. Findings per feedback item

### 3.1 Traceability

| # | Feedback | What the source shows | Stage |
| --- | --- | --- | --- |
| 1a | Output pane lacks the OSC Output Preview of the Input pane | Clarified by the reporter: they want a new tab with a live receive viewer for OSC and WebSocket, grouped by sender and path, showing only the changing values. Nothing like it exists. `OSCServer` can read the sender of each message (`lo_message_get_source`, already used for its client log), `WebSocketServer` parses inbound client messages (haptics) but keeps no per-message record. The outbound preview (`GetOutputPreview`, drawn at the end of `InputMapperUI::DrawMappingContent`) stays a separate item, 1b | 4 |
| 1b | Move the preview into its own Diagnostics pane | No such pane, sidebar has eight entries, `Debug Log` is the nearest | 4 |
| 2a | `B0` becomes a PS X icon but has no tooltip saying it is `B0` | `GenericVisualizer` draws the glyph or, in numbered mode, `B%d`. The icon branch has no hover tooltip | 2 |
| 2b | Device Input dropdown shows only `B0`, no PS X icon | The dropdown (`DrawButtonInputCombo`) uses `ButtonDisplayName`, which handles only SpaceMouse names and otherwise returns `"Button N"`. It never calls `InputLabelProvider`. Clarified by the reporter: an input must be showable as an SDL name, a mapping name or an icon, switchable, with the tooltip showing the other two (stage 2). The Devices pane has only a two-way switch today (`show_named_inputs`: icons or numbered) | 2 |
| 2c | The two together are worse | Same cause: the name the user sees in the list cannot be matched to the icon or number in the Devices pane | 2 |
| 3 | Rumble path and command syntax only in the source | Table `kHapticFields` in `OSCServer.cpp` is the only complete list. The two READMEs partly disagree with it (3.3). No part of the UI shows a path or an argument list for the receive side | 3 |
| 4 | An icon for the executable | No `.ico`, `.icns` or `.rc` in the repository. Linux builds write a generated placeholder SVG (the letters "IB" on grey) from `CMakeLists.txt`. `resources/inputbridge.desktop` says `Icon=inputbridge` while the generated one says `org.inputbridge.InputBridge` | 8 |
| 5 | An "Edit Field" button in Protocols | An `Edit` button already exists, but only for custom fields (`!fd.isBuiltIn`), small, after the `X` button. Built-in fields cannot be edited. Whether the reporter looked at a built-in field is question 3 | 6 |
| 6 | A "Create Category" button | Rename, Delete, Merge and Hide/Show Category buttons exist. A category exists only as a string on a field (the editor builds its list from the fields), so an empty category cannot exist and there is nothing to create | 6 |
| 7 | Move away from hardcoded fields like `btn_weapon_main` | About 100 `addOut` and `addIn` calls in `ProtocolRegistry::LoadBuiltinCatalog`. External `input_fields.json` adds fields but cannot change or remove built-ins | 6 |
| 8 | Alphabetize fields or give them a number | Categories are sorted (`std::sort` in `DrawFieldTable`). Fields inside a category keep catalog order. The Input pane lists fields in the order of the protocol definition (`GetEnabledFields`). No order value exists | 6 |
| 9 | Channel mix range cannot go from 0 to -1, workaround: negative weights | The custom range code forces min <= max after every drag (`InputMapperUI.cpp`, the block after `##rangeMax`). `ApplyOutputRange` itself is linear and would accept min > max. The preset `-1..0` maps raw -1 to -1 and raw +1 to 0, which is not "0 to -1" | 1 |
| 10 | A number cannot be typed into weights | Confirmed by the reporter: the weight sliders on the Input page show no edit pen button, and not all elements on that page respect the column wrap. In the code the weight slider is `UI::SliderFloat` with width `-FLT_MIN` in a 120 pixel column, the pen button of `EditableSlider` is drawn after it with `SameLine`, so it falls outside the column and is clipped. The same pattern (full-width widget plus a `SameLine` item) is the likely cause of the other overflowing elements. Ctrl+Click still works but is not discoverable. Typed values are also clamped to the slider range (-2 to 2) | 1 |
| 11 | A constant value without a button press | The original wording was "whether an arbitrary number or just a simple ConnectionEstablished bool", both examples come from the feedback, not from the app (see question 5). No source for one. Analog fields with no bound input are skipped, button overrides need a device (`instance_id != 0`), digital fields come only from button or analog-to-digital mappings | 5 |
| 12 | Shareable controller mappings (for example `Resonite_PS4.json` for a team): "I suspect the `device_guid` field will break this process if someone else tries to load this mapping, is this true?" | **Yes, in part.** A profile stores the SDL joystick GUID of the device in every binding (`device_guid` in sources, haptic targets, button mappings, digital mappings, analog-to-digital and channel mix sources). On load and on every device connect, `MappingProfileStore::HandleDeviceConnectionChange` looks each GUID up among the connected devices (`guidMap`) and sets the runtime `instance_id`, no match gives `instance_id` 0, which the runtime treats as unbound. Nothing crashes and no warning is shown, the mapping simply does nothing. Details in 3.4 | 9 |
| 13 | New request: an OSC and WebSocket debug tab that shows all sent and received messages, grouped by client IP and path with only the values updating, and received messages colour coded by whether they are known | Nothing like it exists. The nearest things are the `Debug Log` page (text lines, no grouping) and the `Recv:` lines in the OSC log. Sent messages are built in `OSCServer` and `WebSocketServer` and are not recorded anywhere, received messages carry their sender (`lo_message_get_source` for OSC). "Known" can be decided from data the app already has: the haptic table (`kHapticFields`) and the field paths and WebSocket keys of the active protocol definitions. This request contains 1a, so both are planned as one tab in stage 4 | 4 |
| 14 | New request: the Virtual Devices section of the Devices pane should be collapsed by default unless it contains devices | `SidebarLayout.cpp` drew the header with `ImGuiTreeNodeFlags_DefaultOpen`, so it was always open at start, with the add form and "No virtual devices active." taking space | 2 |
| 15 | New report: the D-Pad and hat icons no longer use the outline variant, with the highlighted version when a direction is chosen | The Kenney fonts ship, for every controller family, `<family>_dpad_none` (outline pad, nothing highlighted) and `<family>_dpad_<direction>_outline` (outline pad with that direction highlighted), next to the solid `<family>_dpad_<direction>`. The label code used the outline set only for the Wii font (since commit `f4c1539`), Xbox, PlayStation, Switch and Steam Deck/Controller D-Pad buttons and hats used the solid glyphs, and an idle hat on those families showed the generic joystick glyph. Rendering the Wii glyphs confirmed which is which | 2 |
| 16 | New request: the Diagnostics page should have a toggle to switch to a side by side view for send and receive | `DiagnosticsPanel::Draw` shows four tabs (OSC send, OSC receive, WebSocket send, WebSocket receive) and `DrawView` draws one of them at a time, so what is sent and what is received cannot be seen together | 4 |
| 17 | New request: undo and redo everywhere, not only in the Protocols editor | `UndoRedoManager` (`src/Core/UndoRedo.h`, Command pattern, 50 entries) is wired only into `ProtocolEditorWindow`: toolbar Undo/Redo, `Ctrl+Z`, `Ctrl+Y` and `Ctrl+Shift+Z`, with commands pushed for hiding a field from a protocol, deleting a field, and deleting, renaming or merging a category. Creating, editing or deleting a field, creating or deleting a protocol, and every edit in the Input and Output panes bypass it. One static manager is shared by all definitions, so a history can cross between protocols | 7 |
| 18 | New request from GrandpaVape: provide arm64 builds | `.github/workflows/build.yml` builds Windows on `windows-2025` (x64, copying the x64 `libcrypto-3-x64.dll` and `libssl-3-x64.dll`) and Linux on `ubuntu-24.04` (x64) runners for AppImage, Flatpak, Ubuntu, Fedora and Arch. The AppImage step downloads `linuxdeploy-x86_64.AppImage`, the Flatpak manifest is architecture-neutral but CI builds it on x64. The macOS job runs on `macos-15`, which GitHub documents as arm64. CMake has no architecture switch, SDL3, liblo, Dear ImGui and uWebSockets are built from source and already build on arm64 macOS. There is no Linux or Windows arm64 job. The reporter confirmed the scope: Windows on ARM and Linux arm64, macOS is already arm64 | not scheduled |
| 19 | New request from Floofy: import and export of whole profiles, for 0.14.0 | No import or export action exists for mapping profiles. The Input pane's profile section (`InputMapperUI::DrawProfileSelector`) offers only Active Profile, Create New, Rename and Delete. Profiles are one `.json` file per profile in `MappingProfileStore::GetMappingsDirectory()`, so sharing one today means copying the file by hand. Stage 9 already plans `Export profile` and `Import profile` with a file dialog, name-clash handling and the device report, this request confirms that workflow for 0.14.0 | 9 |
| 20 | New request: a minimize to tray feature, for 0.14.0 | Closing the window ends the program: `Application::ProcessEvents` sets `m_running = false` on `SDL_EVENT_QUIT` and on `SDL_EVENT_WINDOW_CLOSE_REQUESTED`. Minimizing leaves a taskbar entry. There is no tray code. InputBridge is used as a background bridge while a game or VR session runs, so the window is usually in the way. The main loop (`Application::Run`) updates devices, the mappers and the servers and then calls `RenderFrame`, so hiding the window cannot simply stop the loop. Parts of the per-frame work live inside the draw code (for example `DiagnosticsPanel::Tick` is called from `DrawSidebarLayout`) and would stop with it. SDL 3 provides a tray API (`SDL_CreateTray`, `SDL_CreateTrayMenu`, in `SDL_tray.h`), so no new dependency is needed on its face, how well it works per desktop is the risk | 8b |
| 21 | New request from marsmaantje: add the Types, Value and Graph columns of the Diagnostics page to the Re-point dialog table | The Diagnostics tables (`DrawView` in `DiagnosticsPanel.cpp`) show per row a data type (`DataTypeLabel`), the current value (`ValueText`) and a `PlotLines` history of the recent values. The Re-point preview (`InputMapperUI::DrawRepointPreview`, built from `PreviewRepoint`) had four columns: Output, Saved input, On new device and Result. It checks that the input exists on the new device (`CheckFit`) but shows nothing live, so the user cannot tell whether axis 2 on the new pad is the stick they expect without closing the dialog and moving it. The live values are readable on the spot: the preview already finds the `DeviceState` of the target, and `SDL_GetJoystickAxis`, `SDL_GetJoystickButton` and `SDL_GetJoystickHat` give the reading of the exact input the binding would use. Sensor and haptic rows and devices the app has not opened have no reading | 9 |

### 3.2 Order inside a stage

Each stage lists tasks as `[ ]` (open). A task marked **(test)** adds or extends a unit test in `tests/`.

### 3.3 Documentation that disagrees with the source (found while reading, feeds stage 3)

| Topic | `README.md` | `protocols/README.md` | Source (`OSCServer.cpp`, `HapticDispatcher.cpp`) |
| --- | --- | --- | --- |
| DualSense trigger path | `/haptic/dualsense_trigger_{left\|right}_{effect}` | not listed | `/haptic/dualsense/trigger/{left\|right}/{effect}` (the old name is only the WebSocket key) |
| Rumble arguments | `iiffi`: id, slot, low, high, duration | id, low, high, duration (no slot) | `iiffi`, five arguments required, slot is argument 2 |
| Subchannel path `/haptic/rumble/0` | "encode the slot in the URL" | same | The path only makes the address unique for hosts that deliver one message per path per frame. The slot argument is still required and is the one used (comment in `haptic_subchannel_handler`) |
| Periodic | `iiififfii` | different order, 8 arguments | `iiififfii` (new) and `iififfii` (legacy, no wave type) |
| Condition | `iiiffffffi`: ..., right_sat, left_sat, right_coeff, left_coeff, deadband, center, duration | type, L_coeff, R_coeff, L_sat, R_sat, ... | the README order |
| DualSense `off` | not listed | not listed | type string `i` in the table, comment in the registry says no arguments |
| Xbox impulse trigger | not listed | not listed | `/haptic/xbox/trigger`, `iiii` |

### 3.4 What happens when someone else loads a mapping (feedback 12)

Read from `MappingProfileStore.cpp`, `DeviceManager.cpp` and the bundled `mappings/*.json`, not yet tried on two machines.

| Question | Answer from the source |
| --- | --- |
| Does the file load on another machine? | Yes. Only a missing or empty `name` is rejected. The GUIDs are plain strings. |
| Do the bindings work? | Only if a connected device reports the exact same GUID string. Otherwise `instance_id` is 0 and the binding is silently unbound. A profile looks loaded but sends nothing for those inputs, and nothing tells the user why. |
| When is a GUID the same on two machines? | SDL builds the GUID from the connection type (bus), vendor and product ids, a version, a name checksum and driver bytes. Two people with the same model usually match, but the same pad over USB and over Bluetooth does not (the bundled DualSense profile has a Bluetooth style GUID starting `0500`, while the other bundled GUID, `0300ee50...`, is a USB one), and the same pad on another operating system or input driver can differ. |
| What else is tied to one machine? | Wii Remote GUIDs get a hash of the HID path appended (`DeviceManager::GetDeviceGUIDString`), so they never match elsewhere. Haptic targets carry a `device_guid` as well. Host and port settings travel with the profile and may not suit another network. |
| Two identical controllers? | `guidMap` is keyed by GUID, so the second pad of the same model overwrites the first and only one can be mapped. Not caused by sharing, but the same weakness. |
| A way to import, export or re-point a mapping? | No. Profiles are `.json` files in the mappings folder (`GetMappingsDirectory`). The only fix today is to edit the GUIDs by hand or rebind every input. The file name is `<name>.json`, so a copied file whose `name` field differs creates a second file the next time it is saved. |
| Raw numbers | `button_index` and `axis` are SDL joystick indices. The same GUID gives the same numbering, a different driver for the same pad could number buttons differently, so matching by model alone is not a full guarantee (question 11). |

## 4. Current progress

| Stage | Feedback | Size | Status |
| --- | --- | --- | --- |
| 1. Weight entry, page layout and inverted ranges | 9, 10 | S to M | Code complete. Pen button, Ctrl+Click hint, range tooltip, save/load and typing a weight confirmed by the reporter, narrow widths and UI scales check moved to the next version on 18 December |
| 2. Input display styles, icons and tooltips, Devices pane | 2a, 2b, 2c, 14 | M | Complete, input names and icons confirmed correct by the reporter |
| 3. Haptic command reference | 3 | M | Code complete, Output pane reference seen by the reporter, its height fix and the Protocols editor line not yet seen |
| 4. OSC and WebSocket debug tab, and diagnostics | 1a, 1b, 13 | M to L | Complete, Diagnostics page and side by side view (16) confirmed by the reporter |
| 5. Constant outputs | 11 | M | Code complete and tested, `Constant Outputs` section seen in the running app on 18 December and its column widths fixed for narrow windows (see 4af) |
| 6. Editable field and category catalog | 5, 6, 7, 8 | L | 6a code complete and tested, reset to defaults and editing a shipped field confirmed by the reporter, the missing-field row not yet seen, 6b code complete and tested, not yet seen in the running app, 6c coded (see 4n), not yet built in full or seen, 6d coded (see 4o), not yet built in full or seen, 6e coded (see 4p) |
| 7. Undo and redo everywhere | 17 | M | Coded (7a, see 4q, 7b, see 4r), the profile restore path is tested since 18 December (see 4ag), not yet seen in the running app |
| 8. Application icon | 4 | M | Coded with the supplied artwork (see 4s), the tray icon is confirmed working on KDE Plasma and Windows (18 December), not built on macOS, AppImage or Flatpak |
| 8b. Minimize to tray | 20 | S to M | Coded (see 4u), tray icon confirmed on KDE Plasma and Windows (18 December), other desktops and macOS not tried, device connect and disconnect notification added for Linux (see 4ag, 4ah) and Windows (see 4ai), confirmed working on Windows (19 December), the Linux notification on a real desktop and macOS (no backend) not tried |
| 9. Portable controller mappings | 12, 19 | M to L | Complete (19 December, reporter): coded (see 4v, 4x), real-hardware check done, the export/import data path is tested, see 4ad |
| 10. Quality gates and release | all | S | Started: full `ctest` 710 of 710 on Linux (18 December, 4af), README features and `CHANGELOG.md` updated, compatibility round trip run on 18 profiles from two config sets (no controllers, no UI), profile JSON now has its own round trip tests (4ad), wiki pages updated and checked against the source (4ae), per-platform checklist, full `ctest` on each platform and feedback replies open |

### 4b. Stage 1 work done so far (12 December 2026)

Changes are in the repository clone and in `InputBridge_stage1.patch` (apply with `git apply`). What was checked: the new `tests/test_output_range.cpp` (9 cases) compiles and passes with g++ and googletest 1.14, the four changed source files pass a g++ syntax check against Dear ImGui, SDL3 and nlohmann json headers, with liblo replaced by a stand-in header. What was not checked: a full CMake build (the sandbox has no cmake, and the `lib/` submodules are empty), the other test files, and the UI in a running app. The layout changes in particular need a look on screen.

- `OutputRange.h` (new): `ApplyOutputRange` and the bounds function moved out of `InputSignalProcessing.cpp`, so tests use the real code. Ids 6 (`0..-1`) and 7 (`1..-1`) appended, stored ids 0 to 5 unchanged.
- `InputMapperUI.cpp`: the min <= max swap is gone, an "inverted" marker shows when min > max, the Range combo lists the new presets next to the old ones (display order differs from the stored ids), weight typing accepts -10 to 10, the weight column is 150 px, and the Inv, DZ, Range and Min/Max items wrap inside their column instead of running past it.
- `EditableSlider.cpp/.h`: the slider is shortened so the pen button stays inside the cell, new optional typed range arguments.
- Side effect to know: a profile saved with range 6 or 7 and opened in 0.13.0 falls back to `-1..1` (unknown ids use the default).

### 4c. Stage 2 work done so far (12 December 2026)

Same checks as 4b: the new `tests/test_input_display_style.cpp` (7 cases) compiles and passes with g++ and googletest 1.14, and the edited files pass a g++ syntax check against Dear ImGui, SDL3 and nlohmann json headers with liblo stubbed (`Application.cpp` shows two errors that do not come from these changes: the version macro that CMake defines, and the docking build of Dear ImGui). No full build and no run of the app.

- `UI/InputDisplayStyle.h` (new): the three styles (Icon, Mapping name, SDL name), the text and tooltip formatting, the preference migration, and the process-wide current style. No ImGui or SDL, so it is tested directly.
- Settings: the "Named Inputs" checkbox is replaced by an "Input Display" combo. It is stored as `InputDisplayStyle`, `ShowNamedInputs` is still written so an older build keeps working. A preference file without the new key migrates (checkbox on gives Icon, off gives SDL name).
- Devices pane: every button gets a tooltip with the other forms (in numbered mode as well). Mapping name style draws text names instead of glyphs.
- Input pane: the button dropdown rows and the closed combo show the name in the chosen style, with the same tooltip. SpaceMouse bridge names are unchanged. The old text `Button 0` is now `B0` in SDL style, to match the Devices pane.
- Second pass (same day):
  - Axis and hat entries in the Input pane use the style too (`Left Stick X`, `D-Pad Up`, or `Axis 0`, `Hat 0 Up` in SDL style) and have tooltips with the other forms.
  - Glyphs: combo rows show the controller glyph in front of the text in Icon style, as does the closed button combo. It uses only the public Dear ImGui API (the project avoids `imgui_internal.h`): the preview text is padded with spaces and the glyph is drawn over the padding. Pixel placement is a guess until seen on screen.
  - Quick switch: an "Input names" combo at the top of the Input pane and above the device list on the Devices pane. Settings, Devices and Input all call `InputDisplay::SetStyle`, and one hook in `Application` saves the preference, so they cannot disagree.
  - Tests: 4 more cases (axis and hat text and tooltips, the change hook), 11 in total in `test_input_display_style.cpp`.
- Third pass (same day):
  - Gamepad inputs have a real SDL name (`a`, `leftx`, `dpup`) from `SDL_GetGamepadStringForButton` and `...ForAxis`, the raw index stays in the tooltip. Plain joysticks still show `B0` (question 2).
  - A gamepad hat bound to the D-Pad is named `D-Pad Up` instead of `Hat 0 Up`.
  - Tooltips list the fields the input is mapped to in the active output definition (`Mappers/InputMapping/MappedFields.h`, hooked up in `InputMapper`). They are built only while hovered.
  - Devices pane: axes and hats have tooltips too. Input pane: the closed axis, button and hat combos have them, and the closed hat combo follows the style. The button columns are 130 px.
  - Audit: the button-to-analog and analog-to-digital tables use the shared combos, so they show no other raw names.
  - Checks: full CMake build on Linux (Ubuntu 24, `SDL_X11_XTEST=OFF`), 535 of 535 tests pass with `ctest`.
- Fourth pass (after checking the uploaded `InputBridge_1.zip`, which already contained the third pass, syntax and unit tests only, no full build on this side):
  - The SDL identifiers existed in `InputLabelProvider` and the text functions, but several call sites did not pass them on, so the SDL name style still showed `B0` or `Axis 0` in the Input pane. Now the Input pane button, axis and hat rows pass them (`a`, `leftx`, `dpup` for gamepads, the raw index otherwise).
  - The tooltips of the Input pane rows (button, axis, hat) and of the Devices pane buttons now carry the SDL gamepad identifier and the "Mapped to" lines, like the axis and hat tooltips on the Devices pane.
  - Decision: the compact numbered grid of the Devices pane (SDL name style) keeps `B0`. SDL identifiers such as `rightshoulder` are long and would break the eight-per-row grid, the tooltip shows the identifier. Question 2 asks whether the SDL style should show identifiers there too.
  - Tests: two more cases (identifier in the SDL style, three-form tooltip), 16 in `test_input_display_style.cpp`.
- Still open in stage 2: a look at the UI in a running app with real controllers. `FormatInput` exists as a set of text and tooltip functions rather than one call.

### 4e. Compile fixes after the second upload (12 December 2026)

The second upload (`InputBridge.zip`) was the earlier upload with a patch applied on top of an already patched tree. Findings, checked with g++ against Dear ImGui (docking branch), SDL3 and nlohmann json headers:

- `src/Visualizers/GenericVisualizer.cpp` was cut off: the last `else` branch of the hat drawing had no closing braces and no end of the class (`error: expected '}' at end of input`). The file is restored with the tooltips of the fourth pass.
- `tests/CMakeLists.txt`: `test_mapped_fields` did not link `SDL3::SDL3`, although `MappingTypes.h` includes `<SDL3/SDL.h>`, the other tests that include it do link it. Fixed. (The rejected hunk in `tests/CMakeLists.txt.rej` carried the same line.)
- Seven `*.rej` files (`InputMapper.cpp`, `InputMapperUI.cpp`, `InputDisplayStyle.h`, `InputLabelProvider.cpp/.h`, `GenericVisualizer.cpp`, `tests/CMakeLists.txt`) were left in the tree by the failed patch. Their hunks were already in the files, so they can be deleted.
- Not errors of the code: in this environment `OSCServer.cpp`, `OSCBaseProtocol.cpp`, `OSCProtocol.cpp` and `LinuxWiimoteBluetoothPairing.cpp` do not compile only because liblo and D-Bus headers are missing. Every other source file passes the syntax check, and the three display tests (`test_input_display_style`, `test_output_range`, `test_mapped_fields`, 28 cases) pass. A full CMake build was not possible here.

### 4f. Feedback 15, outline D-Pad icons (12 December 2026)

What is drawn now, for every family with a D-Pad glyph set (Xbox, PlayStation, Switch, Steam Deck, Steam Controller, Wii, Steam Controller V2 uses the Steam Deck font):

- idle hat: the outline pad with nothing highlighted (`<family>_dpad_none`, before, the generic joystick glyph for most families),
- chosen or held direction, on a hat or on a D-Pad button: the outline pad with that direction highlighted (`<family>_dpad_<direction>_outline`, before, the solid glyph for most families). Diagonals show the vertical direction, as before.

Code: new `UI/DpadGlyphs.h` (plain data: the code points per family and direction, and the hat value to direction rule), used by a new `ButtonInfoFor` wrapper in `InputLabelProvider.cpp` (the old table is now `ButtonInfoTable`) and by the idle branch of `GetHatLabel`. The unused `GetHatDirectionIcons` was left alone. Tests: `tests/test_dpad_glyphs.cpp` (4 cases, registered in `tests/CMakeLists.txt`), including one that reads the `*_map.txt` files of the fonts and checks every code point in the table, it passes here. I could not see the result on screen: the glyph choice is checked against the font maps and by rendering the Wii glyphs, not in the running app.

Open: which family the report was about is not known. If a family looks wrong on screen, the table in `DpadGlyphs.h` is the one place to change.

### 4d. Feedback 14 (12 December 2026)

Done in `SidebarLayout.cpp`: the Virtual Devices header no longer has `DefaultOpen`. At start it is open only if virtual devices already exist, and it opens by itself when the list goes from empty to non-empty (so a device added from the form is visible), in between the user can collapse or expand it. The edited file passes the g++ syntax check apart from one error about the docking build of Dear ImGui that is not from this change. No test (the rule is two lines inside the draw code) and not seen in the running app. Adding a device from the collapsed state needs one click to open the header first, which follows from the request.

### 4g. Stage 3, haptic command reference (13 December 2026)

Found while starting: the table is not called `kHapticFields` in this tree. It was `kFieldHandlerSpecs` in `OSCServer.cpp` (finding 3 and task 1 of stage 3 use the old name).

- `Network/HapticFieldTable.h` (new, no liblo): one row per command with field id, default path, type string, comma separated argument names, effect kind, side, WebSocket `effect` (and `effect_type` for the DualSense triggers), description and a legacy flag. `HapticEffectKind` moved here, `OSCServer::HapticEffectKind` is now an alias, so existing code is unchanged. `OSCServer::RebuildInputHandlersFor` registers its methods from this table. Helpers: `Signature`, `ExampleCommand` (an `oscsend` line), `HasSubchannelForm`, `GenerateMarkdown`.
- `docs/Haptic_Reference.md` is generated from the table. `test_haptic_field_table` compares the file with the generator, run it with `IB_UPDATE_DOCS=1` to rewrite the file after a table change.
- `README.md` and `protocols/README.md` now match the table (every row of 3.3 except the Wii rumble note, question 10). DualSense `off`: the type string `i` is right, `DispatchDualSenseOff` reads one argument (the id), the comment in the catalog is not the source of truth. The slot argument is documented as required on subchannel paths.
- `UI/HapticReferencePanel.cpp` (new, in `CMakeLists.txt`): a "Command reference" header under the targets table in the Output pane, with path, type string, arguments, WebSocket names, the listening port, the configured virtual ids and a Copy button for an example message.
- Tests: `tests/test_haptic_field_table.cpp`, 8 cases (unique path and type string, argument names match the type string, side only on trigger paths, subchannel form agrees with `ParseSubchannelPath`, example command, generated Markdown equals the committed file). They compile and pass with g++ and googletest 1.14.
- Checked: the new panel passes a g++ syntax check against Dear ImGui (docking) and SDL3, `OutputMapper.cpp` and `OSCServer.cpp` show no errors from these changes (the remaining errors come from the stand-in liblo header and an older SDL3 than the project uses). Not checked: a full CMake build, the other test files, the panel in the running app.
- Not done: the Protocols editor row (type string and argument names next to the path box). The WebSocket parser comment in `HapticParser.cpp` lists `wave_type` as 0 Sine, 1 Triangle, 2 SawtoothUp, 3 SawtoothDown, `HapticPeriodicType` has Square at 1, so that comment is out of date.

### 4h. Stage 4, Network Debug and Diagnostics (13 December 2026)

- Engine-free, tested (`tests/test_network_debug.cpp`, 27 cases, compiled and run with g++ and googletest 1.14): `Network/NetworkMessageStore` (one row per transport, direction, client and path, change counter that moves only when the value changes, rate, bounded sparkline history, limits of 2000 rows and 64 clients with a dropped counter, pause, clear, capture off by default), `Network/WebSocketPayload.h` (splits a payload into rows: haptic effects by effect name and `effect_type`, other objects one row per key, anything else one `(text)` row, never throws), `Network/PathClassifier` (active, inactive, unknown, OSC subchannel paths, a haptic path with no matching target is inactive).
- `Network/NetworkDebugIndex.cpp` builds the index from `HapticFieldTable` and `ProtocolRegistry`, with the same path and enabled rule as `OSCServer::RebuildInputHandlersFor`. Not tested (needs the registry).
- Capture hooks: OSC receive in `dynamic_field_handler`, `haptic_subchannel_handler` and `generic_handler`, OSC send in `Send`, WebSocket receive in the `.message` callback and send in `Broadcast(msg, opCode)`. Every hook starts with one atomic check, so with the capture off nothing is formatted or stored. The capture is on only while the Network Debug page is open, unless "Keep capturing when this page is closed" is set.
- Pages: `UI/NetworkDebugPanel` (grouped by client, filter, in and out, unknown only, changing only, sort, pause, clear, copy and save to `network_debug.txt` in the data folder, row detail with a copy button for the path and for a test message) and `UI/DiagnosticsPanel` (the output preview, the protocol view, the definition names). Colours were picked to be readable on both themes, every row also has a text badge and a tooltip with the reason.
- Fixed on the way: the OSC "Recv:" log line for haptic messages ended in `]]`.
- Checked: `WebSocketServer.cpp` compiles with WebSockets on against uWebSockets and a current SDL3 (syntax only, no link). Not checked: a full CMake build, and the pages in the running app (layout, the three colours on each theme).
- Changes after the first test (13 December): rows keep their position (default sort is "first seen", name and last change are options), the sparkline has its own `Graph` column, and gamepad, wheel and keyboard UI navigation are off by default (`DisableGamepadNavigation` and `DisableKeyboardNavigation` default to true, `Application::SetupImGui` no longer enables the flags, a value saved earlier by the user still wins).
- Known limits: a WebSocket message handled by a legacy `IProtocol` (not a definition field and not a haptic effect) is shown as unknown, WebSocket haptic rows carry no device id, so they are only checked against "any target set up", sent rows are not classified.
- Questions 1 and 7 are closed: Diagnostics is its own entry, and the active section is not persisted.

### 4i. Network Debug and Diagnostics merged (13 December 2026)

Requested after testing: one `Diagnostics` page instead of two, tabs per transport and direction, and no plain text preview.

- Sidebar: one `Diagnostics` entry (section id 8). `NetworkDebugPanel` became `DiagnosticsPanel`, the old text-only Diagnostics panel is gone.
- Tabs: `OSC send`, `OSC receive`, `WebSocket send` and `WebSocket receive`. The toolbar (capture, pause, clear, copy, save, filter, changing only, sort, keep capturing) is shared by all tabs. The direction combo was removed, the tabs replace it.
- `Unknown only` (toolbar): on the receive tabs, shows only paths and keys that nothing in the app handles. A separate Unmapped tab was tried and removed again at the reporter's request. The State column is hidden on the two send tabs.
- The plain text output preview is removed from the Input page and from Diagnostics (feedback 1b is now met by the tabs, not by moving the text). `InputMapper::GetOutputPreview` and `OutputRuntimeUpdater::GetOutputPreview` still exist in the code, unused by the UI, so the planned preview test can still be written against them.
- Compile-checked only (g++, ImGui, SDL3, uWebSockets), not seen in the running app.

### 4j. Follow-up changes (13 December 2026)

- Diagnostics: "Types" shows data type names, details open in a modal (Close button, title bar close, Esc), magnifying glass sidebar icon, wider Types column, fixed test message for T, F, N and I.
- Shorter hover tooltips across the app.
- Output pane command reference: one summary line with details in a tooltip, taller scrolling table with a frozen header.
- Protocols editor: haptic input fields show their type string and argument names.
- Input page: Delete and channel mix buttons wrap in narrow space.
- Version 0.14.0-alpha, "Floofy" added to the beta testers.
- Checked: Linux build without X11 or Wayland, 582 tests pass. Windows and macOS not built.

### 4a. Remaining work to completion (14 December 2026)

- Moved to the next version (18 December): the on-screen check of narrow widths and UI scales (stage 1). Still open: the command reference height and the Protocols editor argument line (stage 3).
- Stage 5: the `Constant Outputs` section at narrow widths, and both System sources against a running OSC and WebSocket server (see 4k).
- Stage 6a: reset to defaults and editing a shipped field (through an `input_fields.json` override) confirmed in the running app by the reporter on 14 December. Still to see: the `[system]` and `(override)` row tags and a missing-field definition. The editor's Edit button now creates overrides too (stage 6b).
- Stage 6b: the new Edit button layout on every row, the type-change confirmation and the haptic Create/Edit path in the running app (see 4m).
- Stage 5 fixes and stage 6c (see 4n): full build, `ctest` and on-screen check.
- Stage 6d (see 4o): full build, `ctest` and on-screen check.
- Stage 6e (see 4p): full `ctest`, and check the MPV definitions show no missing fields.
- Stage 7a (see 4q): full build and on-screen check.
- Stage 7b (see 4r): full build and on-screen check. The restore path of 7a has a test now (4ag), the registry restore of 7b still has none.
- Stage 8 (see 4s): tray icon confirmed on KDE Plasma and Windows. Still open: builds on macOS, AppImage and Flatpak, and a look at the icon in each.
- Stage 8b (see 4u): tray icon confirmed on KDE Plasma and Windows, and the device notification confirmed on Windows (19 December). Still open: X11 against Wayland on KDE, the other desktops, macOS, and the Linux notification on a real desktop (4ag). The tray restore fix (4ai) on Windows with a maximized, normal and minimized window.
- Stage 9 (see 4v): complete, the real-hardware check was done by the reporter (19 December).
- Stage 10: not started.

### 4k. Stage 5, constant outputs (14 December 2026)

- `InputMapping/ConstantOutputs.h` (new, engine-free, no ImGui or SDL call): the rules for a constant (`MappingTypes.h` gained `ConstantMapping` and `SystemConstantSource`), `ResolveConstantAnalogValue`/`ResolveConstantDigitalValue`, `HasBoundAnalogInput`/`HasBoundDigitalInput` (the precedence rule) and the additive JSON.
- Runtime (`OutputRuntimeUpdater.cpp`): a constant is the base value of an analog field (`ComputeAnalogValues`) and of a digital field (`ResolveSingleDigitalField`, and the starting value of the first Toggle/SetOn/SetOff press). Button-to-analog, channel mixes, momentary mappings and toggle state still override it in the existing order. The "has a source" checks accept a constant, so a constant-only field is sent and previewed, preview lines add ` (constant)` when no device input shadows it. Constants take part in the change snapshot and the 500 ms resend, so a host that starts later still receives them.
- A cleared axis source (an `outputToInput` entry with axis -1 and instance 0) no longer hides the constant: only a bound source counts.
- System sources: `server_running` (the OSC or WebSocket server is bound) and `client_seen` (OSC's existing client set or a live WebSocket client), both across both transports because one profile runs both servers.
- Profile: `constant_mappings` is additive. Files now carry `"profile_version": 2`, before the first rewrite of a file without it, the original is copied to `mappings/backups/<name>.pre-v2.json` (the protocol editor's `BackupManager` uses a different root and is left alone). Old profiles load unchanged, and an older build ignores both keys.
- Input pane: a `Constant Outputs` section after the analog channels, with the target field (analog and digital fields of the active definition), a float box or checkbox that follows the field type, a `System` checkbox that swaps the value for a source combo, `missing field`, `duplicate` (an earlier row wins) and `overridden` warnings, and Delete.
- `IsOutputAddressBound` (used by the legacy wheel and button send paths) counts a constant, so a constant-only legacy field is still sent.
- Tests: `tests/test_constant_outputs.cpp`, 27 cases: resolution of all three kinds, `server_running`/`client_seen` transitions, the shadow rule against axis, button, channel mix and analog-to-digital inputs, duplicate lookup, and the JSON round trip including hand-edited values. Full Linux build, 609 of 609 `ctest` tests pass.
- Decisions: constants are their own list, so the planned "remove the `instance_id == 0` skip in `ApplyButtonOverrides` for the new kind" was not needed, that skip still guards button mappings without a device. The `connection_established` catalog field stays open with stage 6a as planned, the two System sources can already drive any enabled digital field, so `ConnectionEstablished` can be tried today by pointing a constant at one.
- Not checked: the section in the running app (layout at narrow widths) and both System sources against real servers.

### 4l. Stage 6a, built-in catalog as data (14 December 2026)

- `Protocols/BuiltinFieldCatalog.h` (new, engine-free): the compiled table moved out of `ProtocolRegistry`, 54 output fields and 28 input fields, each with an `order`. It stays as the fallback for a missing or invalid shipped file.
- `protocols/builtin_fields.json` (new, shipped and copied next to the executable like the rest of `protocols/`): the same table with `order` and a `"system": true` flag on the fields code dispatches by id.
- `ProtocolDefinition.h`: `FieldDescriptor` gained `order` and `isSystem`, the id of a shipped field is documented as stable.
- Loading: `LoadShippedBuiltinCatalog()` reads `SDL_GetBasePath()/protocols/builtin_fields.json` and falls back section by section to the compiled table. Fields are sorted by `order`. A hand-edited file cannot unlock a system field by dropping the flag: the compiled id list is checked as well.
- User changes are overrides, not edits of the shipped file: `Protocols/FieldCatalogJson.h` (new) parses and writes the catalog shape, and an `input_fields.json` entry with `"override": true` replaces the matching built-in by id. `ParseOverride` applies only the keys the entry states, so an override can change just the path and keep every other shipped value. Entries without the flag that carry a built-in id are still treated as stale copies from older builds and ignored, so an app update can change the defaults. Custom output and custom input fields are now both written back, the old save path wrote only `output_fields` and dropped custom haptic fields.
- `protocols/README.md` and the seeded `protocols/input_fields.json` describe the two-file split: `builtin_fields.json` is read-only reference data, custom fields and overrides live in `input_fields.json`, and a definition entry whose id is gone appears under `Missing fields`.
- Registry: `RestoreFieldDefault(id)` and `IsFieldOverridden(id)` added. `UpdateOutputField` keeps a shipped field's id and a system field's type, `DeleteOutputField` refuses built-ins and system fields. The editor row shows `[system]`, `(override)` and a `Restore default` button when an override exists.
- Missing fields: a definition entry whose id is not in the catalog is no longer auto-registered as a generic custom field. It is kept, logged, and shown under `Missing fields` with a one-click `Remove`, so a removed or renamed field is visible instead of silently invented.
- Tests: 13 cases added to `tests/test_protocol_data.cpp`: shipped file equals the compiled table field by field, unique ids across both catalogs, sequential order, the system-flag split against `HapticFieldTable` ids, parse/serialise round trip, partial overrides inheriting the shipped values, and the override rules (unknown id rejected, custom field rejected, system type protected). Full Linux build, 622 of 622 `ctest` tests pass.
- Decisions: the shipped file is read from the install directory instead of being copied into the writable protocols directory, so an app update refreshes the defaults and user changes stay in `input_fields.json`. At 6a an override still had to be written by hand, 6b added the visible Edit action on shipped rows (see 4m).
- Checked by the reporter on 14 December: the full suite passes (622 of 622), and reset to defaults and editing a shipped field work in the running app. Still not seen: the `[system]` and `(override)` row tags and a missing-field row.

### 4m. Stage 6b, Edit Field on every row (14 December 2026)

- Editor rows (`ProtocolEditorWindow.cpp`): `Edit` is a normal labelled button before delete on every field row, shipped or custom, `Duplicate` stays next to it. Clicking Edit on a shipped field opens the same Create/Edit modal. Its type combo is disabled for system fields, with a tooltip.
- Catalog routing: the modal saves through `ApplyFieldEdit`, which picks the output or haptic catalog (`UpdateInputField`/`AddInputField` added beside the output versions) and takes a backup first. A shipped field is stored as an override by id, custom fields still add or update in place. `FieldCatalogJson::MergeEdit` keeps a shipped field's id and a system field's type, and takes the built-in/system flags from the catalog, not the editor.
- Type change: if a protocol definition or a mapping profile refers to the field, Update Field opens a confirmation listing both (`CollectFieldUsages` over `ProtocolRegistry::GetDefinitions` and the new engine-free `Mappers/InputMapping/FieldUsage.h`, which scans `mappings`, `button_mappings`, `digital_mappings`, `analog_to_digital_mappings`, `channel_mixes`, `constant_mappings` and `digital_toggle_states` in every profile file). With no references the change applies directly. The id never changes, so existing references keep resolving, the warning asks to re-check ranges, modes and thresholds.
- Haptic catalog fixes found on the way: `+ Create Field` and Duplicate in the Input Fields picker now target the haptic catalog (`s_cfIsInput`), the modal saves through `UpdateInputField`/`AddInputField` instead of always writing the output catalog, and deleting a custom haptic field uses the new `DeleteInputField` (undo re-adds it to the same catalog).
- `protocols/README.md` now says that Edit on a shipped row stores an override, hand-written override entries still work the same way.
- Tests: 5 cases added to `tests/test_protocol_data.cpp`: `MergeEdit` keeps a shipped id and a system type, takes the edited type for a custom field, an edited override survives serialisation/reload and equals the shipped default after restore, every profile section is detected, and the directory scan sorts profiles, ignores unrelated ones and skips malformed JSON. Full Linux build, 627 of 627 `ctest` tests pass.
- Undo for create/edit is left to stage 7 (it covers every edit in one place), 6b keeps the backup before each save.
- Not checked: the new button layout and the type-change confirmation in the running app.

### 4n. Stage 5 fixes and stage 6c, categories as objects (14 December 2026)

- Stage 5: each server now sends off for "Server running" constants to its own clients just before it stops (stop, app exit, restart). A channel mix with no connected source no longer overwrites a constant.
- `Protocols/CategoryCatalog.h` (new, engine-free). Only created categories are stored (`output_categories`, `input_categories` in `input_fields.json`), the others still come from the fields, so app updates keep changing shipped ones.
- Editor: `Create Category`, empty categories are listed as "(empty)", names are unique without regard to case, Delete Category moves the fields to a chosen category instead of deleting them, Rename, Delete with a move, and Merge go through the undo manager. Removing an empty category and creating one have no undo (stage 7).
- The hidden flag and order are stored but not used by the editor yet. The Create Field modal already had the category list.
- Tests: `tests/test_category_catalog.cpp`, one constant-output case updated for the mix fix. Built with g++ and SDL headers only: 564 pass, `test_backup_manager` and `test_preferences` were not linked.

### 4o. Stage 6d, ordering (14 December 2026)

- `Protocols/FieldOrdering.h`: numbered items first by number, ties and unnumbered items by label ignoring case. Shipped fields already carry numbers (6a), so their default order is unchanged, new custom fields get no number. Categories without a number sort by name.
- Editor: up and down arrows per field (the category is renumbered 1..n), `A-Z`, `Category up`/`Category down`, and an optional `Show order numbers` box. Moves are disabled while filtering and have no undo (stage 7). Moving a category stores all categories of that catalog, so one that later empties stays listed.
- Overrides now store only the values that differ from the shipped field.
- Question 6: catalog order is the default and a definition entry may carry its own `order` (within the category). That override has no editor control, it is read from the definition JSON.
- The Input pane, combos, preview and sending use the same list (`GetEnabledFields`), now sorted by category and field order rather than the order in the definition.
- Tests: `tests/test_field_ordering.cpp`, 6 cases, 570 pass with g++ and SDL headers only (`test_backup_manager` and `test_preferences` not linked).

### 4p. Stage 6e, docs and templates (15 December 2026)

- Found on the way: the MPV definitions and templates used `input_power_up`, `unflip` and `btn_flare`, which were in no catalog and had no inline definition, so since 6a they showed as missing and were not sent. They are now shipped digital fields, which also fixes copies already seeded into user folders.
- `connection_established` (stage 5 task) is shipped and listed in the Resonite definition. It sends nothing until a constant, for example `Client seen`, targets it. A definition already seeded on a user's machine is not updated, enable the field there in the editor.
- The field tables in `protocols/README.md` are generated (`Protocols/FieldTableMarkdown.h`), categories and order are documented.
- Tests: `tests/test_protocol_docs.cpp` (README matches the catalog, bundled files use known or inline fields, `IB_UPDATE_DOCS=1` rewrites the tables). 572 pass with g++ and SDL headers only (`test_backup_manager` and `test_preferences` not linked).

### 4q. Stage 7a, undo and redo in the Input and Output panes (15 December 2026)

Stage 7 is split: 7a is the profile panes, 7b the protocol editor.

- `Core/SnapshotHistory.h` records snapshots of the profile's mappings (not server settings or live toggle states), so every edit is covered without a command for each. A change is recorded once no widget is held, so a drag is one entry. 50 entries.
- The history is cleared when another profile is selected, or profiles are loaded, created, renamed or deleted.
- Question 13: a binding to an unplugged device is restored unbound, its GUID is kept, so it rebinds when the device returns.
- Undo saves the profile, and reopens haptic devices.
- Buttons and shortcuts on the Input and Output pages, `Cmd` on macOS. Ctrl+Z is left to a text box while it is being edited.
- Tests: `tests/test_snapshot_history.cpp`. The restore path itself had no test then, it has since 18 December (4ag). 578 pass with g++ and SDL headers only (`test_backup_manager` and `test_preferences` not linked).

### 4r. Stage 7b, undo and redo in the protocol editor (15 December 2026)

- One history of registry snapshots (fields, categories, definitions) replaces the hand-written commands, so create, edit, delete, toggles, paths, keys, ordering, categories and import are all covered. A snapshot is taken after a save or definition delete, once no widget is held.
- Restoring rewrites the catalog file and any definition that differs, and deletes definitions the state does not have. The running flag is kept as it is now. The history clears on a reload from disk.
- The history is global to the editor, not per protocol, a restored state is always consistent, and undo selects a protocol it brings back.
- Not covered: templates, presets, backups.
- Restore has no test, the tooltip labels do (`tests/test_snapshot_history.cpp`). 579 pass with g++ and SDL headers only (`test_backup_manager` and `test_preferences` not linked).

### 4s. Stage 8, application icon (15 December 2026)

- Artwork: the icon supplied on 15 December (a joystick base under radio arcs, white on black) is `resources/icons/inputbridge.svg`, the only source. The only change to the file is a `viewBox`, so it scales. `resources/icons/make_icons.py` (needs Pillow and CairoSVG) renders it to the PNGs (16 to 512), `inputbridge.ico` (16, 24, 32, 48, 64, 128, 256), `inputbridge.icns` and `src/App/WindowIconData.h`. A new icon means replacing the SVG and running the script.
- Windows: `resources/windows/InputBridge.rc.in` becomes `InputBridge.rc` (icon plus version resource from `PROJECT_VERSION` and the suffix) and is added to the target.
- macOS: the `.icns` goes into the bundle's Resources and `MACOSX_BUNDLE_ICON_FILE` is set.
- Linux: the generated "IB" placeholder is gone. `resources/org.inputbridge.InputBridge.desktop` replaces both desktop files (`Icon=org.inputbridge.InputBridge`), the SVG and every PNG size install under `share/icons/hicolor/`. The AppImage step now reads the icon and desktop file from `resources/`.
- Window: `SDL_SetWindowIcon` from the compiled-in 64 pixel bitmap, and `SDL_HINT_APP_ID` set to the app id so Wayland finds the desktop file.
- CI: `CMakeLists.txt` stops at configure time if an icon file is missing (tried here by removing one), and `tests/test_icon_assets.cpp` checks the files and the sizes inside the `.ico`.
- Not done: the Windows resource, the macOS bundle, the AppImage and the Flatpak were not built, the Flatpak should pick the icon up through `cmake --install`. 584 tests pass with g++ and SDL headers only (`test_backup_manager` and `test_preferences` not linked).

### 4t. About page: Tools, and menu order (15 December 2026)

- The About page has a "Tools used" table below the libraries, listing GodSVG (MIT License, structured SVG editor used for the icon).
- About is now the last sidebar entry, below Diagnostics. The section ids are unchanged, only the order the items are drawn in moved.

### 4u. Stage 8b, close to tray and start minimized (16 December 2026)

- `App/TrayPolicy.h` (engine-free) decides every case, `App/TrayIcon.*` wraps SDL's tray (menu: Show/Hide, a disabled status line such as "OSC on, WebSocket off, no client", Quit).
- Settings: `Close to tray` and `Start minimized`, preference keys `CloseToTray` and `StartMinimized`, both off by default. The window is created hidden and shown once the settings are read.
- The window is hidden only when the tray exists. Quit from the tray, the Exit button and a system quit always quit. `SDL_HINT_QUIT_ON_LAST_WINDOW_CLOSE` is off so the close button is ours to handle.
- While hidden the loop still runs `UpdateLogic` (haptics, devices, servers, tray status), skips drawing, sets the Diagnostics capture as if its page were not visible, and sleeps 8 ms per pass. Battery polling uses the slower minimized interval. Audit result: the only work found inside the draw code was `DiagnosticsPanel::Tick`.
- Differences from the plan: the toggles are not greyed out beforehand, because SDL cannot tell whether a tray exists without creating one. Turning one on creates the icon, if that fails, a red note appears under the toggles and the options have no effect (the close button quits, the window starts normally). The tray icon exists only while one toggle is on.
- Not done: a left click on the icon (SDL's activate callback is not in every 3.x release, so the menu is the way back), raising the window when a second copy is started (the program has no single-instance check), a monochrome macOS menu bar icon, a 32 pixel tray icon is compiled in next to the window icon.
- **Crash report (16 December, KDE, Linux):** turning a tray toggle on aborted the program with a D-Bus assertion (`_dbus_check_is_valid_utf8`, a string that is not valid UTF-8 or is missing). The exact string is not identified yet, since the crash was not reproduced. Changes made: the app name, version and id are set explicitly with `SDL_SetAppMetadata` (SDL's tray sends them over D-Bus), the menu separator (a null label) was removed, and a crash guard was added: the preference `TrayCreateInProgress` is set before the tray is created and cleared after, so if the program dies inside the tray code, the next start turns both toggles off with a note instead of crashing at every start. Still needed from the reporter: the SDL version in `lib/sdl` and a backtrace (`gdb -ex run --args ./InputBridge`, toggle, then `bt`).
- Flatpak gets `--talk-name=org.kde.StatusNotifierWatcher`, the README documents the option and the GNOME limitation.
- Tests: `tests/test_tray_policy.cpp`, 7 cases (every option combination, "no tray never hides", system quit). The tray wrapper and the loop have no test. 591 pass with g++ and SDL headers only (`test_backup_manager` and `test_preferences` not linked).

### 4v. Stage 9, portable controller mappings (16 December 2026)

- New engine-free code in `Mappers/InputMapping/`: `DeviceIdentity.h` (GUID parser, family table for PS3, PS4, PS5, Xbox, Switch), `DeviceMatcher.h` (the ladder: exact, then model, then family, the last two only for a `portable` profile) and `ProfileDevices.h` (device table, Re-point, make portable, JSON). Parsing was checked against real USB and Bluetooth layouts for Xbox, DualSense and DualShock 4.
- Schema: `portable` and `device_match` (one entry per device with vendor, product, family, label and slot), profile version 3. A file with a lower version is copied to `mappings/backups/<name>.pre-v3.json` once before it is first rewritten. Old files load unchanged, as not portable.
- `MappingProfileStore::HandleDeviceConnectionChange` and `OutputMapper::HandleDeviceConnectionChange` use the same ladder (the profile supplies `portable` and slot). Each device now resolves once per profile, so all its bindings agree. Two identical pads: the first connected (by scan order, then GUID) is used, where before the last one overwrote the first, `Use device` picks another and is stored per device, not per binding, so two identical pads cannot yet be bound to different entries.
- Wii Remote bridge devices: with `portable`, matched by their 32 character base GUID (the machine hash is ignored), `Make portable` strips the hash. SpaceMouse bridge devices carry no hash and already match exactly.
- UI (Input pane, under the profile controls): `Import...`, `Export...` with `Make portable`, a name clash asks Replace, Keep both or Cancel, and a collapsible `Devices in this profile` list with the match level in colour, the connected device, a note when matched by model or family, `Use device`, `Re-point...` and a `Portable` checkbox. The list opens by itself when something is not found or matched loosely, and its title turns red. Re-point, Use device and Portable are covered by undo.
- Question 11 decisions: `Make portable` resets the OSC host to 127.0.0.1 and keeps ports, family matching is on for portable profiles only.
- Not done: the real-hardware check (same pad over USB and Bluetooth, Windows and Linux, the stored GUID layouts are assumed from SDL's format), the example mappings (Resonite PS4 and Xbox) and the wiki page, the Output pane's own device list for haptic targets (their devices appear in the same list, and use the same ladder), a store-level test of export then import (the store links the device code, done in 4ad by moving the JSON code out of the store).
- Tests: `tests/test_device_matching.cpp`, 16 cases (parser, ladder order and levels, two identical pads, Wii kind matching, Re-point over all six places, make portable, JSON round trip and an old file, a portable profile binding on a different GUID). 607 pass with g++ and SDL headers only (`test_backup_manager` and `test_preferences` not linked).

### 4w. Re-point preview: live Value (feedback 21, requested by marsmaantje, 16 December 2026)

- Feature requester: marsmaantje. The request: the Types, Value and Graph columns that the Diagnostics page has should also be in the table of the Re-point dialog.
- The table in `InputMapperUI::DrawRepointPreview` now has five columns: Output, Saved input, On new device, **Value** and Result. (The first version, 16 December, also had Types and Graph columns, marsmaantje's follow-up removed both, so `InputTypeText`, `m_RepointHistory` and the per-row history are gone.)
- Value: the live reading of that input on the chosen new device. An axis is shown from -1 to 1 with three decimals, a button or hat direction as `true` or `false`, a whole hat as its `SDL_HAT_*` number. A row shows `-` when it cannot be read: sensor and haptic rows, a device the app has not opened (Wii Remote and 3Dconnexion bridge devices), or an input the new device does not have.
- Why it helps: the user can move a stick or press a button on the new device and see which row reacts, before pressing Re-point. The numbers stay as saved (the rule of 4v is unchanged), this only shows what they would read.
- Layout: the dialog is no longer auto-sized. It opens at 80 % of the window width and 70 % of its height (at most 70 by 32 font heights), can be resized, and is kept inside the window. Only the table scrolls: it fills the room left above the buttons. The columns are resizable (drag a header border), Output, Saved input and On new device start at the width of their content, Value at 5 font heights, and Result takes the width that is left, so the table fits the dialog by default. A horizontal scrollbar appears only when the columns together are wider than the dialog, and a vertical one only when the rows are taller than the table. The rest of the dialog (heading, device combo, preview summary lines) is sized to the dialog: the combo is full width and the text wraps.
- Diagnostics graphs (same follow-up): the history of an entry holds one value per change, so a boolean that toggles drew a zigzag with a tooth per sample (48 samples in 110 px). Rows whose OSC type tags are all `T` or `F` now plot only the last 12 samples on a fixed 0 to 1 scale (`IsBoolRow`, `kBoolGraphSamples` in `DiagnosticsPanel.cpp`), which is about the line density of the old Re-point graph. Numeric rows are unchanged. `NetworkDebugPanel.cpp` has the same call but is not in `CMakeLists.txt`, so it was left alone.
- Not done: the data type of the output field (for example the OSC type of the field the row feeds) is not shown, because the preview rows carry only the field id, showing it needs a registry lookup per row. A test for the new code is not added: the reading needs an open SDL joystick, so it is checked by hand. The change was not compiled in the sandbox (no SDL or Dear ImGui headers there), so a build on a platform that has them is the first thing to check.

### 4x. Stage 9, badge on unbound rows (16 December 2026)

- A binding whose saved device is not connected showed a plain `None` in its device combo, the same as a binding that was never set. The device combo now shows `Not found: <saved label>` (for example `Not found: PS5 controller`) in red, with a tooltip that says the binding does nothing until the device is plugged in or re-pointed. Covered: the axis source combo (`DrawAxisCombo`, used by the analog output, analog to digital and channel mix rows), the digital output device combo and the button to analog device combo. Helpers `IsUnbound` and `UnboundLabel` sit next to `MatchColor` in `InputMapperUI.cpp`.
- Not done: the Output pane's haptic target device combo has no badge yet. Not compiled (no SDL or Dear ImGui headers in the sandbox) and not seen on screen.

### 4y. Undo gaps and haptic target badge (16 December 2026)

- Protocol selection (OSC and WebSocket, send and receive) is now part of the profile undo history. Undo keeps the live hosts, ports and switches.
- Fixed: choosing `None` as a protocol did not reach the server, so a later save could restore the old one.
- The Output pane's haptic target combo shows `Not found: <device>` for a saved device that is not connected.
- Not compiled with SDL and Dear ImGui, and not seen on screen.
- Still without undo: creating, renaming, deleting and importing profiles (each clears the history), server host, port and enable settings, application settings, templates, presets and backups.

### 4z. Shortcut routing and tray server switches (16 December 2026)

- Undo and redo shortcuts use `ImGuiInputFlags_RouteGlobal`, so they no longer need keyboard focus inside the page.
- The tray menu has separate `OSC server` and `WebSocket server` checkboxes that start and stop them, the status line shows the client state only.
- Not compiled with SDL and Dear ImGui, and not tried on a desktop.

### 4aa. Tray symbols and undo on the Profiles page (16 December 2026)

- Tray entries start with a symbol, SDL tray entries take no separate icon.
- The Profiles page has the Undo and Redo buttons and shortcuts, so `Auto-map` can be undone there.
- Built on Linux. Undo and redo tried on screen under Xvfb without controllers, the tray menu not seen.

### 4ab. Local MinGW build: `__cpuid` clash (17 December 2026)

- Found on a local Debug build with MSYS2 UCRT64 (GCC 16.1) from VS Code. Translation units that include nlohmann_json before SDL fail (`test_protocol_data`, `OSCProtocol.cpp`, `WebSocketProtocol.cpp`, `ProtocolEditorWindow.cpp`): GCC's `<cpuid.h>` defines a 5-argument `__cpuid` macro, which then breaks the 2-argument function declared by mingw-w64's `<intrin.h>` that `SDL_assert.h` pulls in. Linux, MSVC and the CI Windows jobs (which use MSVC through `ilammy/msvc-dev-cmd`) are not affected.
- Fix, without touching `lib/`: under `if(MINGW)`, `-include intrin.h` is added for C++ files of the `InputBridge` target (`CMakeLists.txt`) and of every test target (`tests/CMakeLists.txt`, set after GoogleTest so it is not affected). `<intrin.h>` is then always read first, its include guard stops it being read again after the macro exists.
- Not built with MinGW in the sandbox (no `lib/` folder and no MinGW there). First thing to check: delete the CMake cache, reconfigure and rebuild locally. If the error remains in a vendored library's own sources, it needs a separate fix.

### 4ac. Resonite gamepad mappings from 0.9.0 (17 December 2026)

- Source: `InputBridge_SnubbleJr_Mappings.zip` (six 0.9.0 profiles, the protocol `6144e2a87b5bac50` and a user `input_fields.json` with 34 custom gamepad fields). The profile keys (`mappings`, `button_mappings`, `osc_output_*`) are unchanged in 0.14.0, so the profiles load as they are, what changed is the protocol file and the catalog.
- Protocol: `protocols/definitions/6144e2a87b5bac50.json` (same id, so the profiles still resolve) and `protocols/templates/Resonite_OSC_Gamepad.json`. `direction` is now `send`. The `button_0` to `button_21` and `axis_0` to `axis_9` fields were only in the user's old catalog, so their label, category and type are written inline in the protocol (as the Steam Link definition does) and the app needs no catalog edit. OSC paths are unchanged.
- Mappings in `mappings/`: `Resonite OSC Gamepad - Xbox`, `- Steam Controller`, `- HID Guitar`, `- Legacy Guitar`. Each is written like a `Make portable` export: `profile_version` 3, `portable` true and a `device_match` entry per GUID (vendor and product id from the GUID, label from the profile name). Axis entries gain explicit `range_min` and `range_max` (-1 and 1, the defaults). Bindings, axis and button numbers, deadzones and inversions are unchanged. Checked by script: every target id resolves in the protocol.
- Not shipped: the 0.9.0 files `PS4` and `Modern Guitar` are byte for byte copies of `HID Guitar` (same GUIDs, vendor 0x1209 product 0x2882, and an internal name of `HID Guitar`), so `PS4` is not a PS4 mapping. Anything that was not in the supplied zip is not needed, so there is no separate PS4 or Modern Guitar mapping.
- `HID Guitar` lists two GUIDs with the same vendor and product (they differ in the name checksum). With `portable` both resolve to the one connected guitar.
- Not run in the app or compiled: the files were produced and checked with a script. First check: import a mapping, confirm the device report, and watch `Resonite OSC Gamepad` appear under Protocols and in the template list.

### 4ad. Profile JSON moved out of the store, round trip tests (17 December 2026)

- Why: the stage 9 test task for export then import was open because `ParseProfile` and `SerializeProfile` lived in an anonymous namespace inside `MappingProfileStore.cpp`, which links `DeviceManager`, `OutputMapper` and both servers, so nothing could test them without the whole engine.
- Change: the JSON conversion (the `Parse*` and `Serialize*` functions, the two mode enum macros and `kProfileVersion`) moved unchanged into a new header, `src/Mappers/InputMapping/ProfileJson.h`, as `inline` functions in `InputMapping`. The only edits are `inline`, the include and removing the old copy. The code was compared against the original text. `MappingProfileStore.cpp` includes it and behaves as before, `ExportProfile`, `ImportProfile`, `LoadProfiles` and `SaveProfile` call the same functions.
- Tests: `tests/test_profile_roundtrip.cpp`, 17 cases, registered in `tests/CMakeLists.txt` (with `IB_SOURCE_DIR`). Every section of a profile survives save and load, including an inverted custom range, a hat mask, all three constant kinds and the server settings, a second save is identical to the first, a file on disk round trips, a 0.13.0 style file (no version, `is_toggle`) loads unchanged, as not portable, and is upgraded on the first save, keys from a newer version are ignored, a file without a name is rejected. For export: `Make portable` drops the Wii Remote hash, resets the host and keeps the ports, leaves the original profile alone, never changes a button, hat or axis number, lists every device once, and re-export is stable. A portable file binds by model (DualSense over Bluetooth) or by family (another Xbox pad) on a different GUID, and an unshared file does not. The files in `mappings/` all load and round trip, the four Resonite files are version 3 and portable with a `device_match` entry per device, every target id resolves in its protocol definition (the three legacy names `Steering`, `Throttle` and `Brake` in `MPV Car Steering Wheel` are allowed, as in `kGenericOutputs`).
- Checked: compiled with g++ (C++20, `-Wall -Wextra`, AddressSanitizer and UndefinedBehaviorSanitizer) against the SDL 3.2 headers, nlohmann_json and GoogleTest 1.14, 17 of 17 pass. Three deliberate breakages of the code under test (Wii hash kept on export, `range_max` not saved, host not reset by `Make portable`) each made tests fail. The 19 test targets that need only their own source file were also built and run: 305 of 305 pass. The other 12 targets need liblo, uWebSockets, the stubs or the engine and were not built.
- Not checked: `MappingProfileStore.cpp` was not compiled, because it needs liblo, Dear ImGui and the other submodules that the sandbox does not have. The change there is a removal plus one include, and nothing else in `src/` used the moved names, but a full build is the first thing to do. The store's own folder handling (name clash, activation after import) is still only covered by hand.
- Found while writing the tests: a Wii Remote GUID with a machine hash is the only place `Make portable` changes a stored GUID. Everything else is carried as is, so a profile exported from a Bluetooth pad still lists the Bluetooth GUID and relies on the ladder to match it elsewhere. This is as designed in 4v and is now pinned by a test.

### 4ae. Wiki updated for 0.14.0 (17 December 2026)

- Source: `InputBridge_wiki.zip` (ten pages). Every statement added or changed was taken from the source, from `docs/Haptic_Reference.md` or from this document, not from memory of the older wiki. The type strings of all 27 haptic rows in the generated reference were compared with the OSC page by script.
- Pages changed: `Building-from-Source`, `Input-Mapping`, `Protocol-System`, `OSC-Reference`, `WebSocket-Reference`, `User-Interface`, `Network-Servers`, `Quick-Start-Guide`, `Home`. `Building-from-Source` has one change: the AppImage command now uses `resources/icons/inputbridge.svg`, `resources/org.inputbridge.InputBridge.desktop` and `--executable`, as in the CI workflow since stage 8. `Device-Visibility` is unchanged.
- Added: analog to digital mappings and channel mixes (neither was in the wiki), the Range presets including `0..-1`, `1..-1` and Custom with an inverted marker, input display styles, constants with both System sources and the precedence rule, sharing a mapping (the match levels, the device report, Re-point preview, two identical pads, what to tell a team, the shipped example mappings), undo and redo with what is and is not covered, the profile file backup `mappings/backups/<name>.pre-v3.json`, the editable field catalog (Edit on every row, overrides, Restore default, `[system]`, Missing fields, change of type warning, categories, ordering), the full built-in field lists (58 output, 28 input), a Diagnostics section, the Profiles section, the Output page's Command reference.
- Errors found in the old wiki and corrected:
  - Periodic `wave_type` was listed as 0 Sine, 1 Triangle, 2 Sawtooth Up, 3 Sawtooth Down. The code has 0 Sine, 1 Square, 2 Triangle, 3 Sawtooth Up, 4 Sawtooth Down (`HapticPeriodicType`), so the example marked "Triangle" played a square wave. Fixed on the OSC and WebSocket pages. The same stale list was in a comment in `HapticParser.cpp` (the open item of 4g), that comment is corrected too.
  - The legacy periodic layout was written `iiififfii` (with `wave_type`), it is `iififfii`.
  - `/inputbridge/haptics/*` (short and long, and the subchannel form) are documented on the OSC and Network pages, but nothing in the source registers them since the 0.11.0 restructure. Removed.
  - The subchannel tables left out the slot argument and the example sent messages without it. The handler takes the slot from the argument and the path only gives it a distinct address. Rewritten with the full layouts.
  - The device id was described as an SDL instance id (WebSocket page) or left undefined. It is the virtual id of a haptic target on the Output page.
  - "Both are always active regardless of protocol selection" was wrong: a protocol that lists a field decides its path and enabled state (`RebuildInputHandlersFor`).
  - Mapping profiles were said to live in the XDG config directory, the code uses the data directory (the User Interface page already said so).
  - Presets and templates were described as two things, the editor has only **Save as Template** and a Template dropdown. The "Preset" steps in the Quick Start and Protocol pages are corrected.
  - The sidebar was drawn with eight entries, there are ten (Profiles and Diagnostics were missing), and Diagnostics was described under Input.
  - Custom fields "can be deleted or renamed" and hand editing was the way to change a shipped field, any field can now be edited.
- Checked: all internal links and anchors resolve, every table has consistent columns. The one broken link, `../../releases` on the Quick Start page, was there before and is left alone.
- Not checked: the pages were not rendered on GitHub, the button and section names come from the source strings, not from the running app, so a label that differs on screen should be corrected in the wiki. The wiki repository is separate from this one.

### 4af. Full Linux build, 710 tests, first look at the running app (18 December 2026)

- Build: the whole application and all test targets build on Linux (GCC 13, Ninja, Debug) with the real SDL 3 (main branch, 3.2.10 lacks `SDL_HapticEffectID`), Dear ImGui (docking), liblo, uWebSockets v20.80.0 and uSockets at the pinned commit. This removes the "not compiled with SDL and Dear ImGui" caveat on Linux for 4w, 4x, 4y, 4z, 7a and 7b.
- Tests: `ctest` runs 710 of 710 with none skipped, including `test_backup_manager`, `test_preferences`, `test_haptic_parser`, `test_network_debug` and the profile tests that earlier runs could not link.
- Running app (Xvfb, software renderer, no controllers, Linux only): seen and working: the red `Not found: <device>` badge on unbound rows (4x), Undo and Redo on the Input and Profiles pages, Auto-map enabling Undo, the device list under Profiles (opens by itself, red title, `not found - 21 bindings`, Re-point, Import, Export, Make portable, Portable), the Constant Outputs section (stage 5), all four Resonite mappings and the Resonite protocol present on a fresh data folder (4ac).
- Fixed: the Constant Outputs table used a fixed 190 px Value column and a 55 px System column, so the header read `Syst...` and the Field combo shrank to about 90 px in a 700 px window. The fixed columns now scale with the font (Value 6.5, System 3.6 font heights), the Field and trailing columns share the rest by weight (4 and 2.2) so `Delete` is no longer clipped. Checked at the default width and at 700 px.
- Fixed (second pass): at 700 px the Button to Analog and Digital Output tables shrank the Device column to `D...` and clipped `Bind` and `Delete`, and the Analog to Digital table had the same fixed pixel widths. The three tables now size their fixed columns from the font, give the Device or Axis Source column the larger stretch weight, and keep a minimum width (32, 33 and 37 font heights, `BeginTableMinWidth` in `InputMapperUI.cpp`). In a pane narrower than that the table sits in a child window with its own horizontal scrollbar, so rows stay readable and the page's vertical scroll is unchanged. The first attempt, `ImGuiTableFlags_ScrollX` on the table itself, collapsed the table to its scrollbar and was dropped. Checked at 700 px with the Xbox profile's 21 Button to Analog rows, and at the default width, where no scrollbar shows. The Output pane tables and the Re-point preview were not checked.
- Still not seen: Diagnostics, Protocols editor, Settings and tray, the Output pane, any UI scale other than the default, the Re-point preview with a connected device, and everything that needs real controllers or another platform.

### 4ag. Restore path test, tray notification and checkbox labels (18 December 2026)

- Stage 1: the check at narrow widths and UI scales moves to the next version (stage table, 4a and the stage 1 task list are updated, the narrow layout fixes of 4af stay).
- Stage 8 and 8b: the reporter confirmed the tray icon works on KDE Plasma and Windows. Not covered by that: X11 against Wayland on KDE, the other desktops, macOS, and the Flatpak and AppImage builds.
- Stage 7 restore test: `MappingProfileStore::EditState` and `RestoreEditState` kept their logic inside the store, which links the engine. The two pure parts moved unchanged in behaviour into `ProfileJson.h` as `EditStateOf` and `ApplyEditState` (the store calls both, and the protocol switch, `SnapshotServerSettings`, haptic target hand-over and save stay in the store). One difference: the haptic targets are now detached before the state is parsed, so a state that fails to parse hands them back in the `catch`.
  - `tests/test_snapshot_history.cpp`, 6 new cases (`RestorePath`): undo puts every section back, undo then redo through a real `SnapshotHistory` gives both states, the name and live server settings (host, ports, switches, toggle states) are kept, protocol ids are reported and not applied, a binding to an unplugged device keeps its GUID (question 13), text that is not a state throws and changes nothing. Two of the cases fail when `constantMappings` is dropped from the restore (tried).
  - Not covered: `ProtocolRegistry::RestoreSnapshot` (stage 7b, it writes files and needs `ProtocolRegistry`), the store's own steps around the call (closing haptic devices, `UpdateActiveProtocols`, saving).
- Tray menu: the OSC and WebSocket entries were already checkboxes, their label no longer starts with a symbol (`OSC server`, `WebSocket server`). The other entries keep their symbol.
- Tray menu stays open after a click: **not possible with SDL's tray.** SDL closes the native menu on every entry click on every platform and has no option for it. Decision (18 December): keep the checkboxes, the menu closes. The ways around it (an own ImGui popup near the icon instead of the native menu) were not chosen.
- Tray notification for a connected device (SDL's tray has no notification call):
  - `App/DeviceNotification.h` (engine-free): shown only while the tray icon exists and not in the first 5 seconds after start (devices that are already plugged in are reported as connections too), the text is `<device name> connected` with the name cleaned and cut at 80 bytes.
  - `DeviceManager::SetDeviceConnectedCallback`, called for an SDL joystick or gamepad, a Wii Remote or Balance Board and a 3Dconnexion device. Virtual joysticks are skipped (bridge joysticks of the two bridged families and the app's own virtual devices), the real device is reported by its own scan.
  - `App/DesktopNotifier.*`: Linux calls the freedesktop `Notify` method with `gdbus` and falls back to `notify-send`, started with an argument list (no shell) on a worker thread. No library is linked. Windows and macOS return false, no backend yet. Flatpak gets `--talk-name=org.freedesktop.Notifications`.
  - Checked: under `dbus-run-session` with `dbus-monitor` the call arrives as `Notify(s, u, s, s, s, as, a{sv}, i)` with a name containing an apostrophe, a double quote and a backslash intact. This found that `gdbus` reads an untyped `[]` as a string when it cannot introspect the service, so every argument is typed. Not seen: a real notification on a desktop, `notify-send` as the fallback (not installed here).
  - Corrected: an earlier note in this work claimed libdbus was already a build dependency. It is not, `LinuxWiimoteBluetoothPairing.cpp` is not in `CMakeLists.txt`.
  - Tests: `tests/test_device_notification.cpp`, 6 cases (needs a tray, startup grace, message text, name cleaning, long and multi-byte names, GVariant quoting). 12 new cases in two targets, so 722 are expected in a full `ctest` (710 plus 12), which was not run in this pass.
- Checked here: the changed sources compile (`-fsyntax-only`) against SDL main, Dear ImGui docking, liblo and uWebSockets headers, and the profile, tray policy, device matching, snapshot history and notification tests pass with g++ and sanitizers. A full build and `ctest` was not run in this pass.

### 4ah. Disconnect notification, icons, setting, aligned server entries (18 December 2026)

- Count of the task lists in section 5 (18 December): 131 tasks, 121 done, 1 moved to the next version (stage 1 narrow widths), 9 open (stage 10: 8, stage 9 real-hardware check: 1).
- Disconnect: `DeviceManager::SetDeviceChangedCallback(name, kind, connected)` replaces the connect-only callback. Reported on SDL joystick removal, a stale Wii Remote and a 3D mouse that went away, none for virtual devices. The removal paths report from inside the `remove_if` predicate, because the elements after `remove_if` are moved-from. Text: `<device> disconnected`.
- Icons: the placeholder came from asking for the app's own icon name, which is only in the icon theme once the app is installed. The notification now names standard icons from the freedesktop naming list: `input-gaming` (gamepads, Wii Remote and Balance Board) and `input-mouse` (3Dconnexion), the same icon for connect and disconnect. Seen in the D-Bus call, not on a desktop (an icon theme without `input-gaming` would still show a placeholder).
- Setting: Settings, `Notify when devices connect or disconnect`, preference `NotifyDeviceChanges`, on by default. It acts only while the tray icon exists.
- Tray alignment: the gap was the check indicator gutter the desktop reserves for every entry once one entry is a native checkbox. The two server entries are now buttons whose label starts with a box glyph (`\u2611` or `\u2610`), so all entries share one left edge. Trade-off: they are no longer native checkboxes, and the state changes on the next menu refresh (a click refreshes it within a frame). Not seen on screen.
- Tests: `tests/test_device_notification.cpp` grows to 9 cases (setting off, disconnect text, icon per kind), so 725 are expected in a full `ctest`, not run in this pass. The changed sources compile against SDL, Dear ImGui, liblo and uWebSockets headers.

### 4ai. Tray restore, Windows notification, Windows test fix, Settings tidy-up (19 December 2026)

- Stage 9 is complete (reported 19 December): the real-hardware check is done. The stage table and 4a say so.
- Tray restore bug: showing the window from the tray reset its size and state. Cause: `Application::ShowFromTray` called `SDL_RestoreWindow` on every show, and for a window that is maximized (not minimized) that un-maximizes it. Fix: `HideToTray` takes a snapshot (maximized, minimized, fullscreen, and the position and size of a normal window) and `ShowFromTray` calls `SDL_RestoreWindow` only for a minimized window, then puts back whatever the platform lost (maximize, fullscreen, or the saved rectangle). A window hidden while minimized is left to the system. The decisions are engine-free in `App/WindowRestore.h`, 10 cases in `tests/test_window_restore.cpp`. Not seen yet on Windows: a maximized, a normal and a minimized window each hidden to the tray and shown again.
- Windows device notification (`DesktopNotifier.cpp`): SDL's tray icon cannot carry a balloon (its window and id are private), so one worker thread owns a hidden message window and an icon of its own and sends a `Shell_NotifyIcon` balloon, which Windows 10 and 11 show as a toast with the app icon. The icon is added when a notification is sent and removed after 10 idle seconds, at most 8 are queued, and an icon lost to an Explorer restart is added again. `DesktopNotifier::SetAppIcon` is called at startup and `DesktopNotifier::Shutdown` before `SDL_Quit`. `shell32`, `user32` and `gdi32` are linked on Windows. **Confirmed working on Windows (19 December, reporter).** macOS still has no backend. The toast does not appear when Focus Assist or do-not-disturb is on, or notifications are off for the app.
- Windows test failure: `ProfileRoundTrip.SurvivesAFileOnDisk` failed on Windows with `remove_all: The process cannot access the file because it is being used by another process`. The test removed its temp folder while its `std::ifstream` was still open, which Linux allows and Windows does not. The stream is now read inside its own scope and closed first, and both `remove_all` calls (the one in `TempDir` and the cleanup) use the `error_code` form so a leftover folder cannot fail a test. All other tests passed on Windows. With the 10 new window cases, 735 are expected in a full `ctest` (725 plus 10), not run in this pass.
- Settings page needs a tidy-up (noted 19 December, reporter): the page is cluttered. It has grown by a few options per stage and now holds about 20 controls in one column: frame rate and VSync, battery LED, 3Dconnexion support, gamepad and keyboard navigation switches, slider edit buttons, the three tray options, UI and font scale with `Scale with Window` and `Reset UI`, the colour theme, external folders, the Linux permission rule and `Check for common issues`, with only a few separators between them. To plan, not started:
  - [x] List every control on the page (27 buttons, boxes, sliders and combos, none added or dropped, checked by comparing the control labels before and after).
  - [x] Group them under headings (done 19 December, see 4aj).
  - [x] Put the rarely used options (performance, Linux troubleshooting) in their own groups at the end (done, see 4aj; folding them was tried and dropped).
  - [ ] Check the page at the smallest and largest UI scale together with the narrow-layout work in `Later: portrait and narrow layouts`.

### 4aj. Settings page regrouped (19 December 2026)

- `UI/SettingsPanel.cpp`, `DrawSettingsContent`: same controls, same preferences, same signature, only the order and the headings changed. Six groups, each with a `SeparatorText` heading (a first version folded Performance and Troubleshooting under collapsing headers, replaced by plain headings on 19 December at the reporter's request, so nothing on the page is hidden):
  - **Appearance:** colour theme (with Refresh), UI scale, font scale, Scale with Window, Reset UI, Input Display, Slider Edit Buttons.
  - **Window and tray:** Close to tray, Start minimized, device notifications, the tray error line.
  - **Devices and input:** 3Dconnexion support, Battery LED and poll interval, the gamepad and keyboard navigation switches.
  - **Files and folders:** the six folder buttons (no heading of their own any more).
  - **Performance:** the frame time line, VSync and Framerate Limit.
  - **Troubleshooting** (Linux only): the udev rule buttons and `Check for common issues`.
- The notification tooltip now says Linux and Windows (it said Linux only).
- Checked: compiles against SDL main, Dear ImGui docking and nlohmann json headers with the same two warnings as before (an unused `resetW` and an unused `show_named_inputs`, both older). The control inventory is identical before and after (27 controls). Not seen on screen: the section order and spacing, the page at narrow widths and at the smallest and largest UI scale.
- Not done: help text under each heading, and folding the rarely used groups (Performance, Troubleshooting) if the page still feels long. A decision for later, the first version had them folded.

### 4ak. Version 0.14.0-beta (19 December 2026)

- The reporter considers 0.14.0 a beta at this point. `INPUTBRIDGE_VERSION_SUFFIX` in `CMakeLists.txt` is now `-beta` (the window title, About page and installer version strings follow it). The release workflow already marks a tag containing `-beta` as a prerelease, so a tag such as `v0.14.0-beta` publishes as one.
- Full `ctest` passes on Windows (reporter, 19 December). Window restore from the tray and the Windows device notification are confirmed there as well.
- Still open before a final 0.14.0: the in-app checklist on each platform, the on-screen checks listed in 4a (narrow widths and the Settings page at the smallest and largest UI scale, stages 5 to 7 in the running app), the macOS builds, X11 against Wayland on KDE with the other desktops, the Linux notification on a real desktop, and the feedback replies.

## 5. Recommended stages

### Stage 1: weight entry, page layout and inverted ranges (S to M)

Feedback 10 and 9. Two small fixes that unblock the channel mix, the first thing a user of the feature meets.

Typing a weight (10):

- [x] (13 December: reporter confirms the pen button is there) Reproduce on the Input page (confirmed by the reporter: no pen button on the weight sliders) at the default window width and ui scale, and with `Slider Edit Buttons` on and off.
- [x] (13 December: remaining button rows now wrap when the cell is narrow, checked by reading and building, not on screen) (partly done: the weight rows and the Inv, DZ, Range, Min and Max row now wrap, the other tables still to audit) Audit every table and row on the Input page for widgets that ignore their column: list each `SetNextItemWidth(-FLT_MIN)`, fixed width or `SameLine` that is wider than the cell (combos with a button after them, the range min/max fields, delete buttons, the sensor and channel mix rows). Fix them with one layout helper that takes the cell width, subtracts the trailing buttons and clamps, instead of per-site numbers.
- [x] In `EditableSlider.cpp` reserve the pen button width in the slider width (use `-(penWidth + ItemSpacing.x)` instead of `-FLT_MIN` at the call sites, or let `UI::SliderFloat` do it when the remaining width is negative). Fixing it in the widget covers every table that uses it.
- [~] (18 December: moved to the next version) Check the result at narrow window widths, at the smallest and largest UI scale, and with the sidebar open and collapsed.
- [x] Widen the weight column (done: 150 px, resizable not done) with a sensible minimum (`WidthFixed 120` is the cause of the clip).
- [x] Let a typed weight go beyond the slider range (the slider keeps -2 to 2 for dragging, typing accepts a wider range, for example -10 to 10, with a warning colour past 2). Today a typed value is clamped to the slider range.
- [x] Show the Ctrl+Click hint in the slider tooltip (added in `EditableSlider.cpp`, so every slider gets it).

Inverted output range (9):

- [x] Remove the min <= max swap in the custom range block of `DrawAxisCombo`. `ApplyOutputRange` already computes `min + (r + 1) / 2 * (max - min)`, which inverts correctly when min > max.
- [x] Show an "inverted" marker next to the Min and Max fields when min > max, so a mistyped drag is visible instead of blocked.
- [x] Add presets `0..-1` and `1..-1` to the Range combo (append, never reorder: `outputRange` is stored as an index in profiles).
- [x] Document the current workarounds in the tooltip: a weight of -1 on a `0..1` source, or Inv with the `-1..0` preset (invert runs before the range in `ProcessAxis`, so raw min gives 0 and raw max gives -1).
- [x] **(test)** `ApplyOutputRange` with min > max, with each preset, and the Inv plus preset combination. If the function is not reachable from the tests (it is in an anonymous namespace), move it to `InputSignalProcessing.h`.
- [x] **(test)** A profile with min > max saves and loads unchanged (`test_input_source_json.cpp`, 4 cases, the converters moved to `InputSourceJson.h`, tested at the JSON level, not through the file store) (`range_min`, `range_max`).

### Stage 2: input names, icons and tooltips (M)

Feedback 2a, 2b, 2c. The Devices pane and the Input pane must name the same input the same way, and the user chooses how.

Three display styles for an input (from the reporter):

| Style | Example (PlayStation pad, button 0) | Source |
| --- | --- | --- |
| Icon | the PS X glyph | `InputLabelProvider` glyph, Kenney font |
| Mapping name | `Cross` | `InputLabelProvider` name for the controller family (the name InputBridge's own mapping uses) |
| SDL name | what SDL reports for the input (for a gamepad its button identifier or label, for a plain joystick SDL gives no name, so the raw index `B0`) | SDL |

The chosen style is drawn in the main text, the tooltip shows the other two, plus the raw index. Example: style Icon draws the glyph, the tooltip reads `Cross (mapping) · B0 (SDL)`.

- [x] A setting `input_display_style` (Icon, Mapping name, SDL name) in preferences, replacing the two-way `show_named_inputs` toggle. Migrate the old value: icons on becomes Icon, off becomes SDL name. Default stays Icon.
- [x] (feedback 14) Virtual Devices header collapsed by default, open only while it has devices.
- [x] A quick switch for it: a small combo or cycle button at the top of the Devices pane and the Input pane, plus the entry in Settings, so the user can change it where they are looking (feedback: "you should be able to change the current displaying").
- [x] One formatting function, `FormatInput(dev, kind, index, style)` returning main text, optional glyph and tooltip text. It lives next to `InputLabelProvider` and is the only place that decides the three strings.
- [x] Devices pane: draw by style and hover tooltip on every button, hat direction and axis with the two other names and the raw index. Same tooltip in the numbered mode.
- [x] Input pane: make `ButtonDisplayName` in `InputMapperUI.cpp` call `FormatInput`, so the dropdown rows, the closed combo preview and the table cells follow the style. Fall back to `Button N` only for devices without bindings.
- [x] Icon style inside combos: check that the Kenney font is pushed inside `BeginCombo` and the rows, keep row height constant so mixed icon and text rows do not jump.
- [x] Apply to the axis combo, the hat entries (`Hat 0 Up`), the button-to-analog table and the analog-to-digital table, so no combo is left with raw numbers.
- [x] The tooltip also lists the OSC field the input is currently mapped to, if any (cheap to add, and it answers "what is this B0 used for").
- [x] Keep the stored value unchanged (button index, hat index and mask), this stage changes display only.
- [x] (formatter only, `InputLabelProvider` itself is not under test) **(test)** `FormatInput`: all three styles per controller family, joystick without bindings, SpaceMouse, Wii and Balance Board, tooltip contains the two other forms. The existing tests `test_classic_dpad_button_skip.cpp` and `test_spacemouse_protocol.cpp` show the pattern.
- [x] **(test)** Preference migration from `show_named_inputs`.

### Stage 3: haptic command reference (M)

Feedback 3. Make the receive side visible, correct and written once.

- [x] Move the table of haptic fields (id, path, type string, effect kind, side) out of `OSCServer.cpp` into a header, for example `Network/HapticFieldTable.h`, with argument names and a one line description per field added. `OSCServer` registers its methods from it as it does now.
- [x] Add the subchannel form (`/haptic/<effect>/<slot>`, rumble, constant, periodic, condition only, gain has none) and the rule that the slot argument is still required, to the same header as data.
- [x] (port and ids shown, the user-edited path is not shown, the defaults are, not seen on screen) Output pane: a "Command reference" section below the target table. One row per effect with the OSC path, the type string, the argument names, an example message, the WebSocket `effect` name and a copy button. Show the listening port and the virtual device id of each target next to it (the id is the first argument).
- [x] (13 December: argument line under the path, not seen on screen) (not done) Protocols editor: show the type string and argument names for a haptic input field in its row, next to the path edit box, and keep the `Reset` button to the default path.
- [x] Rewrite the haptic sections of `README.md` and `protocols/README.md` from the table (fixes every row of 3.3). Resolve the DualSense `off` arguments (type string `i` against the comment "no args") against `HapticDispatcher`.
- [x] Generate the Markdown reference from the table with a small script or a test helper, so the docs cannot drift again.
- [x] **(test)** Every entry of the table has a unique path and side, a type string whose length matches the argument names, and (for the subchannel effects) a matching `ParseSubchannelPath` result. Extend `test_osc_subchannel.cpp` and `test_haptic_parser.cpp`.
- [x] **(test)** The generated Markdown equals the committed Markdown.

### Stage 4: OSC and WebSocket debug tab, and diagnostics (M)

Feedback 1a, 1b and 13. One new tab, `Network Debug` (named so it is not confused with the existing text `Debug Log` page), shows all OSC and WebSocket messages, sent and received. Request 13 contains the live receive viewer of 1a, so the two are built as one. The outbound preview (1b) moves to Diagnostics.

What the tab shows (13, 1a):

- Every message the app sends and receives, on both transports, with a direction marker (`out` or `in`).
- Grouped by client IP, then by path (OSC path or WebSocket key or effect name). A group holds one row per path, later messages for a path only update that row's values, they do not add rows. For OSC the client is the sender host and port of a received message and the destination host and port of a sent one. For WebSocket it is the connected client's address.
- Each row shows the current value(s), the type string, a change counter, the time of the last message and the message rate. "Only update the values" means the value cell changes in place and flashes on change, there is no scrolling list.
- Received messages are colour coded in three states:
  - **Active (green):** the path or key is handled right now: an entry of the haptic table (`kHapticFields`, including the subchannel form `/haptic/<effect>/<slot>`) or a field path or WebSocket key of the protocol definition that is active for that transport.
  - **Inactive but known (orange):** the path or key belongs to something the app knows but that is not in use now: a field of a saved protocol definition that is not active, a catalog field the active definition does not enable, or a haptic path whose target is not set up (decided).
  - **Unknown (red):** no match anywhere. These stay visible and are not dropped.
  - Colour is never the only signal: each row also carries a small text badge (`active`, `inactive`, `unknown`) and a tooltip naming the match (for example "haptic rumble, target 0" or "field axis_x of the Steam Link definition, not active"), so the tab is readable with colour blindness and in a screenshot. The three colours need a check against both themes.
  - Sent messages use a neutral colour, because the app built them from its own active protocol.
- Controls: pause, clear, filter by IP or path text, show only in or only out, show only unknown, `Changing only` toggle (hides paths whose value has stopped changing), collapse an IP group, sort by name or last change.

Tasks:

- [x] (ids 8 and 9, the section is not persisted so no migration, both reuse existing icons) New sidebar entries `Network Debug` and `Diagnostics` (decided: Diagnostics is its own entry). Adding it shifts the later entries: check whether the selected page index is persisted in preferences and keep old values mapping to the right page.
- [x] Capture points. Receive: the OSC handlers in `OSCServer` (`generic_handler`, `dynamic_field_handler`, `haptic_subchannel_handler`, the table handlers) and the inbound parse in `WebSocketServer`. Send: the OSC send path (`m_send_address`) and the WebSocket send and broadcast path. Each capture point pushes one record (transport, direction, peer host and port, path, type string, arguments, timestamp, known flag) to one small thread-safe store. The handlers run on the network threads and the UI on the main thread.
- [x] Capturing sent messages must not slow the send loop: the send path pushes a record only when the Network Debug tab or a debug flag is active, and does nothing otherwise. Sent messages go out at the input poll rate, so the same one-slot-per-path rule below is essential.
- [x] Store. A map from (transport, direction, peer, path) to the latest arguments, a change counter, the last change time and a message rate. No history beyond a short sparkline of recent values per entry, so memory stays bounded.
- [x] Known check. One engine-free function `ClassifyPath(transport, path, typeString, registry) -> {state: Active | InactiveKnown | Unknown, reason}`, shared with the stage 3 haptic table and `ProtocolRegistry`, so the colour coding and the real dispatch cannot disagree. "Active" must use the same lookup the dispatcher uses. Build an index of paths and keys over all saved definitions once and rebuild it when definitions or the active selection change, not per message.
- [x] Row detail on click: all arguments in full, the raw type string, the known reason, and a copy button for the path and for a ready-to-send test message.
- [x] Values of a type the viewer does not know (blobs, strings) are shown as the type plus a short text, a malformed message never crashes the UI.
- [x] Bound the store (maximum peers and paths, the oldest quiet entry is dropped) so a port scan or a noisy sender cannot grow it without limit. Show a notice when an entry was dropped.
- [x] (covered by the classifier: an id with no target shows as inactive with the reason, this is not a confirmation that the device played the effect) (not built) Optional on haptic paths: show whether a target accepted the command (virtual id found or not). Build it only if the capture can reach `HapticDispatcher` cheaply, otherwise leave it for later.
- [x] Settings: option to keep the capture on while the tab is closed, off by default. Option to save the current table to a text file for a bug report.

Side by side view (16):

A toggle on the Diagnostics page switches between the current tabbed view and a view that shows send and receive next to each other. It builds on the merged page described in 4i.

- [x] Add a `Side by side` toggle below the toolbar checkboxes, off by default, so the four tabs stay the normal view. Save the choice in preferences.
- [x] With the toggle on, show two tabs, `OSC` and `WebSocket`, each with send in the left pane and receive in the right pane, both with a heading. With it off, show the four tabs as now.
- [x] Each pane groups by client and scrolls on its own, vertically and horizontally. Reuse `DrawView` for both, with a separate ImGui ID per pane.
- [x] The toolbar stays shared by both panes. `Unknown only` filters the receive pane only, the State column stays hidden in the send pane, and clicking a row in either pane opens the same details modal.
- [x] Check narrow windows and large UI scales: the table columns are wide, so the panes stack when the page is narrower than 55 times the font size (on-screen check still needed).
- [x] Manual check: with a client connected, send and receive on both transports, switch the toggle both ways, and restart to confirm the choice persists.

Diagnostics (1b):

- [x] Add the `Diagnostics` sidebar entry (its own entry, not a tab of Network Debug) and move the existing outbound preview there (`GetOutputPreview`: OSC or WebSocket view, active definition, analog, digital, analog-to-digital and channel mix values). Leave a one line link at the bottom of the Input pane or a collapsed copy.
- [x] Show which protocol view (OSC or WebSocket) is previewed and which definition each is bound to, the preview depends on `selectedProtocolView`.
- [x] (nothing changed in the preview code, the Input page copy is now a collapsed header that only computes while open) Preview stays side effect free: `GetOutputPreview` never changes toggle or edge state today (see the comment in `OutputRuntimeUpdater.cpp`), keep that when it is called from a second page.

Tests:

- [x] **(test)** The store: latest value per (transport, direction, peer, path), change counter moves only when the value changes, filters, bounds and eviction, clear, concurrent push and read.
- [x] **(test)** The same path from two peers gives two rows, an in and an out message on the same path give two rows.
- [x] **(test)** `ClassifyPath` (named `ClassifyReceived`, tested on a hand built index, `BuildPathIndex` itself needs `ProtocolRegistry` and has no test): every entry of the haptic table with a target is Active, subchannel paths are Active, a field path of the active definition is Active, the same path in a non-active saved definition is InactiveKnown, a made up path is Unknown, and switching the active definition flips Active and InactiveKnown without a restart.
- [x] **(test)** Capture is off by default and sending with capture off creates no records.
- [x] (13 December: replaced by a static_assert that the preview takes the profile as const, no runtime test) (not done, needs the profile store and device manager) **(test)** `GetOutputPreview` called twice in a row leaves `digitalToggleStates` unchanged.

### Stage 5: constant outputs (M)

Feedback 11. A value that is sent without any input: an arbitrary number, a fixed bool, or a connection flag such as `ConnectionEstablished`.

Design:

- A new mapping list in the profile, `constantMappings`: target field id, kind (`Analog`, `Digital`, `System`), value (float or bool) and, for `System`, the source name.
- Priority: constant is the base value of a field. Axis, button, channel mix and analog-to-digital mappings override it in the order they have today, so a constant can be a default that real input replaces.
- `System` sources, first set: `server_running` (true while the OSC or WebSocket server runs, false when it stops, sent once on stop), and `client_seen` (true once the server has received any message from a client, false after the client timeout the server already tracks, see the "OSC clients timed out" log). A UDP sender cannot know that the receiver got a packet, so the names must not promise delivery (question 5). Both sources are offered as examples of what `ConnectionEstablished` could mean, which one is wanted is not yet decided.
- Sending: constants take part in the existing change detection and the 500 ms resend of dynamic rate mode, so a constant reaches a host that starts after InputBridge.

Tasks:

- [x] (14 December: additive, `"profile_version": 2`, one-time copy to `mappings/backups/<name>.pre-v2.json`, see 4k) Profile schema: add `constantMappings` (optional, default empty) in `MappingProfileStore`, with a profile version bump and a backup before the first rewrite. Old profiles load unchanged.
- [x] (constants are the base in `ComputeAnalogValues` and `ResolveSingleDigitalField`, a cleared source no longer hides them) Runtime: extend `ComputeAnalogValues` and `ResolveSingleDigitalField`, and the "has a source" checks (`HasAnalogFieldSource` and its digital twin) so a field with only a constant is sent and previewed instead of skipped.
- [x] (not needed: constants are a separate list, so the button-mapping skip is untouched, see 4k) Remove the `instance_id == 0` skip in `ApplyButtonOverrides` only for the new mapping kind, the old behaviour for unbound button mappings stays.
- [x] (analog and digital targets, value box or checkbox, `System` checkbox and source combo, missing/duplicate/overridden warnings) Input pane: a "Constant Outputs" section (add, delete, target field combo from the enabled fields of the active protocol, value or system source). Show the field type so an analog field gets a float box and a digital field gets a checkbox.
- [x] (`overridden` badge and tooltip in the row) Field usage validation (the analog-to-digital editor already has it): warn when a constant is shadowed by a bound input.
- [x] (` (constant)` after the value when no device input shadows it) Preview lines for constants, marked as constant.
- [x] (done in stage 6e, see 4p; both System sources can already drive any enabled digital field, which covers the request for today) Ship a field `connection_established` (digital, path `/input/connection_established`, key `connection_established`) in the catalog once stage 6 allows it, and add it to the Resonite template protocols.
- [x] (14 December: `tests/test_constant_outputs.cpp`, 27 cases, no SDL device needed, the output-map order is asserted through the same shadow helpers the runtime uses) **(test)** Constant analog and digital values reach the output maps, precedence against axis, button and mix, a profile with no constants behaves as before, a profile round trip, `server_running` and `client_seen` transitions. `test_input_source.cpp` and `test_protocol_data.cpp` are the closest starting points.

### Stage 6: editable field and category catalog (L)

Feedback 7, 5, 6 and 8. This is the largest change and touches the stored formats, so it goes in substages that each leave the app working.

6a. Catalog as data (7), M.

- [x] (14 December: `protocols/builtin_fields.json`, compiled fallback in `Protocols/BuiltinFieldCatalog.h`, `order` on every entry, a test compares the file and the table, see 4l) Export the 100 or so built-in entries of `LoadBuiltinCatalog` to a shipped file, `protocols/builtin_fields.json`, in the same schema as `input_fields.json` (id, label, category, type, `oscPath`, `wsKey`) plus a new `order` value. A test keeps the file and the old table identical during the move.
- [x] (section-by-section fallback: a missing or truncated section keeps the compiled list) Load the shipped file at start, if it is missing or invalid, fall back to the compiled table so the app never starts with an empty catalog.
- [x] (14 December: `"override": true` entries, `RestoreFieldDefault`/`IsFieldOverridden`, `Restore default` row button, edit UI added in 6b, reset to defaults and editing a shipped field confirmed by the reporter on 14 December, see 4l) User changes to a shipped field are stored in the user catalog as an override by id, not by editing the shipped file, so an update of the app can add new defaults without losing changes. A "Restore default" action removes the override.
- [x] (14 December: `isSystem` on `FieldDescriptor`, the 26 ids in `HapticFieldTable`, `rumble_left` and `rumble_right` are not, the registry keeps the id and type and refuses deletion, see 4l) Split the fields that are bound to code from the rest. The haptic receive fields (`haptic_*`, `xbox_trigger`, `ds_trigger_*`, `rumble_*`) are dispatched by id from the stage 3 table and keep a "system" flag: path and key stay editable, id, type and deletion do not. Output side fields such as `btn_weapon_main` carry no code binding and become ordinary data. Before this, search the source for any code that switches on a literal field id (battery and touch fields are the likely ones) and list them as system fields too.
- [x] (14 December: `UpdateOutputField` keeps a shipped id, the shipped file and the compiled table are the reference, see 4l) Stable ids: ids of shipped fields never change, because protocol definitions and mapping profiles refer to them (the repository's definitions use `btn_weapon_main` already).
- [x] (14 December: unknown ids without an inline definition are kept and shown under `Missing fields` with `Remove`, see 4l) Migration: a definition that refers to an id that no longer exists keeps the entry and shows it as "missing field" with a one click remove, instead of dropping it silently.

6b. Edit Field (5), S.

- [x] (14 December: normal labelled `Edit` button before delete on every row, `Duplicate` beside it, see 4m) Make `Edit` visible and consistent: a labelled button on every field row, not a small button that follows the delete button and only exists for custom fields.
- [x] (14 December: shipped fields write overrides through `ApplyFieldEdit`/`MergeEdit`, a type change that definitions or mapping profiles use opens a confirmation listing them, system types are locked, see 4m) With 6a, editing a shipped field creates an override (label, category, type, default path, default key). A type change on a field that mappings already use asks for confirmation and lists the mappings it would break.
- [x] (14 December: Duplicate kept, the Input Fields picker now creates and edits in the haptic catalog, a backup is taken before each save, undo for create/edit moves to stage 7, see 4m) Keep Duplicate, reuse the Create Field modal and its undo and backup handling.
- [x] (14 December: 5 cases in `tests/test_protocol_data.cpp`, see 4m) **(test)** Edit keeps the id, updates references, survives save and reload, and "Restore default" returns the shipped values.

6c. Categories as objects (6), S to M.

- [x] Store categories in the catalog (name, order, hidden flag) so an empty category can exist. Existing categories are derived from the fields on first load.
- [x] `Create Category` button next to Rename, Delete, Merge and Hide/Show, with a name check (not empty, not a duplicate, case insensitive).
- [x] The Create Field modal offers the list of categories (combo) in addition to free text.
- [x] Delete Category on a non-empty category asks where its fields go (merge target), the existing Merge dialog is the base.
- [x] **(test)** Empty category round trip, duplicate name rejected, delete moves fields.

6d. Ordering (8), M.

- [x] Add an optional `order` number to fields and categories. When it is absent, fields sort by label, case insensitive, instead of the current catalog order (categories already sort by name).
- [x] Editor: an "A-Z" button per category and drag reordering (or up and down buttons if drag is awkward in the tree). Show the number in an optional column so it can be typed.
- [x] Decide where the order lives: in the catalog (one order everywhere) or in each protocol definition (the Input pane already follows definition order). Recommended: catalog order is the default, a definition may override it (question 6).
- [x] The Input pane tables, the field picker and the preview all use the same sorted list.
- [x] **(test)** Sort by label and by `order`, ties, absent values, a definition override.

6e. Docs and templates.

- [x] Update `protocols/README.md` (the field tables are generated from the shipped file), the five bundled definitions and the four templates.

### Stage 7: undo and redo everywhere (M)

Feedback 17. Part of 0.14.0. One predictable behaviour for every edit: `Ctrl+Z` and `Ctrl+Y` (or `Ctrl+Shift+Z`) undo and redo the last change in whatever pane the user is in.

Today `UndoRedoManager` (`src/Core/UndoRedo.h`) keeps 50 `LambdaCommand`s with a description each. `ProtocolEditorWindow` owns one static manager, with toolbar Undo/Redo, tooltips that name the command, and the shortcuts (including `Cmd` on macOS). Commands are pushed only for hiding a field from a protocol, deleting a field, and deleting, renaming or merging a category. Everything else bypasses it: creating, editing or deleting a field, creating or deleting a protocol, enable toggles and path/key edits, every Input pane edit (sources, channel mixes, weights, ranges, analog-to-digital, constants) and every Output pane edit (haptic targets and arguments). The static manager is shared by all definitions, so a history can cross between protocols.

- Found while reading: `ProtocolEditorWindow.cpp` includes `Core/UndoRedo.h`, but no `UndoRedoManager` is used anywhere in this snapshot's sources, so the toolbar Undo/Redo and the existing commands described above are not in this copy. Wire the manager in first, then the items below.
- [x] (done by the snapshot history of 4q and 4r, which clears when another profile is selected or profiles load, and is one global registry history in the editor; earlier note: the manager keeps one history per document, with `SetActiveDocument` and `ClearDocument`, and 7 tests show undo cannot reach another document, a limit and redo branch per document, still to do: call them when a profile or protocol is selected, loaded, replaced or deleted) **(test)** Scope history to one document (protocol or profile), or record the document id on each command and refuse a command whose document has since been replaced or deleted. Clear or scope the history when a profile or protocol loads, test that undo cannot touch another document.
- [x] (a drag is one entry in the snapshot history, a change is recorded once no widget is held, see 4q; earlier note: `EditGesture<T>` in `src/Core/EditGesture.h` pushes one command on release, none when the value did not change, and `DescribeEdit` builds the tooltip text, 7 tests, still to do: use it in the weight, range and deadzone widgets) **(test)** Group a drag into one entry (push on release, not per frame) with a description such as "Channel mix weight, Throttle" that the tooltip shows, test the grouping rule.
- [x] Protocol Editor: bring the remaining actions into the history: create, edit and delete a field (reusing the 6b path), create and delete a protocol, enable toggles, and field path and key edits. Keep `CreateBackupBeforeOperation`, so a backup still exists for anything not undoable.
- [x] Input pane: add and remove a mapping, add and remove a channel mix, a weight drag, a range edit, an analog-to-digital mapping and a constant. Store profile values in the command, not references into a `MappingProfile` that is replaced on load, the stage 5 rules in `ConstantOutputs.h` are the model.
- [x] Output pane: haptic targets and their arguments.
- [x] An undo marks the profile dirty and triggers the same save as the direct edit.
- [x] Decide how an undo treats a device binding whose device has been unplugged: restore it unbound and report it, or refuse the command (question 13).
- [x] (18 December: the profile restore path has tests too, see 4ag. The protocol registry restore has none) **(test)** Undo/redo round trip per command type, the redo branch clears on a new edit, the stack limit is honoured.
- [x] Shortcuts identical to the current editor in every pane, `Cmd` on macOS included, with a tooltip on each Undo/Redo button naming the command.

### Stage 8: application icon (M)

Feedback 4. Needs art, the code work is packaging.

- [x] Decide the artwork and keep one master (SVG) under `resources/icons/`. Until a designer is found, use a simple mark that reads at 16 pixels.
- [x] Windows: a multi-size `.ico` (16, 24, 32, 48, 64, 128, 256) and a `.rc` file added to the `InputBridge` target in `CMakeLists.txt`, so the executable, the taskbar and the file explorer show it. Version resource fields (product name, version from `PROJECT_VERSION`) in the same `.rc`.
- [x] macOS: an `.icns` and `MACOSX_BUNDLE_ICON_FILE` (the target already uses `MACOSX_BUNDLE`).
- [x] Linux: install PNG sizes and the SVG under `share/icons/hicolor/`, replace the generated "IB" placeholder, and make `resources/inputbridge.desktop` and the desktop file written by CMake use the same icon name (`org.inputbridge.InputBridge`, matching the Flatpak manifest).
- [x] Set the window icon at runtime with `SDL_SetWindowIcon` so the title bar and task switcher match on all systems.
- [x] Check the AppImage and Flatpak builds in `.github/workflows/build.yml` pick the icon up.
- [x] A build check in CI that fails if the icon files are missing.

### Stage 8b: minimize to tray (S to M)

Feedback 20, for 0.14.0. It shares the icon work of stage 8 and touches the main loop, so it sits next to it.

- [x] **Two toggles in Settings**, both off by default, stored as new preference keys (`CloseToTray`, `StartMinimized`, an older build ignores them):
  - [x] `Close to tray`: the window's close button hides the window to the tray instead of quitting. The minimize button is not changed and minimizes as usual. An explicit quit (the tray menu's `Quit`, or a quit command inside the app) always quits.
  - [x] `Start minimized`: the program starts with the window hidden in the tray. It does not need `Close to tray`. If the tray cannot be created it starts with a normal window.
  - [x] Both toggles are disabled, with a one-line reason, when the tray is unavailable.
- [x] **Tray icon and menu.** Create the tray with `SDL_CreateTray` using the stage 8 artwork at tray size (a 32 pixel render added to `make_icons.py`, compiled in like the window icon), tooltip "InputBridge", and a menu: `Show InputBridge` (or `Hide`), a disabled status line (servers running, number of clients), `Quit`. A left click on the icon toggles the window where the platform sends click events.
- [x] **Only hide when the tray exists.** If tray creation fails (no tray host on the desktop), do not hide: fall back to the normal minimize or quit, and show a one-line note in Settings that the tray is unavailable. An app with no window and no tray cannot be reached again.
- [x] **Keep running while hidden.** Skip `RenderFrame` and ImGui while the window is hidden, but keep device polling, `InputMapper::Update`, the servers and haptics running. Without `SDL_RenderPresent` there is no vsync pacing, so add a sleep to the hidden loop (for example the server update interval, never a busy loop). Audit what runs inside the draw code and move anything that must keep working while hidden (first candidate: `DiagnosticsPanel::Tick`, others to find) into the update part of the loop.
- [x] **Restore.** `Show` from the tray or a second start of the program raises the window (`SDL_ShowWindow`, `SDL_RestoreWindow`, `SDL_RaiseWindow`) and redraws without a visible jump. Quit from the tray goes through the normal shutdown path (servers stopped, stopping hook of stage 5 sent).
- [x] **Policy as a plain function.** `TrayPolicy` (engine-free): given the two toggles, whether a tray exists and the event (start, close button, tray show, tray quit), return what to do (show window, hide window, quit). **(test)** every combination, including "no tray means never hide and never start hidden".
- [x] **Platforms.** The desktop the team uses is KDE Plasma, so KDE is the first target and the reference for behaviour, the others must work too, or fall back safely (the rule above).
  - KDE Plasma: hosts tray icons natively (StatusNotifierItem). Try on both X11 and Wayland sessions, including left click and the menu.
  - Other Linux desktops: XFCE, Cinnamon, MATE and LXQt host tray icons, GNOME has none without the AppIndicator extension, so there the fallback applies and the README says so. Check what SDL needs at run time on Linux (libraries, D-Bus) and document it.
  - Flatpak: the manifest probably needs access to the status notifier service (`--talk-name=org.kde.StatusNotifierWatcher`) for the icon to appear outside the sandbox, AppImage depends on the host.
  - [x]  Windows: notification area (the icon may sit in the overflow menu until the user pins it).
  - macOS: the menu bar, the supplied icon is white on a black square, so make a monochrome variant (macOS tints template images) or check that SDL's tray draws it acceptably.
- [x] Added later (18 December, see 4ag): a tray notification when a compatible device connects, Linux only for now.

### Stage 9: portable controller mappings (M to L)

Feedback 12 and 19. A mapping such as `Resonite_PS4.json` should work for a whole team without editing GUIDs. Answer to the reporter's question: the suspicion is right (3.4). Design goals: a shared mapping binds to "a PS4 controller" instead of "the exact device that made it", a mismatch is reported instead of silent, and a user can re-point a mapping in one step.

Feedback 19 (Floofy) asks for import and export of whole profiles: one file that carries every section of a mapping, not just a protocol definition. The `Export profile` and `Import profile` actions below answer it and ship with this stage in 0.14.0.

Matching (engine-free, so it is unit tested):

1. Parse the GUID into bus, vendor id, product id, version and the rest. SDL has a helper for this (`SDL_GetJoystickGUIDInfo`), keep a fallback parser for the 16 byte layout so tests do not need SDL.
2. Match in this order and stop at the first hit: exact GUID string, same vendor and product id (ignoring bus, name checksum and driver bytes, so USB and Bluetooth, and other operating systems, still match), same controller family (the SDL gamepad type: PS4, PS5, Xbox, Switch, and so on) when the profile says it is portable. Each step is looser and is shown to the user as such.
3. Several connected devices match one entry: take the first in a stable order (by connection time, then GUID) and show it, allow the user to pick another (the two-pads case of 3.4).
4. No match: leave the entry unbound as today, but report it (see UI).

Stored data (additive, old profiles load unchanged):

- Keep `device_guid` as the exact match. Add optional `device_match` per distinct device in the profile: `vendor_id`, `product_id`, `family`, `label` (the display name, for example "PS4 controller"). Written on save, from the GUID, a profile without it gets it derived on load.
- A profile-level flag `portable` (default off for old profiles, on for ones created from the export). With it on, matching may use steps 2 and 3 of the ladder.
- Profile version bump with a backup before the first rewrite, as for the other formats.

UI and workflow:

- Device report in the Input pane (and in the Output pane for haptic targets): a list of the devices the profile refers to, each with `matched exactly`, `matched by model`, `matched by family` or `not found`, the connected device it uses, and a button to pick another one.
- A visible warning on profile load when something is not found, instead of silence. Also a badge on the unbound rows.
- `Re-point device`: choose a saved device and a connected device, and every entry of the profile that refers to the first now refers to the second (all the places that have a `device_guid`: sources, haptic targets, button, digital, analog-to-digital and channel mix sources).
- `Export profile` and `Import profile` buttons with a file dialog. Export writes the whole profile (every mapping list, channel mix, constant, haptic target and server setting) with a "make portable" option: writes `device_match` and `portable`, drops machine-specific data (Wii Remote GUID hashes, and optionally host and port, to be decided in question 11), and normalises the file name to the profile name. Import copies the file into the mappings folder, resolves a name clash by asking, and runs the device report.
- Shared mappings ship in `mappings/` as examples (a Resonite PS4 one and a Resonite Xbox one) once this works. Xbox, Steam Controller and two guitar mappings are in (see 4ac), a separate PS4 example is not needed.

Tasks:

- [x] Check the assumption on two real setups (same model, USB and Bluetooth, Windows and Linux): record the GUIDs and the button numbering for the same pad.
- [x] Add the GUID parser and the match ladder as an engine-free class, next to `MappingProfileStore`.
- [x] Replace the `guidMap` lookup in `HandleDeviceConnectionChange` and the one in `OutputMapper` with the match ladder, so both agree. Keep exact matching first so nothing changes for current users.
- [x] Fix the duplicate-model overwrite (`guidMap[...] = ...` for the second pad) with a stable order and an index per entry.
- [x] Schema: `device_match` and `portable`, reading and writing in `MappingProfileStore`, profile version, backup.
- [x] Device report UI and the load warning. Badge on unbound rows: coded, see 4x.
- [x] `Re-point device` action covering all six places that store a `device_guid`, undo entry through the existing undo and redo.
- [x] Export and import with file dialog, make-portable option, name clash handling. Import and export carry the whole profile (feedback 19).
- [x] Re-point preview shows a live Value per binding, resizable columns, scrolls only on overflow (feedback 21, marsmaantje), see 4w.
- [x] Do not change `button_index` or `axis` values on import, show a warning when the matched device is only matched by model or family, since numbering may differ.
- [x] Wii Remote and SpaceMouse bridge devices: decide the rule (Wii GUIDs carry a machine specific hash, match by device kind, not by hash, when `portable`).
- [x] Docs: a "Sharing a mapping" section in the README and the wiki, including what to tell a team: same model, same connection type, how to read the device report.
- [x] **(test)** GUID parser (USB and Bluetooth DualSense, Xbox, a Wii suffix GUID, a malformed string). **(test)** Ladder order and the three outcomes. **(test)** Two identical pads. **(test)** `Re-point device` changes every place and nothing else. **(test)** Old profile loads unchanged, export then import round trip, portable file loads and binds on a different GUID with the same vendor and product id. Starting points: `test_protocol_data.cpp` and the profile tests. Done on 17 December: the file part of export then import, the portable file binding on a different GUID and the shipped `mappings/` files are covered by `tests/test_profile_roundtrip.cpp` (4ad).

### Stage 10: quality gates and release (S)

- [ ] All new rules have tests (the **(test)** items above), `ctest` passes with `-DBUILD_TESTS=ON` on the platforms the workflow builds. (19 December: passes on Windows, reporter, after the file handle fix in 4ai, and on Linux, 710 of 710 on 18 December, 4af. Not run: macOS.) (17 December: the stage 9 test items are all covered, see 4ad, the 19 single-source test targets pass on Linux with g++, 305 of 305, a full `ctest` run on each platform is still open.)
- [x] Profile and protocol compatibility: load a 0.13.0 profile, protocol set and `input_fields.json` with the new build, save, and load again with 0.13.0 where the format allows it (additive fields are ignored by the old build).
- [ ] In-app checklist (section 8) run once per platform.
- [x] README feature list and the wiki pages for Protocols, Input mapping and Haptics updated, changelog entry per stage. (17 December: README and `CHANGELOG.md` were done earlier, the wiki is done, see 4ae. The wiki is a separate repository, so the pages go in with their own commit.)
- [ ] Reply to each item of the feedback with the version it landed in (for example "feedback 19, whole-profile import and export: in 0.14.0"), so each reporter learns whether and where their request shipped.

### Later: Settings page layout

The Settings page was cluttered (19 December, see 4ai). Regrouped the same day (4aj), the on-screen check at narrow widths is open.

### Later: portrait and narrow layouts

Reported after testing stages 1 and 2: most of the UI struggles in a portrait or very narrow window. Not part of stages 1 to 10. To plan separately:

- [ ] Collect which panes break first (Input pane tables, Devices grid, Output targets table, the new Command reference table) at portrait sizes and at the smallest and largest UI scale.
- [ ] Decide a minimum supported width, and whether wide tables scroll horizontally or collapse into stacked rows.
- [ ] One shared layout helper for cell width and trailing buttons (the stage 1 audit idea), applied to every table.
- [ ] Sidebar behaviour at narrow widths (auto collapse).

### Suggested order

1. Stage 1 (blockers, small), then stage 2 (medium, very visible).
2. Stage 3 (docs and the shared table), which stage 4 (the known check) and stage 6a reuse.
3. Stage 4, then stage 5 (stage 5 needs the preview to be useful).
4. Stage 6 in substages 6a to 6e, 6b and 6c can ship ahead of 6a as long as they only touch custom fields.
5. Stage 7 (undo and redo) after stage 5, alongside stage 6, 6b and stage 9 reuse it for their edits.
6. Stage 8 can run in parallel at any point, it only needs the art. Stage 8b follows it (it reuses the icon) and should be tried on KDE first, then on the other desktops, before release, since tray support differs.
7. Stage 9 can start after stage 1, since it is mostly separate code (profile store and device matching), its UI part reuses the stage 2 naming for device labels. It answers a question a team is already asking, so consider it early.
8. Stage 10 at the end of each release, not only once.

## 6. Open questions

1. **Network Debug tab (1a, 13) and Diagnostics (1b).** Resolved: one Network Debug tab for OSC and WebSocket, sent and received, grouped by client IP and path, values updating in place, received messages are green (active), orange (known but inactive, including a haptic path with no target set up) or red (unknown), Diagnostics is its own sidebar entry. Nothing open.
2. **Input styles (2b).** Resolved: Icon, Mapping name and SDL name, switchable, tooltip shows the other two. Still open: for a plain joystick SDL has no name, so the SDL style would show only `B0`, is that acceptable? Also, should the compact numbered grid of the Devices pane show SDL identifiers (`rightshoulder`) or keep `B0`? And should the style be one global setting or one per pane?
3. **Edit Field (5).** An `Edit` button exists for custom fields. Ask whether the field in question was a built-in one (then 6b is the answer) or a custom one (then the button is hard to see).
4. **Typing weights (10).** Resolved: the pen button is missing on the Input page weight sliders, and other elements there overflow their columns too (stage 1 now covers all of them). Still open: which other elements the reporter saw, so the audit has a starting list.
5. **Constant value and ConnectionEstablished (11).** Both examples were in the feedback as written ("an arbitrary number or just a simple ConnectionEstablished bool"), this document does not know what was meant and stage 5 supports both: a fixed number or bool per field, and system flags. To decide with the reporter: which field and which value they want to send, and what `ConnectionEstablished` should become true on (the server is running, or a client has sent something). UDP cannot tell the sender that the host received the data. Does the host need a value that changes, or is a constant `true` enough?
6. **Order scope (8).** One order for the catalog, or one per protocol definition? Does a number typed by the user matter more than automatic A-Z?
7. **Persisted sidebar index (4).** Is the selected page stored in preferences? If it is, inserting an entry needs a mapping for old values.
8. **System fields (7).** Besides the haptic fields, which other field ids does code handle by name? A search of the source is the first task of 6a.
9. **Icon (4).** Who makes the artwork, and is there an existing mark the project wants to keep?
10. **Wii rumble (docs).** The README says Wii rumble is not dispatched over OSC or WebSocket, but the Output pane has a Wii rumble bridge target. Decide what the reference of stage 3 says.

11. **Portable mappings (12).** Which setups does the team use (operating systems, controller models, USB or Bluetooth, two identical pads)? Should "portable" match by model (vendor and product id) only, or also by controller family (any PS4 or PS5 pad)? Should export drop host and port? Does the same pad report the same button numbers on the other setups (needs a test on real hardware)?
12. **Side by side view (16).** Assumed: send and receive of one transport sit next to each other, with `OSC` and `WebSocket` as tabs. To confirm with the reporter, Narrow windows are decided: the panes stack.
13. **Undo scope (17).** Should one history span the whole app or one per pane, and should it survive switching profiles and protocols? A switch replaces the document being edited, so either the history is cleared or every command has to carry the document id and refuse to apply to another.
14. **ARM64 builds (18).** Platforms are settled: Windows on ARM and Linux arm64. Still open: should arm64 be part of every release or a separate download, which arm64 runners are available and at what cost, and who can test it on real hardware (controllers, Wii Remote, 3Dconnexion, haptics)?
15. **Whole-profile import and export (19).** Assumed: one mapping profile per file, carrying every section, as Stage 9 plans. Does Floofy mean that, or a bundle of all profiles plus protocol definitions and settings? A bundle can be added later without changing the per-profile file format.
16. **Minimize to tray (20).** Resolved: `Close to tray` is a Settings toggle triggered by the close button (the minimize button is unchanged), and `Start minimized` is a second toggle. The team uses KDE, other common desktops must work or fall back to normal behaviour. The menu is now Show/Hide, a status line and Quit, still open: whether it needs more.

## 7. Known limitations

- Every finding above is from reading the source at one commit. No build was made, no test was run, and the screens were not seen. Open parts of questions 1 to 5 can still change a stage.
- The stages keep the wire formats. A host that needs a different path or argument order has to use the protocol editor, as now.
- The Network Debug tab (stage 4) shows what the app sent and what reached it, not what the other side received or sent: UDP packets lost on the way are not visible, a sender behind a NAT or relay appears as the relay, and "sent" means handed to the socket.
- Reordering and renaming fields (stage 6) never rewrites a field id. A user who wants a different id has to create a new field and remap.
- A constant (stage 5) is sent only while a profile and a protocol that contain it are active, it cannot make an output exist for a protocol that does not list the field.
- Icon artwork (stage 8) is not a coding task and can hold the stage.
- Portable mappings (stage 9) cannot make different drivers number the same button the same way. Matching by model or family is a convenience with a warning, not a guarantee, and a mapping made for one controller still has to be tried on the others.

## 8. Testing approach

- **Unit tests** run with GoogleTest (`cmake -B build -DBUILD_TESTS=ON`, then `ctest`) and cover what is engine-free: input processing, the OSC subchannel parser, the haptic parser and dispatch, protocol data, the validator, undo and redo, backups, preferences, sensor state, the SpaceMouse and Wii decoders. New rules (output range, label formatting, the haptic table, constants, ordering, the ring buffer) are added as engine-free functions with tests first, then wired into the UI.
- **Data compatibility tests** load the files in `protocols/definitions/`, `protocols/templates/` and `mappings/` after each format change, and fail if a field id no longer resolves.
- **In-app checks** stay manual. Checklist per platform: (1) type a weight in a channel mix and drag it, (2) set a custom range from 0 to -1 and watch the live bar, (3) hover a button icon in Devices and compare with the Input dropdown, (4) copy a haptic path from the Output pane and send it from a test client (Resonite, or `oscsend`), then see it in Diagnostics, (5) add a constant, start the server and read it on the host, open Network Debug and check that sent and received paths appear grouped by IP, update in place and that an unknown path is coloured as unknown, (6) create a category, move a field into it, reorder, restart, check it persists, (7) check the executable, taskbar and window icon.
- **Compatibility check with a real host**: Resonite (single message per path per frame, subchannel paths), VRChat OSC and the Steam Link definition.

## 9. References

- Source files: `src/Mappers/InputMapping/InputMapperUI.cpp`, `InputSignalProcessing.cpp`, `OutputRuntimeUpdater.cpp`, `ProtocolFieldUtils.cpp`, `src/Mappers/OutputMapper.cpp`, `src/Network/OSCServer.cpp`, `HapticDispatcher.cpp`, `src/Protocols/ProtocolRegistry.cpp`, `ProtocolEditorWindow.cpp`, `src/UI/EditableSlider.cpp`, `InputLabelProvider.cpp`, `SidebarLayout.cpp`, `src/Visualizers/GenericVisualizer.cpp`, `CMakeLists.txt`.
- `README.md` and `protocols/README.md` of the repository (see 3.3 for where they disagree with the source).
- Dear ImGui (sliders, `InputFloat`, combo and table APIs), SDL3 (gamepad bindings, `SDL_SetWindowIcon`), liblo (OSC method registration and type strings), Kenney Input Prompts v1.5 (icon fonts used by the label provider).
- Format reference for this document: the Sledge2Resonite design document "Source 1 Material and Texture Conversion".

## Potential future features

These are not scheduled, not part of any stage, and need research before they are planned.

### MIDI send and receive (needs research)

Add MIDI as a transport alongside OSC and WebSocket. A code survey rated it moderate to large: roughly a few days for a basic version and two to three weeks for full integration. These are estimates without a prototype.

- OSC and WebSocket identify values by name. MIDI uses channels and numbers, mostly with 7-bit values, so fields need their own mapping.
- Affected areas: port handling, sending inputs (`OutputRuntimeUpdater.cpp`), protocol definitions and editor, haptic receive, and Diagnostics.
- `ITransport` mentions MIDI, but it is built around named values and `OSCServer` does not inherit from it.
- Suggested first step: send only, axes to CC or pitch bend and buttons to notes, on an existing output port.

To research:

- What MIDI should drive (DAW, lighting software, custom hardware), and whether plain CCs are enough.
- Library choice, for example RtMidi or libremidi, since SDL has no MIDI API.
- Virtual ports on Windows, which may need a loopback tool such as loopMIDI.
- How haptic commands with several arguments map to CCs or SysEx.

### ARM64 builds (feedback 18, requested by GrandpaVape, needs planning)

Publish arm64 builds for Windows and Linux, as confirmed by the reporter, alongside the current x64 Windows and Linux artifacts. The macOS job already runs on `macos-15` (arm64), so the gap is Linux arm64 (Raspberry Pi, ARM laptops, handhelds) and Windows on ARM.

- **Linux**: add an `ubuntu-24.04-arm` runner (GitHub provides one for public repositories) for the tarballs and tests, and an arm64 AppImage tool or a plain tarball/Flatpak for arm64. The AppImage step is hard-wired to `linuxdeploy-x86_64.AppImage`, and the Flatpak job needs an arm64 runner or `flatpak-builder --arch=aarch64`.
- **Windows on ARM**: build with the `windows-11-arm` runner or cross-compile, and ship arm64 OpenSSL DLLs instead of the hard-coded `libcrypto-3-x64.dll` and `libssl-3-x64.dll`.
- **Source side**: CMake has no architecture switch, SDL3, liblo, Dear ImGui and uWebSockets are source-built and already build on arm64 macOS. Check any x86-only assumptions in device paths (SpaceMouse, Wii HID) and in the OpenSSL/uWebSockets setup if Windows on ARM is wanted.
- **Decide**: whether arm64 is a release artifact alongside x64 or a separate download, which arm64 CI runners to use and at what cost, and who can test on the hardware. The target list is settled: Windows on ARM and Linux arm64.