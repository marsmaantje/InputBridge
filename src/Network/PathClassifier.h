#pragma once

#include "Network/NetworkMessageStore.h"

#include <optional>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

/**
 * @file PathClassifier.h
 *
 * Decides, for a RECEIVED message, whether the app handles its path or key:
 *   Active        handled right now (green)
 *   InactiveKnown known but not in use (orange)
 *   Unknown       no match anywhere (red)
 * Engine-free: the index is plain data, filled by NetworkDebugIndex.cpp from the
 * haptic table and the protocol definitions, or by a test.
 */
namespace NetDebug {

enum class MatchState : uint8_t { Active, InactiveKnown, Unknown };

struct Classification {
    MatchState  state = MatchState::Unknown;
    std::string reason;
};

struct IndexedPath {
    bool        active = false;
    bool        haptic = false;   ///< first argument is a virtual device id
    std::string reason;           ///< shown in the tooltip
};

class PathIndex {
public:
    /// Adds a path (OSC) or key (WebSocket). When the same path is added twice,
    /// an active entry wins over an inactive one.
    void Add(Transport t, const std::string& path, IndexedPath info);

    /// Virtual ids of the configured haptic targets.
    void SetHapticTargets(std::set<int> ids) { m_targets = std::move(ids); }
    const std::set<int>& HapticTargets() const { return m_targets; }

    const IndexedPath* Find(Transport t, const std::string& path) const;
    std::size_t Size() const { return m_osc.size() + m_ws.size(); }

private:
    std::unordered_map<std::string, IndexedPath> m_osc;
    std::unordered_map<std::string, IndexedPath> m_ws;
    std::set<int> m_targets;
};

/// firstInt is the first argument when it is an int (the haptic device id).
/// OSC subchannel paths /haptic/<effect>/<slot> are recognised here.
Classification ClassifyReceived(const PathIndex& index, Transport t, const std::string& path,
                                std::optional<int> firstInt);

const char* StateBadge(MatchState s); ///< "active", "inactive", "unknown"

} // namespace NetDebug
