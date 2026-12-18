#pragma once

#include <string>

/// A desktop notification (a toast or balloon). SDL's tray has none, so this is
/// its own small layer, one backend per platform.
///
/// Linux: the freedesktop Notifications service, reached through `gdbus` (from
/// glib, on practically every desktop and in the Flatpak runtime) with
/// `notify-send` as the fallback. Both are started as a child process with an
/// argument list, never through a shell. No library is linked for it.
/// Windows: a balloon on a notification-area icon of its own (Shell_NotifyIcon,
/// which Windows 10 and 11 show as a toast). SDL's tray icon cannot carry it, its
/// window and id are private. One worker thread owns a hidden message window and
/// the icon; the icon is added when a notification is sent and removed again
/// after a few idle seconds, so it does not sit next to the tray icon.
/// macOS: not written yet, Send() returns false there.
class DesktopNotifier {
  public:
    /// The icon shown with a notification on Windows (`rgba` is size*size pixels, copied).
    /// Call it once at startup. Linux uses icon theme names and ignores it.
    static void SetAppIcon(const unsigned char* rgba, int size);

    /// Stops the worker and removes its icon. Call it before SDL_Quit; safe to call twice.
    static void Shutdown();

    /// `icon` is an icon theme name (Linux only, Windows shows the app icon). Returns at once. False when this platform has no backend; true means the
    /// request was handed to the backend, not that the desktop showed it.
    static bool Send(const std::string& title, const std::string& body, const std::string& icon);

    /// `text` as a GVariant string literal ('...' with \ and ' escaped), for gdbus.
    static std::string QuoteGVariantString(const std::string& text) {
        std::string quoted = "'";
        for (char c : text) {
            if (c == '\\' || c == '\'') quoted += '\\';
            quoted += c;
        }
        return quoted + "'";
    }
};
