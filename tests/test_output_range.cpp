// Tests for InputMapping::ApplyOutputRange / OutputRangeBounds (the real
// header, not a copy). Covers the presets, custom ranges including inverted
// ones (min > max) and the invert-then-range workaround for "0 to -1".

#include <gtest/gtest.h>

#include "Mappers/InputMapping/OutputRange.h"

using InputMapping::ApplyOutputRange;
using InputMapping::OutputRangeBounds;

TEST(OutputRange, PresetsAtMinCentreMax) {
    struct Row { int id; float atMin, atMid, atMax; };
    const Row rows[] = {
        {0, -1.f, 0.f, 1.f},   // -1..1
        {1, 0.f, 0.5f, 1.f},   // 0..1
        {2, -1.f, -0.5f, 0.f}, // -1..0
        {6, 0.f, -0.5f, -1.f}, // 0..-1
        {7, 1.f, 0.f, -1.f},   // 1..-1
    };
    for (const auto& r : rows) {
        EXPECT_FLOAT_EQ(ApplyOutputRange(-1.f, r.id, 0.f, 0.f), r.atMin) << "range " << r.id;
        EXPECT_FLOAT_EQ(ApplyOutputRange(0.f,  r.id, 0.f, 0.f), r.atMid) << "range " << r.id;
        EXPECT_FLOAT_EQ(ApplyOutputRange(1.f,  r.id, 0.f, 0.f), r.atMax) << "range " << r.id;
    }
}

TEST(OutputRange, HalfRanges) {
    EXPECT_FLOAT_EQ(ApplyOutputRange(0.5f, 3, 0.f, 0.f), 0.5f);
    EXPECT_FLOAT_EQ(ApplyOutputRange(-0.5f, 3, 0.f, 0.f), 0.f);
    EXPECT_FLOAT_EQ(ApplyOutputRange(-0.5f, 4, 0.f, 0.f), 0.5f);
    EXPECT_FLOAT_EQ(ApplyOutputRange(0.5f, 4, 0.f, 0.f), 0.f);
}

TEST(OutputRange, CustomRangeNormal) {
    EXPECT_FLOAT_EQ(ApplyOutputRange(-1.f, 5, 2.f, 4.f), 2.f);
    EXPECT_FLOAT_EQ(ApplyOutputRange(0.f,  5, 2.f, 4.f), 3.f);
    EXPECT_FLOAT_EQ(ApplyOutputRange(1.f,  5, 2.f, 4.f), 4.f);
}

TEST(OutputRange, CustomRangeInvertedMinGreaterThanMax) {
    // 0 at minimum input, -1 at maximum input.
    EXPECT_FLOAT_EQ(ApplyOutputRange(-1.f, 5, 0.f, -1.f), 0.f);
    EXPECT_FLOAT_EQ(ApplyOutputRange(0.f,  5, 0.f, -1.f), -0.5f);
    EXPECT_FLOAT_EQ(ApplyOutputRange(1.f,  5, 0.f, -1.f), -1.f);
}

TEST(OutputRange, CustomInvertedEqualsPreset) {
    for (float r : {-1.f, -0.25f, 0.f, 0.7f, 1.f})
        EXPECT_FLOAT_EQ(ApplyOutputRange(r, 5, 0.f, -1.f), ApplyOutputRange(r, 6, 0.f, 0.f));
}

TEST(OutputRange, InvertThenMinusOneToZeroPresetGivesZeroToMinusOne) {
    // The pre-existing workaround: Inv checkbox (applied before the range)
    // with the -1..0 preset behaves like 0..-1.
    for (float raw : {-1.f, -0.5f, 0.f, 0.5f, 1.f})
        EXPECT_FLOAT_EQ(ApplyOutputRange(-raw, 2, 0.f, 0.f), ApplyOutputRange(raw, 6, 0.f, 0.f));
}

TEST(OutputRange, UnknownIdFallsBackToFullRange) {
    EXPECT_FLOAT_EQ(ApplyOutputRange(0.3f, 99, 0.f, 0.f), 0.3f);
    EXPECT_FLOAT_EQ(ApplyOutputRange(0.3f, -1, 0.f, 0.f), 0.3f);
}

TEST(OutputRange, BoundsAreOrderedForTheLiveBar) {
    auto b = OutputRangeBounds(5, 0.f, -1.f);
    EXPECT_FLOAT_EQ(b.first, -1.f);
    EXPECT_FLOAT_EQ(b.second, 0.f);
    b = OutputRangeBounds(6, 0.f, 0.f);
    EXPECT_FLOAT_EQ(b.first, -1.f);
    EXPECT_FLOAT_EQ(b.second, 0.f);
    b = OutputRangeBounds(7, 0.f, 0.f);
    EXPECT_FLOAT_EQ(b.first, -1.f);
    EXPECT_FLOAT_EQ(b.second, 1.f);
}

TEST(OutputRange, OutputStaysInsideBoundsForEveryPreset) {
    for (int id = 0; id < InputMapping::kRangeCount; ++id) {
        auto b = OutputRangeBounds(id, -2.f, 3.f);
        for (float r = -1.f; r <= 1.f; r += 0.25f) {
            float v = ApplyOutputRange(r, id, -2.f, 3.f);
            EXPECT_GE(v, b.first - 1e-5f) << "range " << id;
            EXPECT_LE(v, b.second + 1e-5f) << "range " << id;
        }
    }
}
