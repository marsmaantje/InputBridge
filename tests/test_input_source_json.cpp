#include <gtest/gtest.h>
#include "Mappers/InputMapping/InputSourceJson.h"

using namespace InputMapping;

TEST(InputSourceJson, InvertedCustomRangeRoundTrips) {
    InputSource src;
    src.deviceGuid = "030000004c050000cc09000000006800";
    src.axisIndex = 3;
    src.outputRange = 5; // Custom
    src.customRangeMin = 0.f;
    src.customRangeMax = -1.f; // min > max must be kept, not swapped

    const InputSource back = ParseInputSource(SerializeInputSource(src));
    EXPECT_EQ(back.customRangeMin, 0.f);
    EXPECT_EQ(back.customRangeMax, -1.f);
    EXPECT_EQ(back.outputRange, 5);
    EXPECT_EQ(back.axisIndex, 3);
    EXPECT_EQ(back.deviceGuid, src.deviceGuid);
}

TEST(InputSourceJson, NewRangePresetIdsRoundTrip) {
    for (int id : {6, 7}) {
        InputSource src;
        src.outputRange = id;
        EXPECT_EQ(ParseInputSource(SerializeInputSource(src)).outputRange, id);
    }
}

TEST(InputSourceJson, ThroughTextKeepsInvertedRange) {
    InputSource src;
    src.customRangeMin = 1.f;
    src.customRangeMax = -1.f;
    const std::string text = SerializeInputSource(src).dump();
    const InputSource back = ParseInputSource(json::parse(text));
    EXPECT_EQ(back.customRangeMin, 1.f);
    EXPECT_EQ(back.customRangeMax, -1.f);
}

TEST(InputSourceJson, MissingKeysUseDefaults) {
    const InputSource back = ParseInputSource(json::object());
    EXPECT_EQ(back.outputRange, 0);
    EXPECT_EQ(back.customRangeMin, -1.f);
    EXPECT_EQ(back.customRangeMax, 1.f);
    EXPECT_EQ(back.axisIndex, -1);
}
