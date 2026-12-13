#include "Network/NetworkMessageStore.h"

#include <algorithm>

namespace NetDebug {

Store& Store::Instance() {
    static Store s;
    return s;
}

std::string Store::MakeKey(const Record& r) {
    std::string k;
    k.reserve(r.peer.size() + r.path.size() + 6);
    k += (r.transport == Transport::Osc) ? 'O' : 'W';
    k += (r.direction == Direction::In)  ? 'i' : 'o';
    k += '\x1f';
    k += r.peer;
    k += '\x1f';
    k += r.path;
    return k;
}

static std::string Cut(const std::string& s, std::size_t n) {
    if (s.size() <= n) return s;
    return s.substr(0, n) + "...";
}

void Store::EvictOldestLocked() {
    auto oldest = m_slots.end();
    for (auto it = m_slots.begin(); it != m_slots.end(); ++it)
        if (oldest == m_slots.end() || it->second.e.lastSeenMs < oldest->second.e.lastSeenMs)
            oldest = it;
    if (oldest == m_slots.end()) return;
    const std::string peerKey = std::string(oldest->second.e.transport == Transport::Osc ? "O" : "W") +
                                (oldest->second.e.direction == Direction::In ? "i" : "o") + oldest->second.e.peer;
    auto pit = m_peerEntries.find(peerKey);
    if (pit != m_peerEntries.end() && --pit->second == 0) m_peerEntries.erase(pit);
    m_slots.erase(oldest);
    m_dropped.fetch_add(1, std::memory_order_relaxed);
}

void Store::Push(const Record& r, uint64_t nowMs) {
    if (!m_enabled.load(std::memory_order_relaxed) || m_paused.load(std::memory_order_relaxed)) return;

    std::lock_guard<std::mutex> lock(m_mutex);

    const std::string key = MakeKey(r);
    const std::string peerKey = std::string(r.transport == Transport::Osc ? "O" : "W") +
                                (r.direction == Direction::In ? "i" : "o") + r.peer;

    auto it = m_slots.find(key);
    if (it == m_slots.end()) {
        // A new peer beyond the limit is refused (a port scan must not evict real senders).
        if (m_peerEntries.find(peerKey) == m_peerEntries.end() && m_peerEntries.size() >= m_limits.maxPeers) {
            m_dropped.fetch_add(1, std::memory_order_relaxed);
            return;
        }
        while (m_slots.size() >= m_limits.maxEntries) EvictOldestLocked();

        Slot s;
        s.e.transport = r.transport;
        s.e.direction = r.direction;
        s.e.peer = r.peer;
        s.e.path = r.path;
        s.e.firstSeenMs = nowMs;
        s.e.lastChangeMs = nowMs;
        s.windowStartMs = nowMs;
        it = m_slots.emplace(key, std::move(s)).first;
        ++m_peerEntries[peerKey];
        // First message always counts as a change so the row flashes once.
        it->second.e.changeCount = 0;
    }

    Slot& s = it->second;
    Entry& e = s.e;

    std::vector<std::string> args;
    const std::size_t n = std::min(r.args.size(), m_limits.maxArgs);
    args.reserve(n);
    for (std::size_t i = 0; i < n; ++i) args.push_back(Cut(r.args[i], m_limits.maxArgChars));

    const bool first = (e.messageCount == 0);
    const bool changed = first || e.types != r.types || e.args != args;

    ++e.messageCount;
    e.lastSeenMs = nowMs;
    if (changed) {
        ++e.changeCount;
        e.lastChangeMs = nowMs;
        e.types = r.types;
        e.args = std::move(args);
        e.hasFirstInt = r.hasFirstInt;
        e.firstInt = r.firstInt;
        if (r.hasNumber) {
            e.history.push_back(r.number);
            if (e.history.size() > m_limits.maxHistory)
                e.history.erase(e.history.begin(), e.history.end() - static_cast<std::ptrdiff_t>(m_limits.maxHistory));
        }
    }

    // Rate: messages per second over the last completed window of >= 1 s.
    ++s.windowCount;
    const uint64_t span = nowMs - s.windowStartMs;
    if (span >= 1000) {
        e.ratePerSec = static_cast<float>(s.windowCount) * 1000.f / static_cast<float>(span);
        s.windowStartMs = nowMs;
        s.windowCount = 0;
    }
}

std::vector<Entry> Store::Snapshot() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    std::vector<Entry> out;
    out.reserve(m_slots.size());
    for (const auto& [k, s] : m_slots) out.push_back(s.e);
    return out;
}

void Store::Clear() {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_slots.clear();
    m_peerEntries.clear();
    m_dropped.store(0, std::memory_order_relaxed);
}

std::size_t Store::EntryCount() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_slots.size();
}

std::size_t Store::PeerCount() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_peerEntries.size();
}

void Store::SetLimits(const Limits& l) {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_limits = l;
    while (m_slots.size() > m_limits.maxEntries) EvictOldestLocked();
}

Limits Store::GetLimits() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_limits;
}

std::string PeerGroupLabel(const Entry& e) {
    std::string s = (e.transport == Transport::Osc) ? "OSC " : "WebSocket ";
    s += (e.direction == Direction::In) ? "in " : "out ";
    s += e.peer;
    return s;
}

std::string DataTypeLabel(const Entry& e) {
    if (e.transport != Transport::Osc) return e.types;
    std::string s;
    for (const char tag : e.types) {
        if (!s.empty()) s += ", ";
        switch (tag) {
        case 'i': s += "int"; break;
        case 'h': s += "int64"; break;
        case 'f': s += "float"; break;
        case 'd': s += "double"; break;
        case 's': s += "string"; break;
        case 'S': s += "symbol"; break;
        case 'c': s += "char"; break;
        case 'b': s += "blob"; break;
        case 'm': s += "midi"; break;
        case 't': s += "timetag"; break;
        case 'T': case 'F': s += "bool"; break;
        case 'N': s += "nil"; break;
        case 'I': s += "infinitum"; break;
        default:  s += tag; break;
        }
    }
    return s;
}

} // namespace NetDebug
