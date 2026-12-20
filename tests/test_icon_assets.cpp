// The icon files are packaged by CMake, the AppImage and the Flatpak. They must
// exist, and the Windows icon must carry every size Explorer asks for.
#include "App/WindowIconData.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <vector>

namespace {
const std::filesystem::path kRoot = IB_SOURCE_DIR;

std::vector<unsigned char> Read(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}
} // namespace

TEST(IconAssets, FilesExist) {
    for (const char* file : {"resources/icons/inputbridge.svg", "resources/icons/inputbridge.ico",
                             "resources/icons/inputbridge.icns", "resources/windows/InputBridge.rc.in",
                             "resources/org.inputbridge.InputBridge.desktop"})
        EXPECT_TRUE(std::filesystem::exists(kRoot / file)) << file;
    for (int size : {16, 24, 32, 48, 64, 128, 256, 512})
        EXPECT_TRUE(std::filesystem::exists(kRoot / "resources/icons/png" /
                                            (std::to_string(size) + "x" + std::to_string(size) + ".png")))
            << size;
}

TEST(IconAssets, WindowsIconHasEverySize) {
    const auto ico = Read(kRoot / "resources/icons/inputbridge.ico");
    ASSERT_GE(ico.size(), 6u);
    EXPECT_EQ(ico[0] | ico[1] << 8, 0); // reserved
    EXPECT_EQ(ico[2] | ico[3] << 8, 1); // type: icon
    const int count = ico[4] | ico[5] << 8;
    ASSERT_GE(ico.size(), 6u + 16u * count);
    std::vector<int> sizes;
    for (int i = 0; i < count; ++i) {
        const int width = ico[6 + 16 * i]; // 0 means 256
        sizes.push_back(width == 0 ? 256 : width);
    }
    for (int wanted : {16, 24, 32, 48, 64, 128, 256})
        EXPECT_TRUE(std::find(sizes.begin(), sizes.end(), wanted) != sizes.end()) << wanted;
}

TEST(IconAssets, MacIconIsAnIcnsFile) {
    const auto icns = Read(kRoot / "resources/icons/inputbridge.icns");
    ASSERT_GE(icns.size(), 8u);
    EXPECT_EQ(std::string(icns.begin(), icns.begin() + 4), "icns");
}

TEST(IconAssets, DesktopFileUsesTheAppIdIcon) {
    const auto text = Read(kRoot / "resources/org.inputbridge.InputBridge.desktop");
    const std::string s(text.begin(), text.end());
    EXPECT_NE(s.find("Icon=org.inputbridge.InputBridge"), std::string::npos);
}

TEST(IconAssets, WindowIconPixelsMatchTheirSize) {
    EXPECT_EQ(sizeof(kWindowIconPixels), static_cast<size_t>(kWindowIconSize) * kWindowIconSize * 4);
    bool anyOpaque = false;
    for (size_t i = 3; i < sizeof(kWindowIconPixels); i += 4) anyOpaque = anyOpaque || kWindowIconPixels[i] == 255;
    EXPECT_TRUE(anyOpaque);
}
