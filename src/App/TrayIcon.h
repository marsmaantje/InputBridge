#pragma once

#include <SDL3/SDL.h>

#include <atomic>
#include <string>

/// The system tray icon and its menu (Show/Hide, a status line, Quit).
/// Menu clicks only record a request; Application reads it once per frame.
class TrayIcon {
  public:
    enum class Request { None, ShowHide, Quit };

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

  private:
    static void SDLCALL OnShowHide(void* userdata, SDL_TrayEntry*);
    static void SDLCALL OnQuit(void* userdata, SDL_TrayEntry*);

    SDL_Tray*      m_tray = nullptr;
    SDL_Surface*   m_icon = nullptr; // kept alive as long as the tray
    SDL_TrayEntry* m_showHide = nullptr;
    SDL_TrayEntry* m_status = nullptr;
    std::string    m_statusText;
    std::string    m_error;
    bool           m_hidden = false;
    std::atomic<int> m_request{static_cast<int>(Request::None)};
};
