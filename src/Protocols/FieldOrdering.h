#pragma once

// -----------------------------------------------------------------------------
// The one sort rule for fields and categories (stage 6d). Engine-free.
//
// Items with a positive order number come first, by number. The rest follow.
// Equal numbers, and items without one, sort by label, ignoring case.
// -----------------------------------------------------------------------------

#include <algorithm>
#include <cctype>
#include <string>

namespace FieldOrdering {

inline std::string Lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

// A protocol definition's own number replaces the catalog's.
inline int Effective(int catalogOrder, int definitionOrder) {
    return definitionOrder > 0 ? definitionOrder : catalogOrder;
}

inline bool Before(int orderA, const std::string& labelA, int orderB, const std::string& labelB) {
    const bool numberedA = orderA > 0, numberedB = orderB > 0;
    if (numberedA != numberedB) return numberedA;
    if (numberedA && orderA != orderB) return orderA < orderB;
    return Lower(labelA) < Lower(labelB);
}

} // namespace FieldOrdering
