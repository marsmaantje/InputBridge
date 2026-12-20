#pragma once

// -----------------------------------------------------------------------------
// A protocol definition's id is also its file name (protocols/definitions/<id>.json),
// so an id that arrives from outside, such as inside a shared profile file, must not
// be able to leave that folder. Engine-free, unit tested.
// -----------------------------------------------------------------------------

#include <string>

namespace ProtocolDefinitionId {

/// Letters, digits, '_' and '-', 1 to 64 characters. Covers every shipped id
/// ("vrchat_osc", "7e46de1cc59851f0") and every generated one.
inline bool IsSafe(const std::string& id) {
    if (id.empty() || id.size() > 64) return false;
    for (const char c : id) {
        const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
                        c == '_' || c == '-';
        if (!ok) return false;
    }
    return true;
}

} // namespace ProtocolDefinitionId
