#include <gtest/gtest.h>
#include "Network/NetworkMessageStore.h"
#include "Network/PathClassifier.h"
#include "Network/WebSocketPayload.h"
#include "Network/HapticFieldTable.h"

#include <thread>

using namespace NetDebug;

namespace {
Record Msg(const std::string& peer, const std::string& path, std::vector<std::string> args,
           Direction d = Direction::In, Transport t = Transport::Osc) {
    Record r;
    r.transport = t; r.direction = d; r.peer = peer; r.path = path; r.types = "f"; r.args = std::move(args);
    return r;
}
} // namespace

// -- Store -------------------------------------------------------------------

TEST(NetDebugStore, CaptureIsOffByDefaultAndCreatesNothing) {
    Store s;
    EXPECT_FALSE(s.IsEnabled());
    s.Push(Msg("a:1", "/x", {"1"}), 0);
    EXPECT_EQ(s.EntryCount(), 0u);
    EXPECT_FALSE(Store::Instance().IsEnabled());
}

TEST(NetDebugStore, OneRowPerKeyWithLatestValue) {
    Store s; s.SetEnabled(true);
    s.Push(Msg("a:1", "/x", {"0.1"}), 10);
    s.Push(Msg("a:1", "/x", {"0.2"}), 20);
    s.Push(Msg("a:1", "/x", {"0.3"}), 30);
    auto e = s.Snapshot();
    ASSERT_EQ(e.size(), 1u);
    EXPECT_EQ(e[0].args[0], "0.3");
    EXPECT_EQ(e[0].messageCount, 3u);
    EXPECT_EQ(e[0].changeCount, 3u);
    EXPECT_EQ(e[0].lastSeenMs, 30u);
}

TEST(NetDebugStore, ChangeCounterMovesOnlyWhenTheValueChanges) {
    Store s; s.SetEnabled(true);
    s.Push(Msg("a:1", "/x", {"1"}), 10);
    s.Push(Msg("a:1", "/x", {"1"}), 20);
    s.Push(Msg("a:1", "/x", {"1"}), 30);
    auto e = s.Snapshot()[0];
    EXPECT_EQ(e.messageCount, 3u);
    EXPECT_EQ(e.changeCount, 1u);
    EXPECT_EQ(e.lastChangeMs, 10u);
    EXPECT_EQ(e.lastSeenMs, 30u);
    s.Push(Msg("a:1", "/x", {"2"}), 40);
    e = s.Snapshot()[0];
    EXPECT_EQ(e.changeCount, 2u);
    EXPECT_EQ(e.lastChangeMs, 40u);
}

TEST(NetDebugStore, SamePathFromTwoPeersGivesTwoRows) {
    Store s; s.SetEnabled(true);
    s.Push(Msg("a:1", "/x", {"1"}), 1);
    s.Push(Msg("b:2", "/x", {"1"}), 2);
    EXPECT_EQ(s.EntryCount(), 2u);
    EXPECT_EQ(s.PeerCount(), 2u);
}

TEST(NetDebugStore, InAndOutOnTheSamePathGiveTwoRows) {
    Store s; s.SetEnabled(true);
    s.Push(Msg("a:1", "/x", {"1"}, Direction::In), 1);
    s.Push(Msg("a:1", "/x", {"1"}, Direction::Out), 2);
    EXPECT_EQ(s.EntryCount(), 2u);
}

TEST(NetDebugStore, TransportsAreSeparate) {
    Store s; s.SetEnabled(true);
    s.Push(Msg("a", "x", {"1"}, Direction::In, Transport::Osc), 1);
    s.Push(Msg("a", "x", {"1"}, Direction::In, Transport::WebSocket), 2);
    EXPECT_EQ(s.EntryCount(), 2u);
}

TEST(NetDebugStore, PauseKeepsRowsAndIgnoresNewMessages) {
    Store s; s.SetEnabled(true);
    s.Push(Msg("a:1", "/x", {"1"}), 1);
    s.SetPaused(true);
    s.Push(Msg("a:1", "/x", {"2"}), 2);
    s.Push(Msg("a:1", "/y", {"2"}), 3);
    auto e = s.Snapshot();
    ASSERT_EQ(e.size(), 1u);
    EXPECT_EQ(e[0].args[0], "1");
}

