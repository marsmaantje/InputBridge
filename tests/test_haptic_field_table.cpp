#include <algorithm>
#include <gtest/gtest.h>
#include "Network/HapticFieldTable.h"
#include "Network/OSCSubchannel.h"

#include <cstdlib>
#include <fstream>
#include <set>
#include <sstream>
#include <string>

using namespace HapticFieldTable;

TEST(HapticFieldTable, PathAndTypespecPairsAreUnique) {
    std::set<std::string> seen;
    for (const Entry& e : kEntries) {
        const std::string key = std::string(e.path) + " " + e.typespec;
        EXPECT_TRUE(seen.insert(key).second) << "duplicate " << key;
    }
}

TEST(HapticFieldTable, ArgumentNamesMatchTypespecLength) {
    for (const Entry& e : kEntries) {
        EXPECT_EQ(ArgNameCount(e), ArgCount(e)) << e.path << " " << e.typespec;
        EXPECT_EQ(std::string(e.argNames).rfind("id", 0), 0u) << e.path << ": first argument must be the device id";
        for (const char* t = e.typespec; *t; ++t)
            EXPECT_TRUE(*t == 'i' || *t == 'f') << e.path;
    }
}

TEST(HapticFieldTable, SideIsSetExactlyForDualSenseTriggers) {
    for (const Entry& e : kEntries) {
        const bool ds = std::string(e.path).rfind("/haptic/dualsense/trigger/", 0) == 0;
        EXPECT_EQ(e.side != nullptr, ds) << e.path;
        if (ds) {
            EXPECT_TRUE(std::string(e.side) == "left" || std::string(e.side) == "right") << e.path;
            EXPECT_NE(e.wsEffectType, nullptr) << e.path;
            // The path ends in /<side>/<effect_type>.
            const std::string tail = std::string("/") + e.side + "/" + e.wsEffectType;
            const std::string path = e.path;
            ASSERT_GE(path.size(), tail.size());
            EXPECT_EQ(path.substr(path.size() - tail.size()), tail) << e.path;
        }
    }
}

TEST(HapticFieldTable, FieldIdsAreUniquePerLayout) {
    std::set<std::string> seen;
    for (const Entry& e : kEntries) {
        const std::string key = std::string(e.fieldId) + " " + e.typespec;
        EXPECT_TRUE(seen.insert(key).second) << key;
    }
}

TEST(HapticFieldTable, SubchannelFormMatchesParser) {
    for (const Entry& e : kEntries) {
        const std::string path = std::string(e.path) + "/3";
        const SubchannelPath sub = ParseSubchannelPath(path);
        if (HasSubchannelForm(e.kind)) {
            EXPECT_TRUE(sub.valid) << path;
            EXPECT_EQ(sub.slot, 3) << path;
        } else {
            EXPECT_FALSE(sub.valid) << path;
        }
    }
}

TEST(HapticFieldTable, ExampleCommandHasOneValuePerArgument) {
    for (const Entry& e : kEntries) {
        std::istringstream in(ExampleCommand(e, 9068));
        std::string tok;
        std::size_t n = 0;
        while (in >> tok) ++n;
        EXPECT_EQ(n, 5 + ArgCount(e)) << e.path; // oscsend host port path types + values
    }
}

TEST(HapticFieldTable, RumbleExample) {
    EXPECT_EQ(ExampleCommand(kEntries[0], 9068),
              "oscsend localhost 9068 /haptic/rumble iiffi 0 0 0.5 0.5 200");
}

TEST(HapticFieldTable, WiiRumbleNoteIsInTheReference) {
    const std::string md = GenerateMarkdown();
    EXPECT_NE(md.find("Wii rumble is faked by rapidly turning it on and off, so Bluetooth timing issues make it inconsistent."),
              std::string::npos);
    bool inTable = false;
    for (const DeviceNote& n : kDeviceNotes) inTable |= std::string(n.device) == "Wii Remote";
    EXPECT_TRUE(inTable);
}

TEST(HapticFieldTable, GeneratedMarkdownMatchesCommittedCopy) {
    const std::string path = std::string(IB_SOURCE_DIR) + "/docs/Haptic_Reference.md";
    const std::string generated = GenerateMarkdown();

    if (const char* upd = std::getenv("IB_UPDATE_DOCS"); upd && *upd == '1') {
        std::ofstream out(path, std::ios::binary);
        ASSERT_TRUE(out.good()) << path;
        out << generated;
    }

    std::ifstream in(path, std::ios::binary);
    ASSERT_TRUE(in.good()) << path << " missing; run with IB_UPDATE_DOCS=1 to create it";
    std::stringstream ss;
    ss << in.rdbuf();
    // A Windows checkout may have CRLF line endings; only the text matters.
    std::string committed = ss.str();
    committed.erase(std::remove(committed.begin(), committed.end(), '\r'), committed.end());
    EXPECT_EQ(committed, generated) << "docs/Haptic_Reference.md is out of date; run this test with IB_UPDATE_DOCS=1";
}
