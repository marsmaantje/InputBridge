#pragma once

// -----------------------------------------------------------------------------
// The tray notification for a newly connected device. Engine-free.
//
// DeviceManager reports a connection, Application asks ShouldNotify() and then
// sends Describe() through DesktopNotifier.
// -----------------------------------------------------------------------------

#include <cstdint>
#include <string>

namespace DeviceNotification {

// Devices that are already plugged in when the program starts are reported as
// connections too (the initial scan, a Wii Remote found by the first Bluetooth
// scan). They are not news, so nothing is shown during the first seconds.
inline constexpr std::uint64_t kStartupGraceMs = 5000;

inline constexpr std::size_t kMaxNameBytes = 80;

struct Message {
    std::string title;
    std::string body;
};

// Only with a tray icon (the notification belongs to it), and not at startup.
inline bool ShouldNotify(bool trayExists, std::uint64_t msSinceStart) {
    return trayExists && msSinceStart >= kStartupGraceMs;
}

// Device names come from the hardware: drop control characters, trim, cut a long
// name without splitting a UTF-8 character, and never show an empty one.
inline std::string CleanName(const std::string& raw) {
    std::string name;
    for (unsigned char c : raw) name += (c < 0x20 || c == 0x7F) ? ' ' : static_cast<char>(c);
    const auto first = name.find_first_not_of(' ');
    if (first == std::string::npos) return "Controller";
    name = name.substr(first, name.find_last_not_of(' ') - first + 1);
    if (name.size() > kMaxNameBytes) {
        std::size_t cut = kMaxNameBytes;
        while (cut > 0 && (static_cast<unsigned char>(name[cut]) & 0xC0) == 0x80) --cut; // continuation byte
        name = name.substr(0, cut);
        const auto last = name.find_last_not_of(' ');
        name = (last == std::string::npos ? std::string() : name.substr(0, last + 1)) + "...";
    }
    return name;
}

inline Message Describe(const std::string& deviceName) {
    return {"InputBridge", CleanName(deviceName) + " connected"};
}

} // namespace DeviceNotification
