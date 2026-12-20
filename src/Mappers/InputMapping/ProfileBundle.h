#pragma once

// -----------------------------------------------------------------------------
// Files a mapping profile needs besides itself. A profile only names its
// protocol definitions by id; the definitions are separate files on this PC, so a
// bare profile exported to another PC points at nothing. An exported profile
// therefore carries the definitions it uses under "protocol_definitions", and
// import installs them and points the profile at the installed ids.
//
// Engine-free helpers (no registry, no servers), unit tested.
// -----------------------------------------------------------------------------

#include "MappingTypes.h"

#include <algorithm>
#include <map>
#include <string>
#include <vector>

namespace InputMapping {

/// Key of the definition array in an exported profile file.
inline constexpr const char* kBundledDefinitionsKey = "protocol_definitions";

/// The protocol definition ids a profile points at, without empties or
/// duplicates, in the order OSC send, OSC receive, WebSocket send, WebSocket receive.
inline std::vector<std::string> ReferencedProtocolIds(const MappingProfile& profile) {
    std::vector<std::string> ids;
    for (const std::string* id : {&profile.oscOutputProtocolId, &profile.oscInputProtocolId,
                                  &profile.wsOutputProtocolId, &profile.wsInputProtocolId})
        if (!id->empty() && std::find(ids.begin(), ids.end(), *id) == ids.end()) ids.push_back(*id);
    return ids;
}

/// Replaces protocol ids by `installedAs[oldId]`. Ids that are not in the map stay.
inline void RemapProtocolIds(MappingProfile& profile, const std::map<std::string, std::string>& installedAs) {
    for (std::string* id : {&profile.oscOutputProtocolId, &profile.oscInputProtocolId,
                            &profile.wsOutputProtocolId, &profile.wsInputProtocolId}) {
        const auto it = installedAs.find(*id);
        if (it != installedAs.end()) *id = it->second;
    }
}

} // namespace InputMapping
