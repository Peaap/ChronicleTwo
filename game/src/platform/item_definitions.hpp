#pragma once

#include <map>
#include <optional>
#include <string>
#include <vector>

namespace dc2::content {
struct ItemDefinition {
    std::string key, name;
    std::vector<std::string> routes;
    int base, starter = 0;
    std::optional<int> attack, whp, defense, value, energy, abs;
};
using Items = std::map<int, ItemDefinition>;
const Items &MountedItems();
}

namespace dc2::catalog {
int TemplateType(int id);
const content::Items &RegisteredItems();
int TemplateId(int id);
}
