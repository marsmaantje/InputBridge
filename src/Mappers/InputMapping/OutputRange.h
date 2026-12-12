#pragma once

// -----------------------------------------------------------------------------
// Output range remap for analog sources. Header-only and free of SDL/ImGui so
// the unit tests exercise the real function instead of a copy.
//
// Range ids are stored in mapping profiles ("range"): never renumber them,
// only append. The Range combo may show them in a different order.
//   0: -1..1   1: 0..1   2: -1..0   3: +half   4: -half   5: custom
//   6: 0..-1   7: 1..-1
// -----------------------------------------------------------------------------

#include <algorithm>
#include <utility>

namespace InputMapping {

constexpr int kRangeCustom = 5;
constexpr int kRangeCount  = 8;

// Remaps `r` (already clamped to [-1, 1]) into the configured output range.
// A custom range with min > max is valid and gives an inverted output.
inline float ApplyOutputRange(float r, int outputRange, float customMin, float customMax) {
    switch (outputRange) {
        case 1: return (r + 1.f) * 0.5f;        // 0..1
        case 2: return (r - 1.f) * 0.5f;        // -1..0
        case 3: return std::max(r, 0.f);        // +half
        case 4: return std::max(-r, 0.f);       // -half
        case 5: return customMin + (r + 1.f) * 0.5f * (customMax - customMin); // custom
        case 6: return -(r + 1.f) * 0.5f;       // 0..-1 (raw min -> 0, raw max -> -1)
        case 7: return -r;                      // 1..-1
        default: return r;                      // -1..1
    }
}

// Lower and upper bound of the output, used to scale the live value bar.
inline std::pair<float, float> OutputRangeBounds(int outputRange, float customMin, float customMax) {
    switch (outputRange) {
        case 1: return {0.f, 1.f};
        case 2: return {-1.f, 0.f};
        case 3: return {0.f, 1.f};
        case 4: return {0.f, 1.f};
        case 5: return {std::min(customMin, customMax), std::max(customMin, customMax)};
        case 6: return {-1.f, 0.f};
        case 7: return {-1.f, 1.f};
        default: return {-1.f, 1.f};
    }
}

} // namespace InputMapping
