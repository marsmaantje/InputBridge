// The tray notification for a connected device (policy and text only).
// DesktopNotifier::Send starts a helper program and is not tested here, its
// argument quoting is.

#include "App/DesktopNotifier.h"
#include "App/DeviceNotification.h"

#include <gtest/gtest.h>

using namespace DeviceNotification;

TEST(DeviceNotification, NeedsATrayIcon) {
    EXPECT_FALSE(ShouldNotify(true, false, 60000));
    EXPECT_TRUE(ShouldNotify(true, true, 60000));
}

TEST(DeviceNotification, SettingTurnsItOff) {
    EXPECT_FALSE(ShouldNotify(false, true, 60000));
}

TEST(DeviceNotification, NothingDuringTheStartupGrace) {
    EXPECT_FALSE(ShouldNotify(true, true, 0));
    EXPECT_FALSE(ShouldNotify(true, true, kStartupGraceMs - 1));
    EXPECT_TRUE(ShouldNotify(true, true, kStartupGraceMs));
}

TEST(DeviceNotification, MessageNamesTheDevice) {
    const Message m = Describe("Xbox 360 Controller", Kind::Gamepad, true);
    EXPECT_EQ(m.title, "InputBridge");
    EXPECT_EQ(m.body, "Xbox 360 Controller connected");
}

TEST(DeviceNotification, DisconnectSaysDisconnected) {
    EXPECT_EQ(Describe("Wii Remote", Kind::Wiimote, false).body, "Wii Remote disconnected");
}

TEST(DeviceNotification, IconFitsTheDeviceKind) {
    EXPECT_STREQ(IconName(Kind::Gamepad), "input-gaming");
    EXPECT_STREQ(IconName(Kind::Wiimote), "input-gaming");
    EXPECT_STREQ(IconName(Kind::SpaceMouse), "input-mouse");
    EXPECT_EQ(Describe("SpaceNavigator", Kind::SpaceMouse, true).icon, "input-mouse");
    // The same icon for connect and disconnect, the text tells them apart.
    EXPECT_EQ(Describe("Pad", Kind::Gamepad, false).icon, Describe("Pad", Kind::Gamepad, true).icon);
}

TEST(DeviceNotification, NameIsCleaned) {
    EXPECT_EQ(CleanName("  PS5\tController\n "), "PS5 Controller");
    EXPECT_EQ(CleanName(""), "Controller");
    EXPECT_EQ(CleanName(" \t\n"), "Controller");
}

TEST(DeviceNotification, LongNameIsCutWithoutSplittingACharacter) {
    EXPECT_EQ(CleanName(std::string(kMaxNameBytes, 'a')).size(), kMaxNameBytes);

    const std::string cut = CleanName(std::string(200, 'a'));
    EXPECT_EQ(cut, std::string(kMaxNameBytes, 'a') + "...");

    // "é" is two bytes; the limit falls in the middle of one.
    std::string accented(kMaxNameBytes - 1, 'a');
    accented += "\xC3\xA9\xC3\xA9";
    const std::string result = CleanName(accented);
    EXPECT_EQ(result, std::string(kMaxNameBytes - 1, 'a') + "...");
}

TEST(DesktopNotifier, QuotesAGVariantString) {
    EXPECT_EQ(DesktopNotifier::QuoteGVariantString("Pad"), "'Pad'");
    EXPECT_EQ(DesktopNotifier::QuoteGVariantString("Bob's pad"), "'Bob\\'s pad'");
    EXPECT_EQ(DesktopNotifier::QuoteGVariantString("a\\b"), "'a\\\\b'");
    EXPECT_EQ(DesktopNotifier::QuoteGVariantString(""), "''");
}
