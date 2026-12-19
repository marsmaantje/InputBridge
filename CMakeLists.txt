cmake_minimum_required(VERSION 3.16)
project(InputBridge VERSION 0.14.0)
# project() accepts numbers only, so a pre-release tag is kept separately.
# Empty for a final release, "-beta" (or "-rc") for a pre-release.
set(INPUTBRIDGE_VERSION_SUFFIX "")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/output)

set(ENABLE_EXCLUSIVE_INPUT ON CACHE BOOL "Enable device-hide support (HidHide on Windows, evdev grab on Linux, IOKit seize on macOS)" FORCE)
set(ENABLE_WEBSOCKETS ON CACHE BOOL "Enable WebSocket server support" FORCE)
set(ENABLE_OSC ON CACHE BOOL "Enable OSC support" FORCE)

# Add SDL3
# We assume lib/sdl contains the SDL3 source code.
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/lib/sdl/CMakeLists.txt")
    # Fix for CI: Disable XScrnSaver dependency
    #set(SDL_X11_XSCRNSAVER OFF CACHE BOOL "Disable XScrnSaver" FORCE)
    #set(SDL_X11_XCURSOR OFF CACHE BOOL "Disable XCursor" FORCE)
    #set(SDL_X11_XINPUT OFF CACHE BOOL "Disable XInput" FORCE)
    #set(SDL_X11_XRANDR OFF CACHE BOOL "Disable XRandR" FORCE)
    #set(SDL_X11_XSHAPE OFF CACHE BOOL "Disable XShape" FORCE)
    #set(SDL_X11_XFIXES OFF CACHE BOOL "Disable XFixes" FORCE)
    add_subdirectory(lib/sdl)
else()
    # Fallback to system installed SDL3
    find_package(SDL3 REQUIRED)
endif()

# Add nlohmann_json
add_library(nlohmann_json INTERFACE)
target_include_directories(nlohmann_json INTERFACE lib/nlohmann_json/include)

# Add liblo
# Configure liblo options to minimize build targets and enforce static linking
set(WITH_TOOLS OFF CACHE BOOL "Disable liblo tools" FORCE)
set(WITH_TESTS OFF CACHE BOOL "Disable liblo tests" FORCE)
set(WITH_EXAMPLES OFF CACHE BOOL "Disable liblo examples" FORCE)
set(WITH_CPP_TESTS OFF CACHE BOOL "Disable liblo C++ tests" FORCE)
set(WITH_STATIC ON CACHE BOOL "Enable liblo static lib" FORCE)
set(WITH_SHARED OFF CACHE BOOL "Disable liblo shared lib" FORCE)

# liblo's CMakeLists.txt is located in the 'cmake' subdirectory
# CMP0218 (CMake >= 4.x): CMAKE_WARN_DEPRECATED/CMAKE_ERROR_DEPRECATED variables
# are ignored unless this policy is explicitly OLD. We still rely on the
# variable-based suppression below, so opt into OLD explicitly rather than
# leaving the policy unset (which just warns while still behaving as OLD).
if(POLICY CMP0218)
    cmake_policy(SET CMP0218 OLD)
endif()
if(DEFINED CMAKE_WARN_DEPRECATED)
    set(CMAKE_WARN_DEPRECATED_OLD ${CMAKE_WARN_DEPRECATED})
else()
    unset(CMAKE_WARN_DEPRECATED_OLD)
endif()
set(CMAKE_WARN_DEPRECATED OFF)
add_subdirectory(lib/liblo/cmake lib/liblo EXCLUDE_FROM_ALL)
if(DEFINED CMAKE_WARN_DEPRECATED_OLD)
    set(CMAKE_WARN_DEPRECATED ${CMAKE_WARN_DEPRECATED_OLD})
else()
    unset(CMAKE_WARN_DEPRECATED)
endif()

# Create an alias 'lo' to the library target.
# This ensures compatibility with the rest of the project that links against 'lo'
if(TARGET liblo_static)
    add_library(lo ALIAS liblo_static)
else()
    add_library(lo ALIAS liblo)
endif()

# Add ImGui
# ImGui does not have a root CMakeLists.txt, so we define the library here.
set(IMGUI_DIR lib/imgui)
add_library(imgui STATIC
    ${IMGUI_DIR}/imgui.cpp
    ${IMGUI_DIR}/imgui_demo.cpp
    ${IMGUI_DIR}/imgui_draw.cpp
    ${IMGUI_DIR}/imgui_tables.cpp
    ${IMGUI_DIR}/imgui_widgets.cpp
    ${IMGUI_DIR}/backends/imgui_impl_sdl3.cpp
    ${IMGUI_DIR}/backends/imgui_impl_sdlrenderer3.cpp
)
target_include_directories(imgui PUBLIC ${IMGUI_DIR} ${IMGUI_DIR}/backends)
target_link_libraries(imgui PUBLIC SDL3::SDL3)

