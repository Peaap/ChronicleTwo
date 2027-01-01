#include "platform/gameplay_events.hpp"
#include "object/dun/chest_selection.hpp"
#include "object/world/actors.hpp"
#include "platform/gameplay_services.hpp"
#include "object/dun/spheda_attempt.hpp"
#include "dungeon_lab.hpp"
#include "object/dun/floor_snapshot.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <type_traits>
#include <vector>
#include "actionchara.hpp"
#include "vlgr_info.hpp"
#include "gamepad.hpp"
#include "map.hpp"
#include "mapload.hpp"
#include "sceneevent.hpp"
#include "gameutil.hpp"
#include "collision.hpp"
#include "campaign_save.hpp"
#include "platform/party_affinity.hpp"
#include "editmap.hpp"
#include "editanalyze.hpp"
#include "editparts.hpp"
#include "save_slots.hpp"
#include <nlohmann/json.hpp>
#include "automap.hpp"
#include "navigation.hpp"
#include "event_func.hpp"
#include "effscript.hpp"
#include "scene.hpp"
#include "cameracontrol.hpp"
#include "dng_event.hpp"
#include "dng_effect.hpp"
#include "dng_main.hpp"
#include "dng_object.hpp"
#include "gamedata.hpp"
#include "mainloop.hpp"
#include "mapparts.hpp"
#include "monster.hpp"
#include "platform/game_loop_state.hpp"
#include "platform/replay_timing.hpp"
#include "platform/paths.hpp"
#include "platform/native_60.hpp"
#include "pot.hpp"
#include "render/renderer.hpp"
#include "savedata.hpp"
#include "scenesnd.hpp"
#include "test_hooks.hpp"
#include "userdata.hpp"

void BindDungeonAreaParts();

namespace dc2::floor {
namespace {
struct Generation {
    int stage, floor;
    unsigned seed;
};
std::optional<Generation> generated, pending;
using Bytes = std::vector<unsigned char>;

// Only explicitly selected scalar fields are archived. No addresses, memory owners,
// script stacks or graphics handles may cross the scene lifetime boundary.
struct Fields {
    Bytes *output{};
    const Bytes *input{};
    size_t cursor{};
    template<class T> void operator()(T &v) {
        if constexpr (std::is_array_v<T>) {
            for (auto &element : v) (*this)(element);
        } else {
            static_assert(std::is_arithmetic_v<T> || std::is_enum_v<T> || std::is_same_v<T, ScriptVariable>);
            if (input) {
                std::memcpy(&v, input->data() + cursor, sizeof(v));
                cursor += sizeof(v);
            } else {
                const auto *p = reinterpret_cast<const unsigned char *>(&v);
                output->insert(output->end(), p, p + sizeof(v));
            }
        }
    }
    template<class A, class B, class... More>
    void operator()(A &a, B &b, More &... more) { (*this)(a); (*this)(b, more...); }

    void Key(CActionChara &actor, CHRINFO_KEY_SET *&key) {
        // Bind animations to the new model's key lists. No old motion pointers survive.
        int set = -1, index = -1;
        if (key && !input) {
            for (int s = 0; s < CHARA_MOTION_SET_MAX; ++s) {
                if (!actor.key_list[s]) continue;
                for (int i = 0; i < actor.key_num[s]; ++i) {
                    if (&actor.key_list[s][i] == key) {
                        set = s;
                        index = i;
                        break;
                    }
                }
            }
        }
        (*this)(set, index);
        if (input) {
            key = set >= 0 && set < CHARA_MOTION_SET_MAX && actor.key_list[set] &&
                  index >= 0 && index < actor.key_num[set] ? &actor.key_list[set][index] : nullptr;
        }
    }
    void Motion(CActionChara &actor) {
        Key(actor, actor.now_key);
        Key(actor, actor.posed_key);
        Key(actor, actor.next_key);
        (*this)(actor.frame, actor.frame_ratio, actor.step, actor.prev_frame, actor.blend, actor.blend_speed,
                actor.now_set, actor.prev_set, actor.next_set, actor.now_flags, actor.prev_flags,
                actor.next_flags, actor.motion_status, actor.velocity, actor.move_accel,
                actor.old_pos, actor.front_vec, actor.accele.accele, actor.accele.speed,
                actor.accele.move_speed, actor.add_vec, actor.add_speed, actor.add_decel, actor.add_time,
                actor.blow_vec, actor.blow_rate, actor.shot_wait, actor.muteki_time, actor.no_hit_time,
                actor.post_hit_fields, actor.damage_time, actor.stagger, actor.stagger_time);
    }

