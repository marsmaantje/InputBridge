#pragma once

#include <SDL3/SDL.h>

#include <atomic>
#include <string>

/// The system tray icon and its menu (Show/Hide, OSC and WebSocket switches, a status line, Quit).
/// Menu clicks only record a request; Application reads it once per frame.
class TrayIcon {
  public:
    enum class Request { None, ShowHide, ToggleOsc, ToggleWebSocket, Quit };

    TrayIcon() = default;
    ~TrayIcon() { Destroy(); }
    TrayIcon(const TrayIcon&) = delete;
    TrayIcon& operator=(const TrayIcon&) = delete;

    /// `rgba` holds size*size pixels. Returns false when the desktop has no
    /// tray or SDL cannot create one (the reason is in `Error()`).
    bool Create(const unsigned char* rgba, int size, const char* tooltip);
    void Destroy();
    bool Exists() const { return m_tray != nullptr; }
    const std::string& Error() const { return m_error; }

    Request TakeRequest() { return static_cast<Request>(m_request.exchange(static_cast<int>(Request::None))); }
    void SetWindowHidden(bool hidden); // Show or Hide in the first entry
    void SetStatus(const std::string& text);
    void SetServers(bool oscRunning, bool webSocketRunning); // the two check boxes

  private:
    static void SDLCALL OnShowHide(void* userdata, SDL_TrayEntry*);
    static void SDLCALL OnToggleOsc(void* userdata, SDL_TrayEntry*);
    static void SDLCALL OnToggleWebSocket(void* userdata, SDL_TrayEntry*);
    static void SDLCALL OnQuit(void* userdata, SDL_TrayEntry*);

    SDL_Tray*      m_tray = nullptr;
    SDL_Surface*   m_icon = nullptr; // kept alive as long as the tray
    SDL_TrayEntry* m_showHide = nullptr;
    SDL_TrayEntry* m_status = nullptr;
    SDL_TrayEntry* m_osc = nullptr;
    SDL_TrayEntry* m_webSocket = nullptr;
    std::string    m_statusText;
    // SDL may keep the label pointer instead of copying it, so a label must stay
    // valid until the next one replaces it: two buffers, written alternately.
    std::string    m_labelBuffer[2];
    int            m_labelIndex = 0;
    // The server entries are buttons whose label starts with a box glyph: a native
    // checkbox entry makes the desktop reserve a gutter at the left of every
    // entry, and the other entries would not line up with it.
    struct ToggleLabel {
        std::string buffer[2];
        int         index = 0;
        int         shown = -1; // -1 nothing yet, else 0 or 1
    };
    void SetToggle(SDL_TrayEntry* entry, ToggleLabel& label, const char* text, bool on);
    ToggleLabel    m_oscLabel, m_webSocketLabel;
    std::string    m_error;
    bool           m_hidden = false;
    std::atomic<int> m_request{static_cast<int>(Request::None)};
};