TEST(NetDebugStore, ClearEmptiesEverything) {
    Store s; s.SetEnabled(true);
    s.Push(Msg("a:1", "/x", {"1"}), 1);
    s.Clear();
    EXPECT_EQ(s.EntryCount(), 0u);
    EXPECT_EQ(s.PeerCount(), 0u);
}

TEST(NetDebugStore, EntryLimitEvictsTheOldestQuietRow) {
    Limits l; l.maxEntries = 3;
    Store s(l); s.SetEnabled(true);
    s.Push(Msg("a:1", "/1", {"1"}), 10);
    s.Push(Msg("a:1", "/2", {"1"}), 20);
    s.Push(Msg("a:1", "/3", {"1"}), 30);
    s.Push(Msg("a:1", "/1", {"1"}), 40); // /1 is busy again, /2 is now the oldest
    s.Push(Msg("a:1", "/4", {"1"}), 50);
    auto e = s.Snapshot();
    EXPECT_EQ(e.size(), 3u);
    bool has2 = false;
    for (auto& x : e) has2 |= (x.path == "/2");
    EXPECT_FALSE(has2);
    EXPECT_EQ(s.DroppedCount(), 1u);
}

TEST(NetDebugStore, PeerLimitRefusesNewPeersButKeepsKnownOnes) {
    Limits l; l.maxPeers = 2;
    Store s(l); s.SetEnabled(true);
    s.Push(Msg("a:1", "/x", {"1"}), 1);
    s.Push(Msg("b:1", "/x", {"1"}), 2);
    s.Push(Msg("c:1", "/x", {"1"}), 3); // refused
    s.Push(Msg("a:1", "/y", {"1"}), 4); // known peer, new path: fine
    EXPECT_EQ(s.PeerCount(), 2u);
    EXPECT_EQ(s.EntryCount(), 3u);
    EXPECT_EQ(s.DroppedCount(), 1u);
}

TEST(NetDebugStore, LongArgumentsAndManyArgumentsAreCut) {
    Limits l; l.maxArgs = 2; l.maxArgChars = 5;
    Store s(l); s.SetEnabled(true);
    s.Push(Msg("a", "/x", {"123456789", "b", "c"}), 1);
    auto e = s.Snapshot()[0];
    ASSERT_EQ(e.args.size(), 2u);
    EXPECT_EQ(e.args[0], "12345...");
}

TEST(NetDebugStore, HistoryIsBounded) {
    Limits l; l.maxHistory = 4;
    Store s(l); s.SetEnabled(true);
    for (int i = 0; i < 20; ++i) {
        Record r = Msg("a", "/x", {std::to_string(i)});
        r.hasNumber = true; r.number = static_cast<float>(i);
        s.Push(r, static_cast<uint64_t>(i));
    }
    auto e = s.Snapshot()[0];
    ASSERT_EQ(e.history.size(), 4u);
    EXPECT_EQ(e.history.back(), 19.f);
    EXPECT_EQ(e.history.front(), 16.f);
}

TEST(NetDebugStore, RateIsMessagesPerSecondOverAWindow) {
    Store s; s.SetEnabled(true);
    for (uint64_t t = 0; t <= 1000; t += 10) s.Push(Msg("a", "/x", {std::to_string(t)}), t);
    auto e = s.Snapshot()[0];
    EXPECT_NEAR(e.ratePerSec, 101.f, 2.f);
}

TEST(NetDebugStore, ConcurrentPushAndSnapshot) {
    Store s; s.SetEnabled(true);
    std::vector<std::thread> th;
    for (int t = 0; t < 4; ++t)
        th.emplace_back([&s, t] {
            for (int i = 0; i < 2000; ++i)
                s.Push(Msg("p" + std::to_string(t) + ":1", "/x" + std::to_string(i % 20), {std::to_string(i)}),
                       static_cast<uint64_t>(i));
        });
    for (int i = 0; i < 200; ++i) (void)s.Snapshot();
    for (auto& x : th) x.join();
    EXPECT_EQ(s.EntryCount(), 80u);
}

