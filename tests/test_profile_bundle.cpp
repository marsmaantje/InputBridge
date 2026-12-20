// Files that travel inside an exported profile: which protocol definitions it
// references, how ids are remapped on import, and which definition ids are safe
// to use as a file name. Engine-free; the registry's own install step needs the
// whole application and is not covered here.

#include "Mappers/InputMapping/ProfileBundle.h"
#include "Protocols/DefinitionId.h"

#include <gtest/gtest.h>

#include <string>
#include <vector>

using namespace InputMapping;

TEST(ProfileBundle, ReferencedIdsAreUniqueAndSkipEmpty) {
    MappingProfile p;
    p.oscOutputProtocolId = "aaa";
    p.oscInputProtocolId  = "";
    p.wsOutputProtocolId  = "bbb";
    p.wsInputProtocolId   = "aaa"; // same definition used twice
    EXPECT_EQ(ReferencedProtocolIds(p), (std::vector<std::string>{"aaa", "bbb"}));
}

TEST(ProfileBundle, ProfileWithoutProtocolsReferencesNothing) {
    EXPECT_TRUE(ReferencedProtocolIds(MappingProfile{}).empty());
}

TEST(ProfileBundle, RemapChangesOnlyIdsInTheMap) {
    MappingProfile p;
    p.oscOutputProtocolId = "old1";
    p.oscInputProtocolId  = "keep";
    p.wsOutputProtocolId  = "old1";
    p.wsInputProtocolId   = "";
    RemapProtocolIds(p, {{"old1", "new1"}, {"unrelated", "x"}});
    EXPECT_EQ(p.oscOutputProtocolId, "new1");
    EXPECT_EQ(p.oscInputProtocolId, "keep");
    EXPECT_EQ(p.wsOutputProtocolId, "new1");
    EXPECT_EQ(p.wsInputProtocolId, "");
}

TEST(ProfileBundle, EmptyRemapChangesNothing) {
    MappingProfile p;
    p.oscOutputProtocolId = "a";
    RemapProtocolIds(p, {});
    EXPECT_EQ(p.oscOutputProtocolId, "a");
}

TEST(DefinitionId, ShippedAndGeneratedIdsAreSafe) {
    for (const char* id : {"vrchat_osc", "projectbabble_resonite", "steamlink", "7e46de1cc59851f0", "a-b_C9"})
        EXPECT_TRUE(ProtocolDefinitionId::IsSafe(id)) << id;
}

TEST(DefinitionId, PathsAndOddIdsAreRejected) {
    for (const char* id : {"", "../evil", "a/b", "a\\b", "..", "name.json", "with space", "C:x", "a\nb"})
        EXPECT_FALSE(ProtocolDefinitionId::IsSafe(id)) << id;
    EXPECT_FALSE(ProtocolDefinitionId::IsSafe(std::string(65, 'a')));
    EXPECT_TRUE(ProtocolDefinitionId::IsSafe(std::string(64, 'a')));
}
