cmake_minimum_required(VERSION 3.16)
project(InputBridgeTests)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# ── Locate SDL3 ───────────────────────────────────────────────────────────────
if(NOT TARGET SDL3::SDL3)
    set(SDL3_PARENT_SRC "${CMAKE_CURRENT_SOURCE_DIR}/../lib/sdl")
    if(EXISTS "${SDL3_PARENT_SRC}/CMakeLists.txt")
        add_subdirectory("${SDL3_PARENT_SRC}" "${CMAKE_CURRENT_BINARY_DIR}/sdl3" EXCLUDE_FROM_ALL)
    else()
        find_package(SDL3 REQUIRED)
    endif()
endif()

find_package(Threads REQUIRED)

# ── Fetch GoogleTest ──────────────────────────────────────────────────────────
include(FetchContent)
include(GoogleTest)

FetchContent_Declare(
    googletest
    GIT_REPOSITORY https://github.com/google/googletest.git
    GIT_TAG        v1.14.0
    GIT_SHALLOW    TRUE
)
set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)

enable_testing()

# MinGW: pre-include <intrin.h> in every test target (defined below, so GoogleTest
# above is unaffected). Avoids the __cpuid macro/function clash between GCC's
# <cpuid.h> (nlohmann_json) and mingw-w64's <intrin.h> (SDL3).
if(MINGW)
    add_compile_options("$<$<COMPILE_LANGUAGE:CXX>:SHELL:-include intrin.h>")
endif()

# ── Common paths ──────────────────────────────────────────────────────────────
set(IB_SRC      "${CMAKE_SOURCE_DIR}/src")
set(IB_JSON     "${CMAKE_SOURCE_DIR}/lib/nlohmann_json/include")
set(IB_WHEELRPM "${CMAKE_SOURCE_DIR}/src/WheelRpm/include")

# 1. test_result ───────────────────────────────────────────────────────────────
add_executable(test_result test_result.cpp)
target_include_directories(test_result PRIVATE ${IB_SRC})
target_link_libraries(test_result PRIVATE GTest::gtest_main)
gtest_discover_tests(test_result)

