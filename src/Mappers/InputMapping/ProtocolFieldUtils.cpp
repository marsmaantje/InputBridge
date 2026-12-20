#include "ProtocolFieldUtils.h"
#include "Protocols/FieldOrdering.h"
#include "Protocols/ProtocolRegistry.h"

#include <algorithm>

namespace InputMapping {

const FieldDescriptor* FindFieldDescriptor(const std::string& id) {
    for (const auto& fd : ProtocolRegistry::GetInstance().GetOutputFields())
        if (fd.id == id) return &fd;
    for (const auto& fd : ProtocolRegistry::GetInstance().GetInputFields())
        if (fd.id == id) return &fd;
    return nullptr;
}

FieldPairs GetEnabledFields(const ProtocolDefinition& def, FieldType type) {
    FieldPairs result;
    for (const auto& pf : def.fields) {
        if (!pf.enabled) continue;
        const auto* fd = FindFieldDescriptor(pf.fieldId);
        if (fd && fd->type == type) result.push_back({&pf, fd});
    }

    // Category order first, then field order (the definition may override it).
    const auto& registry = ProtocolRegistry::GetInstance();
    auto categories = registry.GetCategoryNames(false);
    for (auto& name : registry.GetCategoryNames(true)) categories.push_back(std::move(name));
    const auto rank = [&](const std::string& name) { return std::ranges::find(categories, name) - categories.begin(); };
    std::stable_sort(result.begin(), result.end(), [&](const auto& a, const auto& b) {
        const auto rankA = rank(a.second->category), rankB = rank(b.second->category);
        if (rankA != rankB) return rankA < rankB;
        return FieldOrdering::Before(FieldOrdering::Effective(a.second->order, a.first->order), a.second->label,
                                     FieldOrdering::Effective(b.second->order, b.first->order), b.second->label);
    });
    return result;
}

} // namespace InputMapping