# Add uWebSockets
if(ENABLE_WEBSOCKETS)
    # For flatpak, we provide sources via the manifest.
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/lib/uSockets_download/src" AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/lib/uWebSockets_download/src")
        message(STATUS "Using pre-downloaded uSockets/uWebSockets for Flatpak build.")
        set(usockets_lib_SOURCE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/lib/uSockets_download)
        set(uwebsockets_lib_SOURCE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/lib/uWebSockets_download)
    else()
        include(FetchContent)

        # Suppress warning about FetchContent_Populate being deprecated (CMake 3.30+)
        if(POLICY CMP0169)
            cmake_policy(SET CMP0169 OLD)
        endif()

        # Libuv (Required for uSockets on Windows)
        if(WIN32)
            FetchContent_Declare(
                libuv
                GIT_REPOSITORY https://github.com/libuv/libuv.git
                GIT_TAG v1.48.0
                GIT_SUBMODULES ""
            )
            FetchContent_MakeAvailable(libuv)
        endif()

        # uSockets
        # Pinned to the exact commit that uWebSockets v20.80.0 was built/tested against
        # (see uWebSockets' .gitmodules at that tag), rather than a floating branch.
        FetchContent_Declare(
            usockets_lib
            GIT_REPOSITORY https://github.com/uNetworking/uSockets.git
            GIT_TAG 86097c490263ab662d62e8e7b541390bdec7d149
            GIT_SUBMODULES ""
        )
        FetchContent_GetProperties(usockets_lib)
        if(NOT usockets_lib_POPULATED)
            FetchContent_Populate(usockets_lib)
        endif()

        # uWebSockets
        # Pinned to the latest tagged release instead of the floating `master`
        # branch, so upstream regressions (e.g. the HttpCache.h ODR bug) can't
        # silently break the build. Bump deliberately when ready.
        FetchContent_Declare(
            uwebsockets_lib
            GIT_REPOSITORY https://github.com/uNetworking/uWebSockets.git
            GIT_TAG v20.80.0
            GIT_SUBMODULES ""
            PATCH_COMMAND bash -c "test -f src/HttpCache.h && sed -i 's/^unsigned long time_ms()/inline unsigned long time_ms()/' src/HttpCache.h || true"
        )
        FetchContent_GetProperties(uwebsockets_lib)
        if(NOT uwebsockets_lib_POPULATED)
            FetchContent_Populate(uwebsockets_lib)
        endif()
    endif()

    # Define uSockets library manually
    set(USOCKETS_SOURCES
        ${usockets_lib_SOURCE_DIR}/src/bsd.c
        ${usockets_lib_SOURCE_DIR}/src/context.c
        ${usockets_lib_SOURCE_DIR}/src/loop.c
        ${usockets_lib_SOURCE_DIR}/src/socket.c
        ${usockets_lib_SOURCE_DIR}/src/udp.c
    )

    if(WIN32)
        list(APPEND USOCKETS_SOURCES ${usockets_lib_SOURCE_DIR}/src/eventing/libuv.c)
    else()
        list(APPEND USOCKETS_SOURCES ${usockets_lib_SOURCE_DIR}/src/eventing/epoll_kqueue.c)
    endif()

    find_package(OpenSSL)
    if(OpenSSL_FOUND)
        list(APPEND USOCKETS_SOURCES
            ${usockets_lib_SOURCE_DIR}/src/crypto/openssl.c
            ${usockets_lib_SOURCE_DIR}/src/crypto/sni_tree.cpp
        )
    endif()

    add_library(uSockets STATIC ${USOCKETS_SOURCES})
    target_include_directories(uSockets PUBLIC ${usockets_lib_SOURCE_DIR}/src)

    # Add compile definitions to prevent winsock conflicts
    if(WIN32)
        target_compile_definitions(uSockets PUBLIC
            WIN32_LEAN_AND_MEAN
            NOMINMAX
            _WINSOCK_DEPRECATED_NO_WARNINGS
        )
    endif()

    if(OpenSSL_FOUND)
        target_link_libraries(uSockets PUBLIC OpenSSL::SSL OpenSSL::Crypto)
        target_compile_definitions(uSockets PUBLIC LIBUS_USE_OPENSSL)

        if(WIN32)
            set(OPENSSL_LIB_PATH "${OPENSSL_CRYPTO_LIBRARY}")
            # Handle the case where OPENSSL_CRYPTO_LIBRARY is a list (e.g., optimized;path;debug;path)
            if("${OPENSSL_LIB_PATH}" MATCHES ";")
                foreach(ITEM ${OPENSSL_LIB_PATH})
                    if(EXISTS "${ITEM}")
                        set(OPENSSL_LIB_PATH "${ITEM}")
                        break()
                    endif()
                endforeach()
            endif()

            get_filename_component(OPENSSL_LIB_DIR "${OPENSSL_LIB_PATH}" DIRECTORY)
            # The DLL names carry the architecture: -x64 for x64 builds, -arm64 for Windows on ARM.
            find_file(OPENSSL_CRYPTO_DLL NAMES libcrypto-3-x64.dll libcrypto-3-arm64.dll libcrypto-1_1-x64.dll HINTS "${OPENSSL_LIB_DIR}/../bin" NO_DEFAULT_PATH)
            find_file(OPENSSL_SSL_DLL NAMES libssl-3-x64.dll libssl-3-arm64.dll libssl-1_1-x64.dll HINTS "${OPENSSL_LIB_DIR}/../bin" NO_DEFAULT_PATH)
            if(OPENSSL_CRYPTO_DLL AND OPENSSL_SSL_DLL)
                install(FILES ${OPENSSL_CRYPTO_DLL} ${OPENSSL_SSL_DLL} DESTINATION bin)
            endif()
        endif()
    else()
        target_compile_definitions(uSockets PUBLIC LIBUS_NO_SSL)
    endif()

    if(WIN32)
        target_compile_definitions(uSockets PUBLIC LIBUS_USE_LIBUV)
        target_link_libraries(uSockets PUBLIC uv_a ws2_32)
    endif()

    add_library(uWebSockets INTERFACE)
    target_include_directories(uWebSockets INTERFACE ${uwebsockets_lib_SOURCE_DIR}/src)
    target_link_libraries(uWebSockets INTERFACE uSockets)

    # ZLIB is required for uWebSockets
    find_package(ZLIB)
    if(ZLIB_FOUND)
        target_link_libraries(uWebSockets INTERFACE ZLIB::ZLIB)
    else()
        target_compile_definitions(uWebSockets INTERFACE UWS_NO_ZLIB)
    endif()

