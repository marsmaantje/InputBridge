// Putting the window back after it was hidden to the tray (policy only; the SDL
// calls are in Application::ShowFromTray).

#include "App/WindowRestore.h"

#include <gtest/gtest.h>

using namespace WindowRestore;

namespace {
Snapshot Normal(int x = 100, int y = 80, int w = 1280, int h = 720) {
    return Capture(false, false, false, x, y, w, h);
}
Snapshot Maximized() { return Capture(true, false, false, -8, -8, 1936, 1056); }
Snapshot Minimized() { return Capture(false, true, false, -32000, -32000, 160, 28); }
Snapshot Fullscreen() { return Capture(false, false, true, 0, 0, 1920, 1080); }
} // namespace

TEST(WindowRestore, OnlyANormalWindowKeepsItsRectangle) {
    EXPECT_TRUE(Normal().hasRect);
    EXPECT_FALSE(Maximized().hasRect);
    EXPECT_FALSE(Minimized().hasRect); // Windows reports -32000,-32000
    EXPECT_FALSE(Fullscreen().hasRect);
    EXPECT_FALSE(Capture(false, false, false, 0, 0, 0, 0).hasRect); // nothing to keep
}

TEST(WindowRestore, MaximizedWindowIsNeverRestored) {
    // This was the bug: SDL_RestoreWindow on a maximized window un-maximizes it.
    EXPECT_FALSE(NeedsRestore(Maximized()));
    EXPECT_FALSE(NeedsRestore(Normal()));
    EXPECT_FALSE(NeedsRestore(Fullscreen()));
}

TEST(WindowRestore, MinimizedWindowIsBroughtUp) {
    EXPECT_TRUE(NeedsRestore(Minimized()));
}

TEST(WindowRestore, MaximizedStaysMaximizedWhenThePlatformKeptIt) {
    const Fixes f = Reapply(Maximized(), Maximized());
    EXPECT_FALSE(f.maximize);
    EXPECT_FALSE(f.moveResize);
    EXPECT_FALSE(f.fullscreen);
}

TEST(WindowRestore, MaximizedIsMaximizedAgainWhenThePlatformLostIt) {
    const Fixes f = Reapply(Maximized(), Normal());
    EXPECT_TRUE(f.maximize);
    EXPECT_FALSE(f.moveResize); // the rectangle is the system's business once maximized
}

TEST(WindowRestore, NormalWindowKeepsItsSizeAndPlace) {
    EXPECT_FALSE(Reapply(Normal(), Normal()).moveResize);
    EXPECT_TRUE(Reapply(Normal(), Normal(0, 0, 1280, 720)).moveResize);  // moved
    EXPECT_TRUE(Reapply(Normal(), Normal(100, 80, 800, 600)).moveResize); // resized
}

TEST(WindowRestore, NormalWindowIsNotMovedWhileMaximized) {
    // A rectangle can only be set on a window in its normal state.
    EXPECT_FALSE(Reapply(Normal(), Maximized()).moveResize);
}

TEST(WindowRestore, FullscreenComesBack) {
    EXPECT_FALSE(Reapply(Fullscreen(), Fullscreen()).fullscreen);
    EXPECT_TRUE(Reapply(Fullscreen(), Normal()).fullscreen);
}

TEST(WindowRestore, HiddenWhileMinimizedForcesNothing) {
    const Fixes f = Reapply(Minimized(), Maximized());
    EXPECT_FALSE(f.maximize);
    EXPECT_FALSE(f.moveResize);
    EXPECT_FALSE(f.fullscreen);
}

TEST(WindowRestore, NoSavedStateChangesNothing) {
    // Started minimized to the tray: nothing was captured before the first show.
    const Fixes f = Reapply(Snapshot{}, Normal());
    EXPECT_FALSE(f.maximize);
    EXPECT_FALSE(f.moveResize);
    EXPECT_FALSE(f.fullscreen);
}
