#pragma once

// -----------------------------------------------------------------------------
// The field tables of protocols/README.md, generated from the shipped catalog.
// -----------------------------------------------------------------------------

#include "ProtocolDefinition.h"

#include <string>
#include <vector>

namespace FieldTableMarkdown {

// One table per category, in the order the categories first appear.
inline std::string Section(const std::string& title, const std::vector<FieldDescriptor>& fields) {
    std::string out = "## " + title + "\n";
    std::vector<std::string> categories;
    for (const auto& f : fields) {
        bool seen = false;
        for (const auto& c : categories) seen = seen || c == f.category;
        if (!seen) categories.push_back(f.category);
    }
    for (const auto& category : categories) {
        out += "\n### " + category + "\n\n| ID | Label | Type | OSC path | WebSocket key |\n|----|----|----|----|----|\n";
        for (const auto& f : fields) {
            if (f.category != category) continue;
            out += "| `" + f.id + "` | " + f.label + " | " +
                   (f.type == FieldType::DigitalButton ? "digital" : "analog") + " | `" + f.defaultOscPath +
                   "` | `" + f.defaultWsKey + "` |\n";
        }
    }
    return out;
}

inline std::string Generate(const std::vector<FieldDescriptor>& output, const std::vector<FieldDescriptor>& input) {
    return Section("Built-in Output Fields (sent server → client)", output) + "\n" +
           Section("Built-in Input Fields (received client → server, haptic / rumble)", input);
}

} // namespace FieldTableMarkdown