endif() # if(ENABLE_WEBSOCKETS)

# Find Threads (required for std::thread)
find_package(Threads REQUIRED)

#if(ENABLE_OSC AND NOT TARGET lo)
#    message(WARNING "liblo not found. Disabling OSC support.")
#    set(ENABLE_OSC OFF)
#endif()

# Icon files must exist: fail at configure time, so CI catches a missing one.
set(IB_ICON_DIR "${CMAKE_CURRENT_SOURCE_DIR}/resources/icons")
set(IB_ICON_ICO  "${IB_ICON_DIR}/inputbridge.ico")
set(IB_ICON_ICNS "${IB_ICON_DIR}/inputbridge.icns")
set(IB_ICON_SVG  "${IB_ICON_DIR}/inputbridge.svg")
set(IB_ICON_PNG_SIZES 16 24 32 48 64 128 256 512)
set(IB_ICON_FILES ${IB_ICON_ICO} ${IB_ICON_ICNS} ${IB_ICON_SVG}
    "${CMAKE_CURRENT_SOURCE_DIR}/resources/org.inputbridge.InputBridge.desktop"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/App/WindowIconData.h")
foreach(size ${IB_ICON_PNG_SIZES})
    list(APPEND IB_ICON_FILES "${IB_ICON_DIR}/png/${size}x${size}.png")
endforeach()
foreach(icon_file ${IB_ICON_FILES})
    if(NOT EXISTS "${icon_file}")
        message(FATAL_ERROR "Missing icon file: ${icon_file} (see resources/icons/make_icons.py)")
    endif()
endforeach()

# InputBridge Executable
add_executable(InputBridge
    WIN32 MACOSX_BUNDLE
    # Entry point
    src/main.cpp
    # Application lifecycle
    src/App/Application.cpp
    src/App/TrayIcon.cpp
    src/App/DesktopNotifier.cpp
    src/App/AppLog.cpp
    # Core utilities
    src/Core/UndoRedo.cpp
    src/Core/BackupManager.cpp
    src/Core/ProtocolValidator.cpp
    # Device management
    src/Devices/DeviceManager.cpp
    src/Devices/BatteryMonitor.cpp
    src/Devices/DeviceFactory.cpp
    src/Devices/VirtualDeviceManager.cpp
    # Wiimote / Balance Board / Nunchuk / Classic Controller / Guitar Hero
    # (raw-HID, parallel to the SDL_Joystick-based devices above - see
    # src/Devices/Wiimote/README.md)
    src/Devices/Wiimote/WiimoteADPCM.cpp
    src/Devices/Wiimote/WiimoteDecoder.cpp
    src/Devices/Wiimote/WiimoteDevice.cpp
    src/Devices/Wiimote/WiimoteHidTransport.cpp
    src/Devices/Wiimote/WiimoteManager.cpp
    src/Devices/Wiimote/WiimoteVirtualBridge.cpp
    # Direct Bluetooth L2CAP transport (Linux only - #ifdef __linux__'d out
    # to an empty translation unit elsewhere, same convention as
    # src/ExclusiveMode/*.cpp below). Bypasses the OS HID subsystem so
    # this Wiimote stops sharing its data-reporting mode with anything
    # else that also opens the hidraw node (Steam Input, most notably -
    # see src/Devices/Wiimote/README.md).
    src/Devices/Wiimote/Linux/WiimoteL2CAPTransport.cpp
    src/Devices/Wiimote/Linux/WiimoteBluetoothUtil.cpp
    # In-app udev-rule installer trigger for the Wiimote/Balance Board
    # hidraw permission issue (see packaging/linux/README.md). Same
    # Linux-only-but-unconditionally-listed convention as the two files
    # just above - empty translation unit on other platforms via the
    # #ifdef __linux__ wrapping the whole file.
    src/Devices/Wiimote/Linux/LinuxUdevInstaller.cpp
    # Read-only "check for common issues" diagnostics backing the button
    # in Settings > Linux Permissions - same #ifdef __linux__-wrapped
    # empty-translation-unit convention as the files above.
    src/Devices/Wiimote/Linux/WiimoteLinuxDiagnostics.cpp
    # 3Dconnexion 6-DOF devices (SpaceNavigator / SpaceMouse): passive,
    # read-only HID reader bridged into virtual joysticks - see
    # src/Devices/SpaceMouse/README.md
    src/Devices/SpaceMouse/SpaceMouseProtocol.cpp
    src/Devices/SpaceMouse/SpaceMouseDevice.cpp
    src/Devices/SpaceMouse/SpaceMouseManager.cpp
    src/Devices/SpaceMouse/SpaceMouseVirtualBridge.cpp
    # Haptic and force feedback
    src/Haptics/HapticDevice.cpp
    src/Haptics/GamepadHaptics.cpp
    src/Haptics/SteeringWheelHaptics.cpp
    src/Haptics/FlightStickHaptics.cpp
    src/Haptics/DualSenseTriggerEffectGenerator.cpp
    src/Haptics/DualSenseController.cpp
    src/Haptics/XboxController.cpp
    src/Network/HapticParser.cpp
    src/Network/HapticDispatcher.cpp
    src/Devices/SensorReader.cpp
    # Settings
    src/Preferences/Preferences.cpp
    # Input device visualizers
    src/Visualizers/GenericVisualizer.cpp
    src/Visualizers/GamepadVisualizer.cpp
    src/Visualizers/GamepadHapticsVisualizer.cpp
    src/Visualizers/FlightStickVisualizer.cpp
    src/Visualizers/FlightStickHapticsVisualizer.cpp
    src/Visualizers/SteeringWheelVisualizer.cpp
    src/Visualizers/SteeringWheelHapticsVisualizer.cpp
    src/Visualizers/VirtualDeviceVisualizer.cpp
    src/Visualizers/WiimoteVisualizer.cpp
    src/Visualizers/SensorVisualizer.cpp
    # Networking
    src/Network/NetworkStatusWindow.cpp
    # Device input and protocol output mappings
    src/Mappers/ButtonBinder.cpp
    src/Mappers/InputMapper.cpp
    src/Mappers/InputMapping/MappingProfileStore.cpp
    src/Mappers/InputMapping/InputBindingListener.cpp
    src/Mappers/InputMapping/OutputRuntimeUpdater.cpp
    src/Mappers/InputMapping/InputMapperUI.cpp
    src/Mappers/InputMapping/InputSignalProcessing.cpp
    src/Mappers/InputMapping/ProtocolFieldUtils.cpp
    src/Mappers/OutputMapper.cpp
    # WebSocket and OSC protocols
    src/Protocols/OSCValidation.h
    src/Protocols/OSCProtocol.cpp
    src/Protocols/ProtocolManager.cpp
    src/Protocols/WebSocketProtocol.cpp
    src/Protocols/MarsmaantjeOldProtocol.cpp
    src/Protocols/MarsmaantjeNewProtocol.cpp
    src/Protocols/OSCBaseProtocol.cpp
    src/Protocols/OSCBackAlleyRacingProtocol.cpp
    src/Protocols/ProtocolEditorWindow.cpp
    src/Protocols/ProtocolRegistry.cpp
    # Utilities
    src/Utils/FileDialog.cpp
    src/Utils/OpenFolder.cpp
    # UI helpers
    src/UI/ThemeManager.cpp
    src/UI/AboutWindow.cpp
    src/UI/DebugLogPanel.cpp
    src/UI/HapticReferencePanel.cpp
    src/UI/DiagnosticsPanel.cpp
    src/Network/NetworkMessageStore.cpp
    src/Network/PathClassifier.cpp
    src/Network/NetworkDebugIndex.cpp
    src/UI/FontManager.cpp
    src/UI/DeviceIconProvider.cpp
    src/UI/DevicePanel.cpp
    src/UI/SettingsPanel.cpp
    src/UI/SidebarLayout.cpp
    src/UI/InputLabelProvider.cpp
    src/UI/EditableSlider.cpp
)

if(ENABLE_WEBSOCKETS)
    target_sources(InputBridge PRIVATE
        src/Network/WebSocketServer.cpp
        src/Protocols/WebSocketProtocol.cpp
    )
endif()

if(ENABLE_OSC)
    target_sources(InputBridge PRIVATE
        src/Network/OSCServer.cpp
        src/Network/OSCSubchannel.cpp
        src/Protocols/OSCProtocol.cpp
    )
endif()

target_include_directories(InputBridge PRIVATE
    src
)

if(ENABLE_EXCLUSIVE_INPUT)
    target_sources(InputBridge PRIVATE
        src/ExclusiveMode/InputExclusiveMode.cpp
        src/ExclusiveMode/LinuxExclusiveMode.cpp
        src/ExclusiveMode/MacOSExclusiveMode.cpp
        src/ExclusiveMode/WindowsExclusiveMode.cpp
    )
endif()

# Application icon: Windows resource (icon and version info), macOS bundle icon.
if(WIN32)
    enable_language(RC)
    set(IB_VERSION_STRING "${PROJECT_VERSION}${INPUTBRIDGE_VERSION_SUFFIX}")
    configure_file(resources/windows/InputBridge.rc.in "${CMAKE_BINARY_DIR}/InputBridge.rc" @ONLY)
    target_sources(InputBridge PRIVATE "${CMAKE_BINARY_DIR}/InputBridge.rc")
endif()
if(APPLE)
    target_sources(InputBridge PRIVATE "${IB_ICON_ICNS}")
    set_source_files_properties("${IB_ICON_ICNS}" PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
    set_target_properties(InputBridge PROPERTIES MACOSX_BUNDLE_ICON_FILE inputbridge.icns)
endif()

# MinGW: GCC's <cpuid.h> (pulled in by nlohmann_json) defines a 5-argument __cpuid
# macro that breaks mingw-w64's <intrin.h> (pulled in by SDL3) when it comes later.
# Pre-including <intrin.h> declares the function first. Applied to our own
# target only, so the vendored libraries under lib/ stay untouched.
if(MINGW)
    target_compile_options(InputBridge PRIVATE
        "$<$<COMPILE_LANGUAGE:CXX>:SHELL:-include intrin.h>")
endif()

# Add compile definitions to InputBridge
target_compile_definitions(InputBridge PRIVATE
    INPUTBRIDGE_VERSION="${PROJECT_VERSION}${INPUTBRIDGE_VERSION_SUFFIX}"
)

if(WIN32)
    target_compile_definitions(InputBridge PRIVATE
        WIN32_LEAN_AND_MEAN
        NOMINMAX
    )
endif()

# CRITICAL: Apply the preprocessor definitions based on CMake options
if(ENABLE_EXCLUSIVE_INPUT)
    target_compile_definitions(InputBridge PRIVATE ENABLE_EXCLUSIVE_INPUT=1)
    message(STATUS "Exclusive input mode: ENABLED")
else()
    message(STATUS "Exclusive input mode: DISABLED")
endif()

if(ENABLE_WEBSOCKETS)
    target_compile_definitions(InputBridge PRIVATE ENABLE_WEBSOCKETS=1)
    message(STATUS "WebSocket support: ENABLED")
else()
    message(STATUS "WebSocket support: DISABLED")
endif()

if(ENABLE_OSC)
    target_compile_definitions(InputBridge PRIVATE ENABLE_OSC=1)
    message(STATUS "OSC support: ENABLED")
else()
    message(STATUS "OSC support: DISABLED")
endif()

# Link libraries - order matters on Windows!
target_link_libraries(InputBridge PRIVATE
    imgui
    SDL3::SDL3
    Threads::Threads
    nlohmann_json
)

if(ENABLE_WEBSOCKETS)
    target_link_libraries(InputBridge PRIVATE uWebSockets)
endif()

# Platform-specific libs for exclusive device access
if(TARGET lo)
    target_link_libraries(InputBridge PRIVATE lo)
    # Explicitly add liblo include directories
    target_include_directories(InputBridge PRIVATE lib/liblo ${CMAKE_BINARY_DIR}/lib/liblo)
    if(WIN32 AND WITH_SHARED)
        target_compile_definitions(InputBridge PRIVATE LIBLO_DLL)
    endif()
endif()

if(WIN32)
    if(ENABLE_EXCLUSIVE_INPUT)
        # HidHide uses SetupDi (setupapi) to enumerate HID instance paths
        # and CfgMgr32 for device info.  No DirectInput dependency needed.
        target_link_libraries(InputBridge PRIVATE setupapi cfgmgr32)
    endif()
    # Windows native file dialogs and networking; shell32/user32/gdi32 for the
    # device notification (Shell_NotifyIcon balloon, see DesktopNotifier.cpp)
    target_link_libraries(InputBridge PRIVATE ws2_32 comdlg32 shell32 user32 gdi32)
endif()

if(APPLE AND ENABLE_EXCLUSIVE_INPUT)
    find_library(IOKIT_LIB IOKit)
    find_library(COREFOUNDATION_LIB CoreFoundation)
    target_link_libraries(InputBridge PRIVATE ${IOKIT_LIB} ${COREFOUNDATION_LIB})
endif()

# Copy SDL3.dll to the output directory on Windows
if(WIN32)
    add_custom_command(TARGET InputBridge POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
        $<TARGET_FILE:SDL3::SDL3>
        $<TARGET_FILE_DIR:InputBridge>
    )

    # Generate a script to copy other runtime dependencies (OpenSSL, ZLib, etc.) to the build directory
    set(COPY_DEPS_SCRIPT "${CMAKE_BINARY_DIR}/CopyRuntimeDependencies.cmake")
    file(WRITE "${COPY_DEPS_SCRIPT}" "
        file(GET_RUNTIME_DEPENDENCIES
            EXECUTABLES \"\${EXECUTABLE_FILE}\"
            RESOLVED_DEPENDENCIES_VAR RDEPS
            UNRESOLVED_DEPENDENCIES_VAR URDEPS
            DIRECTORIES \"\${BINARY_DIR}\"
            POST_EXCLUDE_REGEXES \"^C:/[Ww][Ii][Nn][Dd][Oo][Ww][Ss]/[Ss][Yy][Ss][Tt][Ee][Mm]32/.*\"
        )
        foreach(DEP \${RDEPS})
            file(INSTALL DESTINATION \"\${BINARY_DIR}\" TYPE SHARED_LIBRARY FILES \"\${DEP}\")
        endforeach()
    ")
    add_custom_command(TARGET InputBridge POST_BUILD
        COMMAND ${CMAKE_COMMAND} -DEXECUTABLE_FILE=$<TARGET_FILE:InputBridge> -DBINARY_DIR=$<TARGET_FILE_DIR:InputBridge> -P "${COPY_DEPS_SCRIPT}"
        COMMENT "Resolving and copying runtime dependencies..."
    )

    install(FILES $<TARGET_FILE:SDL3::SDL3> DESTINATION bin)
endif()

install(TARGETS InputBridge
    RUNTIME DESTINATION bin
    BUNDLE DESTINATION .
)

# Copy the themes/ folder next to the executable at build time so the
# program can find its themes in the development build layout.
# On macOS the app bundle keeps resources in Contents/Resources/, not next to
# the binary in Contents/MacOS/, so we redirect the destination accordingly.
if(APPLE)
    add_custom_command(TARGET InputBridge POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_CURRENT_SOURCE_DIR}/themes"
        "$<TARGET_BUNDLE_CONTENT_DIR:InputBridge>/Resources/themes"
        COMMENT "Copying themes/ into app bundle Resources"
    )
    install(DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/themes"
        DESTINATION "InputBridge.app/Contents/Resources/themes"
        FILES_MATCHING PATTERN "*.json"
    )
else()
    add_custom_command(TARGET InputBridge POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_CURRENT_SOURCE_DIR}/themes"
        "$<TARGET_FILE_DIR:InputBridge>/themes"
        COMMENT "Copying themes/ to build output directory"
    )

    # Install the themes/ folder alongside the binary.
    install(DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/themes"
        DESTINATION bin
        FILES_MATCHING PATTERN "*.json"
    )
endif()

# Copy the fonts/ folder next to the executable at build time so the
# program can find its fonts in the development build layout.
# Map files (*.txt) are excluded - they are only needed to look up codepoints
# when editing KenneyIcons.h and serve no purpose at runtime.
if(APPLE)
    add_custom_command(TARGET InputBridge POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_CURRENT_SOURCE_DIR}/fonts"
        "$<TARGET_BUNDLE_CONTENT_DIR:InputBridge>/Resources/fonts"
        COMMENT "Copying fonts/ into app bundle Resources"
    )
    add_custom_command(TARGET InputBridge POST_BUILD
        COMMAND ${CMAKE_COMMAND}
            -DFONT_DIR="$<TARGET_BUNDLE_CONTENT_DIR:InputBridge>/Resources/fonts"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/RemoveFontMapFiles.cmake"
        COMMENT "Removing font map files from bundle Resources/fonts"
    )
    install(DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/fonts"
        DESTINATION "InputBridge.app/Contents/Resources/fonts"
        FILES_MATCHING PATTERN "*.ttf" PATTERN "*.otf"
    )
else()
    add_custom_command(TARGET InputBridge POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_CURRENT_SOURCE_DIR}/fonts"
        "$<TARGET_FILE_DIR:InputBridge>/fonts"
        COMMENT "Copying fonts/ to build output directory"
    )
    add_custom_command(TARGET InputBridge POST_BUILD
        COMMAND ${CMAKE_COMMAND}
            -DFONT_DIR="$<TARGET_FILE_DIR:InputBridge>/fonts"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/RemoveFontMapFiles.cmake"
        COMMENT "Removing font map files from build output directory"
    )

    # Install the fonts/ folder alongside the binary.
    install(DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/fonts"
        DESTINATION bin
        FILES_MATCHING PATTERN "*.ttf" PATTERN "*.otf"
    )
