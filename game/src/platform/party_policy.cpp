#include "platform/party_policy.hpp"
#include "platform/georamod_rules.hpp"
#include "platform/gameplay_balance.hpp"
#include "platform/wasm_guest.hpp"
#include "party_module.hpp"
#include <algorithm>
#include <cstdlib>
#include <cstdio>

// Same portable policy for builds compiled without the sandbox.
#ifndef CT_GEORAMOD_WASM
#include "../../official-mods/expeditions/party.c"
#endif

namespace dc2::plugins { bool PartyPolicy(std::string_view,gm_exchange *); }

namespace party {
namespace {
using Json = nlohmann::json;
const char *Str(const Json &v) { return v.get_ref<const std::string &>().c_str(); }
struct Data {
    size_t revision = size_t(-1);
    std::array<Assignment,45> rows{};
    std::array<int,5> weights{};
    std::string policy;
    std::unique_ptr<dc2::plugins::Guest> guest;
    bool failed = false;

    void Load() {
        const auto &doc = balance::PartyDefinition();
        revision = balance::PartyRevision();
        policy = doc.at("policy");
        weights = doc.at("weights").get<decltype(weights)>();
        for (const auto &row : doc.at("jobs")) {
            auto &job = rows.at(row.at("id").get<int>());
            job.name = Str(row.at("name"));
            job.floors = row.at("floors");
            int index = 0;
            for (auto &r : row.at("rewards"))
                job.choices[index++] = {Str(r.at("label")),r.at("item").get<int>(),r.at("quantity").get<int>()};
        }
    }
};
Data &Current() {
    static Data d;
    if (d.revision != balance::PartyRevision()) {
        d = Data{};
        d.Load();
    }
    return d;
}
}
const Assignment &Catalog::operator[](int job) const { return Current().rows.at(job); }
bool Ready() {
    if (!balance::Get().companions && !balance::Get().expeditions) return false;
    auto &d = Current();
    if (d.failed) return false;
    if (d.policy != "standard") return dc2::plugins::PartyPolicy(d.policy,nullptr);
#ifdef CT_GEORAMOD_WASM
    if (!d.guest) {
        if (const char *off = std::getenv("DC2_DISABLE_WASM"); off && *off=='1') return false;
        try {
            auto module = balance::PartyModule();
            const bool external = !module.empty();
            if (!external) module.assign(std::begin(kPartyModule),std::end(kPartyModule));
            d.guest = dc2::plugins::OpenGuest(std::move(module));
            std::fprintf(stderr,"GeoraMod: loaded party policy ABI 1 (Wasm, %s)\n",external?"pack":"bundled");
        } catch (const std::exception &e) {
            std::fprintf(stderr,"GeoraMod: party unavailable: %s\n",e.what());
            d.failed = true;
            return false;
        }
    }
#endif
    return true;
}
Result Query(gm_party_query op, std::initializer_list<int> args) {
    if (args.size()>32 || !Ready()) return {};
    gm_exchange box{};
    box.abi=GM_ABI;
    box.phase=GM_PARTY;
    box.request_id=op;
    box.setting_count=static_cast<uint32_t>(args.size());
    std::copy(args.begin(),args.end(),box.settings);
    auto &d = Current();
    if (d.policy != "standard") {
        if (!dc2::plugins::PartyPolicy(d.policy,&box)) return {};
    } else {
#ifdef CT_GEORAMOD_WASM
        unsigned fuel=10000;
        try { d.guest->Invoke(box,fuel); }
        catch (const std::exception &e) {
            std::fprintf(stderr,"GeoraMod: party paused: %s\n",e.what());
            d.failed=true;
            return {};
        }
#else
        if (!decide(&box)) return {};
#endif
    }
    Result result{};
    std::copy_n(box.state,result.size(),result.begin());
    return result;
}
Result Board(unsigned period,int taken) {
    auto &w=Current().weights;
    return Query(GM_BOARD,{int(period),taken,w[0],w[1],w[2],w[3],w[4]});
}
const char *CoordinatorName() { return Str(balance::PartyDefinition().at("name")); }
int Coordinate(int i) {
    return i>=0 && i<6 ? balance::PartyDefinition().at("coordinates")[i].get<int>() : 0;
}
const char *Dialogue(std::string_view key,bool pose) {
    const auto &lines=balance::PartyDefinition().at("dialogue");
    auto it=lines.find(std::string(key));
    return it==lines.end() ? "" : Str(it->at(pose?"pose":"text"));
}
int Recovery(gm_ap_reason reason,int count) {
    if (!balance::Get().companions) return 0;
    return int(std::min(100u,Query(GM_AP,{reason,count})[0]));
}
int Bonus(int clears) { return int(std::min(6u,Query(GM_BONUS,{clears})[0])); }
} // namespace party
