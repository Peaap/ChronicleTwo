#pragma once

#include <map>
#include <string>
#include <vector>
#include <nlohmann/json.hpp>

namespace balance {
struct Override {
    nlohmann::json value;
    std::string source;
    nlohmann::json table;
    std::vector<unsigned char> module{};
};
using Overrides = std::map<std::string, Override>;

struct Package {
    std::string source, id, title, author, version, description;
    std::vector<std::string> tags;
    Overrides rules;
    bool bundled = false, enabled = true;
};
struct Control {
    std::string key, label, suffix;
    std::vector<int> choices;
    int value, initial, minimum, maximum, step;
    bool toggle;
    std::string locked;
    void Change(int direction);
    std::string Text() const;
};
// Built-in defaults, loose packages and ZIPs use the same public document.
Package ParseMetadata(const nlohmann::json &metadata);
Package ParsePackage(const nlohmann::json &document, const std::string &source, const Overrides &previous);
std::vector<Package> Defaults();
const nlohmann::json &PartyDefinition();
size_t PartyRevision();
std::vector<unsigned char> PartyModule();
std::vector<Control> Controls(const Package &package);
bool SaveControls(const Package &package, const std::vector<Control> &controls);
void PublishRules(Overrides rules, bool safe, std::string provider = {});
}
