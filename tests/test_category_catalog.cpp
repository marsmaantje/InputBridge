#include "Protocols/CategoryCatalog.h"

#include <gtest/gtest.h>

namespace {
FieldDescriptor Field(const char* id, const char* category) {
    FieldDescriptor f;
    f.id = id;
    f.category = category;
    return f;
}
} // namespace

TEST(CategoryCatalog, EmptyCategoryRoundTrips) {
    nlohmann::json j;
    j["output_categories"] = CategoryCatalog::Serialize({{"Pinball"}, {"Lights", 3, true}});
    const auto loaded = CategoryCatalog::Parse(j, "output_categories");
    ASSERT_EQ(loaded.size(), 2u);
    EXPECT_EQ(loaded[0].name, "Pinball");
    EXPECT_EQ(loaded[1].order, 3);
    EXPECT_TRUE(loaded[1].hidden);
    EXPECT_EQ(CategoryCatalog::Names(loaded, {}), (std::vector<std::string>{"Lights", "Pinball"}));
}

TEST(CategoryCatalog, ExistingCategoriesComeFromFields) {
    const auto names = CategoryCatalog::Names({{"B"}}, {Field("x", "A"), Field("y", "B")});
    EXPECT_EQ(names, (std::vector<std::string>{"A", "B"}));
}

TEST(CategoryCatalog, RejectsEmptyAndDuplicateNames) {
    const std::vector<std::string> existing{"Lights", "Analog"};
    EXPECT_FALSE(CategoryCatalog::NameError("  ", existing).empty());
    EXPECT_FALSE(CategoryCatalog::NameError(" lights ", existing).empty());
    EXPECT_TRUE(CategoryCatalog::NameError("Pinball", existing).empty());
    EXPECT_TRUE(CategoryCatalog::NameError("lights", existing, "Lights").empty());
    EXPECT_FALSE(CategoryCatalog::NameError("analog", existing, "Lights").empty());
}

TEST(CategoryCatalog, MoveThenRemove) {
    std::vector<FieldDescriptor> fields{Field("x", "A"), Field("y", "B")};
    std::vector<FieldCategory> stored{{"A"}};
    CategoryCatalog::MoveFields(fields, "A", "B");
    CategoryCatalog::Remove(stored, "A");
    EXPECT_EQ(CategoryCatalog::Names(stored, fields), (std::vector<std::string>{"B"}));
}

TEST(CategoryCatalog, MalformedEntriesAreSkipped) {
    const auto j = nlohmann::json::parse(R"({"c": [1, {}, {"name": 2}, {"name": "Ok", "order": "x"}]})");
    const auto loaded = CategoryCatalog::Parse(j, "c");
    ASSERT_EQ(loaded.size(), 1u);
    EXPECT_EQ(loaded[0].name, "Ok");
}
