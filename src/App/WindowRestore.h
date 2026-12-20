#pragma once

// -----------------------------------------------------------------------------
// Putting the window back the way it was after it was hidden to the tray.
// Engine-free.
//
// The old code called SDL_RestoreWindow on every show. For a window that is
// maximized (not minimized) that un-maximizes it, so a maximized window came
// back at its normal size. Now the state is taken when the window is hidden and
// only the steps that are needed are done when it is shown again.
// -----------------------------------------------------------------------------

namespace WindowRestore {

struct Snapshot {
    bool maximized  = false;
    bool minimized  = false;
    bool fullscreen = false;
    // Position and size, only meaningful when the window was in its normal
    // state (not maximized, minimized or fullscreen): a minimized window has
    // no usable rectangle (Windows reports -32000,-32000).
    int  x = 0, y = 0, w = 0, h = 0;
    bool hasRect = false;

    bool IsNormal() const { return !maximized && !minimized && !fullscreen; }
};

// A snapshot of a window in the given state. `x y w h` are only stored when the
// window is in its normal state.
inline Snapshot Capture(bool maximized, bool minimized, bool fullscreen, int x, int y, int w, int h) {
    Snapshot s;
    s.maximized  = maximized;
    s.minimized  = minimized;
    s.fullscreen = fullscreen;
    if (s.IsNormal() && w > 0 && h > 0) {
        s.x = x; s.y = y; s.w = w; s.h = h;
        s.hasRect = true;
    }
    return s;
}

// Step 1, right after showing: a window that is minimized now has to be brought
// up. A window that is maximized or normal must NOT be restored.
inline bool NeedsRestore(const Snapshot& now) { return now.minimized; }

struct Fixes {
    bool fullscreen = false; // go fullscreen again
    bool maximize   = false; // maximize again
    bool moveResize = false; // set the saved position and size again
};

// Step 2, once the window is up (and after a restore from minimized, with a
// fresh `now`): what is still different from `saved`.
//
// A window that was hidden while minimized has no earlier state to return to
// here; the system restores whatever it was before it was minimized, so
// nothing is forced.
inline Fixes Reapply(const Snapshot& saved, const Snapshot& now) {
    Fixes fixes;
    if (saved.minimized) return fixes;
    if (saved.fullscreen) {
        fixes.fullscreen = !now.fullscreen;
        return fixes;
    }
    if (saved.maximized) {
        fixes.maximize = !now.maximized;
        return fixes;
    }
    // Normal window: only a window that is also normal now can be moved or resized.
    if (saved.hasRect && now.IsNormal() &&
        (now.x != saved.x || now.y != saved.y || now.w != saved.w || now.h != saved.h))
        fixes.moveResize = true;
    return fixes;
}

} // namespace WindowRestore