// -- WebSocket payload split ------------------------------------------------

TEST(NetDebugPayload, HapticEffectBecomesOneRowNamedAfterTheEffect) {
    auto rows = SplitWebSocketPayload(R"({"effect":"rumble","id":0,"low_freq":0.5})");
    ASSERT_EQ(rows.size(), 1u);
    EXPECT_EQ(rows[0].path, "rumble");
}

TEST(NetDebugPayload, DualSenseTriggerPathIncludesEffectType) {
    auto rows = SplitWebSocketPayload(R"({"effect":"dualsense_trigger","effect_type":"feedback","trigger":"left"})");
    ASSERT_EQ(rows.size(), 1u);
    EXPECT_EQ(rows[0].path, "dualsense_trigger/feedback");
}

TEST(NetDebugPayload, OtherObjectsGiveOneRowPerKey) {
    auto rows = SplitWebSocketPayload(R"({"steering":0.25,"brake":1,"name":"x"})");
    ASSERT_EQ(rows.size(), 3u);
    bool sawSteering = false;
    for (auto& r : rows) if (r.path == "steering") { sawSteering = true; EXPECT_TRUE(r.hasNumber); EXPECT_FLOAT_EQ(r.number, 0.25f); }
    EXPECT_TRUE(sawSteering);
}

TEST(NetDebugPayload, MalformedTextNeverThrows) {
    for (const char* bad : {"", "{", "not json", "[1,2,3]", "42", "\xff\xfe", "{\"a\":"}) {
        auto rows = SplitWebSocketPayload(bad);
        ASSERT_EQ(rows.size(), 1u) << bad;
        EXPECT_EQ(rows[0].path, "(text)");
    }
}

TEST(NetDebugPayload, LongValuesAreCut) {
    auto rows = SplitWebSocketPayload("{\"k\":\"" + std::string(1000, 'a') + "\"}", 20);
    ASSERT_EQ(rows.size(), 1u);
    EXPECT_LE(rows[0].value.size(), 24u);
}

// -- Classifier ---------------------------------------------------------------

namespace {
PathIndex MakeIndex(std::set<int> targets = {0}) {
    PathIndex idx;
    idx.SetHapticTargets(std::move(targets));
    for (const auto& e : HapticFieldTable::kEntries) {
        IndexedPath p; p.active = true; p.haptic = true; p.reason = std::string("haptic ") + e.fieldId;
        idx.Add(Transport::Osc, e.path, p);
    }
    IndexedPath f; f.active = true; f.reason = "field axis_x of definition \"A\"";
    idx.Add(Transport::Osc, "/input/axis_x", f);
    IndexedPath g; g.active = false; g.reason = "field axis_x of definition \"B\", not active";
    idx.Add(Transport::Osc, "/other/axis_x", g);
    return idx;
}
} // namespace

TEST(NetDebugClassifier, EveryHapticTableEntryWithATargetIsActive) {
    const PathIndex idx = MakeIndex({0});
    for (const auto& e : HapticFieldTable::kEntries) {
        auto c = ClassifyReceived(idx, Transport::Osc, e.path, 0);
        EXPECT_EQ(c.state, MatchState::Active) << e.path;
    }
}

TEST(NetDebugClassifier, SubchannelPathsAreActive) {
    const PathIndex idx = MakeIndex({0});
    for (const char* p : {"/haptic/rumble/0", "/haptic/constant/3", "/haptic/periodic/7", "/haptic/condition/2"})
        EXPECT_EQ(ClassifyReceived(idx, Transport::Osc, p, 0).state, MatchState::Active) << p;
    EXPECT_EQ(ClassifyReceived(idx, Transport::Osc, "/haptic/gain/1", 0).state, MatchState::Unknown);
}

TEST(NetDebugClassifier, HapticWithoutAMatchingTargetIsInactive) {
    const PathIndex none = MakeIndex({});
    EXPECT_EQ(ClassifyReceived(none, Transport::Osc, "/haptic/rumble", 0).state, MatchState::InactiveKnown);
    const PathIndex other = MakeIndex({5});
    auto c = ClassifyReceived(other, Transport::Osc, "/haptic/rumble", 0);
    EXPECT_EQ(c.state, MatchState::InactiveKnown);
    EXPECT_NE(c.reason.find("virtual id 0"), std::string::npos);
    EXPECT_EQ(ClassifyReceived(other, Transport::Osc, "/haptic/rumble", 5).state, MatchState::Active);
    EXPECT_EQ(ClassifyReceived(other, Transport::Osc, "/haptic/rumble/2", 0).state, MatchState::InactiveKnown);
}

