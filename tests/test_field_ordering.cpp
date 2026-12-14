#include "Protocols/CategoryCatalog.h"
#include "Protocols/FieldCatalogJson.h"
#include "Protocols/FieldOrdering.h"

#include <gtest/gtest.h>

using FieldOrdering::Before;

TEST(FieldOrdering, NumberedFirstThenByLabel) {
    EXPECT_TRUE(Before(1, "Zulu", 2, "Alpha"));
    EXPECT_TRUE(Before(9, "Zulu", 0, "Alpha"));
    EXPECT_FALSE(Before(0, "Alpha", 9, "Zulu"));
    EXPECT_TRUE(Before(0, "alpha", 0, "Bravo"));
}

TEST(FieldOrdering, TiesSortByLabelIgnoringCase) {
    EXPECT_TRUE(Before(3, "apple", 3, "Banana"));
    EXPECT_FALSE(Before(3, "Banana", 3, "apple"));
}

TEST(FieldOrdering, DefinitionOverridesCatalog) {
    EXPECT_EQ(FieldOrdering::Effective(5, 0), 5);
    EXPECT_EQ(FieldOrdering::Effective(5, 1), 1);
}

TEST(FieldOrdering, CategoryOrderStoresDerivedCategories) {
    std::vector<FieldCategory> stored;
    CategoryCatalog::SetOrder(stored, {"b", "A"});
    EXPECT_EQ(CategoryCatalog::Names(stored, {}), (std::vector<std::string>{"b", "A"}));
}

TEST(FieldOrdering, OverrideStatesOnlyWhatChanged) {
    FieldDescriptor def;
    def.id = "x";
    def.label = "X";
    def.order = 4;
    FieldDescriptor changed = def;
    changed.order = 1;
    const auto item = FieldCatalogJson::SerializeOverride(changed, def);
    EXPECT_EQ(item.size(), 3u); // id, override, order
    EXPECT_EQ(FieldCatalogJson::ParseOverride(item, def).order, 1);
}

TEST(FieldOrdering, EditWithoutANumberKeepsTheOldOne) {
    FieldDescriptor existing;
    existing.order = 7;
    EXPECT_EQ(FieldCatalogJson::MergeEdit(existing, FieldDescriptor{}).order, 7);
}
