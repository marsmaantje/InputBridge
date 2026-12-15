#pragma once

// -----------------------------------------------------------------------------
// Undo/redo by snapshots of one document (stage 7a). Engine-free.
//
// Call Observe() every frame with the document's current state. A change is
// recorded once no widget is being held, so a whole drag or text edit becomes
// one entry. A different document id clears the history, so undo can never
// touch another document.
// -----------------------------------------------------------------------------

#include <deque>
#include <optional>
#include <string>
#include <utility>

template <class State = std::string> class BasicSnapshotHistory {
  public:
    explicit BasicSnapshotHistory(size_t limit = 50) : m_limit(limit) {}

    // `describe(before, after)` names the change for the button tooltip.
    template <typename Describe>
    void Observe(const std::string& document, const State& state, bool busy, Describe&& describe) {
        if (!m_started || document != m_document) {
            m_started = true;
            m_document = document;
            m_current = state;
            m_undo.clear();
            m_redo.clear();
            return;
        }
        if (busy || state == m_current) return;
        m_undo.push_back({m_current, describe(m_current, state)});
        if (m_undo.size() > m_limit) m_undo.pop_front();
        m_redo.clear();
        m_current = state;
    }

    // The state to apply, or nothing.
    std::optional<State> Undo() { return Step(m_undo, m_redo); }
    std::optional<State> Redo() { return Step(m_redo, m_undo); }

    bool CanUndo() const { return !m_undo.empty(); }
    bool CanRedo() const { return !m_redo.empty(); }
    std::string UndoLabel() const { return m_undo.empty() ? "" : m_undo.back().label; }
    std::string RedoLabel() const { return m_redo.empty() ? "" : m_redo.back().label; }

  private:
    struct Entry {
        State state;
        std::string label;
    };

    std::optional<State> Step(std::deque<Entry>& from, std::deque<Entry>& to) {
        if (from.empty()) return std::nullopt;
        Entry entry = std::move(from.back());
        from.pop_back();
        to.push_back({m_current, entry.label});
        m_current = std::move(entry.state);
        return m_current;
    }

    size_t m_limit;
    bool m_started = false;
    std::string m_document;
    State m_current{};
    std::deque<Entry> m_undo;
    std::deque<Entry> m_redo;
};

using SnapshotHistory = BasicSnapshotHistory<>;