TEST(NetDebugClassifier, ActiveInactiveAndUnknownFields) {
    const PathIndex idx = MakeIndex();
    EXPECT_EQ(ClassifyReceived(idx, Transport::Osc, "/input/axis_x", std::nullopt).state, MatchState::Active);
    EXPECT_EQ(ClassifyReceived(idx, Transport::Osc, "/other/axis_x", std::nullopt).state, MatchState::InactiveKnown);
    EXPECT_EQ(ClassifyReceived(idx, Transport::Osc, "/made/up", std::nullopt).state, MatchState::Unknown);
}

TEST(NetDebugClassifier, SwitchingTheActiveDefinitionFlipsTheStates) {
    // The index is rebuilt when the selection changes; the same path flips with it.
    PathIndex a;
    IndexedPath on; on.active = true;  on.reason = "field of A";
    IndexedPath off; off.active = false; off.reason = "field of B, not active";
    a.Add(Transport::Osc, "/p", on);
    PathIndex b;
    b.Add(Transport::Osc, "/p", off);
    EXPECT_EQ(ClassifyReceived(a, Transport::Osc, "/p", std::nullopt).state, MatchState::Active);
    EXPECT_EQ(ClassifyReceived(b, Transport::Osc, "/p", std::nullopt).state, MatchState::InactiveKnown);
}

TEST(NetDebugClassifier, AnActiveEntryWinsOverAnInactiveOneForTheSamePath) {
    PathIndex idx;
    IndexedPath off; off.active = false; off.reason = "inactive";
    IndexedPath on;  on.active = true;   on.reason = "active";
    idx.Add(Transport::Osc, "/p", off);
    idx.Add(Transport::Osc, "/p", on);
    EXPECT_EQ(ClassifyReceived(idx, Transport::Osc, "/p", std::nullopt).state, MatchState::Active);
    PathIndex idx2;
    idx2.Add(Transport::Osc, "/p", on);
    idx2.Add(Transport::Osc, "/p", off);
    EXPECT_EQ(ClassifyReceived(idx2, Transport::Osc, "/p", std::nullopt).state, MatchState::Active);
}

TEST(NetDebugClassifier, TransportsDoNotShareNames) {
    PathIndex idx;
    IndexedPath on; on.active = true;
    idx.Add(Transport::WebSocket, "steering", on);
    EXPECT_EQ(ClassifyReceived(idx, Transport::WebSocket, "steering", std::nullopt).state, MatchState::Active);
    EXPECT_EQ(ClassifyReceived(idx, Transport::Osc, "steering", std::nullopt).state, MatchState::Unknown);
}

TEST(NetDebugClassifier, BadgeTextNeverRelyOnColourAlone) {
    EXPECT_STREQ(StateBadge(MatchState::Active), "active");
    EXPECT_STREQ(StateBadge(MatchState::InactiveKnown), "inactive");
    EXPECT_STREQ(StateBadge(MatchState::Unknown), "unknown");
}

TEST(NetworkDebugTypes, OscBooleanTypeDoesNotFollowValue) {
    NetDebug::Entry e;
    e.types = "iTf";
    EXPECT_EQ(NetDebug::DataTypeLabel(e), "int, bool, float");
    e.types = "iFf";
    EXPECT_EQ(NetDebug::DataTypeLabel(e), "int, bool, float");
}

TEST(NetworkDebugTypes, WebSocketRowsReportValueType) {
    const auto rows = NetDebug::SplitWebSocketPayload(R"({"a":true,"b":1,"c":"x"})");
    ASSERT_EQ(rows.size(), 3u);
    EXPECT_EQ(rows[0].type, "bool");
    EXPECT_EQ(rows[1].type, "number");
    EXPECT_EQ(rows[2].type, "string");
}
