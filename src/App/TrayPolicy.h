#pragma once

// -----------------------------------------------------------------------------
// What the window and tray do on each event (stage 8b). Engine-free.
//
// The rule that matters: the window is only ever hidden when a tray icon
// exists, because a hidden window with no tray icon cannot be reached again.
// -----------------------------------------------------------------------------

#include <string>

namespace TrayPolicy {

struct Options {
    bool closeToTray   = false; // the close button hides the window
    bool startMinimized = false; // start hidden in the tray
    bool trayAvailable = false; // a tray icon exists right now
};

enum class Event {
    Start,         // the program has started
    CloseButton,   // the window's close button
    SystemQuit,    // the system asks the program to quit (logout, SIGTERM, Cmd+Q)
    TrayShowHide,  // the tray menu's Show/Hide entry
    TrayQuit,      // the tray menu's Quit entry
};

enum class Action { ShowWindow, HideWindow, Quit };

// `windowHidden` is whether the window is hidden now (for the Show/Hide entry).
inline Action Decide(const Options& options, Event event, bool windowHidden = false) {
    switch (event) {
    case Event::Start:
        return options.startMinimized && options.trayAvailable ? Action::HideWindow : Action::ShowWindow;
    case Event::CloseButton:
        return options.closeToTray && options.trayAvailable ? Action::HideWindow : Action::Quit;
    case Event::TrayShowHide:
        return windowHidden ? Action::ShowWindow : Action::HideWindow;
    case Event::SystemQuit:
    case Event::TrayQuit:
        return Action::Quit;
    }
    return Action::Quit;
}

// The disabled status line of the tray menu.
inline std::string StatusText(bool oscRunning, bool webSocketRunning, bool clientConnected) {
    std::string text = "OSC ";
    text += oscRunning ? "on" : "off";
    text += ", WebSocket ";
    text += webSocketRunning ? "on" : "off";
    if (oscRunning || webSocketRunning) text += clientConnected ? ", client connected" : ", no client";
    return text;
}

} // namespace TrayPolicy