endif()

# Copy the protocols/ folder next to the executable at build time so the
# program can find its presets and templates in the development build layout.
if(APPLE)
    add_custom_command(TARGET InputBridge POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_CURRENT_SOURCE_DIR}/protocols"
        "$<TARGET_BUNDLE_CONTENT_DIR:InputBridge>/Resources/protocols"
        COMMENT "Copying protocols/ into app bundle Resources"
    )
    install(DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/protocols"
        DESTINATION "InputBridge.app/Contents/Resources/protocols"
        FILES_MATCHING PATTERN "*.json"
    )
else()
    add_custom_command(TARGET InputBridge POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_CURRENT_SOURCE_DIR}/protocols"
        "$<TARGET_FILE_DIR:InputBridge>/protocols"
        COMMENT "Copying protocols/ to build output directory"
    )

    # Install the protocols/ folder alongside the binary.
    install(DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/protocols"
        DESTINATION bin
        FILES_MATCHING PATTERN "*.json"
    )
endif()

# Copy the mappings/ folder at build time.
if(APPLE)
    add_custom_command(TARGET InputBridge POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_CURRENT_SOURCE_DIR}/mappings"
        "$<TARGET_BUNDLE_CONTENT_DIR:InputBridge>/Resources/mappings"
        COMMENT "Copying mappings/ into app bundle Resources"
    )
    install(DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/mappings"
        DESTINATION "InputBridge.app/Contents/Resources/mappings"
        FILES_MATCHING PATTERN "*.json"
    )
