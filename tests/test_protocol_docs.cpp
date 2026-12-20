// The README tables and the bundled protocol files must agree with the shipped
// field catalog. Run with IB_UPDATE_DOCS=1 to rewrite the tables.
#include "Protocols/FieldCatalogJson.h"
#include "Protocols/FieldTableMarkdown.h"

#include <gtest/gtest.h>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <set>

namespace {

const std::filesystem::path kProtocols = std::filesystem::path(IB_SOURCE_DIR) / "protocols";

std::string ReadText(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    std::string text{std::istreambuf_iterator<char>(in), {}};
    std::erase(text, '\r');
    return text;
}

std::vector<FieldDescriptor> Shipped(const char* key) {
    std::vector<FieldDescriptor> fields;
    const auto catalog = nlohmann::json::parse(ReadText(kProtocols / "builtin_fields.json"));
    for (const auto& item : catalog.at(key)) fields.push_back(FieldCatalogJson::ParseField(item, true));
    return fields;
}

} // namespace

TEST(ProtocolDocs, ReadmeTablesMatchTheCatalog) {
    const std::string start = "<!-- fields:start -->\n", end = "<!-- fields:end -->";
    std::string readme = ReadText(kProtocols / "README.md");
    const auto from = readme.find(start), to = readme.find(end);
    ASSERT_NE(from, std::string::npos);
    ASSERT_NE(to, std::string::npos);
    const auto body = from + start.size();
    const std::string generated = FieldTableMarkdown::Generate(Shipped("output_fields"), Shipped("input_fields"));

    if (const char* update = std::getenv("IB_UPDATE_DOCS"); update && *update == '1') {
        readme.replace(body, to - body, generated);
        std::ofstream(kProtocols / "README.md", std::ios::binary) << readme;
        return;
    }
    EXPECT_EQ(readme.substr(body, to - body), generated) << "run this test with IB_UPDATE_DOCS=1";
}

TEST(ProtocolDocs, BundledFilesUseKnownOrInlineFields) {
    std::set<std::string> known;
    for (const char* key : {"output_fields", "input_fields"})
        for (const auto& f : Shipped(key)) known.insert(f.id);

    for (const char* folder : {"definitions", "templates"}) {
        for (const auto& entry : std::filesystem::directory_iterator(kProtocols / folder)) {
            if (entry.path().extension() != ".json") continue;
            const auto file = nlohmann::json::parse(ReadText(entry.path()));
            for (const auto& f : file.at("fields")) {
                const std::string id = f.value("fieldId", "");
                EXPECT_TRUE(known.count(id) || f.contains("label"))
                    << entry.path().filename().string() << ": " << id;
            }
        }
    }
}
