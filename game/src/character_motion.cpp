#include "common.h"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <optional>
#include <span>
#include <stdexcept>
#include <unordered_map>
#include <utility>

#include "character_motion.hpp"
#include "player_pose.hpp"
#include "character.hpp"
#include "mg_frame.hpp"
#include "mglib.hpp"
#include "mg_texture.hpp"
#include "render/renderer.hpp"
#include "platform/native_60.hpp"
#include <cstdio>
#include <cstdlib>
#include "gameutil.hpp"
#include "mg_memory.hpp"
#include "platform/model_assets.hpp"

namespace character_motion {
namespace {
/**
 * The registered actions of one motion set.
 */
struct Set {
    std::uint32_t                           stamp = 0; /**< Registration stamp, also written into the anchor. */
    std::vector<Action>                     actions;   /**< Actions in game-frame order. */
    std::span<const std::byte>              storage;   /**< Arena memory holding the channels and the anchor. */
    std::optional<dc2::memory::ArenaBuffer> anchor;    /**< Exact allocation lease checked before the anchor is read. */
};

/**
 * The action last posed on one frame tree, the source of the next blend.
 */
struct Posed {
    const Mot_List *anchor = nullptr; /**< Motion set of the action. */
    std::uint32_t   stamp = 0;        /**< Registration of the motion set when posed. */
    std::size_t     action = 0;       /**< Index of the action in its motion set. */
};

/**
 * Registered motion sets by their channel anchor.
 */
std::unordered_map<const Mot_List *, Set> &Registry() {
    static std::unordered_map<const Mot_List *, Set> registry;
    return registry;
}

/**
 * Last posed action by frame tree root.
 */
std::unordered_map<const mgCFrame *, Posed> &PosedActions() {
    static std::unordered_map<const mgCFrame *, Posed> posed;
    return posed;
}

/**
 * Reads the registration stamp an anchor carries in its otherwise unused tail.
 */
std::uint32_t StampOf(const Mot_List &anchor) {
    std::uint32_t stamp = 0;
    std::memcpy(&stamp, anchor.unk_1C, sizeof(stamp));
    return stamp;
}

/**
 * Finds the registered set of an anchor.
 *
 * A set whose storage an arena handed out again is already forgotten. An anchor overwritten some other
 * way no longer carries its stamp, so its set is forgotten here.
 */
const Set *Lookup(const Mot_List *anchor) {
    if (!anchor) {
        return nullptr;
    }
    const auto found = Registry().find(anchor);
    if (found == Registry().end()) {
        return nullptr;
    }
    if ((found->second.anchor && found->second.anchor->Bytes().empty()) || StampOf(*anchor) != found->second.stamp) {
        Forget(anchor);
        return nullptr;
    }
    return &found->second;
}

/**
 * Finds the index of the action whose interval holds a game frame.
 */
std::optional<std::size_t> IndexAt(std::span<const Action> actions, float frame) {
    for (std::size_t index = 0; index < actions.size(); ++index) {
        const auto &action = actions[index];
        if (frame >= static_cast<float>(action.base) && frame <= static_cast<float>(action.base) + action.duration) {
            return index;
        }
    }
    return std::nullopt;
}

/**
 * Finds the action a game frame falls in, or the nearest one before it for a frame between or past
 * the intervals, as the game clamps a motion's keys.
 */
std::optional<std::size_t> NearestAt(std::span<const Action> actions, float frame) {
    if (const auto index = IndexAt(actions, frame)) {
        return index;
    }
    std::optional<std::size_t> nearest;
    for (std::size_t index = 0; index < actions.size(); ++index) {
        if (static_cast<float>(actions[index].base) <= frame && (!nearest || actions[index].base > actions[*nearest].base)) {
            nearest = index;
        }
    }
    if (!nearest && !actions.empty()) {
        nearest = 0;
    }
    return nearest;
}

/**
 * Offsets a game frame into an action, clamped to its interval.
 */
float Local(const Action &action, float frame) {
    return std::clamp(frame - static_cast<float>(action.base), 0.0f, action.duration);
}

/**
 * Applies one auxiliary (material, camera, vertex or visibility) channel at a local game frame.
 *
 * An action's channels are sliced to its KEY interval and end on its last frame, where the retail
 * motion carried on. There the game's MotionProc finds no later key to interpolate toward and divides
 * zero by zero, so material alpha and colour become NaN and a fading effect draws at full brightness.
 * At or past its last key the channel holds that key, the value the game read there from the whole motion.
 */
Mot_List *ApplyAuxiliary(mgCFrame &root, float local, Mot_List *channel, mgCCamera *camera) {
    const u32 last = channel->key_frames[channel->key_count - 1];
    if (local >= static_cast<float>(last)) {
        return MotionProc(&root, last, last, 0.0f, channel, camera);
    }
    return MotionProc(&root, local, channel, camera);
}

/**
 * Applies one action's channels at a local game frame.
 */
void Apply(mgCFrame &root, const Action &action, float local, mgCCamera *camera) {
    for (auto *channel = action.head; channel;) {
        if (!channel->key_count) {
            channel = channel->next;
            continue;
        }
        if (model_assets::ApplyChannel(root, local, local, 0, *channel)) {
            channel = channel->next;
        } else {
            channel = ApplyAuxiliary(root, local, channel, camera);
        }
    }
}
} // namespace

void Register(Mot_List *anchor, std::vector<Action> actions, std::span<const std::byte> storage, mgCMemory *producer) {
    std::optional<dc2::memory::ArenaBuffer> allocation;
    if (producer != nullptr) {
        allocation = dc2::memory::ArenaBuffer::Bind(*producer, {reinterpret_cast<u8 *>(anchor), sizeof(*anchor)});
        if (allocation->Bytes().empty()) {
            throw std::invalid_argument("motion anchor lacks a live allocation");
        }
    }
    static std::uint32_t next_stamp = 0;
    // A cleared arena holds zero, so zero never stamps a set.
    if (++next_stamp == 0) {
        ++next_stamp;
    }
    // A set registered again at the same anchor drops the old one's poses along with its actions.
    Forget(anchor);
    std::memcpy(anchor->unk_1C, &next_stamp, sizeof(next_stamp));
    Registry().insert_or_assign(anchor, Set{.stamp = next_stamp, .actions = std::move(actions), .storage = storage, .anchor = allocation});
}

void Forget(const Mot_List *anchor) {
    if (!anchor) {
        return;
    }
    Registry().erase(anchor);
    std::erase_if(PosedActions(), [anchor](const auto &entry) { return entry.second.anchor == anchor; });
}

void ForgetStorage(const void *begin, const void *end) {
    const auto first = reinterpret_cast<std::uintptr_t>(begin);
    const auto last = reinterpret_cast<std::uintptr_t>(end);
    if (first >= last || Registry().empty()) {
        return;
    }
    std::vector<const Mot_List *> released;
    for (const auto &[anchor, set] : Registry()) {
        if (set.storage.empty()) {
            continue;
        }
        const auto storage_first = reinterpret_cast<std::uintptr_t>(set.storage.data());
        const auto storage_last = storage_first + set.storage.size();
        if (storage_first < last && first < storage_last) {
            released.push_back(anchor);
        }
    }
    for (const auto *anchor : released) {
        Forget(anchor);
    }
}

void ForgetPose(const mgCFrame *root) {
    dc2::pose::Forget(const_cast<mgCFrame *>(root));
    PosedActions().erase(root);
}

void Clear() {
    dc2::pose::player = {};
    Registry().clear();
    PosedActions().clear();
}

std::span<const Action> Actions(const tagMOTION_TYPE &motion) {
    const auto *set = Lookup(motion.motion_list);
    if (!set) {
        return {};
    }
    return set->actions;
}

const Action *Find(const tagMOTION_TYPE &motion, std::string_view name) {
    const auto actions = Actions(motion);
    const auto found = std::ranges::find(actions, name, &Action::name);
    return found == actions.end() ? nullptr : &*found;
}

const Action *At(const tagMOTION_TYPE &motion, float frame) {
    const auto actions = Actions(motion);
    const auto index = IndexAt(actions, frame);
    return index ? &actions[*index] : nullptr;
}

void Pose(mgCFrame &root, tagMOTION_TYPE &motion, float frame, mgCCamera *camera) {
    const auto *set = Lookup(motion.motion_list);
    if (!set) {
        return;
    }
    const auto index = NearestAt(set->actions, frame);
    if (!index) {
        return;
    }
    const auto &action = set->actions[*index];
    const float local = Local(action, frame);
    Apply(root, action, local, camera);
    if (dc2::pose::Live(&root) && dc2::pose::Gait(action.name) && action.duration > 0) {
        const bool running = action.name == "run";
        const float mix = running ? 1 - dc2::pose::player.run : dc2::pose::player.run;
        if (mix > 0.f) {
            const auto *other = Find(motion, running ? "walk" : "run");
            if (other && other->duration > 0)
                model_assets::BlendActions(root, action.head, local, other->head, local / action.duration * other->duration, mix);
        }
    }
    PosedActions().insert_or_assign(&root, Posed{.anchor = motion.motion_list, .stamp = set->stamp, .action = *index});
}

void Blend(mgCFrame &root, tagMOTION_TYPE &motion, float from, float to, float blend, mgCCamera *camera) {
    const auto actions = Actions(motion);
    const auto target_index = NearestAt(actions, to);
    if (!target_index) {
        return;
    }
    const auto &target = actions[*target_index];
    const float target_local = Local(target, to);
    // The game blends from the frame it last posed; that action may belong to another motion set. A set
    // released or registered again since then no longer holds that action.
    const Action *source = nullptr;
    if (const auto found = PosedActions().find(&root); found != PosedActions().end()) {
        // Lookup may forget a stale set and its poses, this one included, so the record is copied first.
        const Posed posed = found->second;
        const auto *set = Lookup(posed.anchor);
        if (set && set->stamp == posed.stamp && posed.action < set->actions.size()) {
            const auto &candidate = set->actions[posed.action];
            if (from >= static_cast<float>(candidate.base) && from <= static_cast<float>(candidate.base) + candidate.duration + 1) {
                source = &candidate;
            }
        }
    }
    if (!source) {
        if (const auto index = IndexAt(actions, from)) {
            source = &actions[*index];
        }
    }
    if (!source) {
        Apply(root, target, target_local, camera);
        return;
    }
    const float source_local = std::min(from - static_cast<float>(source->base), source->duration);
    if (source == &target) {
        for (auto *channel = target.head; channel;) {
            if (!channel->key_count) {
                channel = channel->next;
                continue;
            }
            if (model_assets::ApplyChannel(root, source_local, target_local, blend, *channel)) {
                channel = channel->next;
            } else {
                channel = MotionProc(&root, static_cast<unsigned int>(source_local), static_cast<unsigned int>(target_local), blend, channel, camera);
            }
        }
        return;
    }
    model_assets::BlendActions(root, source->head, source_local, target.head, target_local, blend);
    // Auxiliary channels of the two actions differ, so the target's apply unblended.
    for (auto *channel = target.head; channel;) {
        if (!channel->key_count || model_assets::IsNativeChannel(*channel)) {
            channel = channel->next;
        } else {
            channel = ApplyAuxiliary(root, target_local, channel, camera);
        }
    }
}
} // namespace character_motion

