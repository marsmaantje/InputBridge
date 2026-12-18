#pragma once

#include <SDL3/SDL.h>
#include <functional>
#include <string>
#include "imgui.h"
#include "Preferences/Preferences.h"

/// The two tray options of Settings (stage 8b).
struct TraySettings {
    bool&              closeToTray;
    bool&              startMinimized;
    bool&              notifyDevices;    // desktop notification when a device connects or disconnects
    const std::string& error;            // empty unless the tray could not be created
    std::function<void()> changed;       // call after a toggle; creates or removes the tray
};

/// Renders the Settings section content without any Begin/End wrapper.
/// The caller is responsible for placing this inside a suitable child window.
///
/// Parameters that are modified by user interaction (scale values, vsync,
/// battery LED toggle) are passed by reference so the Application can react
/// immediately (e.g. rebuild the font atlas or toggle VSync on the renderer).
void DrawSettingsContent(float&              user_ui_scale,
                         float&              user_font_scale,
                         bool&               scale_with_window,
                         SDL_Window*         window,
                         int                 initial_width,
                         int                 initial_height,
                         PreferencesManager& prefs,
                         bool&               vsync,
                         int&                framerate_limit,
                         SDL_Renderer*       renderer,
                         const ImGuiIO&      io,
                         bool&               enable_battery_led,
                         bool&               disable_gamepad_nav,
                         bool&               disable_keyboard_nav,
                         class DeviceManager& deviceManager,
                         bool&               show_named_inputs,
                         bool&               show_slider_edit_buttons,
                         TraySettings&       tray);