else()
    add_custom_command(TARGET InputBridge POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_CURRENT_SOURCE_DIR}/mappings"
        "$<TARGET_FILE_DIR:InputBridge>/mappings"
        COMMENT "Copying mappings/ to build output directory"
    )

    # Install the mappings/ folder alongside the binary.
    install(DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/mappings"
        DESTINATION bin
        FILES_MATCHING PATTERN "*.json"
    )
endif()

if(UNIX AND NOT APPLE)
    # Desktop file and icon, named after the Flatpak app id (AppImage and Flatpak need this).
    install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/resources/org.inputbridge.InputBridge.desktop"
        DESTINATION share/applications)
    install(FILES "${IB_ICON_SVG}" RENAME org.inputbridge.InputBridge.svg
        DESTINATION share/icons/hicolor/scalable/apps)
    foreach(size ${IB_ICON_PNG_SIZES})
        install(FILES "${IB_ICON_DIR}/png/${size}x${size}.png" RENAME org.inputbridge.InputBridge.png
            DESTINATION share/icons/hicolor/${size}x${size}/apps)
    endforeach()

    # Wiimote/Balance Board hidraw permissions (see packaging/linux/README.md).
    # These are host system config, not app payload, so `cmake --install`
    # deliberately does NOT write to /etc/udev/rules.d itself (that would
    # make a plain, non-root `cmake --install` fail, or silently need
    # root). Instead we ship the rules file + installer script under
    # share/inputbridge/udev so packagers/users can apply it explicitly:
    #   sudo <prefix>/share/inputbridge/udev/install-udev-rules.sh
    install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/packaging/linux/udev/71-inputbridge-wiimote.rules"
        "${CMAKE_CURRENT_SOURCE_DIR}/packaging/linux/udev/71-inputbridge-3dconnexion.rules"
        DESTINATION share/inputbridge/udev)
    install(PROGRAMS "${CMAKE_CURRENT_SOURCE_DIR}/packaging/linux/install-udev-rules.sh"
        DESTINATION share/inputbridge/udev)

    # Also copy both next to the built binary (dev/build-tree layout, same
    # idea as the themes/fonts POST_BUILD copies above) so the in-app
    # "Fix permissions" button (DevicePanel.cpp / LinuxUdevInstaller) finds
    # them without needing a full `cmake --install` first.
    add_custom_command(TARGET InputBridge POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory
        "$<TARGET_FILE_DIR:InputBridge>/share/inputbridge/udev"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/packaging/linux/udev/71-inputbridge-wiimote.rules"
        "${CMAKE_CURRENT_SOURCE_DIR}/packaging/linux/udev/71-inputbridge-3dconnexion.rules"
        "${CMAKE_CURRENT_SOURCE_DIR}/packaging/linux/install-udev-rules.sh"
        "$<TARGET_FILE_DIR:InputBridge>/share/inputbridge/udev/"
        # copy_if_different drops the exec bit; restore it so the in-app
        # "Fix permissions" button can run the script directly (it falls back
        # to /bin/bash otherwise, but logs a note about it).
        COMMAND chmod +x "$<TARGET_FILE_DIR:InputBridge>/share/inputbridge/udev/install-udev-rules.sh"
        COMMENT "Copying udev installer assets to build output directory"
    )
