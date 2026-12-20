#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

/**
 * @file NetworkMessageStore.h
 *
 * Latest-value store behind the "Diagnostics" page. The network threads push
 * one Record per sent or received OSC / WebSocket message; the store keeps ONE
 * entry per (transport, direction, peer, path), updated in place, so the page
 * shows a row whose values change instead of a scrolling list.
 *
 * Engine-free (std only) so it can be unit tested; the servers and the UI
 * both talk to the singleton below. Capture is OFF by default and Push() is a
 * single atomic load while it is off, so the send loop pays nothing.
 */
namespace NetDebug {

enum class Transport : uint8_t { Osc, WebSocket };
enum class Direction : uint8_t { In, Out };

/// One message as seen by a capture point. Arguments are already formatted.
struct Record {
    Transport   transport = Transport::Osc;
    Direction   direction = Direction::In;
    std::string peer;      ///< "host:port" (OSC), client address (WebSocket in), "all clients" (WebSocket out)
    std::string path;      ///< OSC path, or WebSocket key / effect name
    std::string types;     ///< OSC type string; "json" / "text" / "binary" for WebSocket
    std::vector<std::string> args;
    bool        hasFirstInt = false; ///< first argument is an int (the haptic device id)
    int         firstInt    = 0;
    bool        hasNumber   = false; ///< numeric value for the sparkline
    float       number      = 0.f;
};

struct Entry {
    Transport   transport = Transport::Osc;
    Direction   direction = Direction::In;
    std::string peer;
    std::string path;
    std::string types;
    std::vector<std::string> args;
    bool        hasFirstInt = false;
    int         firstInt    = 0;

    uint64_t messageCount = 0;   ///< all messages for this key
    uint64_t changeCount  = 0;   ///< messages whose values differed from the previous one
    uint64_t firstSeenMs  = 0;
    uint64_t lastSeenMs   = 0;
    uint64_t lastChangeMs = 0;
    float    ratePerSec   = 0.f; ///< messages per second over the last full window
    std::vector<float> history;  ///< recent numeric values (oldest first), bounded
};

struct Limits {
    std::size_t maxEntries = 2000;
    std::size_t maxPeers   = 64;
    std::size_t maxHistory = 48;
    std::size_t maxArgs    = 32;   ///< arguments beyond this are cut
    std::size_t maxArgChars = 200; ///< one formatted argument longer than this is cut
};

class Store {
public:
    static Store& Instance();

    Store() = default;
    explicit Store(const Limits& l) : m_limits(l) {}

    /// Capture switch. Off by default; Push() returns immediately while off.
    void SetEnabled(bool on) { m_enabled.store(on, std::memory_order_relaxed); }
    bool IsEnabled() const   { return m_enabled.load(std::memory_order_relaxed); }

    /// Pause keeps the entries on screen but ignores new messages.
    void SetPaused(bool p) { m_paused.store(p, std::memory_order_relaxed); }
    bool IsPaused() const  { return m_paused.load(std::memory_order_relaxed); }

    /// Records one message. Thread safe. nowMs is a monotonic millisecond clock.
    void Push(const Record& r, uint64_t nowMs);

    /// Copy of all entries (most recently changed first when sortByChange).
    std::vector<Entry> Snapshot() const;

    void Clear();

    std::size_t EntryCount() const;
    std::size_t PeerCount() const;
    /// Entries or messages thrown away because a limit was reached.
    uint64_t DroppedCount() const { return m_dropped.load(std::memory_order_relaxed); }

    void SetLimits(const Limits& l);
    Limits GetLimits() const;

private:
    struct Slot { Entry e; uint64_t windowStartMs = 0; uint32_t windowCount = 0; };

    static std::string MakeKey(const Record& r);
    void EvictOldestLocked();

    mutable std::mutex m_mutex;
    std::unordered_map<std::string, Slot> m_slots;
    std::unordered_map<std::string, std::size_t> m_peerEntries; // peer key -> entry count
    Limits m_limits;
    std::atomic<bool> m_enabled{false};
    std::atomic<bool> m_paused{false};
    std::atomic<uint64_t> m_dropped{0};
};

/// Monotonic millisecond clock used by every capture point and the page.
inline uint64_t NowMs() {
    using namespace std::chrono;
    return static_cast<uint64_t>(duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count());
}

/// "key" text for a row filter and for grouping: "OSC in 127.0.0.1:5000".
std::string PeerGroupLabel(const Entry& e);

/// Data type names for an entry, as shown in the "Types" column. OSC tags become
/// names, one per argument; OSC encodes a boolean's value in its tag (T / F), so
/// both read "bool". WebSocket entries already carry a name.
std::string DataTypeLabel(const Entry& e);

} // namespace NetDebug
