#include "platform/pack_manager.hpp"
#include "platform/native_config.hpp"
#include "gamedata.hpp"
#include <algorithm>
#include <format>

namespace datapacks::manager {
Thumbnail Preview(const vfs::Ref &file, bool cover) {
    if (!file) return {.caption="No original"};
    std::vector<uint8_t> bytes, pixels;
    uint32_t w=0, h=0;
    std::string error;
    if (cover && vfs::Size(file).value_or(UINT64_MAX) > 8*1024*1024) return {};
    if (!ReadFileBytes(file, bytes)) return {.caption="Preview unavailable"};
    // Bound untrusted cover dimensions before allocating a decoded image.
    if (cover) {
        auto dimension = [&](size_t pos) {
            return (uint32_t(bytes[pos])<<24) | (uint32_t(bytes[pos+1])<<16) |
                   (uint32_t(bytes[pos+2])<<8) | bytes[pos+3];
        };
        if (bytes.size()<24 || dimension(16)>4096 || dimension(20)>4096 ||
            uint64_t(dimension(16))*dimension(20)>8388608) return {};
    }
    if (!DecodePng(bytes, w, h, pixels, error) || !w || !h)
        return {.caption="Preview unavailable"};
    const auto divisor = (std::max(w,h)+383)/384;
    Thumbnail result{std::max(1u,w/divisor), std::max(1u,h/divisor), {}, std::format("{} x {}",w,h)};
    result.rgba.resize(result.width*result.height*4);
    for (uint32_t y=0; y<result.height; ++y) {
        for (uint32_t x=0; x<result.width; ++x) {
            const size_t src = size_t(y*h/result.height)*w + x*w/result.width;
            std::copy_n(pixels.data()+src*4, 4, result.rgba.data()+(y*result.width+x)*4);
        }
    }
    return result;
}

namespace {
using Json = native_config::Json;
constexpr std::string_view prefix = "menu/cfg7/";
struct Table { const char *file, *rows; int family = 0; };
constexpr Table tables[] = {{"comdat","records"}, {"wepdat","weapons",USED_ITEM_TYPE_WEAPON},
    {"atdat","attachments",USED_ITEM_TYPE_ATTACH}, {"itemdat","items"}, {"grddat","guards"},
    {"robodat","parts"}, {"fishdat","fish"}};

Json Read(const vfs::Ref &file) {
    std::vector<uint8_t> bytes;
    if (!file || !ReadFileBytes(file, bytes, 8*1024*1024)) throw std::runtime_error("Missing or oversized item table");
    return Json::parse(bytes);
}

using Rows = std::map<int,Json>;
Rows Index(const Json &doc, const Json &common, Table table) {
    native_config::ValidateItemTable(doc);
    const auto &rows = doc.at(table.rows);
    Rows result;
    if (table.family) {
        // Weapons and attachments use list indices. Resolve each side with its own common table.
        for (const auto &record : common.at("records")) {
            if (ConvertUsedItemType(record.at("type").get<int>()) != table.family) continue;
            result.emplace(record.at("item_no").get<int>(), rows.at(record.at("list_no").get<size_t>()));
        }
    } else {
        for (const auto &row : rows)
            if (!result.emplace(row.at("item_no").get<int>(), row).second)
                throw std::runtime_error("Duplicate item number");
    }
    return result;
}

std::string Field(std::string key) {
    if (key == "/status/0") return "Attack";
    if (key == "/status/1") return "Durable";
    if (key == "/durability") return "WHP";
    if (key == "/levelup_exp") return "ABS";
    if (key.starts_with("/")) key.erase(0,1);
    std::ranges::replace(key, '_', ' ');
    std::ranges::replace(key, '/', ' ');
    return key;
}
} // namespace

void CompareItems(Review &review, const std::shared_ptr<const vfs::Mount> &originals,
                  const std::atomic_bool &cancel) {
    std::map<std::string,const Asset *> selected;
    for (const auto &asset : review.assets) {
        auto key = vfs::FoldKey(asset.path);
        const bool physical = key.starts_with("gameplay/");
        if (physical) key.erase(0,9);
        if (!key.starts_with(prefix)) continue;
        auto &winner = selected[key];
        if (!winner || (winner->pack == asset.pack && physical)) winner = &asset;
    }
    if (selected.empty() || !originals) return;
    const auto base = [&](const std::string &key) {
        auto file = vfs::Find(originals,"gameplay/"+key);
        return file ? file : vfs::Find(originals,key);
    };
    const auto path = [](const char *file) { return std::format("{}{}.cfg.json",prefix,file); };
    std::map<int,std::string> names;
    try {
        const auto doc = Read(base(path("comdatmes1")));
        for (const auto &msg : doc.at("messages"))
            if (msg.contains("name") && msg.at("name").is_string())
                names.emplace(msg.at("item_no").get<int>(),msg.at("name").get<std::string>());
    } catch (const std::exception &) {} // IDs are sufficient on an untranslated base.
    for (auto table : tables) {
        if (cancel) return;
        const auto key = path(table.file);
        const auto match = selected.find(key);
        if (match == selected.end()) continue;
        const auto &asset = *match->second;
        try {
            const auto common = table.family ? Read(base(path("comdat"))) : Json{};
            const auto draft = table.family && selected.contains(path("comdat")) ?
                Read(selected.at(path("comdat"))->file) : common;
            const auto before = Index(Read(base(key)),common,table);
            const auto after = Index(Read(asset.file),draft,table);
            std::map<int,bool> ids;
            for (auto &[id,_] : before) ids[id] = true;
            for (auto &[id,_] : after) ids[id] = true;
            for (auto &[id,_] : ids) {
                if (cancel) return;
                std::string changes;
                if (!before.contains(id)) changes = "Added";
                else if (!after.contains(id)) changes = "Removed";
                else {
                    if (before.at(id) == after.at(id)) continue;
                    const auto old = before.at(id).flatten(), now = after.at(id).flatten();
                    auto keys = old;
                    keys.update(now);
                    for (const auto &[k,value] : keys.items()) {
                        if (old.contains(k) && now.contains(k) && old.at(k) == now.at(k)) continue;
                        if (!changes.empty()) changes += "\n";
                        changes += Field(k) + "   " + (old.contains(k) ? old.at(k).dump().substr(0,48) : "-") +
                            "  >  " + (now.contains(k) ? now.at(k).dump().substr(0,48) : "-");
                        if (changes.size() > 2048) { changes += "\nMore changes omitted"; break; }
                    }
                }
                const auto title = std::format("#{}   {}",id,names.contains(id) ? names[id] : table.rows);
                review.items.push_back({title,changes.substr(0,changes.find('\n')),
                    title + "\n" + asset.pack + " / " + table.rows + "\nBase  >  Mod\n" + changes});
            }
        } catch (const std::exception &e) {
            review.errors.push_back(asset.pack + " / " + key + " - " + e.what());
        }
    }
}
} // namespace datapacks::manager
