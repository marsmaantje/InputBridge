#pragma once

#include <string>

/// A desktop notification (a toast or balloon). SDL's tray has none, so this is
/// its own small layer, one backend per platform.
///
/// Linux: the freedesktop Notifications service, reached through `gdbus` (from
/// glib, on practically every desktop and in the Flatpak runtime) with
/// `notify-send` as the fallback. Both are started as a child process with an
/// argument list, never through a shell. No library is linked for it.
/// Windows and macOS: not written yet, Send() returns false there.
class DesktopNotifier {
  public:
    /// Returns at once. False when this platform has no backend; true means the
    /// request was handed to the backend, not that the desktop showed it.
    static bool Send(const std::string& title, const std::string& body);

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
