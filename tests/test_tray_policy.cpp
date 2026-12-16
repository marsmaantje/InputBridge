#include "App/TrayPolicy.h"

#include <gtest/gtest.h>

using namespace TrayPolicy;

namespace {
Options Make(bool close, bool start, bool tray) { return {close, start, tray}; }
}

TEST(TrayPolicy, CloseButtonHidesOnlyWithTheOptionAndATray) {
    EXPECT_EQ(Decide(Make(true, false, true), Event::CloseButton), Action::HideWindow);
    EXPECT_EQ(Decide(Make(false, false, true), Event::CloseButton), Action::Quit);
    EXPECT_EQ(Decide(Make(true, false, false), Event::CloseButton), Action::Quit); // no tray: quit as before
}

TEST(TrayPolicy, StartMinimizedNeedsATray) {
    EXPECT_EQ(Decide(Make(false, true, true), Event::Start), Action::HideWindow);
    EXPECT_EQ(Decide(Make(false, true, false), Event::Start), Action::ShowWindow);
    EXPECT_EQ(Decide(Make(false, false, true), Event::Start), Action::ShowWindow);
    // Close to tray alone does not hide at start.
    EXPECT_EQ(Decide(Make(true, false, true), Event::Start), Action::ShowWindow);
}

TEST(TrayPolicy, TheTwoOptionsAreIndependent) {
    // Started hidden, close to tray off: once shown, the close button quits.
    EXPECT_EQ(Decide(Make(false, true, true), Event::CloseButton), Action::Quit);
}

TEST(TrayPolicy, TrayMenuTogglesAndQuits) {
    EXPECT_EQ(Decide(Make(true, false, true), Event::TrayShowHide, /*windowHidden=*/true), Action::ShowWindow);
    EXPECT_EQ(Decide(Make(true, false, true), Event::TrayShowHide, /*windowHidden=*/false), Action::HideWindow);
    EXPECT_EQ(Decide(Make(true, true, true), Event::TrayQuit), Action::Quit);
}

TEST(TrayPolicy, SystemQuitIsNeverHidden) {
    for (bool close : {false, true})
        for (bool tray : {false, true})
            EXPECT_EQ(Decide(Make(close, close, tray), Event::SystemQuit), Action::Quit);
}

TEST(TrayPolicy, NoTrayNeverHides) {
    for (bool close : {false, true})
        for (bool start : {false, true})
            for (Event e : {Event::Start, Event::CloseButton, Event::SystemQuit, Event::TrayQuit})
                EXPECT_NE(Decide(Make(close, start, false), e), Action::HideWindow);
}

TEST(TrayPolicy, StatusText) {
    EXPECT_EQ(StatusText(false, false, false), "OSC off, WebSocket off");
    EXPECT_EQ(StatusText(true, false, false), "OSC on, WebSocket off, no client");
    EXPECT_EQ(StatusText(true, true, true), "OSC on, WebSocket on, client connected");
}