    template<class T> void Pose(T &actor) {
        float pos[4]{}, rotation[4]{};
        actor.GetPosition(pos);
        actor.GetRotation(rotation);
        // SetPosition and SetRotation consume xyz only. Inactive objects can
        // retain a zero homogeneous lane until their first real movement.
        pos[3] = 1.0f;
        rotation[3] = 0.0f;
        (*this)(pos, rotation);
        if (input) {
            actor.SetPosition(pos);
            actor.SetRotation(rotation);
        }
    }
};

enum Section { Grid, Loot, Enemies, Player, Camera, Events, Count };
constexpr const char *names[] = {"map", "loot", "monsters", "player", "camera", "events"};

Bytes Layout() {
    Bytes result;
    Fields put{&result};
    auto &d = *DngSaveDataDungeon;
    put(d.stage_id, d.floor_id[d.stage_id], AutoMapGen.grid_w, AutoMapGen.grid_h,
        AutoMapGen.cell_w, AutoMapGen.cell_d, AutoMapGen.room_num, AutoMapGen.door_room);
    for (auto &cell : AutoMapGen.GridCells()) {
        bool present = cell.parts != nullptr;
        put(cell.kind, cell.parts_no, cell.room_no, cell.road_link, cell.link, present);
    }
    return result;
}

bool Ready() {
    if (BTsubo.state == POT_STATE_HOLD || BTsubo.state == POT_STATE_FLY) return false;
    if (!PortDungeonFieldControl() || !DngSaveDataDungeon || !MainChara__2 || !ActiveMonster ||
        !TreasureBoxMan || !NowFloorInfoPtr || BattleAreaScene->boss_map ||
        DngSaveDataDungeon->stage_id < 0 || DngSaveDataDungeon->stage_id >= SAVE_DUNGEON_NUM) return false;
    return AutoMapGen.grid_w > 0 && AutoMapGen.grid_h > 0 &&
        AutoMapGen.GridCells().size() == size_t(AutoMapGen.grid_w) * AutoMapGen.grid_h;
}

void VisitLoot(Fields &field, auto &boxes, auto &nearBox, auto &drops) {
    for (auto &box : boxes) {
        field(box.state, box.flags, box.lid_open, box.item, box.num);
        field.Pose(box);
    }
    field(nearBox);
    for (auto &item : drops) {
        field(item.pos, item.velocity, item.draw_pos, item.tex_u, item.tex_v, item.tex_w, item.tex_h,
              item.width, item.height, item.fall_time, item.wait_time, item.angle, item.bob_height,
              item.get_delay, item.pull_speed, item.pull_accel, item.get_range, item.type, item.glow,
              item.exp, item.num, item.exp_param, item.item_no, item.can_get, item.wire_index,
              item.alpha, item.anim_frame, item.glow_phase, item.state);
    }
}

void Visit(Section section, Fields field) {
    switch (section) {
    case Grid:
        field(AutoMapGen.minimap_enable, BattleAreaScene->minimap_reveal);
        for (auto &cell : AutoMapGen.GridCells()) {
            field(cell.visible, cell.wall, cell.attr);
            if (cell.parts) field(cell.parts->minimap_tile, cell.parts->show, cell.parts->draw_off,
                                  cell.parts->move_flag, cell.parts->fixed_time);
        }
        break;
    case Loot:
        VisitLoot(field, TreasureBoxMan->box, TreasureBoxMan->near_box, PullItem);
        break;
    case Enemies:
        field(ActiveMonster->shared_script_vars);
        for (int i = 0; i < MONSTER_ACTIVE_MAX; ++i) {
            auto *m = ActiveMonster->GetActiveMonster(i);
            if (!m) continue;
            field(m->state, m->chara_kind, m->life, m->max_life, m->gate_key, m->drop_badge,
                  m->status.attr, m->status.poison_count, m->status.grey_time, m->status.slow_time,
                  m->script_vars, m->secondary_script_vars, m->reward_exp, m->reward_money,
                  m->place_pos, m->next_pos, m->next_rot, m->move_speed, m->rot_speed,
                  m->damage_time, m->dead_alpha, m->alpha, m->attrib, m->target_no);
            field.Motion(*m);
            field.Pose(*m);
            if (field.input && m->state == ACTIVE_MONSTER_LIVE) m->UpdatePosition();
        }
        break;
    case Player:
        {
            auto &battle = *GetBattleCharaInfo();
            field(battle.status_fraction, battle.monster_power_fraction, battle.poison_count, battle.regen_count);
        }
        field.Motion(*MainChara__2);
        field.Pose(*MainChara__2);
        if (field.input) MainChara__2->UpdatePosition();
        break;
    case Camera: {
        float pos[4]{}, ref[4]{}, next[4]{}, target[4]{};
        MainCamera.GetPos(pos);
        MainCamera.GetRef(ref);
        MainCamera.GetNextPos(next);
        MainCamera.GetNextRef(target);
        field(pos, ref, next, target, MainCamera.rot_back, MainCamera.rot_back_angle, MainCamera.dir_offset);
        if (field.input) {
            MainCamera.SetPos(pos);
            MainCamera.SetRef(ref);
            MainCamera.SetNextPos(next);
            MainCamera.SetNextRef(target);
            // Camera setters update xyz only. Preserve the captured homogeneous lanes too.
            MainCamera.pos[3] = pos[3];
            MainCamera.ref[3] = ref[3];
            MainCamera.next_pos[3] = next[3];
            MainCamera.next_ref[3] = target[3];
        }
        break;
    }
    case Events: {
        auto &b = *BattleAreaScene;
        auto &f = *NowFloorInfoPtr;
        field(b.floor_status, b.timer, b.battle_clear, b.weather, b.subject_counter, b.practice_actions,
              f.flag, f.kill_count, f.visit_count, f.fast_destroy_time, f.spheda_clear,
              GeoStone.flag, GeoStone.angle, GeoStone.anime, RandomCircle.pos, RandomCircle.active,
              RandomCircle.hit, AutoMapGen.healing_point.enable, AutoMapGen.healing_point.timer);
        field.Pose(GeoStone);
        field(BTsubo.state, BTsubo.position, BTsubo.velocity, BTsubo.gravity, BTsubo.hold_pos,
              BTsubo.prev_hold_pos, BTsubo.break_pos, BTsubo.fly_time);
        break;
    }
    default: break;
    }
}
} // namespace

struct Snapshot {
    Generation generation;
    std::string campaign_data;
    Bytes layout;
    std::array<Bytes, Count> parts;
    std::array<std::optional<int>, MONSTER_ACTIVE_MAX> roster;
    unsigned random;
};

void OnRoomSetup() {
    if (!DngSaveDataDungeon) return;
    const int stage = DngSaveDataDungeon->stage_id;
    if (stage < 0 || stage >= SAVE_DUNGEON_NUM) return;
    const int floor = DngSaveDataDungeon->floor_id[stage];
    // After the parent is resumed, the next ordinary floor uses normal entry saves.
    if (Tracking() && !pending && !HasParent()) ResetSession();
    if (pending && pending->stage == stage && pending->floor == floor) std::srand(pending->seed);
    pending.reset();
    generated = Generation{stage, floor, RandomState()};
}

void PrepareReturn(const Snapshot &snapshot, INIT_LOOP_ARG &next) {
    pending = snapshot.generation;
    next.map_no = pending->stage;
    next.floor_no = pending->floor;
    next.event_no = 1010;
}

std::shared_ptr<const Snapshot> Capture() {
    if (!Ready() || !generated || generated->stage != DngSaveDataDungeon->stage_id ||
        generated->floor != DngSaveDataDungeon->floor_id[generated->stage]) return {};
    auto state = std::make_shared<Snapshot>();
    state->generation = *generated;
    state->campaign_data = campaign::DungeonCheckpoint();
    state->random = RandomState();
    state->layout = Layout();
    for (int i = 0; i < MONSTER_ACTIVE_MAX; ++i) {
        auto *m = ActiveMonster->GetActiveMonster(i);
        if (m) state->roster[i] = m->monster_id;
    }
    for (int i = 0; i < Count; ++i) Visit(Section(i), Fields{&state->parts[i]});
    return state;
}

bool Matches(const Snapshot &snapshot) {
    const auto actual = Capture();
    if (!actual) return false;
    bool same = actual->random == snapshot.random && actual->layout == snapshot.layout &&
                actual->roster == snapshot.roster;
    if (actual->campaign_data != snapshot.campaign_data) {
        same = false;
        auto mismatch = std::mismatch(actual->campaign_data.begin(), actual->campaign_data.end(),
                                      snapshot.campaign_data.begin(), snapshot.campaign_data.end());
        size_t offset = mismatch.first - actual->campaign_data.begin();
        std::fprintf(stderr, "floor-snapshot mismatch campaign byte=%zu\n", offset);
    }
    for (int i = 0; i < Count; ++i) {
        if (actual->parts[i] != snapshot.parts[i]) {
            const auto &a = actual->parts[i], &b = snapshot.parts[i];
            auto diff = std::mismatch(a.begin(), a.end(), b.begin(), b.end());
            std::fprintf(stderr, "floor-snapshot mismatch %s byte=%zu\n", names[i], size_t(diff.first - a.begin()));
            same = false;
        }
    }
    return same;
}

bool Restore(const Snapshot &snapshot) {
    const auto fresh = Capture();
    if (!fresh || fresh->layout != snapshot.layout || fresh->roster != snapshot.roster) {
        std::fprintf(stderr, "floor-snapshot refused ready=%d layout=%d roster=%d\n", !!fresh,
                     fresh && fresh->layout == snapshot.layout, fresh && fresh->roster == snapshot.roster);
        return false;
    }
    // The layout fixes cell and tile counts. The roster fixes the exact set of actor slots.
    for (int i = 0; i < Count; ++i)
        if (fresh->parts[i].size() != snapshot.parts[i].size()) return false;
    auto apply = [](const Snapshot &state) {
        for (int i = 0; i < Count; ++i) Visit(Section(i), Fields{nullptr, &state.parts[i]});
        std::srand(state.random);
    };
    if (!campaign::RestoreDungeonCheckpoint(snapshot.campaign_data)) return false;
    apply(snapshot);
    if (Matches(snapshot)) return true;
    campaign::RestoreDungeonCheckpoint(fresh->campaign_data);
    apply(*fresh);
    return false;
}

namespace {
using Json = nlohmann::json;
std::shared_ptr<const Snapshot> parent;
std::shared_ptr<Snapshot> resume;
bool tracking = false;
bool failed = false;

// A key belongs to this visit. The two scenes share a campaign floor number,
// so the visit state, not the number, selects the generation and restore path.
enum class Route { Hidden, Key, Away, Spent };
constexpr int dungeonCount = 7;
int exitCell = -1;
static_assert(dungeonCount == SAVE_DUNGEON_NUM);

struct VisitState {
    Route route = Route::Hidden;
    bool legacyLayout = false;
    bool spawned = false;
    bool loadAway = false;
    Bytes inactive;
    int hero = 0;
    std::optional<std::array<float, 4>> gate;
};
VisitState visit;
bool buildingBack = false;

// Both layouts live for one floor. The scene owns one set of render and
// collision bindings, so inactive cells never own pointers into stack 2.
struct AreaLayout {
    std::vector<CAutoMapParts> cells;
    AUTOMAP_ROOM rooms[AUTOMAP_ROOM_MAX]{};
    int width{}, height{}, count{}, door{}, random{};
    void Store(bool keepBindings = false) {
        auto &g = AutoMapGen;
        width = g.grid_w;
        height = g.grid_h;
        count = g.room_num;
        door = g.door_room;
        random = g.random_map;
        std::copy_n(g.room, AUTOMAP_ROOM_MAX, rooms);
        const auto grid = g.GridCells();
        cells.assign(grid.begin(), grid.end());
        if (!keepBindings) {
            for (auto &cell : cells) {
                if (cell.parts) cell.wall = cell.parts->move_flag;
                cell.parts = nullptr;
            }
        }
    }
    void Bind() const {
        auto &g = AutoMapGen;
        g.grid_w = width;
        g.grid_h = height;
        g.room_num = count;
        g.door_room = door;
        g.random_map = random;
        std::copy_n(rooms, AUTOMAP_ROOM_MAX, g.room);
        std::copy(cells.begin(), cells.end(), g.GridCells().begin());
    }
};
struct Population {
    int refer, param, key;
    std::array<float, 4> position;
};
struct Area {
    AreaLayout layout;
    std::array<CTreasureBox, TREASURE_BOX_MAX> boxes{};
    std::array<CPullItem, DNG_PULL_ITEM_NUM> drops{};
    std::vector<Population> spawns;
    int reveal{}, stone{}, clear{};
    decltype(RandomCircle.active) circles{};
    CHealingPoint healing{};
    std::array<float,4> entry{};
    bool initialized{};
};
struct FloorAreas {
    Area main, back;
    int returnCell = -1;
};
std::unique_ptr<FloorAreas> areas;
int held = 0;
bool released = false;
bool gateAction = false;
bool cacheScript = false;
enum class Trial { None, Rush, Boss };
struct Encounter {
    const char *name;
    int event, stage, floor, target;
};
// Battle replay entries. Use the final form for multi-stage encounters.
constexpr Encounter bosses[] = {
    {"Halloween",21020,0,7,500}, {"Linda",21010,0,4,601},
    {"Butterfly",22030,1,15,501}, {"Memo Eater",23020,2,18,68},
    {"Gaspard and Fire",23030,2,23,510}, {"Puppet Shigura",24010,3,9,516},
    {"Jaming and Shingala",24020,3,20,522}, {"Death Ark",25010,4,16,517},
    {"Gaspard II",25020,4,22,512}, {"Monster Gaspard",25030,4,22,511},
    {"Trentos",26010,1,12,609}, {"Lapis Garter",26020,2,15,611},
    {"Sea Dragon",26030,3,14,612}, {"Inferno",26040,4,8,613},
    {"Sirus",26050,5,0,515}, {"Emperor Griffon",27010,5,27,617},
    {"Dream Spiral I",27020,5,27,603}, {"Dream Spiral II",27030,5,27,604},
    {"Dream Spiral III",27040,5,27,605}, {"Dream Spiral IV",27050,5,27,606},
    {"Dream Spiral V",27060,5,27,607}, {"Dark Element",27070,5,27,621},
    {"Metal Flotsam",28010,6,27,628}, {"Dark Genie",28020,6,38,629}
};
constexpr const char *tiers[] = {"Normal", "Hard", "Extreme"};
enum class Rule { Open, NoHealing, Melee, Ranged, Limited };
constexpr const char *rules[] = {"Open", "No healing", "Melee only", "Ranged only", "10 WHP budget"};
constexpr const char *medals[] = {"", "Bronze", "Silver", "Gold", "Platinum"};
struct TrialRun {
    Trial choice = Trial::None;
    Trial active = Trial::None;
    int elapsed = 0, result = 0, best = 0, feedback = 0, earned = 0;
    bool started = false, returning = false, cycling = false;
    int index = 0, tier = 0, bonus = 0;
    Rule rule = Rule::Open;
    std::string key;
    std::array<int, 4> replayWeapons{};
    float hp[2]{};
    float wear = 0;
    bool violation = false, entering = false, crest = false;
};
TrialRun trial;
constexpr int RushLimit = 60 * 60;
const Encounter &Boss() { return bosses[trial.index]; }
int Prize(Trial kind) {
    return (kind == Trial::Boss ? 750 : 300) * (1 + trial.tier) * (trial.rule == Rule::Open ? 2 : 3) / 2;
}
int Rank(int fields) {
    const int unit = trial.choice == Trial::Boss ? 45 * 60 : 15 * 60;
    return fields <= 0 ? 0 : fields <= unit ? 4 : fields <= 2*unit ? 3 : fields <= 3*unit ? 2 : 1;
}
bool Unlocked(const Encounter &b) {
    if (!DngSaveDataDungeon) return false;
    auto *f = DngSaveDataDungeon->GetFloorInfoPtr(b.stage, b.event == 26050 ? 1 : b.floor);
    // The final ending goes straight to credits, without a floor-clear save.
    if (b.event == 28020 && f && (f->flag & DNG_FLOOR_FLAG_OPEN)) return true;
    return f && (f->flag & DNG_FLOOR_FLAG_CLEAR);
}
bool NextBoss(int direction) {
    constexpr int count = int(std::size(bosses));
    for (int n = 1; n <= count; ++n) {
        const int i = (trial.index + n*direction + count) % count;
        if (Unlocked(bosses[i])) {
            trial.index = i;
            return true;
        }
    }
    return false;
}
void SelectRecord() {
    trial.key = trial.choice == Trial::Rush ? std::format("trial.rush.{}.{}", generated->stage, generated->floor)
        : Boss().event == 21020 ? "trial.halloween" : std::format("trial.boss.{}", Boss().event);
    if (trial.tier || trial.rule != Rule::Open)
        trial.key += std::format(".{}.{}", trial.tier, int(trial.rule));
    trial.best = campaign::TrialBest(trial.key);
    trial.crest = campaign::TrialBest(trial.key + ".crest") > 0;
}
bool Target(int id, bool final) {
    if (Boss().event == 27010 && !final) return id >= 615 && id <= 617;
    if (Boss().event == 27060 && id == 608) return true;
    if (Boss().event == 22030) return id >= 501 && id <= 508;
    return id == Boss().target;
}
bool Eligible() {
    if (dungeon_lab::active) return false;
    return generated && generated->stage >= 0 && generated->stage < dungeonCount &&
           generated->floor > 0 && !(AutoMapGen.gen_flag & AUTOMAP_GEN_FIXED_FLOOR) &&
           DngSaveDataDungeon && generated->stage == DngSaveDataDungeon->stage_id &&
           generated->floor == DngSaveDataDungeon->floor_id[generated->stage] && balance::Get().back_rooms &&
           BattleAreaScene && !BattleAreaScene->boss_map;
}

// Version 1 uses the Windows x64 scalar layout in Visit order. Bump this on any
// field/order/type change. The campaign slot checksum covers the whole extension.
std::string Encode(const Bytes &bytes) {
    static constexpr char digits[] = "0123456789abcdef";
    std::string out;
    out.reserve(bytes.size() * 2);
    for (auto b : bytes) {
        out += digits[b >> 4];
        out += digits[b & 15];
    }
    return out;
}
Bytes Decode(const Json &value) {
    const auto &text = value.get_ref<const std::string &>();
    if (text.empty() || text.size() % 2 || text.size() > 8 * 1024 * 1024) throw std::invalid_argument("size");
    auto nibble = [](char c) {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        throw std::invalid_argument("hex");
    };
    Bytes result(text.size()/2);
    for (size_t i = 0; i < result.size(); ++i)
        result[i] = (nibble(text[2*i]) << 4) | nibble(text[2*i+1]);
    return result;
}
Json Pack(const Snapshot &s) {
    Json result = {{"stage", s.generation.stage}, {"floor", s.generation.floor},
                   {"seed", s.generation.seed}, {"random", s.random}, {"layout", Encode(s.layout)}};
    for (auto id : s.roster) result["roster"].push_back(id ? Json(*id) : Json(nullptr));
    for (int i = 0; i < Count; ++i) result[names[i]] = Encode(s.parts[i]);
    return result;
}
std::shared_ptr<Snapshot> Unpack(const Json &j) {
    auto s = std::make_shared<Snapshot>();
    auto number = [&](const char *key) {
        const auto &n = j.at(key);
        if (!n.is_number_unsigned() || n > UINT32_MAX) throw std::invalid_argument(key);
        return n.get<unsigned>();
    };
    s->generation = {int(number("stage")), int(number("floor")), number("seed")};
    if (!GetSaveData()->save_dungeon.GetFloorInfoPtr(s->generation.stage, s->generation.floor))
        throw std::invalid_argument("floor");
    s->random = number("random");
    s->layout = Decode(j.at("layout"));
    const auto &ids = j.at("roster");
    if (!ids.is_array() || ids.size() != s->roster.size()) throw std::invalid_argument("roster");
    for (size_t i = 0; i < ids.size(); ++i) {
        if (ids[i].is_null()) continue;
        if (!ids[i].is_number_integer() || ids[i] < INT_MIN || ids[i] > INT_MAX)
            throw std::invalid_argument("id");
        s->roster[i] = ids[i].get<int>();
    }
    for (int i = 0; i < Count; ++i) s->parts[i] = Decode(j.at(names[i]));
    return s;
}
} // namespace

void ResetSession() {
    gateAction = false;
    exitCell = -1;
    areas.reset();
    parent.reset();
    resume.reset();
    pending.reset();
    generated.reset();
    visit = {};
    trial = {};
    cacheScript = false;
    held = 0;
    released = false;
    tracking = failed = false;
}
bool Tracking() { return tracking; }
bool HasParent() { return bool(parent); }

bool SuspendParent() {
    if (parent || resume || failed) return false;
    parent = Capture();
    if (!parent) return false;
    tracking = true;
    return true;
}
bool ReturnToParent(INIT_LOOP_ARG &next) {
    if (!Ready() || !parent || resume || failed) return false;
    auto merged = campaign::WithExcursionRewards(parent->campaign_data);
    if (merged.empty()) return false;
    resume = std::make_shared<Snapshot>(*parent);
    resume->campaign_data = std::move(merged);
    PrepareReturn(*resume, next);
    return true;
}
// Only explicit disk saves serialize the inactive side. Travel uses the live pair.
static void InactiveFields(Area &a, Fields field) {
    int nearBox = -1;
    VisitLoot(field, a.boxes, nearBox, a.drops);
    field(a.reveal, a.stone, a.clear, a.circles, a.healing.enable, a.healing.timer);
    for (auto &cell : a.layout.cells) field(cell.visible, cell.wall, cell.attr);
    for (auto &spawn : a.spawns) field(spawn.key);
}

static bool SwitchSide();

bool WriteSession(std::string &progress) {
    // A chest script changes the lid and inventory on different updates.
    // Never persist an intermediate state, or a scene still in transit.
    if (pending || resume || failed || (BackFloor() && BattleAreaScene && BattleAreaScene->script.running)) return false;
    auto active = Capture();
    if (!active) return false;
    auto data = Json::parse(progress);
    auto &j = data["dungeonSnapshot"];
    j = {{"version", 1}, {"active", Pack(*active)}};
    if (visit.route != Route::Hidden || tracking)
        j["backFloor"] = {{"route", int(visit.route)}, {"tileGate", !visit.legacyLayout},
                          {"spawned", visit.spawned}, {"hero", visit.hero}, {"keyStage", active->generation.stage}};
    if (visit.route == Route::Key && visit.gate) j["backFloor"]["gate"] = *visit.gate;
    if (areas && areas->back.initialized && !parent) {
        Bytes inactive;
        InactiveFields(BackFloor() ? areas->main : areas->back, Fields{&inactive});
        j["backFloor"]["inactiveV1"] = Encode(inactive);
        j["backFloor"]["gate"] = areas->main.entry;
    } else if (BackFloor() && !parent) return false;
    if (parent) {
        j["parent"] = Pack(*parent);
        j["parent"]["checkpoint"] = parent->campaign_data;
    }
    progress = data.dump();
    return true;
}
bool ReadSession(std::string &progress, int stage, int floor) {
    try {
        auto data = Json::parse(progress);
        if (!data.contains("dungeonSnapshot")) { ResetSession(); return true; }
        auto &j = data.at("dungeonSnapshot");
        if (!j.at("version").is_number_integer() || j.at("version") != 1) return false;
        auto active = Unpack(j.at("active"));
        if (active->generation.stage != stage || active->generation.floor != floor) return false;
        std::shared_ptr<Snapshot> suspended;
        if (j.contains("parent")) {
            suspended = Unpack(j.at("parent"));
            suspended->campaign_data = j.at("parent").at("checkpoint").get<std::string>();
            auto check = std::make_unique<SaveDocument>();
            if (SaveJsonRead(suspended->campaign_data, *check) != SaveJsonError::None ||
                check->image.program_loop_no != LOOP_DUNGEON ||
                check->image.dungeon_no != suspended->generation.stage ||
                check->image.floor_id != suspended->generation.floor) return false;
        }
        VisitState saved;
        if (j.contains("wood") || j.contains("backFloor")) {
            const bool legacy = j.contains("wood");
            const auto &w = j.at(legacy ? "wood" : "backFloor");
            if (legacy ? (stage != 1 || floor != 4 || j.contains("backFloor")) : w.at("keyStage") != stage) return false;
            if (w.contains("gate")) {
                if (!w.at("gate").is_array() || w.at("gate").size() != 4) return false;
                saved.gate = w.at("gate").get<std::array<float, 4>>();
                for (float value : *saved.gate) if (!std::isfinite(value)) return false;
                if (saved.gate->back() != 1.f) return false;
            }
            int state = w.at("route").get<int>();
            saved.legacyLayout = !w.value("tileGate", false);
            saved.hero = w.at("hero").get<int>();
            saved.spawned = w.at("spawned").get<bool>();
            if (w.contains("inactiveV1")) {
                if (suspended || !saved.gate || (state != int(Route::Away) && state != int(Route::Key))) return false;
                saved.inactive = Decode(w.at("inactiveV1"));
                saved.loadAway = state == int(Route::Away);
                state = int(Route::Key); // Generate the main side first, including its original spawn points.
            }
            if (stage < 0 || stage >= dungeonCount || floor <= 0 || (saved.gate && state != int(Route::Key)) || state < 0 || state > int(Route::Spent) ||
                (state == int(Route::Away)) != bool(suspended) ||
                (saved.hero != USER_CHARA_MAX && saved.hero != USER_CHARA_MONICA) ||
                (suspended && (suspended->generation.stage != stage || suspended->generation.floor != floor)))
                return false;
            saved.route = Route(state);
        }
        data.erase("dungeonSnapshot");
        progress = data.dump();
        ResetSession();
        tracking = true;
        visit = saved;
        resume = std::move(active);
        pending = resume->generation;
        parent = std::move(suspended);
        return true;
    } catch (const std::exception &) { return false; }
}
void BindLoadedCampaign() {
    if (resume) resume->campaign_data = campaign::DungeonCheckpoint();
}
void ResumeStep() {
    if (!resume || failed || pending || !Ready()) return;
    if (!visit.inactive.empty()) {
        // Build both rosters from the floor seed before applying saved scalar fields.
        if (!SwitchSide() || (!visit.loadAway && !SwitchSide())) {
            failed = true;
            std::fprintf(stderr, "floor-snapshot FAIL missing side layout\n");
            return;
        }
        auto &inactive = visit.loadAway ? areas->main : areas->back;
        Bytes check;
        InactiveFields(inactive, Fields{&check});
        if (check.size() != visit.inactive.size()) {
            failed = true;
            std::fprintf(stderr, "floor-snapshot FAIL incompatible inactive area\n");
            return;
        }
        InactiveFields(inactive, Fields{nullptr, &visit.inactive});
        visit.inactive.clear();
        visit.loadAway = false;
    }
    if (!Restore(*resume)) {
        failed = true;
        std::fprintf(stderr, "floor-snapshot FAIL incompatible scene, snapshot writes disabled\n");
        return;
    }
    std::fprintf(stderr, "floor-snapshot resumed stage=%d floor=%d matched=1 campaign=1 rng=1\n",
                 resume->generation.stage, resume->generation.floor);
    if (!BackFloor() && parent && parent->generation.stage == resume->generation.stage &&
        parent->generation.floor == resume->generation.floor) parent.reset();
    resume.reset();
}

bool BuildingBackArea() { return buildingBack; }

void PrepareAreas() {
    areas.reset();
    if (!Eligible() || parent || InTrial() || AutoMapGen.GridCells().empty() || (exitCell < 0 && !visit.legacyLayout)) return;
    auto pair = std::make_unique<FloorAreas>();
    auto &g = AutoMapGen;
    pair->main.layout.Store(true);
    const auto rng = RandomState();
    const auto places = g.place_parts_num;
    const auto mini = g.minimap_enable;
    const auto navi = g.navi_enable;
    buildingBack = true;
    std::srand(generated->seed ^ 0x5a5au);
    g.Build();
    buildingBack = false;
    if (g.minimap_enable && !g.GridCells().empty()) pair->back.layout.Store();
    pair->main.layout.Bind();
    g.place_parts_num = places;
    g.minimap_enable = mini;
    g.navi_enable = navi;
    std::srand(rng);
    const auto &cells = pair->back.layout.cells;
    for (int i = 0; i < int(cells.size()); ++i) {
        if (cells[i].parts_no >= 32 && cells[i].parts_no < 36) {
            pair->returnCell = i;
            areas = std::move(pair);
            break;
        }
    }
}

bool InTrial() { return trial.active != Trial::None; }
bool SelectingTrial() { return AtTrialGate() && trial.choice != Trial::None; }
int TrialTier() { return InTrial() ? trial.tier : 0; }
int TrialEvent(int event) {
    if (trial.active == Trial::Boss && Boss().event == 27010 && (event == 500 || event == 501))
        return event + 28500; // Skip the campaign flashback maps, spawn the next form here.
    return event;
}
bool RedirectTrialExit(INIT_LOOP_ARG &next) {
    if (!InTrial() || trial.returning || !parent) return false;
    if (trial.entering) {
        trial.entering = false;
        return false;
    }
    // Unexpected story transitions, escapes and game-over all forfeit the run.
    trial.result = 0;
    trial.returning = true;
    resume = std::make_shared<Snapshot>(*parent);
    PrepareReturn(*resume, next);
    return true;
}
bool TrialLoadoutLocked() {
    // Some battle viewer scripts grant equipment before the map load, others after it.
    return trial.active == Trial::Boss && !trial.started && !trial.returning;
}
void TrialWeaponUse(int slot, float wear) {
    if (!InTrial() || !trial.started || trial.returning) return;
    trial.wear += std::max(0.f, wear);
    trial.violation |= (trial.rule == Rule::Melee && slot != 0) ||
                       (trial.rule == Rule::Ranged && slot != 1) ||
                       (trial.rule == Rule::Limited && trial.wear > 10.f);
}
bool AtTrialGate() { return false; }
bool BackFloor() { return visit.route == Route::Away && trial.active != Trial::Boss; }

void FinishTrialExit() {
    if (!trial.returning || !resume) return;
    trial.bonus = Rank(trial.result) * (1 + trial.tier + int(trial.rule != Rule::Open));
    trial.crest |= trial.tier == 2 && trial.rule != Rule::Open && Rank(trial.result) == 4;
    if (!campaign::RestoreTrial(resume->campaign_data, trial.key, trial.result, trial.earned, trial.crest,
                                visit.hero, trial.bonus)) failed = true;
    trial.feedback = 180;
    trial.best = trial.result && (!trial.best || trial.result < trial.best) ? trial.result : trial.best;
    trial.active = Trial::None;
    trial.returning = false;
    visit.route = Route::Key;
    held = 0;
    released = false;
}
int BackPreset(int choice, int floor, int count) {
    if (buildingBack && count > 1) return (choice + 1) % count;
    if (!BackFloor() || !parent || count < 2) return choice;
    // Reproduce the parent preset selection without advancing the bonus scene RNG.
    const auto state = RandomState();
    std::srand(parent->generation.seed);
    const int original = floor >= 19 ? iRand(10) : (floor == 5 || floor == 11) ? 0 : iRand(19) + 1;
    std::srand(state);
    return choice == original ? (choice + 1) % count : choice;
}

void LeaveDungeon(bool nextDungeon) {
    // Only a deliberate excursion, trial or load spans two dungeon loops.
    if (nextDungeon && (pending || resume || InTrial() || parent)) return;
    ResetSession();
}

void MonsterDefeated() {
    if (visit.route != Route::Hidden || !areas || !Eligible() || resume || failed ||
        replay_timing::Scenario() == "floor-roundtrip") return;
    tracking = true;
}

// Exercise the actual floor generator, not a copy of its rules. The route
// check follows the same two-sided wall bits as UpdateNaviMap.
static std::vector<int> RouteDistances(int start, CMap *templates = nullptr) {
    auto cells = AutoMapGen.GridCells();
    const int w = AutoMapGen.grid_w;
    std::vector<int> distance(cells.size(), -1);
    if (w <= 0 || start < 0 || start >= int(cells.size())) return distance;
    // Before placement only the model templates exist. During replay use
    // the instantiated cells, including any changes to their walls.
    std::vector<unsigned> walls;
    walls.reserve(cells.size());
    for (const auto &cell : cells) {
        if (!templates) walls.push_back(cell.parts ? cell.wall : 15);
        else {
            auto *part = cell.parts_no < 0 ? nullptr : templates->GetParts(PartsInfoData[cell.parts_no].name);
            walls.push_back(part ? part->move_flag : 15);
        }
    }
    std::vector<int> queue{start};
    distance[start] = 0;
    for (size_t i = 0; i < queue.size(); ++i) {
        int at = queue[i];
        navigation::Neighbors(at, w, int(cells.size()), [&](int n) { return walls[n]; }, [&](int next) {
            if (distance[next] >= 0) return;
            distance[next] = distance[at] + 1;
            queue.push_back(next);
        });
    }
    return distance;
}

bool GeneratedRoutes(int expected) {
    const auto cells = AutoMapGen.GridCells();
    int start = -1;
    for (int i = 0; i < int(cells.size()); ++i)
        if (cells[i].parts_no >= 32 && cells[i].parts_no < 36)
            start = i;
    auto *map = DngMainScene->GetMap(0);
    if (!map || start < 0)
        return false;
    const auto steps = RouteDistances(start, map);
    int exits = 0;
    for (int i = 0; i < int(cells.size()); ++i) {
        const int part = cells[i].parts_no;
        if (part < 36 || part >= 52)
            continue;
        if (steps[i] < 1)
            return false;
        exits |= 1 << ((part - 36) / 4);
    }
    return exits == expected && exits != 0;
}

// Reserve an unused terminus after the normal routes have been assigned.
// way28..31 and way36..39 have matching orientations. Preset maps without
// a spare terminus get a one-cell spur from a matching road junction.
void InstallBackExit() {
    exitCell = -1;
    if (!Eligible() || parent || visit.legacyLayout || InTrial() ||
        replay_timing::Scenario() == "floor-roundtrip") return;
    auto &g = AutoMapGen;
    auto cells = g.GridCells();
    auto place = [&](int index, int part) {
        auto &cell = cells[index];
        cell.parts_no = part;
        cell.kind = PartsInfoData[part].kind;
        cell.link = PartsInfoData[part].link;
        cell.attr = 0;
    };
    constexpr int firstExit = AUTOMAP_PARTS_DEAD_END + 8;
    auto *map = DngMainScene->GetMap(0);
    if (!map) return;
    int start = -1;
    for (int i = 0; i < int(cells.size()); ++i)
        if (cells[i].parts_no >= 32 && cells[i].parts_no < 36) start = i;
    if (start < 0) return;
    const auto steps = RouteDistances(start, map);
    struct Branch { int dx, dz, out, in; };
    // Offset from the approach tile to way36, 37, 38 or 39 respectively.
    constexpr Branch branches[] = {{0,-1,AUTOMAP_WALL_NEG_Z,AUTOMAP_WALL_POS_Z},
                                   {1,0,AUTOMAP_WALL_POS_X,AUTOMAP_WALL_NEG_X},
                                   {0,1,AUTOMAP_WALL_POS_Z,AUTOMAP_WALL_NEG_Z},
                                   {-1,0,AUTOMAP_WALL_NEG_X,AUTOMAP_WALL_POS_X}};
    auto walls = [&](int part) {
        auto *model = part < 0 ? nullptr : map->GetParts(PartsInfoData[part].name);
        return model ? int(model->move_flag & 15) : 15;
    };
    for (int i = 0; i < int(cells.size()); ++i) {
        const auto &cell = cells[i];
        const int dir = cell.parts_no - AUTOMAP_PARTS_DEAD_END;
        if (dir < 0 || dir >= 4 || cell.attr & AUTOMAP_ATTR_HIDE || steps[i] < 1) continue;
        auto [dx, dz, out, in] = branches[dir];
        int x = i % g.grid_w - dx, z = i / g.grid_w - dz;
        if (x < 0 || z < 0 || x >= g.grid_w || z >= g.grid_h) continue;
        int approach = z * g.grid_w + x;
        if (steps[approach] >= steps[i] || steps[approach] < 0 || (walls(cells[approach].parts_no) & out) ||
            (walls(firstExit + dir) & in) || walls(firstExit + dir) != walls(cell.parts_no)) continue;
        place(i, firstExit + dir);
        exitCell = i;
        return;
    }
    // Canyon presets use different openings than the generic link table.
    // Only replace a road if the new model retains every original opening.
    for (int i = 0; i < int(cells.size()); ++i) {
        const auto &cell = cells[i];
        if (cell.parts_no < 0 || cell.parts_no >= 28 || cell.attr & AUTOMAP_ATTR_HIDE || steps[i] < 0) continue;
        const int old = walls(cell.parts_no);
        for (int dir = 0; dir < 4; ++dir) {
            auto [dx, dz, out, in] = branches[dir];
            int x = i % g.grid_w + dx, z = i / g.grid_w + dz;
            if (x < 0 || z < 0 || x >= g.grid_w || z >= g.grid_h || !(old & out)) continue;
            int target = z * g.grid_w + x;
            if (cells[target].parts_no != -1 || (walls(firstExit + dir) & in)) continue;
            for (int junction = 20; junction < 24; ++junction) {
                if (walls(junction) != (old & ~out)) continue;
                place(i, junction);
                place(target, firstExit + dir);
                exitCell = target;
                return;
            }
        }
    }
}

static CMapParts *ExitPart() {
    if (!areas) return nullptr;
    const int index = BackFloor() ? areas->returnCell : exitCell;
    auto grid = AutoMapGen.GridCells();
    return index >= 0 && index < int(grid.size()) ? grid[index].parts : nullptr;
}

bool IsBackExit(const CMapParts *part) { return part && part == ExitPart(); }

bool IsBackExitEvent(int part) {
    auto *tile = ExitPart();
    auto *map = tile ? DngMainScene->GetMap(DngMainScene->active_map) : nullptr;
    return map && part >= 0 && map->ConvertParts(tile) == part;
}

bool HasBackGate() { return areas && !BackFloor() && ExitPart(); }

bool GateLocked() { return visit.route == Route::Hidden; }

bool NearEntrance() {
    if (dc2::sphida::revisiting) return false;
    if (!MainChara__2) return false;
    if (parent && BackFloor()) return true;
    auto *tile = ExitPart();
    if (!tile) return false;
    float pos[4]{}, gate[4]{};
    MainChara__2->GetPosition(pos);
    tile->GetPosition(gate);
    return std::abs(pos[0] - gate[0]) <= AutoMapGen.cell_w * .5f &&
           std::abs(pos[2] - gate[2]) <= AutoMapGen.cell_d * .5f;
}

static const char *BackRoomKey() {
    auto *name = GetItemMessage(ITEM_ID_BACK_ROOM_KEY);
    return name && *name ? name : "Back Room Key";
}

// The normal chest script can pay out partially. Only start it when the whole
// cache fits in the main bag, including existing stacks and the ownership cap.
bool CacheBlocked() {
    if (!BackFloor() || !visit.spawned || !TreasureBoxMan) return false;
    const auto &box = TreasureBoxMan->box[0];
    return box.state == TREASURE_BOX_STATE_UNOPENED &&
           CheckGetItemLimmitOver(box.item[0], box.num[0]) < box.num[0];
}

void OnScriptStart(int event) {
    campaign::OnDungeonEvent(event);
    // EventScriptSetup clears event_no immediately after it starts the script.
    cacheScript = event == DNG_EVENT_TREASURE_BOX && BackFloor() && visit.spawned &&
                  TreasureBoxMan && TreasureBoxMan->near_box == 0;
}

int GrantCache(int item, int count) {
    if (!cacheScript || !BackFloor() || !visit.spawned || !TreasureBoxMan) return -1;
    auto &box = TreasureBoxMan->box[0];
    if (item != box.item[0]) return -1;
    // Commit the inventory and the claim on the same game-thread update.
    // A repeated event cannot pay an opened chest, even after a reload.
    if (!UnclaimedCache() || count <= 0 || count != box.num[0] || CacheBlocked()) return 0;
    if (!DngUserData || !dc2::gameplay::GrantReward(*DngUserData, item, count)) return 0;
    box.state = 2;
    dc2::events::Publish({.kind = dc2::events::Kind::BackRoomClaimed, .amount = double(count), .item = item});
    return count;
}

bool ClaimedCache() {
    return BackFloor() && visit.spawned && !resume && !pending && !failed && Ready() &&
           !BattleAreaScene->script.running && TreasureBoxMan->box[0].state != TREASURE_BOX_STATE_UNOPENED;
}

bool UnclaimedCache() {
    return BackFloor() && visit.spawned && TreasureBoxMan &&
           TreasureBoxMan->box[0].state == TREASURE_BOX_STATE_UNOPENED;
}

std::string BackNotice() {
    if (!Ready() || !areas || resume || failed || BattleAreaScene->script.running) return {};
    if (!BackFloor()) {
        if (!NearEntrance()) return {};
        return GateLocked() ? std::string("Back room  /  Requires ") + BackRoomKey() : "Back room";
    }
    if (ClaimedCache()) return "Back floor  /  Treasure collected";
    if (CacheBlocked()) return "Make room for the full reward";
    if (UnclaimedCache()) return "Back floor  /  Treasure available";
    return std::format("Back floor  /  {} guards left", ActiveMonster->GetMonsterNum(-1.f));
}

static void SpawnCache() {
    // Roll from the visit seed only. Waiting, reloading and combat RNG cannot reroll it.
    struct Pool {
        int crystals[4], gems[3], weapons[4]; // Max melee, gun, Monica sword, bangle
    };
    static constexpr Pool pools[] = {
        {{177, 180, 183, 184}, {186, 187, 188}, { 2, 24, 42, 92}}, // Channel
        {{178, 181, 183, 179}, {190, 193, 196}, { 2, 25, 46, 93}}, // Wood
        {{181, 177, 180, 184}, {196, 197, 187}, { 3, 26, 54, 94}}, // Canyon
        {{176, 182, 179, 183}, {188, 191, 194}, { 6, 28, 52, 95}}, // Cave
        {{175, 180, 178, 183}, {186, 192, 196}, { 4, 29, 58, 97}}, // Gundor
        {{177, 179, 181, 184}, {189, 195, 191}, { 7, 27, 64, 98}}, // Palace
        {{175, 176, 182, 184}, {189, 192, 194}, { 8, 30, 59, 96}}, // Mine
    };
    static_assert(std::size(pools) == dungeonCount);
    const int stage = generated->stage;
    const auto &pool = pools[stage];
    // Mix the entire seed before taking percentages. The previous linear roll
    // clustered consecutive seeds into just two categories.
    unsigned bits = generated->seed ^ ((stage + 1u) * 0x9e3779b9u) ^ (generated->floor * 0x85ebca6bu);
    bits ^= bits >> 16;
    bits *= 0x7feb352du;
    bits ^= bits >> 15;
    bits *= 0x846ca68bu;
    bits ^= bits >> 16;
    const unsigned roll = bits % 100;
    const unsigned index = bits / 100;
    const int tier = std::clamp(std::max(stage + 1, GetGameChapter(GetSaveData()->game_progress)) / 3, 0, 2);
    constexpr int supplies[] = {ITEM_ID_MELEE_REPAIR, ITEM_ID_GUN_REPAIR, ITEM_ID_MAGIC_REPAIR};
    const int item = roll < 40 ? pool.crystals[index % 4] :
                     roll < 60 ? supplies[index % 3] :
                     roll < 80 ? pool.gems[index % 3] : pool.weapons[index % 4];
    const int amount = roll < 60 ? 3 + tier : 1;
    float pos[4]{}, rot[4]{};
    MainChara__2->GetPosition(pos);
    MainChara__2->GetRotation(rot);
    pos[0] += 20 * std::sin(rot[1]);
    pos[2] += 20 * std::cos(rot[1]);
    TreasureBoxMan->PutTreasureBox(0, pos, rot[1], 1, item, amount, -1, 0);
    visit.spawned = true;
}

static bool Preview(const char *name);

// Headless fixture uses regular field inputs for entry/return and the chest script for payout.
static bool FindLanding(std::array<float, 4> &entry);

static bool TestExit(CMapParts *part, int number, CSceneEventData &data) {
    auto &points = part->func_point_mngr;
    points.GetStart(FUNC_POINT_EVENT);
    while (auto *point = points.Get()) {
        if (point->event.point_no != number) continue;
        sceVu0FMATRIX matrix;
        point->frame.SetReference(&part->frame);
        point->frame.GetLWMatrix(matrix);
        point->frame.DeleteReference();
        for (int check : {MAP_EVENT_CHECK_ACTION, MAP_EVENT_CHECK_ITEM}) {
            data = {};
            if (!DngMainScene->GetMapEvent(matrix[3], check, &data) || data.event.point_no != number ||
                DngMainScene->GetMap(DngMainScene->active_map)->ConvertParts(part) != data.map_event.parts_no ||
                IsBackExitEvent(data.map_event.parts_no)) return false;
        }
        return true;
    }
    return false;
}

static void UnlockWithBackRoomKey() {
    // Keep the optional key for revisits until normal floor cleanup.
    if (GateLocked() && generated && DngUserData && Ready() &&
        GetUserItemHaveNum(ITEM_ID_BACK_ROOM_KEY) > 0) {
        visit.route = Route::Key;
        tracking = true;
    }
}

// Some Canyon bridges split the monster navigation grid. Check for
// continuous player ground across a split using live collision geometry.
static bool ProbeCanyonPath(int start, int goal) {
    auto &g = AutoMapGen;
    auto *map = DngMainScene->GetMap(DngMainScene->active_map);
    const auto cells = g.GridCells();
    constexpr int samples = 21;
    const int width = g.grid_w*samples, height = g.grid_h*samples;
    auto center = [&](int i) {
        return (i/g.grid_w*samples + samples/2)*width + i%g.grid_w*samples + samples/2;
    };
    std::vector<float> ground(width*height, -99999.f);
    std::vector<unsigned char> seen(width*height);
    auto sample = [&](int i) {
        const int x = i%width, z = i/width;
        if (!cells[z/samples*g.grid_w+x/samples].parts) return false;
        float from[4] = {(x-samples/2)*g.cell_w/samples, 500.f, (z-samples/2)*g.cell_d/samples, 1.f};
        float to[4] = {from[0], -500.f, from[2], 1.f};
        mgVu0FBOX bounds{};
        for (int j : {0,1,2}) {
            bounds.min[j] = to[j]-2.f;
            bounds.max[j] = from[j]+2.f;
        }
        bounds.min[3] = bounds.max[3] = 1.f;
        CCPoly polys[128];
        int hits[32];
        float points[32][4];
        int count = map->GetColPoly(polys, bounds, 128);
        int n = CheckHits(polys, count, from, to, 32, hits, points, 0, 1);
        for (int j = 0; j < n; ++j) {
            if (std::abs(polys[hits[j]].normal[1]) < .7f) continue;
            if (std::abs(points[j][1]) < std::abs(ground[i])) ground[i] = points[j][1];
        }
        return ground[i] > -500.f;
    };
    auto clear = [&](int i, int j) {
        float a[4] = {(i%width-samples/2)*g.cell_w/samples, ground[i]+12.f,
                      (i/width-samples/2)*g.cell_d/samples, 1.f};
        float b[4] = {(j%width-samples/2)*g.cell_w/samples, ground[j]+12.f,
                      (j/width-samples/2)*g.cell_d/samples, 1.f};
        mgVu0FBOX box{};
        for (int k : {0,1,2}) {
            box.min[k] = std::min(a[k],b[k])-2.f;
            box.max[k] = std::max(a[k],b[k])+2.f;
        }
        box.min[3] = box.max[3] = 1.f;
        CCPoly polys[128];
        int count = map->GetColPoly(polys, box, 128);
        int hits[1];
        float points[1][4];
        return !CheckHits(polys, count, a, b, 1, hits, points, 0, 1) &&
               !CheckHits(polys, count, b, a, 1, hits, points, 0, 1);
    };
    std::vector<int> path{center(start)};
    if (!sample(path.front())) return false;
    seen[path.front()] = 2;
    // Stop on the approach to the locked exit, before the door collider.
    const auto link = cells[goal].link;
    const int dx = (link == AUTOMAP_LINK_POS_X) - (link == AUTOMAP_LINK_NEG_X);
    const int dz = (link == AUTOMAP_LINK_POS_Z) - (link == AUTOMAP_LINK_NEG_Z);
    for (size_t k = 0; k < path.size(); ++k) {
        int i = path[k];
        if (i == center(goal) + (dx + dz*width)*(samples/3)) {
            std::fprintf(stderr, "Canyon ground connected samples=%zu\n", path.size());
            return true;
        }
        for (int j : {i-1,i+1,i-width,i+width}) {
            if (j < 0 || j >= width*height || std::abs(j%width-i%width)>1 || seen[j]==2) continue;
            if (!seen[j]) seen[j] = sample(j) ? 1 : 2;
            if (seen[j]==2 || std::abs(ground[i]-ground[j]) > 14.f || !clear(i,j)) continue;
            seen[j] = 2;
            path.push_back(j);
        }
    }
    std::fprintf(stderr, "Canyon ground disconnected samples=%zu\n", path.size());
    return false;
}

static void RouteReplay() {
    auto &g = AutoMapGen;
    const int stage = generated->stage, floor = generated->floor;
    const int expected = BattleAreaScene->floor_manager.GetDngMapNextRoot(floor);
    auto report = [&](const char *result, int value = 0) {
        std::fprintf(stderr, "route-check %d %d %u %s exit=%d mask=%d value=%d\n",
                     stage, floor, generated->seed, result, exitCell, expected, value);
    };
    if (!Eligible()) return report("EXCLUDED", g.gen_flag);
    if (!areas || !ExitPart()) return report("NO_SIDE");
    auto cells = g.GridCells();
    int start = -1;
    for (int i = 0; i < int(cells.size()); ++i)
        if (cells[i].parts_no >= 32 && cells[i].parts_no < 36) start = i;
    if (start < 0) return report("NO_START");
    const auto layout = Layout();
    int distance = -1;
    CSceneEventData event{};
    for (int pass = 0; pass < 2; ++pass) {
        auto steps = RouteDistances(start);
        distance = steps[exitCell];
        if (distance < 1) return report("UNREACHABLE_SIDE", pass);
        int mask = 0;
        for (int i = 0; i < int(cells.size()); ++i) {
            auto &cell = cells[i];
            if (i == exitCell || cell.parts_no < 36 || cell.parts_no >= 52) continue;
            const int route = (cell.parts_no - 36) / 4;
            if (steps[i] < 1 && !(stage == 2 && ProbeCanyonPath(start, i))) return report("UNREACHABLE_NORMAL", i);
            if (!cell.parts || !TestExit(cell.parts, 300 + route*10, event))
                return report("BAD_EVENT", cell.parts_no);
            mask |= 1 << route;
        }
        if (!mask || mask != expected) return report("BAD_MASK", mask);
        const int key = ITEM_ID_BACK_ROOM_KEY;
        if (!pass) {
            std::array<float,4> landing{};
            if (!FindLanding(landing)) return report("NO_GROUND");
            MainChara__2->SetPosition(landing.data());
            MainChara__2->UpdatePosition();
            if (!GateLocked() || !NearEntrance() || GetUserItemHaveNum(key)) return report("BAD_LOCK");
            DngUserData->GetItem(key, 1);
            if (!GetUserItemHaveNum(key)) return report("NO_KEY");
            UnlockWithBackRoomKey();
            if (GateLocked()) return report("KEY_REJECTED");
            visit.hero = DngUserData->active_chr_no;
            visit.gate = landing;
            if (!SwitchSide() || !NearEntrance()) return report("BAD_ENTRY");
            if (!SwitchSide() || !NearEntrance() || Layout() != layout) return report("BAD_RETURN");
        } else {
            if (!GetUserItemHaveNum(key)) return report("LOST_KEY");
            DngMainScene->RunEvent(event.event.point_no, &event);
            if (!DngMainScene->event_run || DngMainScene->event_no != event.event.point_no)
                return report("NO_DISPATCH");
        }
    }
    report("PASS", distance);
}

static void BackReplay() {
    static int ticks = 0, previous = -1;
    static bool opened = false, done = false;
    static int reward = 0, expected = 0;
    const char *test = std::getenv("DC2_BACK_TEST");
    if (!test || !Ready() || BattleAreaScene->script.running) return;
    if (std::string_view(test) == "routes") {
        if (!done) RouteReplay();
        done = true;
        return;
    }
    // The isolated input fixture stands still on a populated floor between visits.
    MainChara__2->muteki_time = 30.f;
    static std::optional<std::filesystem::file_time_type> arrival;
    if (arrival) {
        std::error_code error;
        if (std::filesystem::last_write_time(SaveSlotAutosavePath(), error) != *arrival || error) {
            std::fprintf(stderr, "wood FAIL arrival autosave changed\n");
            done = true;
            return;
        }
    }
    static int trips = 0;
    static std::array<float,4> startPoint;
    static Bytes mainLayout;
    static bool paid = false;
    static bool loadedClearedRoom = false;
    if (done) return;
    if (previous != int(visit.route)) {
        loadedClearedRoom = previous == -1 && BackFloor() && visit.spawned;
        previous = int(visit.route);
        ticks = 0;
        std::fprintf(stderr, "wood state=%d enemies=%d seed=%u\n", previous, ActiveMonster->GetMonsterNum(-1), generated->seed);
    }
    if (++ticks < 30) return;
    const int gateKey = ITEM_ID_BACK_ROOM_KEY;
    if (ticks == 30 && visit.route == Route::Hidden) {
        // Scripted jumps bypass the normal floor event and disable automatic writes.
        // Only opt in for the disposable arrival regression fixture.
        if (std::getenv("DC2_BACK_ARRIVAL")) {
            PortAutosaveResetArrival();
            PortAutosave = true;
            SaveSlotRecordFloorEntry();
            PortAutosaveStep(LOOP_DUNGEON);
            std::error_code error;
            arrival = std::filesystem::last_write_time(SaveSlotAutosavePath(), error);
            if (error) std::fprintf(stderr, "wood FAIL arrival autosave missing\n");
            else std::fprintf(stderr, "wood arrival saved\n");
        }
        mainLayout = Layout();
        MainChara__2->GetPosition(startPoint.data());
        if (Eligible()) {
            std::array<float, 4> point;
            if (!FindLanding(point)) {
                std::fprintf(stderr, "wood FAIL no exit landing cell=%d\n", exitCell);
                done = true;
                return;
            }
            auto *map = DngMainScene->GetMap(DngMainScene->active_map);
            int campaign = 0;
            for (auto &cell : AutoMapGen.GridCells()) {
                if (cell.parts && cell.parts_no >= 36 && cell.parts_no < 52 &&
                    !IsBackExitEvent(map->ConvertParts(cell.parts))) ++campaign;
            }
            if (!campaign || !IsBackExitEvent(map->ConvertParts(ExitPart())) || GetUserItemHaveNum(gateKey))
                std::fprintf(stderr, "wood FAIL exit isolation\n");
            std::fprintf(stderr, "wood tile=%s campaign=%d locked=%d key=%d\n", ExitPart()->name, campaign, GateLocked(), gateKey);
            MainChara__2->ResetAccele();
            MainChara__2->SetPosition(point.data());
            MainChara__2->UpdatePosition();
        }
    }
    const std::string_view mode(test);
    if (ticks == 30 && visit.route == Route::Hidden && !Eligible()) {
        std::fprintf(stderr, "wood excluded fixed=%d boss=%d\n", int(bool(AutoMapGen.gen_flag & AUTOMAP_GEN_FIXED_FLOOR)), int(BattleAreaScene->boss_map));
        done = true;
        return;
    }
    if (ticks == 30 && mode != "gate") Preview(BackFloor() ? "guards.png" : "parent.png");
    if (mode == "verify" && BackFloor() && !visit.spawned) {
        if (ticks == 30) std::fprintf(stderr, "wood FAIL lost chest state\n");
        return;
    }
    if (visit.route == Route::Hidden && mode == "picker" && ticks == 30) {
        DngUserData->GetItem(GetGateKeyIndex(generated->stage, generated->floor), 1);
        DngUserData->GetItem(gateKey, 1);
    }
    if (visit.route == Route::Hidden) {
        static int lockedFields = 0;
        if (mode == "interact") {
            if (ticks == 30) {
                DngUserData->GetItem(GetGateKeyIndex(generated->stage, generated->floor), 1);
                auto *items = GetBattleCharaInfo()->GetActiveItemInfo(0);
                if (items && DngUserData->active_chr_no == USER_CHARA_MAX) {
                    items[DngStatus.active_item].CopyDataItem(ITEM_ID_CAMERA);
                    if (items[DngStatus.active_item].item_no != ITEM_ID_CAMERA)
                        std::fprintf(stderr, "wood FAIL camera setup\n");
                }
            }
        }
        if (GamePad__2.On(PAD_L2) && NearEntrance()) ++lockedFields;
        if (lockedFields >= 40 && !GamePad__2.On(PAD_L2)) {
            Preview("locked.png");
            if (!NearEntrance() || !GateLocked()) std::fprintf(stderr, "wood FAIL locked tile\n");
            else std::fprintf(stderr, "wood PASS locked tile\n");
            if (mode == "interact") {
                for (int i = 0; i < MONSTER_ACTIVE_MAX; ++i) {
                    auto *m = ActiveMonster->GetActiveMonster(i);
                    if (!m || m->state != ACTIVE_MONSTER_LIVE || m->gate_key != gateKey) continue;
                    m->life = 0;
                    m->state = ACTIVE_MONSTER_DEAD;
                    m->dead_alpha = 3;
                    std::fprintf(stderr, "wood key carrier defeated\n");
                    break;
                }
            } else DngUserData->GetItem(gateKey, 1);
            lockedFields = 0;
        }
        return;
    }
    if (BackFloor() && !visit.spawned) {
        if (ticks != 30) return;
        if (BackFloor()) {
            if (parent || !areas || ActiveMonster->GetMonsterNum(-1) != 3 || Layout() == mainLayout ||
                (!(AutoMapGen.gen_flag & AUTOMAP_GEN_PRESET_FLOOR) &&
                 (AutoMapGen.room_num != 3 || AutoMapGen.door_room != -1))) {
                std::fprintf(stderr, "wood FAIL layout or guards\n");
                return;
            }
            if (mode == "escape" || mode == "interact" || mode == "picker") return;
            if (mode == "ko") {
                DngUserData->money += 137;
                DngUserData->GetCharaHpGage(visit.hero)->now = 0;
                return;
            }
        }
        int remaining = 3;
        for (int i = 0; i < MONSTER_ACTIVE_MAX && remaining; ++i) {
            auto *m = ActiveMonster->GetActiveMonster(i);
            if (!m || !m->tbl || m->state != ACTIVE_MONSTER_LIVE) continue;
            m->life = 0;
            m->state = ACTIVE_MONSTER_DEAD;
            m->dead_alpha = 3;
            --remaining;
        }
        return;
    }
    if (visit.route == Route::Key) {
        if (mode == "verify") {
            if (ticks == 30) std::fprintf(stderr, "wood %s loaded gate\n", NearEntrance() ? "PASS" : "FAIL");
            return;
        }
        if (paid) {
            if (ticks != 30) return;
            if (HasParent() || !NearEntrance() || Layout() != mainLayout || GetUserItemHaveNum(gateKey) != 1 || GetUserItemHaveNum(reward) != expected) {
                std::fprintf(stderr, "wood FAIL main return\n");
                done = true;
                return;
            }
            ++trips;
            if (trips == 1 && mode != "away") {
                int row = 0;
                SaveSlots = SaveSlotScan(true);
                if (!campaign::Save(row, true, LOOP_DUNGEON)) std::fprintf(stderr, "wood FAIL save\n");
            }
            std::fprintf(stderr, "wood PASS return=%d item=%d total=%d\n", trips, reward, expected);
            return;
        }
        if (ticks == 30) {
            if (mode == "interact" || mode == "picker") {
                // Put the two keys next to each other in the disposable bag.
                auto *bag = DngUserData->GetUsedDataPtr(0);
                int slot = 0;
                for (int wanted : {GetGateKeyIndex(generated->stage, generated->floor), int(gateKey)}) {
                    for (int i = slot; i < GetNowBagMax(ITEM_BOARD_MAIN); ++i) {
                        if (bag[i].item_no != wanted) continue;
                        if (i != slot) std::swap(bag[i], bag[slot]);
                        ++slot;
                        break;
                    }
                }
                if (slot != 2) std::fprintf(stderr, "wood FAIL gate inventory\n");
            }
            if (mode == "interact" && !GetUserItemHaveNum(GetGateKeyIndex(generated->stage, generated->floor)))
                std::fprintf(stderr, "wood FAIL normal key missing\n");
            Preview("key.png");
            if (mode == "gate") {
                int row = 0;
                SaveSlots = SaveSlotScan(true);
                if (!campaign::Save(row, true, LOOP_DUNGEON)) std::fprintf(stderr, "wood FAIL gate save\n");
            }
            if (!NearEntrance()) std::fprintf(stderr, "wood FAIL missing entrance\n");
            else std::fprintf(stderr, "wood gate=%s\n", BackRoomKey());
        }
        if (mode == "gate" && ticks == 45) {
            MainChara__2->ResetAccele();
            MainChara__2->SetPosition(startPoint.data());
            MainChara__2->UpdatePosition();
        }
        if (mode == "gate" && ticks > 220 && !NearEntrance()) {
            Preview("distant.png");
            std::fprintf(stderr, "wood PASS gate\n");
            done = true;
        }
        return;
    }
    if (BackFloor() && visit.spawned) {
        auto &box = TreasureBoxMan->box[0];
        if (paid || mode == "verify") {
            if (ticks == 30 && (trips || mode == "verify")) {
                const int guards = loadedClearedRoom ? 0 : 3;
                const bool valid = ClaimedCache() && ActiveMonster->GetMonsterNum(-1) == guards &&
                                   (!reward || GetUserItemHaveNum(reward) == expected);
                std::fprintf(stderr, "wood %s %s\n", valid ? "PASS" : "FAIL",
                             loadedClearedRoom ? "resumed cleared room" : "revisit");
            }
            return;
        }
        if (!opened) {
            if (ticks < 95) return;
            Preview("chest.png");
            std::fprintf(stderr, "wood item=%d count=%d before=%d\n", int(box.item[0]), int(box.num[0]),
                         GetUserItemHaveNum(box.item[0]));
            reward = box.item[0];
            expected = GetUserItemHaveNum(reward) + box.num[0];
            float chest[4]{};
            box.GetPosition(chest);
            if (std::getenv("DC2_BACK_FULL")) {
                const int first = DngUserData->SearchSpaceUsedData();
                if (first < 0) { std::fprintf(stderr, "wood FAIL no initial space\n"); return; }
                auto &bag = DngUserData->used_data;
                const auto empty = bag[first];
                for (int i = first; i < GetNowBagMax(ITEM_BOARD_MAIN); ++i)
                    if (bag[i].item_no <= 0) bag[i] = DngUserData->GetCharaDataPtr(USER_CHARA_MAX)->equip[CHARA_EQUIP_MELEE];
                if (DngUserData->SearchSpaceUsedData() >= 0) std::fprintf(stderr, "wood FAIL bag not filled\n");
                if (GetUserItemHaveNum(reward) && CheckGetItemLimmitOver(reward, box.num[0]) == box.num[0]) {
                    // A full bag can legitimately absorb the entire grant into an existing stack.
                    std::fprintf(stderr, "wood merging existing stack\n");
                } else {
                    if (TreasureBoxMan->CheckEvent(chest, 50) >= 0 ||
                        box.state != TREASURE_BOX_STATE_UNOPENED || CheckItemOver())
                        std::fprintf(stderr, "wood FAIL full inventory\n");
                    else std::fprintf(stderr, "wood blocked full bag\n");
                    bag[first] = empty;
                    if (box.num[0] > 1) {
                        // Leave room for exactly one fewer than the payout. Even
                        // repeated interactions must leave every unit in the chest.
                        const int room = box.num[0] - 1;
                        const int fill = GetCommonItemData(reward)->stack_num - room;
                        if (fill <= 0 || DngUserData->GetItemNotOver(reward, fill) != fill ||
                            CheckGetItemLimmitOver(reward, box.num[0]) != room ||
                            TreasureBoxMan->CheckEvent(chest, 50) >= 0 ||
                            TreasureBoxMan->CheckEvent(chest, 50) >= 0 ||
                            GetUserItemHaveNum(reward) != expected - box.num[0] + fill || CheckItemOver())
                            std::fprintf(stderr, "wood FAIL partial stack\n");
                        else std::fprintf(stderr, "wood blocked partial stack\n");
                        bag[first] = empty;
                    }
                }
            }
            if (TreasureBoxMan->CheckEvent(chest, 50) != 0) {
                std::fprintf(stderr, "wood FAIL cache inaccessible\n");
                done = true;
                return;
            }
            BattleAreaScene->script.event_no = DNG_EVENT_TREASURE_BOX;
            EventScriptSetup(&BattleAreaScene->script);
            opened = true;
            ticks = 0;
            return;
        }
        if (!ClaimedCache() || ticks < 50) return;
        float chest[4]{};
        box.GetPosition(chest);
        if (TreasureBoxMan->CheckEvent(chest, 50) >= 0 || (reward && GetUserItemHaveNum(reward) != expected)) {
            std::fprintf(stderr, "wood FAIL duplicate or incomplete payout\n");
            done = true;
            return;
        }
        if (!opened || mode != "return") {
            const bool previousScript = cacheScript;
            cacheScript = true;
            const int before = GetUserItemHaveNum(box.item[0]);
            if (GrantCache(box.item[0], box.num[0]) != 0 || GetUserItemHaveNum(box.item[0]) != before)
                std::fprintf(stderr, "wood FAIL repeated claim\n");
            else std::fprintf(stderr, "wood rejected repeated claim\n");
            cacheScript = previousScript;
        }
        DngUserData->money += 137;
        GetBattleCharaInfo()->AddAbs(CHARA_EQUIP_MELEE, 3.0f, nullptr);
        if (mode == "away") {
            int row = 0;
            SaveSlots = SaveSlotScan(true);
            if (!campaign::Save(row, true, LOOP_DUNGEON)) std::fprintf(stderr, "wood FAIL away save\n");
        }
        paid = true;
        std::fprintf(stderr, "wood PASS payout\n");
    }
}

static bool TrialStep(INIT_LOOP_ARG &next) {
    if (trial.returning || !parent || !BattleAreaScene || !ActiveMonster || !MainChara__2) return false;
    auto *hero = GetBattleCharaInfo();
    if (!hero) return false;
    const bool boss = trial.active == Trial::Boss;
    const bool field = PortDungeonFieldControl() && !BattleAreaScene->script.running;
    bool alive = false, defeated = false;
    for (int i = 0; i < MONSTER_ACTIVE_MAX; ++i) {
        auto *m = ActiveMonster->GetActiveMonster(i);
        if (!m || !m->tbl) continue;
        if (boss && field && !trial.started && replay_timing::Scenario() == "back-floor" && m->life > 0)
            std::fprintf(stderr, "arena event=%d monster=%d hp=%d\n", Boss().event, int(m->monster_id), int(m->life));
        if (boss && !Target(m->monster_id, false)) continue;
        if (m->state == ACTIVE_MONSTER_LIVE && m->life > 0) alive = true;
        else if (boss && m->life <= 0 && Target(m->monster_id, true)) defeated = true;
    }
    if (!trial.started && field && alive) {
        trial.started = true;
        for (int i = 0; i < 2; ++i) trial.hp[i] = DngUserData->GetCharaHpGage(i)->now;
        if (replay_timing::Scenario() == "back-floor") {
            std::fprintf(stderr, "trial active boss=%d\n", int(boss));
            if (boss) for (int i = 0; i < 4; ++i)
                if (trial.replayWeapons[i] != DngUserData->GetCharaDataPtr(i / 2)->equip[i % 2].item_no)
                    std::fprintf(stderr, "trial FAIL preset weapon slot=%d\n", i);
        }
    }
    const bool fixture = replay_timing::Scenario() == "back-floor" && GameHasJump() &&
                         std::getenv("DC2_BACK_TEST") && std::string_view(std::getenv("DC2_BACK_TEST")) == "trial";
    if (fixture && trial.started && field && boss && Boss().event == 27010 &&
        (trial.elapsed == 12 || trial.elapsed == 48)) {
        BattleAreaScene->script.event_no = trial.elapsed == 12 ? 500 : 501;
    }
    if (fixture && trial.started && trial.elapsed == (trial.best ? 150 : 90) && field) {
        Preview("trial.png");
        std::fprintf(stderr, "trial %s boss=%d enemies=%d\n", SaveSlotWriteAutosave(LOOP_DUNGEON) ? "FAIL" : "isolated",
                     int(boss), ActiveMonster->GetMonsterNum(-1));
        DngUserData->money += 123;
        GetSaveData()->SetBitFlag(111, 1);
        const char *test = std::getenv("DC2_TRIAL_OUTCOME");
        if (test) {
            if (std::string_view(test) == "ko") DngUserData->GetCharaHpGage(visit.hero)->now = 0;
            if (std::string_view(test) == "timeout") trial.elapsed = RushLimit - 1;
            if (std::string_view(test) == "violation") {
                if (trial.rule == Rule::NoHealing) ++DngUserData->GetCharaHpGage(visit.hero)->now;
                else TrialWeaponUse(trial.rule == Rule::Melee ? 1 : 0, 11.f);
            }
        } else for (int i = 0; i < MONSTER_ACTIVE_MAX; ++i) {
            auto *m = ActiveMonster->GetActiveMonster(i);
            if (!m || !m->tbl || m->state != ACTIVE_MONSTER_LIVE || (boss && !Target(m->monster_id, false))) continue;
            m->life = 0;
            m->state = ACTIVE_MONSTER_DEAD;
            m->dead_alpha = 3;
        }
    }
    if (trial.started && trial.rule == Rule::NoHealing) {
        for (int i = 0; i < 2; ++i) {
            const float hp = DngUserData->GetCharaHpGage(i)->now;
            trial.violation |= hp > trial.hp[i];
            trial.hp[i] = hp;
        }
    }
    const bool ko = trial.started && (trial.violation || hero->GetNowHp_i() <= 0);
    if (field && trial.started) trial.elapsed += native60::Enabled() ? 1 : native60::authored_fields;
    const bool win = !ko && trial.started && !alive &&
                     (boss ? defeated : ActiveMonster->GetMonsterNum(-1) == 0 && trial.elapsed <= RushLimit);
    if (field && !GamePad__2.On(PAD_L2)) { released = true; held = 0; }
    const bool quit = field && released && GamePad__2.On(PAD_L2) && ++held >= 40;
    if (!ko && !win && !quit && (boss || trial.elapsed < RushLimit)) return false;
    trial.result = win ? std::max(1, trial.elapsed) : 0;
    trial.returning = true;
    resume = std::make_shared<Snapshot>(*parent);
    PrepareReturn(*resume, next);
    return true;
}

// Only the active layout borrows the renderer's tile placements and monster slots.
// A change of side never exits the dungeon loop or rebuilds campaign state.
static void StoreArea(Area &area) {
    area.layout.Store();
    std::copy_n(TreasureBoxMan->box, TREASURE_BOX_MAX, area.boxes.begin());
    std::copy_n(PullItem, DNG_PULL_ITEM_NUM, area.drops.begin());
    std::copy_n(RandomCircle.active, 3, area.circles);
    area.stone = GeoStone.flag;
    area.healing = AutoMapGen.healing_point;
    area.reveal = BattleAreaScene->minimap_reveal;
    area.clear = BattleAreaScene->battle_clear;
    if (area.initialized) {
        for (size_t i = 0; i < area.spawns.size(); ++i) {
            auto *m = ActiveMonster->GetActiveMonster(int(i));
            if (!m || m->state != ACTIVE_MONSTER_LIVE) area.spawns[i].key = -1;
        }
    } else {
        for (int i = 0; i < MONSTER_ACTIVE_MAX; ++i) {
            auto *m = ActiveMonster->GetActiveMonster(i);
            if (!m || !m->tbl || m->tbl->boss || (BackFloor() && m->state != ACTIVE_MONSTER_LIVE)) continue;
            auto &spawn = area.spawns.emplace_back();
            spawn.refer = m->refer_no;
            spawn.param = m->locate_param;
            spawn.key = m->state == ACTIVE_MONSTER_LIVE ? m->gate_key : -1;
            std::copy_n(m->place_pos, 4, spawn.position.begin());
        }
    }
    area.initialized = true;
}

static void BindArea(Area &area) {
    auto &g = AutoMapGen;
    EdEventInfo.dng_event_parts = nullptr;
    EdEventInfo.dng_event_found = false;
    BTsuboCol = nullptr;
    MainChara__2->lock_on = 0;
    if (FxScriptMan) FxScriptMan->AllClearEffSpt();
    for (int i = 0; i < MONSTER_ACTIVE_MAX; ++i) {
        if (auto *m = ActiveMonster->GetActiveMonster(i)) {
            ActiveMonster->locate.SetPutFlag(i, false);
            auto &actors = DngMainScene->Actors();
            actors.Retire(actors.Capture(DNG_CHARA_SLOT_MONSTER + i));
            m->state = ACTIVE_MONSTER_NONE;
            m->chara_kind = ACTION_KIND_NONE;
            m->Show(0, 1);
        }
    }
    area.layout.Bind();
    g.navi_valid = 0;
    BindDungeonAreaParts();
    if (area.initialized) {
        auto grid = g.GridCells();
        for (size_t i = 0; i < grid.size(); ++i)
            if (grid[i].parts) grid[i].parts->move_flag = grid[i].wall = area.layout.cells[i].wall;
    }
    auto *slot = DngMainScene->GetSceneMap(DngMainScene->active_map);
    g.mini_map.SetMapInfo(slot->GetMapView(), g.GridStorage(), g.grid_w, g.grid_h, g.cell_w, g.cell_d);
    RandomCircle.hit = 0;
    if (area.initialized) {
        std::copy(area.boxes.begin(), area.boxes.end(), TreasureBoxMan->box);
        TreasureBoxMan->RebindBoxes();
        std::copy(area.drops.begin(), area.drops.end(), PullItem);
        std::copy_n(area.circles, 3, RandomCircle.active);
        GeoStone.SetFlag(area.stone);
        g.healing_point = area.healing;
        BattleAreaScene->minimap_reveal = area.reveal;
        float rot[4]{};
        for (auto &spawn : area.spawns) {
            if (auto *m = ActiveMonster->SetActiveMonster(spawn.refer, spawn.position.data(), rot, -1)) {
                m->locate_param = spawn.param;
                m->gate_key = spawn.key;
                if (BackFloor()) {
                    m->life += m->life / 2;
                    m->max_life = m->life;
                    m->reward_exp *= 2;
                    m->reward_money *= 2;
                }
            }
        }
        BattleAreaScene->battle_clear = area.clear;
    } else {
        for (auto &box : TreasureBoxMan->box) box.Initialize();
        TreasureBoxMan->RebindBoxes();
        PullItemMan.Clear();
        RandomCircle.Clear();
        GeoStone.SetFlag(0);
        g.healing_point.enable = 0;
        BattleAreaScene->minimap_reveal = 0;
        AutoSetMonster();
    }
    BTsubo.Init(0);
    BTsubo2.Init();
}

// Project the entrance onto the collision surface, starting on the corridor
// side of the tile. Several dungeon sets have elevated or submerged origins.
static bool FindLanding(std::array<float, 4> &entry) {
    auto *part = ExitPart();
    auto *map = DngMainScene->GetMap(DngMainScene->active_map);
    if (!map || !part) {
        if (replay_timing::Scenario() == "back-floor")
            std::fprintf(stderr, "wood missing tile areas=%d map=%d part=%d\n", !!areas, !!map, !!part);
        return false;
    }
    float center[4]{};
    part->GetPosition(center);
    auto &g = AutoMapGen;
    const auto link = g.GridCells()[BackFloor() ? areas->returnCell : exitCell].link;
    const float dx = (link == AUTOMAP_LINK_POS_X) - (link == AUTOMAP_LINK_NEG_X);
    const float dz = (link == AUTOMAP_LINK_POS_Z) - (link == AUTOMAP_LINK_NEG_Z);
    for (float offset : {.32f, .42f, .2f, .1f, 0.f, -.1f}) {
        float from[4] = {center[0] + dx*g.cell_w*offset, center[1]+4200.f,
                         center[2] + dz*g.cell_d*offset, 1.f};
        float to[4] = {from[0], center[1]-4200.f, from[2], 1.f};
        mgVu0FBOX bounds{};
        for (int i : {0,1,2}) {
            bounds.min[i] = to[i]-4.f;
            bounds.max[i] = from[i]+4.f;
        }
        bounds.max[3] = bounds.min[3] = 1.f;
        CCPoly polys[128];
        int count = map->GetColPoly(polys, bounds, 128);
        int hits[32];
        float points[32][4];
        // Exit walkways are ordinary ground. COL_AREA_FLAT is the stricter
        // item-placement tag and intentionally excludes these tiles.
        int n = CheckHits(polys, count, from, to, 32, hits, points, 0, 1);
        if (replay_timing::Scenario() == "back-floor")
            std::fprintf(stderr, "wood landing %s offset=%.2f polys=%d hits=%d\n", part->name, offset, count, n);
        int best = -1;
        for (int j = 0; j < n; ++j) {
            if (std::abs(polys[hits[j]].normal[1]) < .65f) continue;
            if (best < 0 || std::abs(points[j][1]-center[1]) < std::abs(points[best][1]-center[1])) best = j;
        }
        if (best >= 0) {
            std::copy_n(points[best], 3, entry.begin());
            entry[3] = 1.f;
            return true;
        }
    }
    return false;
}

static bool SwitchSide() {
    if (!areas || !visit.gate || !DngMainScene->GetSceneMap(DngMainScene->active_map)) return false;
    const bool entering = !BackFloor();
    Area &from = entering ? areas->main : areas->back;
    Area &to = entering ? areas->back : areas->main;
    if (to.layout.cells.empty()) return false;
    StoreArea(from);
    if (entering) from.entry = *visit.gate;
    visit.route = entering ? Route::Away : Route::Key;
    const auto rng = RandomState();
    if (entering) std::srand(generated->seed ^ 0x51deu);
    BindArea(to);
    if (!to.initialized) {
        if (!ActiveMonster->GetMonsterNum(-1) || !FindLanding(to.entry)) {
            visit.route = Route::Key;
            BindArea(from);
            std::srand(rng);
            return false;
        }
        to.entry[3] = 1.f;
        StoreArea(to);
    }
    std::srand(rng);
    *visit.gate = to.entry;
    float old[4], eye[4], ref[4];
    MainChara__2->GetPosition(old);
    MainCamera.GetPos(eye);
    MainCamera.GetRef(ref);
    for (int i = 0; i < 3; ++i) {
        eye[i] += to.entry[i] - old[i];
        ref[i] += to.entry[i] - old[i];
    }
    MainChara__2->ResetAccele();
    MainChara__2->SetPosition(to.entry.data());
    MainChara__2->UpdatePosition();
    MainCamera.SetPos(eye);
    MainCamera.SetRef(ref);
    MainCamera.SetNextPos(eye);
    MainCamera.SetNextRef(ref);
    AutoMapGen.UpdateNaviMap(to.entry.data(), 4);
    if (replay_timing::Scenario() == "back-floor")
        std::fprintf(stderr, "area switched back=%d enemies=%d parent=%d\n", int(entering), ActiveMonster->GetMonsterNum(-1), int(HasParent()));
    return true;
}

void FinishGateSelection(int selected) {
    if (replay_timing::Scenario() == "back-floor")
        std::fprintf(stderr, "gate selection %d\n", selected);
    if (!BackFloor() && selected == ITEM_ID_BACK_ROOM_KEY && GetUserItemHaveNum(selected) > 0)
        RequestGateAction();
}

bool CanUseGate() {
    return areas && Ready() && NearEntrance() && !DngStatus.eye_view &&
           !BattleAreaScene->script.running && MainChara__2->move_check.landed;
}

// Rebind only after the item picker has released its menu workspace.
bool RequestGateAction() {
    if (!CanUseGate()) return false;
    UnlockWithBackRoomKey();
    gateAction = BackFloor() || visit.route == Route::Key;
    if (replay_timing::Scenario() == "back-floor")
        std::fprintf(stderr, "gate action %s\n", !gateAction ? "locked" : BackFloor() ? "return" : "enter");
    return true;
}

bool BackStep(INIT_LOOP_ARG &next) {
    const bool action = gateAction;
    gateAction = false;
    if (replay_timing::Scenario() == "back-floor" && GameHasJump() && !resume && !failed && generated)
        BackReplay();
    if (resume || failed || (!areas && !parent)) return false;
    UnlockWithBackRoomKey();
    if (visit.route != Route::Key && !BackFloor()) return false;
    auto *actor = GetBattleCharaInfo();
    if (!Ready() || !actor || actor->GetNowHp_i() <= 0 || BattleAreaScene->script.running ||
        DngStatus.eye_view) {
        held = 0;
        return false;
    }
    cacheScript = false;
    if (BackFloor()) {
        if (UnclaimedCache()) TreasureBoxMan->box[0].lid_open = 0.f;
        if (!visit.spawned && MainChara__2->move_check.landed && ActiveMonster->GetMonsterNum(-1) == 0) SpawnCache();
    }
    if (!GamePad__2.On(PAD_L2)) {
        released = true;
        held = 0;
        if (!action) return false;
    }
    if (!NearEntrance() || !MainChara__2->move_check.landed) {
        held = 0;
        return false;
    }
    if (!action && (!released || ++held < 40)) return false;
    held = 0;
    released = false;
    if (parent && BackFloor()) {
        // One-time exit for files saved inside the previous two-loop implementation.
        if (!ReturnToParent(next)) return false;
        visit.route = Route::Spent;
        return true;
    }
    const int id = DngUserData->active_chr_no;
    if (id != USER_CHARA_MAX && id != USER_CHARA_MONICA) return false;
    visit.hero = id;
    if (!BackFloor()) {
        auto &gate = visit.gate.emplace();
        MainChara__2->GetPosition(gate.data());
        gate[3] = 1.f;
    }
    SwitchSide();
    return false;
}

// Isolated two-floor integration fixture.
static bool Preview(const char *name) {
    gfx::RenderLease lease;
    std::vector<std::uint8_t> pixels;
    std::uint32_t width = 0, height = 0;
    return gfx::ReadbackFrame(pixels, width, height) &&
           gfx::WritePng(PathsSaveRoot() / name, pixels.data(), width, height);
}

// Only the isolated party-loop jump fixture drives combat and creates a test save.
bool PartyReplay(int loop, INIT_LOOP_ARG &next) {
    static int frames = 0, killed = 0;
    static bool done = false;
    const char *mode = std::getenv("DC2_PARTY_TEST");
    if (!mode || done || !GameHasJump()) return false;
    auto fail = [](const char *reason) {
        std::fprintf(stderr, "party-loop FAIL %s\n", reason);
        done = true;
        return false;
    };
    constexpr int npc = 1; // Cedric
    if (loop == LOOP_DUNGEON && std::string_view(mode) == "clear") {
        if (killed && BattleAreaScene && BattleAreaScene->battle_clear &&
            DngUserData && party::Clears(DngUserData->party_chara[npc - 1])) {
            static int victory = 0;
            if (++victory == 240) Preview("victory.png");
            if (victory < 240 || !PortDungeonFieldControl() || BattleAreaScene->script.running) {
                if (victory % 180 == 0)
                    std::fprintf(stderr, "party-loop victory=%d mode=%d script=%d pause=%d\n", victory,
                                 int(DngStatus.mode), int(BattleAreaScene->script.running), int(BattleAreaScene->pause_flag));
                return false;
            }
            if (ActiveMonster->GetMonsterNum(-1.0f) || TreasureBoxMan->MimicCount() ||
                party::Clears(DngUserData->party_chara[npc - 1]) != 1 || !Preview("cleared.png")) return fail("clear");
            if (party::Clears(DngUserData->party_chara[4]) != 1 ||
                party::Clears(DngUserData->party_chara[5]) != 1 ||
                DngUserData->party_chara[0].point < 16 || DngUserData->party_chara[4].point < 18 ||
                DngUserData->party_chara[5].point < 24) return fail("training or AP");
            std::fprintf(stderr, "party-loop cleared killed=%d rank=1 field=%d\n", killed, PortDungeonFieldControl());
            next.map_no = 0;
            next.floor_no = next.event_no = -1;
            frames = 0;
            return true;
        }
        if (!Ready() || ++frames < 30) return false;
        if (frames == 30) {
            if (DngSaveDataDungeon->stage_id != 1 || DngSaveDataDungeon->floor_id[1] != 4 ||
                party::Clears(DngUserData->party_chara[npc - 1])) return fail("initial state");
            DngUserData->SetPartyCharaStatus(npc, PARTY_CHARA_STATUS_IN_PARTY);
            for (int id : {5, 6, 7}) DngUserData->SetPartyCharaStatus(id, PARTY_CHARA_STATUS_JOINED);
            if (!party::Assign(*DngUserData, 5, party::Support) ||
                !party::Assign(*DngUserData, 6, party::Reserve) ||
                !party::Assign(*DngUserData, 7, party::Salvage)) return fail("assignments");
            for (int id : {npc, 5, 6}) DngUserData->party_chara[id - 1].point = 0;
            std::fprintf(stderr, "party-loop start monsters=%d mimics=%d\n",
                         ActiveMonster->GetMonsterNum(-1.0f), TreasureBoxMan->MimicCount());
        }
        for (int slot = 0; slot < MONSTER_ACTIVE_MAX; ++slot) {
            auto *m = ActiveMonster->GetActiveMonster(slot);
            if (!m || !m->tbl || m->state != ACTIVE_MONSTER_LIVE) continue;
            m->life = 0;
            m->state = ACTIVE_MONSTER_DEAD;
            m->dead_alpha = 3;
            ++killed;
        }
        if (frames % 30 == 0 && !ActiveMonster->GetMonsterNum(-1.0f) && TreasureBoxMan->MimicCount()) {
            for (int i = 0; i < TREASURE_BOX_MAX; ++i) {
                const auto &box = TreasureBoxMan->box[i];
                if (box.state != TREASURE_BOX_STATE_UNOPENED || !(box.flags & TREASURE_BOX_FLAG_MIMIC)) continue;
                dc2::dungeon::SelectChest(*TreasureBoxMan, i);
                BattleAreaScene->script.event_no = DNG_EVENT_TREASURE_BOX;
                EventScriptSetup(&BattleAreaScene->script);
                std::fprintf(stderr, "party-loop opening mimic %d\n", i);
                return false;
            }
        }
        if (frames % 120 == 0)
            std::fprintf(stderr, "party-loop remaining=%d mimics=%d killed=%d\n",
                         ActiveMonster->GetMonsterNum(-1.0f), TreasureBoxMan->MimicCount(), killed);
        return false;
    }
    if (loop != LOOP_EDIT || !PortTownFieldControl() || ++frames < 45) return false;
    auto *scene = GetMainScene();
    if (scene->now_map_no != 0) return fail("expected Sindain");
    auto *map = static_cast<CEditMap *>(scene->GetMap(scene->active_map));
    auto &user = GetSaveData()->user_data;
    if (!map || party::Clears(user.party_chara[npc - 1]) != 1) return fail("town training");
    if (std::string_view(mode) == "clear" && killed) {
        CEditHouse *house = nullptr;
        for (int i = 0; i < map->info_mngr.parts_info_num && !house; ++i) {
            auto &info = map->info_mngr.parts_info[i];
            if (!(info.attr & EDIT_PARTS_ATR_TYPE_ONE) || !info.edit_name || !info.parts_name ||
                (info.attr & EDIT_PARTS_ATR_NO_REFUND)) continue;
            int slot = map->BuildEditParts(info.edit_name);
            if (slot >= 0) {
                // Reload rebuilds placement from the chain of supports down to fixed terrain.
                EP_PLACE_INFO support{};
                float pos[4]{}, rot[4]{};
                for (int i = 0; i < map->edit_parts_max; ++i) {
                    auto *base = map->GetePlaceParts(i);
                    if (base && base->info && (base->info->attr & EDIT_PARTS_ATR_NO_PREVIEW) &&
                        base->state == EDIT_PARTS_STATE_PLACED) {
                        support.base[support.num++] = i;
                        base->GetLocalPos(pos);
                        break;
                    }
                }
                if (!support.num) return fail("terrain");
                auto *part = map->PlaceEditParts(slot, &support, pos, rot, nullptr);
                if (!part) return fail("placement");
                part->state = EDIT_PARTS_STATE_PLACED;
                if (!CheckLiveChara(0, map, slot, npc)) return fail("housing requirements");
                house = part->house;
            }
        }
        if (!house) return fail("build house");
        party::MoveIn(user, npc, house->npc_no[0]);
        if (party::AbsPercent(&user) != 2) return fail("travel");
        user.SetPartyCharaStatus(4, PARTY_CHARA_STATUS_IN_PARTY);
        if (!party::Assign(user, 5, party::Free) || !party::Assign(user, 6, party::Free))
            return fail("release");
        map->SaveData(&GetSaveData()->edit_data[0]);
        SaveSlots = SaveSlotScan(true);
        int row = 0;
        if (!SaveSlots.saves.empty() || !campaign::Save(row, true, LOOP_EDIT)) return fail("new slot");
    } else if (std::string_view(mode) != "reload") return false;
    const auto *town = PortFindTownLayout(GetSaveData()->edit_data[0]);
    if (!town || !std::ranges::any_of(town->houses, [](const auto &h) { return h.npc_no == npc; }) ||
        !map->CheckLiveNPC(npc, -1) || user.NowPartyCharaID() != 4 || party::AbsPercent(&user) != 0 ||
        !Preview("sindain.png")) return fail("residency");
    if (party::Role(user.party_chara[6]) != party::Salvage || user.party_chara[6].unk_6[4] != 2 ||
        party::Clears(user.party_chara[4]) != 1 || party::Clears(user.party_chara[5]) != 1)
        return fail("expedition persistence");
    std::fprintf(stderr, "party-loop PASS %s training=1 resident_bonus=0 active=4\n", mode);
    done = true;
    return false;
}

bool ReplayStep(INIT_LOOP_ARG &next) {
    enum class Phase { Parent, Away, Returning, Resumed, Done };
    static Phase phase = Phase::Parent;
    static std::shared_ptr<const Snapshot> original;
    static int frames = 0, stage = 0, floor = 0;
    static int defeated = -1, wounded = -1, hp = 0, pies = 0, kills = 0;
    static size_t revealed = 0;
    static bool started = false;
    constexpr int chest = TREASURE_BOX_MAX - 1;
    if (phase == Phase::Done || !PortDungeonFieldControl()) return false;
    auto fail = [](const char *reason) {
        std::fprintf(stderr, "floor-snapshot FAIL %s\n", reason);
        phase = Phase::Done;
    };
    if (failed || resume) return false;
    const char *mode = std::getenv("DC2_FLOOR_TEST");
    const std::string_view test = mode ? mode : "";
    auto rewards = [&] {
        auto &weapon = DngUserData->GetCharaDataPtr(USER_CHARA_MAX)->equip[CHARA_EQUIP_MELEE].data.weapon;
        std::fprintf(stderr, "floor-snapshot rewards money=%d repairs=%d pies=%d abs=%.2f\n",
            int(DngUserData->money), GetUserItemHaveNum(ITEM_ID_GUN_REPAIR),
            GetUserItemHaveNum(ITEM_ID_POTATO_PIE), double(weapon.abs.now));
    };
    auto save = [] {
        int row = 0;
        SaveSlots = SaveSlotScan(true);
        return campaign::Save(row, true, LOOP_DUNGEON);
    };
    if (test == "return" || test == "verify") {
        if (++frames < 30) return false;
        rewards();
        if (test == "return" && phase == Phase::Parent) {
            if (!parent || TreasureBoxMan->box[chest].lid_open < 0.99f || !ReturnToParent(next)) {
                fail("back floor chest or parent missing"); return false;
            }
            frames = 0;
            phase = Phase::Returning;
            return true;
        }
        if (parent || DngSaveDataDungeon->floor_id[1] != 4 ||
            TreasureBoxMan->box[chest].state == TREASURE_BOX_STATE_UNOPENED ||
            TreasureBoxMan->box[chest].lid_open < 0.99f || !Preview("returned.png") ||
            (test == "return" && !save())) { fail("reloaded parent"); return false; }
        std::fprintf(stderr, "floor-snapshot PASS %s\n", mode);
        phase = Phase::Done;
        return false;
    }
    if (!Ready()) {
        fail("requires generated floor");
        return false;
    }
    ++frames;
    auto openChest = [&](int id, int count) {
            float position[4]{}, rotation[4]{};
            MainChara__2->GetPosition(position);
            MainChara__2->GetRotation(rotation);
            position[0] += 22.0f * std::sin(rotation[1]);
            position[2] += 22.0f * std::cos(rotation[1]);
            if (TreasureBoxMan->box[chest].state != TREASURE_BOX_STATE_NONE) {
                fail("no spare chest slot");
                return;
            }
            TreasureBoxMan->PutTreasureBox(chest, position, rotation[1], 1, id, count, -1, 0);
            dc2::dungeon::SelectChest(*TreasureBoxMan, chest);
            BattleAreaScene->script.event_no = DNG_EVENT_TREASURE_BOX;
            replay_timing::Ready();
            EventScriptSetup(&BattleAreaScene->script);
    };
    if (phase == Phase::Parent) {
        if (frames < 30) return false;
        stage = DngSaveDataDungeon->stage_id;
        floor = DngSaveDataDungeon->floor_id[stage];
        if (stage != 1 || floor != 4) { fail("expected dungeon:1:4"); return false; }
        if (!started) {
            started = true;
            frames = 0;
            pies = GetUserItemHaveNum(ITEM_ID_POTATO_PIE);
            openChest(ITEM_ID_POTATO_PIE, 1);
            return false;
        }
        const auto &opened = TreasureBoxMan->box[chest];
        if (opened.state == TREASURE_BOX_STATE_UNOPENED || GetUserItemHaveNum(ITEM_ID_POTATO_PIE) != pies + 1) {
            std::fprintf(stderr, "floor-snapshot chest state=%d before=%d after=%d\n",
                         int(opened.state), pies, GetUserItemHaveNum(ITEM_ID_POTATO_PIE));
            fail("chest reward");
            return false;
        }
        if (defeated < 0) {
            // Enter the regular death/fade path so it accounts for the kill and any key drop.
            for (int i = 0; i < MONSTER_ACTIVE_MAX; ++i) {
                auto *m = ActiveMonster->GetActiveMonster(i);
                if (!m || m->state != ACTIVE_MONSTER_LIVE || !m->tbl) continue;
                defeated = i;
                kills = NowFloorInfoPtr->kill_count;
                m->life = 0;
                m->state = ACTIVE_MONSTER_DEAD;
                m->dead_alpha = 3;
                break;
            }
            if (defeated < 0) fail("no monster");
            frames = 0;
            return false;
        }
        if (ActiveMonster->GetActiveMonster(defeated)->state != ACTIVE_MONSTER_NONE ||
            NowFloorInfoPtr->kill_count != kills + 1) {
            fail("death did not settle");
            return false;
        }
        int changed = 1;
        float drop[4]{};
        for (auto &box : TreasureBoxMan->box) {
            if (box.state != TREASURE_BOX_STATE_UNOPENED) continue;
            box.GetPosition(drop);
            ++changed;
            break;
        }
        for (int i = 0; i < MONSTER_ACTIVE_MAX; ++i) {
            auto *m = ActiveMonster->GetActiveMonster(i);
            if (!m || m->state != ACTIVE_MONSTER_LIVE || m->life < 2) continue;
            wounded = i;
            hp = --m->life;
            ++changed;
            break;
        }
        for (auto &cell : AutoMapGen.GridCells()) {
            if (cell.parts && !cell.visible) {
                revealed = &cell - AutoMapGen.GridCells().data();
                cell.visible = 1;
                ++changed;
                break;
            }
        }
        if (changed != 4) { fail("fixture missing chest, actors or map cell"); return false; }
        auto *item = PullItemMan.GetList(0);
        if (!item) { fail("no pickup slot"); return false; }
        float velocity[4]{0, 2, 0, 1};
        item->SetItem(drop, velocity, PULL_ITEM_MONEY_LARGE);
        AutoMapGen.healing_point.timer = 123;
        kills = NowFloorInfoPtr->kill_count;
        std::fprintf(stderr, "floor-snapshot chest=%d lid=%.2f reward=%d->%d defeated=%d wounded=%d hp=%d\n",
                     int(opened.state), opened.lid_open, pies, GetUserItemHaveNum(ITEM_ID_POTATO_PIE),
                     defeated, wounded, hp);
        if (!SuspendParent()) { fail("suspend"); return false; }
        original = parent;
        std::fprintf(stderr, "floor-snapshot captured stage=%d floor=%d cells=%zu changed=%d\n",
                     stage, floor, AutoMapGen.GridCells().size(), changed);
        if (!original || !Preview("before.png")) { fail("capture"); return false; }
        next.floor_no = 3;
        // Give paired statistics runs a distinct but repeatable excursion layout.
        GameSetSeed(GameSeed().value_or(1234u) ^ 0x5a5au);
        phase = Phase::Away;
    } else if (phase == Phase::Away) {
        if (frames < 45) return false;
        static int repairs = -1;
        if (repairs < 0) {
            repairs = GetUserItemHaveNum(ITEM_ID_GUN_REPAIR);
            rewards();
            frames = 0;
            openChest(ITEM_ID_GUN_REPAIR, 2);
            return false;
        }
        if (GetUserItemHaveNum(ITEM_ID_GUN_REPAIR) != repairs + 2 ||
            TreasureBoxMan->box[chest].lid_open < 0.99f) { fail("back floor chest reward"); return false; }
        if (DngSaveDataDungeon->floor_id[stage] != 3 || Layout() == original->layout ||
            Restore(*original)) { fail("wrong destination or identity guard"); return false; }
        std::fprintf(stderr, "floor-snapshot visited stage=%d floor=3 cells=%zu frames=%d\n",
                     stage, AutoMapGen.GridCells().size(), frames);
        if (!Preview("away.png")) { fail("away capture"); return false; }
        DngUserData->money += 137;
        GetBattleCharaInfo()->AddAbs(CHARA_EQUIP_MELEE, 3.0f, nullptr);
        rewards();
        if (test == "save") {
            if (!save()) { fail("back floor save"); return false; }
            std::fprintf(stderr, "floor-snapshot PASS save\n");
            phase = Phase::Done;
            return false;
        }
        if (!ReturnToParent(next)) { fail("return"); return false; }
        original = resume;
        phase = Phase::Returning;
    } else if (phase == Phase::Returning) {
        rewards();
        if (!Matches(*original) || ActiveMonster->GetActiveMonster(wounded)->life != hp) {
            fail("snapshot readback");
            return false;
        }
        std::fprintf(stderr, "floor-snapshot restored matched=1 campaign=1 rng=1\n");
        frames = 0;
        phase = Phase::Resumed;
        return false;
    } else {
        if (frames == 3 && !Preview("returned.png")) { fail("return capture"); return false; }
        auto *dead = ActiveMonster->GetActiveMonster(defeated);
        auto *survivor = ActiveMonster->GetActiveMonster(wounded);
        if (!AutoMapGen.GridCells()[revealed].visible || !survivor || survivor->life != hp) {
            fail("map discovery or wounded enemy changed after resume");
            return false;
        }
        if (!dead || dead->state != ACTIVE_MONSTER_NONE || NowFloorInfoPtr->kill_count != kills ||
            TreasureBoxMan->box[chest].state == TREASURE_BOX_STATE_UNOPENED ||
            GetUserItemHaveNum(ITEM_ID_POTATO_PIE) != pies + 1) {
            fail("respawn or reward changed after resume");
            return false;
        }
        if (frames >= 120) {
            std::fprintf(stderr, "floor-snapshot PASS resumed=%d\n", frames);
            original.reset();
            phase = Phase::Done;
        }
        return false;
    }
    next.map_no = stage;
    next.event_no = 1010;
    frames = 0;
    return true;
}
} // namespace dc2::floor
