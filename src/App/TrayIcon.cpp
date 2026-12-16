#include "TrayIcon.h"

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

    m_showHide = SDL_InsertTrayEntryAt(menu, -1, m_hidden ? "Show InputBridge" : "Hide InputBridge",
                                       SDL_TRAYENTRY_BUTTON);
    m_osc       = SDL_InsertTrayEntryAt(menu, -1, "OSC server", SDL_TRAYENTRY_CHECKBOX);
    m_webSocket = SDL_InsertTrayEntryAt(menu, -1, "WebSocket server", SDL_TRAYENTRY_CHECKBOX);
    m_labelBuffer[m_labelIndex] = m_statusText.empty() ? "InputBridge" : m_statusText;
    m_status = SDL_InsertTrayEntryAt(menu, -1, m_labelBuffer[m_labelIndex].c_str(),
                                     SDL_TRAYENTRY_BUTTON | SDL_TRAYENTRY_DISABLED);
    SDL_TrayEntry* quit = SDL_InsertTrayEntryAt(menu, -1, "Quit", SDL_TRAYENTRY_BUTTON);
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
    if (m_icon) SDL_DestroySurface(m_icon);
    m_icon = nullptr;
    m_request = static_cast<int>(Request::None);
}

void TrayIcon::SetWindowHidden(bool hidden) {
    m_hidden = hidden;
    if (m_showHide) SDL_SetTrayEntryLabel(m_showHide, hidden ? "Show InputBridge" : "Hide InputBridge");
}

void TrayIcon::SetStatus(const std::string& text) {
    if (text == m_statusText) return; // only touch the menu when it changed
    m_statusText = text;
    if (!m_status) return;
    // `text` is usually a temporary: never hand its buffer to SDL. Fill the buffer
    // the menu is not showing, so the old label stays valid while it is replaced.
    m_labelIndex ^= 1;
    m_labelBuffer[m_labelIndex] = text;
    SDL_SetTrayEntryLabel(m_status, m_labelBuffer[m_labelIndex].c_str());
}

void SDLCALL TrayIcon::OnShowHide(void* userdata, SDL_TrayEntry*) {
    static_cast<TrayIcon*>(userdata)->m_request = static_cast<int>(Request::ShowHide);
}

void TrayIcon::SetServers(bool oscRunning, bool webSocketRunning) {
    // Compare with the menu: a click flips the mark before the server reacts.
    if (m_osc && SDL_GetTrayEntryChecked(m_osc) != oscRunning) SDL_SetTrayEntryChecked(m_osc, oscRunning);
    if (m_webSocket && SDL_GetTrayEntryChecked(m_webSocket) != webSocketRunning)
        SDL_SetTrayEntryChecked(m_webSocket, webSocketRunning);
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