# 2. test_protocol_data ────────────────────────────────────────────────────────
add_executable(test_protocol_data test_protocol_data.cpp)
target_include_directories(test_protocol_data PRIVATE ${IB_SRC} ${IB_JSON} ${IB_WHEELRPM})
target_compile_definitions(test_protocol_data PRIVATE IB_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
target_link_libraries(test_protocol_data PRIVATE GTest::gtest_main SDL3::SDL3)
gtest_discover_tests(test_protocol_data)

# 3. test_protocol_validator ───────────────────────────────────────────────────
add_executable(test_protocol_validator
    test_protocol_validator.cpp
    ${IB_SRC}/Core/ProtocolValidator.cpp
)
target_include_directories(test_protocol_validator PRIVATE ${IB_SRC} ${IB_JSON})
target_link_libraries(test_protocol_validator PRIVATE GTest::gtest_main SDL3::SDL3)
gtest_discover_tests(test_protocol_validator)

# 4. test_undo_redo ────────────────────────────────────────────────────────────
add_executable(test_undo_redo
    test_undo_redo.cpp
    ${IB_SRC}/Core/UndoRedo.cpp
)
target_include_directories(test_undo_redo PRIVATE ${IB_SRC})
target_link_libraries(test_undo_redo PRIVATE GTest::gtest_main)
gtest_discover_tests(test_undo_redo)

# 5. test_backup_manager ───────────────────────────────────────────────────────
add_executable(test_backup_manager
    test_backup_manager.cpp
    ${IB_SRC}/Core/BackupManager.cpp
)
target_include_directories(test_backup_manager PRIVATE ${IB_SRC})
target_link_libraries(test_backup_manager PRIVATE GTest::gtest_main SDL3::SDL3)
gtest_discover_tests(test_backup_manager)

# 6. test_dualsense_trigger ────────────────────────────────────────────────────
add_executable(test_dualsense_trigger
    test_dualsense_trigger.cpp
    ${IB_SRC}/Haptics/DualSenseTriggerEffectGenerator.cpp
)
target_include_directories(test_dualsense_trigger PRIVATE ${IB_SRC})
target_link_libraries(test_dualsense_trigger PRIVATE GTest::gtest_main)
gtest_discover_tests(test_dualsense_trigger)

# 7. test_preferences ─────────────────────────────────────────────────────────
add_executable(test_preferences
    test_preferences.cpp
    ${IB_SRC}/Preferences/Preferences.cpp
)
target_include_directories(test_preferences PRIVATE ${IB_SRC})
target_link_libraries(test_preferences PRIVATE GTest::gtest_main SDL3::SDL3)
gtest_discover_tests(test_preferences)

# 8. test_haptic_parser ────────────────────────────────────────────────────────
add_executable(test_haptic_parser
    test_haptic_parser.cpp
    mocks/output_mapper_stub.cpp
    ${IB_SRC}/Network/HapticParser.cpp
)
target_include_directories(test_haptic_parser PRIVATE
    ${IB_SRC}
    ${IB_WHEELRPM}
    ${IB_JSON}
    ${CMAKE_CURRENT_SOURCE_DIR}
)
target_link_libraries(test_haptic_parser PRIVATE
    GTest::gtest_main
    SDL3::SDL3
    Threads::Threads
)
gtest_discover_tests(test_haptic_parser DISCOVERY_MODE PRE_TEST)

# 9. test_osc_subchannel ───────────────────────────────────────────────────────
# Tests ParseSubchannelPath() in isolation - no liblo dependency required.
# This covers the path-parsing logic that OSCServer::haptic_subchannel_handler
# delegates to, verifying all four effect types, valid/invalid paths, slot
# extraction, and the Resonite multi-slot scenario.
add_executable(test_osc_subchannel
    test_osc_subchannel.cpp
    ${IB_SRC}/Network/OSCSubchannel.cpp
)
target_include_directories(test_osc_subchannel PRIVATE ${IB_SRC})
target_link_libraries(test_osc_subchannel PRIVATE GTest::gtest_main)
gtest_discover_tests(test_osc_subchannel)

# 10. test_sensor_state ────────────────────────────────────────────────────────
# Tests the GyroState, AccelState, and TouchState value-type structs defined in
# Devices/SensorState.h.  No SDL calls are made; the file is header-only, so no
# extra .cpp sources are needed.  Covers default construction, scale constants,
# all TouchState helpers (primaryX/Y/Pressure, centered remapping), and second-
# finger independence.
add_executable(test_sensor_state
    test_sensor_state.cpp
)
target_include_directories(test_sensor_state PRIVATE ${IB_SRC})
target_link_libraries(test_sensor_state PRIVATE GTest::gtest_main SDL3::SDL3)
gtest_discover_tests(test_sensor_state)

# 11. test_input_source ────────────────────────────────────────────────────────
# Tests InputMapper::InputSource default construction, the SensorChannel enum
# ordering relied on by the serialisation code and the UI range-checks, and the
# output-range / deadzone / invert post-processing pipeline shared by
# ProcessSensor() and ProcessAxis().  The pipeline is replicated as a pure free
# function so there is no SDL or DeviceManager dependency.  Also covers
# ButtonToAnalogMapping and ButtonToDigitalMapping defaults.
add_executable(test_input_source
    test_input_source.cpp
)
target_include_directories(test_input_source PRIVATE ${IB_SRC} ${IB_WHEELRPM})
target_link_libraries(test_input_source PRIVATE GTest::gtest_main SDL3::SDL3)
gtest_discover_tests(test_input_source)

# 12. test_wiimote_decoder ─────────────────────────────────────────────────────
# Tests the pure byte->struct decode functions in Devices/Wiimote/WiimoteDecoder.*
# (buttons, accelerometer LSB packing, IR basic-mode bit packing, extension-ID
# classification, Nunchuk/Classic Controller/Balance Board payload decoding,
# and Balance Board calibration + weight interpolation). No SDL_hid_* I/O is
# exercised here - WiimoteDevice/WiimoteManager (the raw-HID layer) are
# intentionally left untested until an injectable HID transport exists for
# them (see Devices/Wiimote/README.md's gap list).
add_executable(test_wiimote_decoder
    test_wiimote_decoder.cpp
    ${IB_SRC}/Devices/Wiimote/WiimoteDecoder.cpp
)
target_include_directories(test_wiimote_decoder PRIVATE ${IB_SRC})
target_link_libraries(test_wiimote_decoder PRIVATE GTest::gtest_main)
gtest_discover_tests(test_wiimote_decoder)

# 13. test_wiimote_adpcm ────────────────────────────────────────────────────────
# Tests the pure PCM16<->nibble encode/decode functions in
# Devices/Wiimote/WiimoteADPCM.* (packing shape, incremental-vs-one-shot
# equivalence, round-trip error bounds, Reset() semantics). No SDL_hid_* I/O
# or WiimoteDevice - same rationale as test_wiimote_decoder above.
add_executable(test_wiimote_adpcm
    test_wiimote_adpcm.cpp
    ${IB_SRC}/Devices/Wiimote/WiimoteADPCM.cpp
)
target_include_directories(test_wiimote_adpcm PRIVATE ${IB_SRC})
target_link_libraries(test_wiimote_adpcm PRIVATE GTest::gtest_main)
gtest_discover_tests(test_wiimote_adpcm)

# 14. test_classic_dpad_button_skip ─────────────────────────────────────────────
# Tests IsClassicDPadButtonIndex()/ShouldSkipButtonInButtonsSection() in
# Devices/Wiimote/WiimoteVirtualBridge.h - the predicate GenericVisualizer's
# "Buttons" section uses to avoid drawing the Classic Controller's D-Pad
# twice (once as Hat_ClassicDPad, once as four separate digital buttons).
# Header-only logic, no .cpp source needed; links SDL3 only because the
# header transitively includes WiimoteDevice.h.
add_executable(test_classic_dpad_button_skip
    test_classic_dpad_button_skip.cpp
)
target_include_directories(test_classic_dpad_button_skip PRIVATE ${IB_SRC})
target_link_libraries(test_classic_dpad_button_skip PRIVATE GTest::gtest_main SDL3::SDL3)
gtest_discover_tests(test_classic_dpad_button_skip)
# 15. test_spacemouse_protocol ──────────────────────────────────────────────────
# Tests the pure report decoder and device-identification logic in
# Devices/SpaceMouse/SpaceMouseProtocol.* (3Dconnexion 6-DOF devices). No SDL
# or HID I/O involved.
add_executable(test_spacemouse_protocol
    test_spacemouse_protocol.cpp
    ${IB_SRC}/Devices/SpaceMouse/SpaceMouseProtocol.cpp
)
target_include_directories(test_spacemouse_protocol PRIVATE ${IB_SRC})
target_link_libraries(test_spacemouse_protocol PRIVATE GTest::gtest_main)
gtest_discover_tests(test_spacemouse_protocol)

# test_output_range ──────────────────────────────────────────────────────────────
add_executable(test_output_range test_output_range.cpp)
target_include_directories(test_output_range PRIVATE ${IB_SRC})
target_link_libraries(test_output_range PRIVATE GTest::gtest_main)
gtest_discover_tests(test_output_range)

# test_input_display_style ───────────────────────────────────────────────────────
add_executable(test_input_display_style test_input_display_style.cpp)
target_include_directories(test_input_display_style PRIVATE ${IB_SRC})
target_link_libraries(test_input_display_style PRIVATE GTest::gtest_main)
gtest_discover_tests(test_input_display_style)

# test_mapped_fields ──────────────────────────────────────────────────────────────
add_executable(test_mapped_fields test_mapped_fields.cpp)
target_include_directories(test_mapped_fields PRIVATE ${IB_SRC})
target_link_libraries(test_mapped_fields PRIVATE GTest::gtest_main SDL3::SDL3)
gtest_discover_tests(test_mapped_fields)

# test_dpad_glyphs ───────────────────────────────────────────────────────────────
add_executable(test_dpad_glyphs test_dpad_glyphs.cpp)
target_include_directories(test_dpad_glyphs PRIVATE ${IB_SRC})
target_compile_definitions(test_dpad_glyphs PRIVATE IB_FONTS_DIR="${CMAKE_SOURCE_DIR}/fonts/Kenney")
target_link_libraries(test_dpad_glyphs PRIVATE GTest::gtest_main)
gtest_discover_tests(test_dpad_glyphs)

# test_haptic_field_table ──────────────────────────────────────────────────────
# Checks the shared haptic path table (Network/HapticFieldTable.h) and that the
# committed docs/Haptic_Reference.md equals the generated Markdown. No liblo.
add_executable(test_haptic_field_table
    test_haptic_field_table.cpp
    ${IB_SRC}/Network/OSCSubchannel.cpp
)
target_include_directories(test_haptic_field_table PRIVATE ${IB_SRC})
target_compile_definitions(test_haptic_field_table PRIVATE IB_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
target_link_libraries(test_haptic_field_table PRIVATE GTest::gtest_main)
gtest_discover_tests(test_haptic_field_table)

# test_input_source_json ───────────────────────────────────────────────────────
# InputSource <-> JSON (Mappers/InputMapping/InputSourceJson.h), including an
# inverted custom output range (min > max).
add_executable(test_input_source_json test_input_source_json.cpp)
target_include_directories(test_input_source_json PRIVATE ${IB_SRC} ${IB_JSON})
target_link_libraries(test_input_source_json PRIVATE GTest::gtest_main SDL3::SDL3)
gtest_discover_tests(test_input_source_json)

# test_constant_outputs ─────────────────────────────────────────────────────────
# Stage 5: constant analog/digital/system values (Mappers/InputMapping/
# ConstantOutputs.h) - resolution, the shadow rule that decides precedence
# against axis/button/mix inputs, and the additive profile JSON.
add_executable(test_constant_outputs test_constant_outputs.cpp)
target_include_directories(test_constant_outputs PRIVATE ${IB_SRC} ${IB_JSON})
target_link_libraries(test_constant_outputs PRIVATE GTest::gtest_main SDL3::SDL3)
gtest_discover_tests(test_constant_outputs)

# test_network_debug ───────────────────────────────────────────────────────────
# Network Debug store, WebSocket payload splitter and path classifier. No liblo.
add_executable(test_network_debug
    test_network_debug.cpp
    ${IB_SRC}/Network/NetworkMessageStore.cpp
    ${IB_SRC}/Network/PathClassifier.cpp
    ${IB_SRC}/Network/OSCSubchannel.cpp
)
target_include_directories(test_network_debug PRIVATE ${IB_SRC} ${IB_JSON})
target_link_libraries(test_network_debug PRIVATE GTest::gtest_main Threads::Threads)
gtest_discover_tests(test_network_debug)

# test_field_ordering ----------------------------------------------------------
add_executable(test_field_ordering test_field_ordering.cpp)
target_include_directories(test_field_ordering PRIVATE ${IB_SRC} ${IB_JSON})
target_link_libraries(test_field_ordering PRIVATE GTest::gtest_main)
gtest_discover_tests(test_field_ordering)

# test_protocol_docs -----------------------------------------------------------
add_executable(test_protocol_docs test_protocol_docs.cpp)
target_include_directories(test_protocol_docs PRIVATE ${IB_SRC} ${IB_JSON})
target_compile_definitions(test_protocol_docs PRIVATE IB_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
target_link_libraries(test_protocol_docs PRIVATE GTest::gtest_main)
gtest_discover_tests(test_protocol_docs)

# test_snapshot_history --------------------------------------------------------
add_executable(test_snapshot_history test_snapshot_history.cpp)
target_include_directories(test_snapshot_history PRIVATE ${IB_SRC} ${IB_JSON})
target_link_libraries(test_snapshot_history PRIVATE GTest::gtest_main SDL3::SDL3)
gtest_discover_tests(test_snapshot_history)

# test_icon_assets -------------------------------------------------------------
add_executable(test_icon_assets test_icon_assets.cpp)
target_include_directories(test_icon_assets PRIVATE ${IB_SRC})
target_compile_definitions(test_icon_assets PRIVATE IB_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
target_link_libraries(test_icon_assets PRIVATE GTest::gtest_main)
gtest_discover_tests(test_icon_assets)

# test_device_notification -----------------------------------------------------
add_executable(test_device_notification test_device_notification.cpp)
target_include_directories(test_device_notification PRIVATE ${IB_SRC})
target_link_libraries(test_device_notification PRIVATE GTest::gtest_main)
gtest_discover_tests(test_device_notification)

# test_tray_policy ------------------------------------------------------------
add_executable(test_tray_policy test_tray_policy.cpp)
target_include_directories(test_tray_policy PRIVATE ${IB_SRC})
target_link_libraries(test_tray_policy PRIVATE GTest::gtest_main)
gtest_discover_tests(test_tray_policy)

# test_device_matching ---------------------------------------------------------
add_executable(test_device_matching test_device_matching.cpp)
target_include_directories(test_device_matching PRIVATE ${IB_SRC} ${IB_JSON})
target_link_libraries(test_device_matching PRIVATE GTest::gtest_main SDL3::SDL3)
gtest_discover_tests(test_device_matching)

# test_profile_roundtrip -------------------------------------------------------
# Profile JSON round trip, export with Make portable, and the files in mappings/.
add_executable(test_profile_roundtrip test_profile_roundtrip.cpp)
target_include_directories(test_profile_roundtrip PRIVATE ${IB_SRC} ${IB_JSON})
target_compile_definitions(test_profile_roundtrip PRIVATE IB_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
target_link_libraries(test_profile_roundtrip PRIVATE GTest::gtest_main SDL3::SDL3)
gtest_discover_tests(test_profile_roundtrip)

# test_profile_bundle -----------------------------------------------------------
# The protocol definitions an exported profile carries: referenced ids, id remap
# on import, and which definition ids are safe file names.
add_executable(test_profile_bundle test_profile_bundle.cpp)
target_include_directories(test_profile_bundle PRIVATE ${IB_SRC})
target_link_libraries(test_profile_bundle PRIVATE GTest::gtest_main SDL3::SDL3)
gtest_discover_tests(test_profile_bundle)

# test_category_catalog --------------------------------------------------------
add_executable(test_category_catalog test_category_catalog.cpp)
target_include_directories(test_category_catalog PRIVATE ${IB_SRC} ${IB_JSON})
target_link_libraries(test_category_catalog PRIVATE GTest::gtest_main)
gtest_discover_tests(test_category_catalog)

# test_window_restore ----------------------------------------------------------
# Which steps put a window back after it was hidden to the tray (maximized stays
# maximized, a normal window keeps its size and place).
add_executable(test_window_restore test_window_restore.cpp)
target_include_directories(test_window_restore PRIVATE ${IB_SRC})
target_link_libraries(test_window_restore PRIVATE GTest::gtest_main)
gtest_discover_tests(test_window_restore)