endif()

if(WIN32)
    include(InstallRequiredSystemLibraries)
    if(CMAKE_INSTALL_SYSTEM_RUNTIME_LIBS)
        install(PROGRAMS ${CMAKE_INSTALL_SYSTEM_RUNTIME_LIBS} DESTINATION bin)
    endif()

    # This script will be executed at install time.
    # It finds all runtime dependencies of InputBridge.exe and installs them into the package.
    install(CODE "
        set(INSTALL_DIR \"\${CMAKE_INSTALL_PREFIX}/bin\")
        message(STATUS \"Gathering runtime dependencies for \${INSTALL_DIR}/InputBridge.exe\")
        file(GET_RUNTIME_DEPENDENCIES
            EXECUTABLES \"\${INSTALL_DIR}/InputBridge.exe\"
            RESOLVED_DEPENDENCIES_VAR RDEPS
            UNRESOLVED_DEPENDENCIES_VAR URDEPS
            POST_EXCLUDE_REGEXES \"^C:/[Ww][Ii][Nn][Dd][Oo][Ww][Ss]/[Ss][Yy][Ss][Tt][Ee][Mm]32/.*\"
        )
        if(URDEPS)
            message(WARNING \"CPack: Unresolved dependencies: \${URDEPS}\")
        endif()
        if(RDEPS)
            message(STATUS \"CPack: Installing runtime dependencies: \${RDEPS}\")
            file(INSTALL DESTINATION \"\${INSTALL_DIR}\" FILES \${RDEPS})
        endif()
    ")
endif()

if(WIN32)
    set(CPACK_GENERATOR "ZIP")
else()
    set(CPACK_GENERATOR "TGZ")
endif()
include(CPack)

# ── Tests ─────────────────────────────────────────────────────────────────────
# Build with: cmake -DBUILD_TESTS=ON ..
# Or set "cmake.configureArgs": ["-DBUILD_TESTS=ON"] in VS Code settings.json
option(BUILD_TESTS "Build unit tests" OFF)
if(BUILD_TESTS)
    # Coverage flags apply to the test targets only (they compile the project sources
    # directly), so SDL, liblo and the other libraries stay uninstrumented.
    include(cmake/Coverage.cmake)
    include(CTest)
    add_subdirectory(tests)
endif()

# Install Licenses
set(LICENSE_DIR "bin/licenses")

install(FILES ${IMGUI_DIR}/LICENSE.txt DESTINATION ${LICENSE_DIR} RENAME IMGUI_LICENSE.txt OPTIONAL)
install(FILES lib/nlohmann_json/LICENSE.MIT DESTINATION ${LICENSE_DIR} RENAME JSON_LICENSE.txt OPTIONAL)
install(FILES lib/liblo/COPYING DESTINATION ${LICENSE_DIR} RENAME LIBLO_LICENSE.txt OPTIONAL)
install(FILES lib/sdl/LICENSE.txt DESTINATION ${LICENSE_DIR} RENAME SDL3_LICENSE.txt OPTIONAL)

if(ENABLE_WEBSOCKETS)
    if(DEFINED usockets_lib_SOURCE_DIR)
        install(FILES ${usockets_lib_SOURCE_DIR}/LICENSE DESTINATION ${LICENSE_DIR} RENAME USOCKETS_LICENSE OPTIONAL)
    endif()
    if(DEFINED uwebsockets_lib_SOURCE_DIR)
        install(FILES ${uwebsockets_lib_SOURCE_DIR}/LICENSE DESTINATION ${LICENSE_DIR} RENAME UWEBSOCKETS_LICENSE OPTIONAL)
        install(FILES ${uwebsockets_lib_SOURCE_DIR}/libdeflate/COPYING DESTINATION ${LICENSE_DIR} RENAME LIBDEFLATE_COPYING OPTIONAL)
    endif()
    if(WIN32 AND DEFINED libuv_SOURCE_DIR)
        install(FILES ${libuv_SOURCE_DIR}/LICENSE DESTINATION ${LICENSE_DIR} RENAME LIBUV_LICENSE OPTIONAL)
    endif()
endif()