namespace dc2::pose {
namespace {
bool Trace() {
    static const bool enabled = std::getenv("DC2_TRACE_POSE") != nullptr;
    return enabled;
}
Vec Vector(const float *p) { return {p[0], p[1], p[2]}; }
Vec Position(mgCFrame *bone) {
    sceVu0FVECTOR p;
    bone->GetWorldPosition0(p);
    return Vector(p);
}
const auto *Clip(CCharacter2 &actor) {
    return actor.now_key && actor.now_set >= 0 && actor.now_set < CHARA_MOTION_SET_MAX
        ? character_motion::At(actor.motion[actor.now_set], actor.now_key->start_frame) : nullptr;
}
bool Allowed(const character_motion::Action *clip) {
    return clip && (Gait(clip->name) || clip->name == "idle" || clip->name == "battle_idle");
}
constexpr const char *feet[]{"L_foot","R_foot"};
}

bool Live(mgCFrame *root) {
    return root && player.root == root && static_cast<unsigned>(mgGetVSyncCount()) - player.tick <= 2;
}

void Forget(mgCFrame *root) {
    if (player.root == root) player = {};
}

void Observe(CCharacter2 &actor, float strength, float threshold, bool grounded,
             CCPoly *polys, int count, int mask, const float *focus) {
    auto *root = actor.CObjectFrame::frame;
    const auto *clip = Clip(actor);
    if (!root || actor.event_motion || actor.seq_mode || !Allowed(clip) || (actor.now_flags & CHARA_MOTION_PAUSE)) {
        Forget(root);
        return;
    }
    const unsigned tick = mgGetVSyncCount();
    if (!Live(root)) player = {.root=root, .tick=tick, .run=RunWeight(strength, threshold)};
    const float dt = native60::StepFraction();
    const float ease = 1.f - std::pow(0.55f, dt);
    player.tick = tick;
    player.faceBlock = clip->name == "battle_idle" ? actor.texture_block : -1;
    player.faceField = mgPortFrameCount();
    player.grounded = grounded;
    player.run += (RunWeight(strength, threshold)-player.run)*ease;
    if (player.run < .001f) player.run=0;
    if (player.run > .999f) player.run=1;

    sceVu0FVECTOR position, rotation;
    actor.GetPosition(position);
    actor.GetRotation(rotation);
    float yaw=0, pitch=0;
    if (focus) {
        const Vec delta=Vector(focus)-Vector(position);
        const float distance=std::hypot(delta.x,delta.z);
        const float angle=std::remainder(std::atan2(delta.x,delta.z)-rotation[1],6.28318531f);
        if (distance > 2 && std::abs(angle)<1.45f) {
            const float attention=Smooth((1.45f-std::abs(angle))/.5f)*(1-.6f*player.run);
            yaw=std::clamp(angle,-.52f,.52f)*attention;
            pitch=std::clamp(std::atan2(delta.y,distance),-.18f,.18f)*attention;
        }
    }
    const float look=1.f-std::pow(.8f,dt);
    player.yaw+=(yaw-player.yaw)*look;
    player.pitch+=(pitch-player.pitch)*look;
    for (int side=0; side<2; ++side) {
        float goal=0;
        auto *foot = grounded && count>0 ? root->SearchFrame(feet[side]) : nullptr;
        if (foot) {
            const Vec ankle=Position(foot);
            const Vec relative=ankle-Vector(position);
            if (relative.length()<45.f) {
                sceVu0FVECTOR probe{ankle.x,position[1]+9,ankle.z,1}, hit{};
                CCPoly support{};
                if (GetFootPoly(probe,18,&support,hit,polys,count,mask)) {
                    const float height=hit[1]-position[1];
                    const float plant=1-Smooth((relative.y-5.f)/7.f);
                    if (std::abs(height)<8 && std::isfinite(plant))
                        goal=std::clamp(height,-3.f,4.f)*std::max(plant,player.contact[side]);
                }
            }
        }
        player.contact[side]=std::max(0.f,player.contact[side]-dt*.25f);
        player.lift[side]=grounded ? player.lift[side]+(goal-player.lift[side])*ease : 0;
    }
    if (Trace()) {
        std::fprintf(stderr,"pose %u %s %.4f %.4f %.4f %.4f %.4f %.4f\n", tick, clip->name.c_str(),
                     actor.frame,player.run,player.lift[0],player.lift[1],player.yaw,player.pitch);
    }
}

void Contacts(CCharacter2 &actor, float before) {
    if (!Live(actor.CObjectFrame::frame) || !player.grounded || actor.event_motion || actor.seq_mode) return;
    const auto *clip=Clip(actor);
    if (!clip || !Gait(clip->name) || !actor.se_list[actor.now_set]) return;
    // Keep audio's separate cooldown. Only the visual plant uses exact
    // crossings; never replay a cue when a pose is drawn twice.
    for (int i=0; i<actor.se_num[actor.now_set]; ++i) {
        const auto &cue=actor.se_list[actor.now_set][i];
        if (cue.loop_slot>0 || cue.kind<CHRINFO_SE_FOOT_0 || cue.kind>CHRINFO_SE_FOOT_1 ||
            cue.frame<actor.now_key->start_frame || cue.frame>actor.now_key->end_frame ||
            !Crossed(before,actor.frame,cue.frame)) continue;
        auto *left=player.root->SearchFrame(feet[0]);
        auto *right=player.root->SearchFrame(feet[1]);
        if (!left || !right) return;
        const int side=Position(left).y<=Position(right).y ? 0 : 1;
        player.contact[side]=1;
        if (Trace()) std::fprintf(stderr,"pose-contact %u %d %.3f\n",player.tick,side,cue.frame);
    }
}

void DrawPose::Turn(mgCFrame *bone, Vec axis, float angle) {
    if (!bone || !bone->parent || used>=saved.size() || !(std::abs(angle)>.0001f)) return;
    sceVu0FMATRIX parent, local;
    bone->parent->GetLWMatrix(parent);
    const Vec x=Vector(parent[0]).unit(), y=Vector(parent[1]).unit(), z=Vector(parent[2]).unit();
    if (std::abs(x.cross(y).dot(z))<.99f) return;
    axis=Vec{axis.dot(x),axis.dot(y),axis.dot(z)}.unit();
    if (axis.length()<.99f) return;
    if (x.cross(y).dot(z)<0) angle=-angle;
    bone->GetLocalMatrix(local);
    auto &copy=saved[used++];
    copy.bone=bone;
    copy.srt=bone->use_srt;
    std::memcpy(copy.local,bone->trans_matrix,sizeof(copy.local));
    const float c=std::cos(angle), s=std::sin(angle);
    for (int i=0;i<3;++i) {
        const Vec v=Vector(local[i]);
        const auto rotated=v*c+axis.cross(v)*s+axis*(axis.dot(v)*(1-c));
        local[i][0]=rotated.x;
        local[i][1]=rotated.y;
        local[i][2]=rotated.z;
    }
    std::memcpy(bone->trans_matrix,local,sizeof(local));
    bone->use_srt=0;
    bone->changed=1;
}

void DrawPose::Leg(mgCFrame &root, int side, float offset) {
    if (std::abs(offset)<.04f) return;
    auto *upper=root.SearchFrame(side ? "R_upleg" : "L_upleg");
    auto *lower=upper ? upper->SearchFrame(side ? "R_leg" : "L_leg") : nullptr;
    auto *foot=lower ? lower->SearchFrame(feet[side]) : nullptr;
    if (!foot) return;
    const Vec hip=Position(upper), knee=Position(lower), ankle=Position(foot);
    Vec joint, end;
    if (!Solve(hip,knee,ankle,ankle+Vec{0,offset,0},joint,end)) return;
    auto align=[&](mgCFrame *bone,Vec a,Vec b) {
        const Vec axis=a.cross(b);
        const float angle=std::min(.36f,std::atan2(axis.length(),a.dot(b)));
        Turn(bone,axis,angle);
        return axis.unit()*angle;
    };
    const Vec first=align(upper,knee-hip,joint-hip);
    const Vec pivot=Position(lower);
    const Vec second=align(lower,Position(foot)-pivot,end-pivot);
    // Counter-rotate the ankle so the authored sole angle survives knee flexion.
    Turn(foot,second,-second.length());
    Turn(foot,first,-first.length());
    if (Trace()) std::fprintf(stderr,"pose-leg %d request %.4f applied %.4f\n",side,offset,Position(foot).y-ankle.y);
}

DrawPose::DrawPose(CCharacter2 &actor) {
    auto *root=actor.CObjectFrame::frame;
    if (!Live(root) || actor.event_motion || actor.seq_mode) return;
    const auto *clip = Clip(actor);
    if (!Allowed(clip)) return;
    player.faceBlock = clip->name == "battle_idle" ? actor.texture_block : -1;
    player.faceField = mgPortFrameCount();
    if (player.grounded) {
        Leg(*root,0,player.lift[0]);
        Leg(*root,1,player.lift[1]);
    }
    if (std::abs(player.yaw)+std::abs(player.pitch)>.001f) {
        auto *spine=root->SearchFrame("spine");
        auto *neck=spine ? spine->SearchFrame("neck") : nullptr;
        if (neck) {
            Turn(spine,{0,1,0},player.yaw*.18f);
            Turn(neck,{0,1,0},player.yaw*.82f);
            sceVu0FVECTOR facing;
            actor.GetRotation(facing);
            Turn(neck,{std::cos(facing[1]),0,-std::sin(facing[1])},-player.pitch);
        }
    }
    if (Trace()) {
        auto *anime=mgTexManager.GetTexAnime(actor.texture_block);
        static bool listed=false;
        if (!listed && anime && anime->group_num>0) {
            listed=true;
            for(int i=0;i<anime->group_num;++i)
                std::fprintf(stderr,"pose-face %d %d %s\n",i,anime->enable[i],anime->name[i]?anime->name[i]:"-");
        }
        auto *bone=root->SearchFrame("R_foot");
        if (bone) {
            const Vec p=Position(bone)-Position(root);
            std::fprintf(stderr,"pose-draw %u %u %.4f %.4f %.4f\n",player.tick,used,p.x,p.y,p.z);
        }
    }
}
DrawPose::~DrawPose() {
    while (used) {
        const auto &copy=saved[--used];
        std::memcpy(copy.bone->trans_matrix,copy.local,sizeof(copy.local));
        copy.bone->use_srt=copy.srt;
        copy.bone->changed=1;
    }
}
} // namespace dc2::pose
