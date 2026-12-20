#include "TrayIcon.h"

namespace {
// SDL's tray entries take a label only, so the icons are symbols in the text.
// The two server entries show their state with a box glyph (see TrayIcon.h).
constexpr const char* kBoxOn  = "\xE2\x98\x91  "; // U+2611
constexpr const char* kBoxOff = "\xE2\x98\x90  "; // U+2610
constexpr const char* kShowLabel      = "\xF0\x9F\x91\x81  Show InputBridge";
constexpr const char* kHideLabel      = "\xF0\x9F\x91\x81  Hide InputBridge";
constexpr const char* kOscLabel       = "OSC server";
constexpr const char* kWebSocketLabel = "WebSocket server";
constexpr const char* kStatusPrefix   = "\xE2\x84\xB9  ";
constexpr const char* kQuitLabel      = "\xE2\x9C\x96  Quit";
} // namespace

bool TrayIcon::Create(const unsigned char* rgba, int size, const char* tooltip) {
    if (m_tray) return true;
    m_error.clear();

    m_icon = SDL_CreateSurfaceFrom(size, size, SDL_PIXELFORMAT_RGBA32, const_cast<unsigned char*>(rgba), size * 4);
    if (!m_icon) {
        m_error = SDL_GetError();
        return false;
    }
    m_tray = SDL_CreateTray(m_icon, tooltip);
    SDL_TrayMenu* menu = m_tray ? SDL_CreateTrayMenu(m_tray) : nullptr;
    if (!menu) {
        m_error = SDL_GetError();
        Destroy();
        return false;
    }

    m_showHide = SDL_InsertTrayEntryAt(menu, -1, m_hidden ? kShowLabel : kHideLabel,
                                       SDL_TRAYENTRY_BUTTON);
    m_oscLabel = m_webSocketLabel = {};
    m_oscLabel.buffer[0]       = std::string(kBoxOff) + kOscLabel;
    m_webSocketLabel.buffer[0] = std::string(kBoxOff) + kWebSocketLabel;
    m_osc       = SDL_InsertTrayEntryAt(menu, -1, m_oscLabel.buffer[0].c_str(), SDL_TRAYENTRY_BUTTON);
    m_webSocket = SDL_InsertTrayEntryAt(menu, -1, m_webSocketLabel.buffer[0].c_str(), SDL_TRAYENTRY_BUTTON);
    m_labelBuffer[m_labelIndex] = kStatusPrefix + (m_statusText.empty() ? std::string("InputBridge") : m_statusText);
    m_status = SDL_InsertTrayEntryAt(menu, -1, m_labelBuffer[m_labelIndex].c_str(),
                                     SDL_TRAYENTRY_BUTTON | SDL_TRAYENTRY_DISABLED);
    SDL_TrayEntry* quit = SDL_InsertTrayEntryAt(menu, -1, kQuitLabel, SDL_TRAYENTRY_BUTTON);
    if (!m_showHide || !m_osc || !m_webSocket || !quit) {
        m_error = SDL_GetError();
        Destroy();
        return false;
    }
    SDL_SetTrayEntryCallback(m_showHide, &TrayIcon::OnShowHide, this);
    SDL_SetTrayEntryCallback(m_osc, &TrayIcon::OnToggleOsc, this);
    SDL_SetTrayEntryCallback(m_webSocket, &TrayIcon::OnToggleWebSocket, this);
    SDL_SetTrayEntryCallback(quit, &TrayIcon::OnQuit, this);
    return true;
}

void TrayIcon::Destroy() {
    if (m_tray) SDL_DestroyTray(m_tray); // also frees the menu and entries
    m_tray = nullptr;
    m_showHide = nullptr;
    m_status = nullptr;
    m_osc = nullptr;
    m_webSocket = nullptr;
    m_oscLabel = m_webSocketLabel = {};
    if (m_icon) SDL_DestroySurface(m_icon);
    m_icon = nullptr;
    m_request = static_cast<int>(Request::None);
}

void TrayIcon::SetWindowHidden(bool hidden) {
    m_hidden = hidden;
    if (m_showHide) SDL_SetTrayEntryLabel(m_showHide, hidden ? kShowLabel : kHideLabel);
}

void TrayIcon::SetStatus(const std::string& text) {
    if (text == m_statusText) return; // only touch the menu when it changed
    m_statusText = text;
    if (!m_status) return;
    // `text` is usually a temporary: never hand its buffer to SDL. Fill the buffer
    // the menu is not showing, so the old label stays valid while it is replaced.
    m_labelIndex ^= 1;
    m_labelBuffer[m_labelIndex] = kStatusPrefix + text;
    SDL_SetTrayEntryLabel(m_status, m_labelBuffer[m_labelIndex].c_str());
}

void SDLCALL TrayIcon::OnShowHide(void* userdata, SDL_TrayEntry*) {
    static_cast<TrayIcon*>(userdata)->m_request = static_cast<int>(Request::ShowHide);
}

void TrayIcon::SetToggle(SDL_TrayEntry* entry, ToggleLabel& label, const char* text, bool on) {
    if (!entry || label.shown == (on ? 1 : 0)) return; // only touch the menu when it changed
    label.shown = on ? 1 : 0;
    // Same two-buffer rule as the status line: SDL may keep the pointer.
    label.index ^= 1;
    label.buffer[label.index] = std::string(on ? kBoxOn : kBoxOff) + text;
    SDL_SetTrayEntryLabel(entry, label.buffer[label.index].c_str());
}

void TrayIcon::SetServers(bool oscRunning, bool webSocketRunning) {
    SetToggle(m_osc, m_oscLabel, kOscLabel, oscRunning);
    SetToggle(m_webSocket, m_webSocketLabel, kWebSocketLabel, webSocketRunning);
}

void SDLCALL TrayIcon::OnToggleOsc(void* userdata, SDL_TrayEntry*) {
    static_cast<TrayIcon*>(userdata)->m_request = static_cast<int>(Request::ToggleOsc);
}

void SDLCALL TrayIcon::OnToggleWebSocket(void* userdata, SDL_TrayEntry*) {
    static_cast<TrayIcon*>(userdata)->m_request = static_cast<int>(Request::ToggleWebSocket);
}

void SDLCALL TrayIcon::OnQuit(void* userdata, SDL_TrayEntry*) {
    static_cast<TrayIcon*>(userdata)->m_request = static_cast<int>(Request::Quit);
}
