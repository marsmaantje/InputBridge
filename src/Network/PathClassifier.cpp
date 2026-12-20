#include "Network/PathClassifier.h"
#include "Network/OSCSubchannel.h"

namespace NetDebug {

void PathIndex::Add(Transport t, const std::string& path, IndexedPath info) {
    auto& m = (t == Transport::Osc) ? m_osc : m_ws;
    auto it = m.find(path);
    if (it == m.end()) { m.emplace(path, std::move(info)); return; }
    if (!it->second.active && info.active) it->second = std::move(info);
}

const IndexedPath* PathIndex::Find(Transport t, const std::string& path) const {
    const auto& m = (t == Transport::Osc) ? m_osc : m_ws;
    auto it = m.find(path);
    return it == m.end() ? nullptr : &it->second;
}

static Classification ApplyTarget(const PathIndex& index, const IndexedPath& p, std::optional<int> firstInt) {
    Classification c;
    c.reason = p.reason;
    c.state = p.active ? MatchState::Active : MatchState::InactiveKnown;
    if (p.active && p.haptic) {
        if (index.HapticTargets().empty()) {
            c.state = MatchState::InactiveKnown;
            c.reason += "; no haptic target is set up in the Output pane";
        } else if (firstInt && !index.HapticTargets().count(*firstInt)) {
            c.state = MatchState::InactiveKnown;
            c.reason += "; no haptic target with virtual id " + std::to_string(*firstInt);
        } else if (firstInt) {
            c.reason += ", target " + std::to_string(*firstInt);
        }
    }
    return c;
}

Classification ClassifyReceived(const PathIndex& index, Transport t, const std::string& path,
                                std::optional<int> firstInt) {
    if (const IndexedPath* p = index.Find(t, path))
        return ApplyTarget(index, *p, firstInt);

    if (t == Transport::Osc) {
        const SubchannelPath sub = ParseSubchannelPath(path);
        if (sub.valid) {
            // The subchannel form shares the arguments, and the enabled state, of the fixed path.
            const char* base = nullptr;
            switch (sub.effect) {
            case SubchannelPath::Effect::Rumble:    base = "/haptic/rumble"; break;
            case SubchannelPath::Effect::Constant:  base = "/haptic/constant"; break;
            case SubchannelPath::Effect::Periodic:  base = "/haptic/periodic"; break;
            case SubchannelPath::Effect::Condition: base = "/haptic/condition"; break;
            default: break;
            }
            if (base) {
                IndexedPath p;
                p.active = true;
                p.haptic = true;
                p.reason = std::string("haptic subchannel ") + base + "/" + std::to_string(sub.slot);
                // A disabled or renamed fixed path does not disable the subchannel handler,
                // which is registered by its own wildcard, so it stays active.
                return ApplyTarget(index, p, firstInt);
            }
        }
    }

    Classification c;
    c.state = MatchState::Unknown;
    c.reason = "no field, haptic command or WebSocket key with this name";
    return c;
}

const char* StateBadge(MatchState s) {
    switch (s) {
    case MatchState::Active:        return "active";
    case MatchState::InactiveKnown: return "inactive";
    default:                        return "unknown";
    }
}

} // namespace NetDebug
