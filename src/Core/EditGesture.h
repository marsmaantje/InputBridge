#pragma once

// -----------------------------------------------------------------------------
// One undo entry for one gesture (a slider drag, a text edit).
//
// A widget that edits a value many times per second must not push a command
// per frame. The pattern for an ImGui widget:
//
//     if (ImGui::IsItemActivated())            gesture.Begin(value);
//     ... widget writes `value` live, nothing is pushed ...
//     if (ImGui::IsItemDeactivatedAfterEdit()) gesture.End(value, undo,
//                                                  "Channel mix weight", "Throttle",
//                                                  [&](const float& v) { target = v; });
//
// End pushes exactly one command (before -> after), or nothing when the value
// ended where it began. Engine-free so the rule can be tested without ImGui.
// -----------------------------------------------------------------------------

#include "UndoRedo.h"

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>

// "Channel mix weight, Throttle": what changed, then which item. The target is
// left out when empty. This text is what the Undo/Redo tooltip shows.
inline std::string DescribeEdit(const std::string& what, const std::string& target) {
    return target.empty() ? what : what + ", " + target;
}

template <typename T>
class EditGesture {
public:
    // True between Begin and End/Cancel.
    bool Active() const { return m_before.has_value(); }

    // Remember the value at the start of the gesture. A second call while a
    // gesture is active is ignored, so the first value is the one undone to.
    void Begin(const T& before) {
        if (!m_before) m_before = before;
    }

    // Abandon the gesture without a history entry.
    void Cancel() { m_before.reset(); }

    // Finish the gesture. `apply` writes a value into the document being
    // edited (it must be safe to call with the value already in place).
    // Returns true when a command was pushed.
    bool End(const T& after, UndoRedoManager& history, const std::string& what,
             const std::string& target, std::function<void(const T&)> apply) {
        if (!m_before) return false;
        T before = std::move(*m_before);
        m_before.reset();
        if (before == after) return false;
        history.ExecuteCommand(std::make_unique<LambdaCommand>(
            DescribeEdit(what, target),
            [apply, after]() { if (apply) apply(after); },
            [apply, before]() { if (apply) apply(before); }));
        return true;
    }

private:
    std::optional<T> m_before;
};
