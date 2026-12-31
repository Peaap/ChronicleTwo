#include "platform/gameplay_events.hpp"
#include "developer.hpp"
#include <optional>
#include "platform/gameplay_stats.hpp"
#include "platform/gameplay_balance.hpp"

#include <chrono>
#include <fstream>
#include <locale>

namespace gameplay_stats {
namespace {
using Clock = std::chrono::steady_clock;
std::ofstream stream;
Clock::time_point start;
int stage = -1, floor_id = -1;
std::optional<dc2::events::Subscription> subscription;
auto observe = [](const dc2::events::Event &event) noexcept {
    if (dc2::dev::running) return;
    using dc2::events::Kind;
    const char *name = nullptr;
    switch (event.kind) {
    case Kind::ActorSpawned:
    case Kind::ActorRetired: return; // Runtime identity is not a player statistic.
    case Kind::FloorEnter: Enter(event.stage, event.floor, event.companion); return;
    case Kind::FloorExit: Leave(); return;
    case Kind::FloorClear: name = "floor_clear"; break;
    case Kind::MonsterHpLost: name = "monster_hp_lost"; break;
    case Kind::LethalHit: name = "lethal_hit"; break;
    case Kind::MonsterDefeated: name = "monster_defeated"; break;
    case Kind::CharacterDamaged: name = "character_damaged"; break;
    case Kind::HitKo: name = "hit_ko"; break;
    case Kind::Death: name = "death"; break;
    case Kind::ItemAcquired: name = "item_acquired"; break;
    case Kind::ItemRemoved: name = "item_removed"; break;
    case Kind::EquipmentChanged: name = "equipment_changed"; break;
    case Kind::RewardGranted: name = "reward_granted"; break;
    case Kind::ExpeditionSent: name = "expedition_sent"; break;
    case Kind::ExpeditionCollected: name = "expedition_collected"; break;
    case Kind::BackRoomClaimed: name = "back_room_claimed"; break;
    case Kind::FusionGained: name = "fusion_gained"; break;
    case Kind::FusionSpent: name = "fusion_spent"; break;
    case Kind::SpecialistFusion: name = "specialist_fusion"; break;
    case Kind::WeaponLevel: name = "weapon_level"; break;
    case Kind::BuildUp: name = "build_up"; break;
    case Kind::WeaponAbs: name = "weapon_abs"; break;
    case Kind::Wear: name = "wear"; break;
    case Kind::RepairUsed: name = "repair_used"; break;
    case Kind::Fp: name = "fp"; break;
    case Kind::SphedaLoss: name = "spheda_loss"; break;
    case Kind::SphedaWin: name = "spheda_win"; break;
    case Kind::SphedaMedal: name = "spheda_medal"; break;
    case Kind::SphedaUnfinished: name = "spheda_unfinished"; break;
    case Kind::SphedaRetry: name = "spheda_retry"; break;
    case Kind::SphedaRevisit: name = "spheda_revisit"; break;
    case Kind::SphedaCourseReady: name = "spheda_course_ready"; break;
    case Kind::SphedaPlayStopped: name = "spheda_play_stopped"; break;
    case Kind::SphedaStrokesConsumed: name = "spheda_strokes_consumed"; break;
    case Kind::AutosaveSucceeded: name = "autosave_succeeded"; break;
    case Kind::AutosaveFailed: name = "autosave_failed"; break;
    }
    Record(name, event.amount, event.item, event.companion, event.monster, event.level, event.target);
};
} // namespace

bool Begin(const std::filesystem::path &root) {
    End();
    const auto folder = root / "gameplay-stats";
    std::error_code ec;
    std::filesystem::create_directories(folder, ec);
    if (ec) return false;
    const auto stamp = std::chrono::system_clock::now().time_since_epoch().count();
    stream.clear();
    stream.imbue(std::locale::classic());
    stream.open(folder / (std::to_string(stamp) + ".csv"), std::ios::out | std::ios::app);
    if (!stream) return false;
    start = Clock::now();
    stream << "elapsed_ms,preset,stage,floor,event,amount,item,companion,fp_percent,lure_multiplier,abs_growth_percent,abs_overflow,monster,level,target\n";
    Record("session_start");
    if (!stream.good()) {
        stream.close();
        return false;
    }
    subscription.emplace(observe);
    return true;
}

void Record(const char *event, double amount, int item, int companion, int monster, int level, int target) {
    if (!stream.is_open() || !stream) return;
    const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - start);
    const auto &rules = balance::Get();
    stream << elapsed.count() << ',' << rules.preset << ',' << stage << ',' << floor_id << ','
           << event << ',' << amount << ',' << item << ',' << companion << ',' << rules.fp_percent
           << ',' << rules.lure_multiplier << ',' << rules.abs_growth_percent << ',' << rules.abs_overflow
           << ',' << monster << ',' << level << ',' << target << '\n';
}

void Leave() {
    if (stage < 0) return;
    Record("floor_exit");
    stage = floor_id = -1;
    stream.flush();
}

void Enter(int dungeon, int floor, int companion) {
    if (!stream.is_open()) return;
    Leave();
    stage = dungeon;
    floor_id = floor;
    Record("floor_enter", 1, -1, companion);
    stream.flush();
}

void End() {
    subscription.reset();
    if (!stream.is_open()) return;
    Leave();
    Record("session_end");
    stream.close();
}
}
