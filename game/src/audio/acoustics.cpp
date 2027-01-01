#include "common.h"

#include "audio/acoustics.hpp"
#include "audio/mixer.hpp"
#include "audio/openal.hpp"
#include "audio/spatial.hpp"
#include "audio/trace.hpp"
#include "../camera_mouse.hpp"
#include "automap.hpp"
#include "gameutil.hpp"
#include "mapselect.hpp"
#include "scenesnd.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <string_view>

namespace game_audio {
namespace {
// Game-thread snapshot. Never retain pointers to maps, grid storage or parts.
struct Door {
    float x, z, width, depth;
    unsigned link, walls;
};
struct Snapshot {
    std::array<CCPoly, 1024> walls;
    std::array<Door, 32> doors;
    std::array<float, 3> center{}, eye{};
    int ticks{}, map{-1}, sub{-1}, type{}, depth{};
    bool enabled{};
    AcousticStats stats{};
} state;

void Gather(CScene &scene, const CAutoMapGen *grid) {
    auto &stats = state.stats;
    stats.walls = stats.doors = 0;
    state.center = state.eye;
    // Retry a smaller neighborhood on dense maps. Never use a truncated list.
    for (float radius : {900.f, 450.f, 225.f}) {
        mgVu0FBOX bounds{};
        for (int i = 0; i < 3; ++i) {
            const float extent = i == 1 ? 250.f : radius;
            bounds.min[i] = state.eye[i] - extent;
            bounds.max[i] = state.eye[i] + extent;
        }
        const int count = MouseCameraCollectPolys(scene, bounds, state.walls.data(), int(state.walls.size()), true);
        if (count < 0 || count >= int(state.walls.size())) {
            ++stats.limited;
            continue;
        }
        int kept = 0;
        for (int i = 0; i < count; ++i) {
            auto &wall = state.walls[i];
            if (wall.area_kind == COL_AREA_WATER || wall.area_kind == COL_AREA_FISHING_WATER ||
                !(std::abs(wall.normal[1]) < .75f)) continue;
            if (kept != i) state.walls[kept] = wall;
            ++kept;
        }
        stats.walls = kept;
        break;
    }
    if (!grid || grid->grid_w <= 0 || !(grid->cell_w > 0 && grid->cell_d > 0)) return;
    const auto cells = grid->GridCells();
    for (int i = 0; i < int(cells.size()); ++i) {
        const auto &cell = cells[i];
        if (!(cell.kind & AUTOMAP_KIND_DOOR) || !cell.wall || !cell.parts) continue;
        const float x = (i % grid->grid_w) * grid->cell_w, z = (i / grid->grid_w) * grid->cell_d;
        if (std::abs(x - state.eye[0]) > 1200 + grid->cell_w ||
            std::abs(z - state.eye[2]) > 1200 + grid->cell_d) continue;
        if (stats.doors == int(state.doors.size())) {
            ++stats.limited;
            break;
        }
        state.doors[stats.doors++] = {x, z, grid->cell_w, grid->cell_d, cell.road_link, cell.wall};
    }
}

void Update(CScene &scene, const float *eye, int map, int sub, audio::Room room, const CAutoMapGen *grid) {
    state.enabled = eye && SpatialAudioStats().active && std::isfinite(eye[0]) &&
                    std::isfinite(eye[1]) && std::isfinite(eye[2]);
    if (!state.enabled) {
        state.ticks = 0;
        return;
    }
    ++state.stats.updates;
    audio::DefaultMixer().SetRoom(room);
    // Third-person cameras can sit behind the entrance wall. Pan from the
    // camera, but trace from the same head marker as character sound cues.
    // Keep the camera origin for remote scene shots and missing actors.
    sceVu0FVECTOR head{};
    if (auto *actor = scene.GetCharacter(scene.player_chara)) {
        if (!actor->GetEntryObjectPos(0, head)) head[1] += 14.f;
        if (std::hypot(head[0] - eye[0], head[1] - eye[1], head[2] - eye[2]) < 350.f)
            eye = head;
    }
    std::copy_n(eye, 3, state.eye.begin());
    bool refresh = state.map != map || state.sub != sub || --state.ticks <= 0;
    for (int i = 0; i < 3; ++i) refresh |= std::abs(state.eye[i] - state.center[i]) > 60;
    if (refresh) {
        state.map = map;
        state.sub = sub;
        state.ticks = 6;
        Gather(scene, grid);
    }
}
} // namespace

audio::Room TownRoom(bool interior, bool train, int type, int depth) {
    if (train) return {.32f, .48f, .62f, .82f};
    if (!interior) return {.085f, .38f, .74f, .45f};
    // Retain the original scene's room/hall choice and authored depth.
    const float gain = .22f + .24f * std::clamp(depth / 100.f, 0.f, 1.f);
    switch (type) {
    case SND_REVERB_STUDIO_A: return {gain, .48f, .50f, .84f};
    case SND_REVERB_STUDIO_B: return {gain, .74f, .58f, .88f};
    case SND_REVERB_STUDIO_C: return {gain, 1.12f, .67f, .91f};
    case SND_REVERB_HALL: return {gain, 1.65f, .76f, .96f};
    case SND_REVERB_SPACE: return {gain, 2.25f, .81f, .98f};
    case SND_REVERB_ECHO:
    case SND_REVERB_DELAY: return {gain, 1.52f, .69f, .46f};
    case SND_REVERB_PIPE: return {gain, 1.38f, .84f, .62f};
    default: return {gain, .68f, .53f, .87f};
    }
}

audio::Room DungeonRoom(int dungeon) {
    static constexpr audio::Room profiles[] = {
        {.48f, 1.85f, .64f, .92f}, // Underground Channel
        {.13f,  .52f, .36f, .69f}, // Rainbow Butterfly Wood
        {.26f, 1.22f, .74f, .53f}, // Starlight Canyon
        {.45f, 2.35f, .59f, .86f}, // Ocean's Roar Cave
        {.29f, 1.08f, .43f, .77f}, // Mount Gundor
        {.42f, 2.10f, .87f, .97f}, // Moon Flower Palace
        {.39f, 1.54f, .49f, .81f}, // Zelmite Mine
    };
    if (dungeon < 0 || dungeon >= int(std::size(profiles))) return TownRoom(true, false, 2, 40);
    return profiles[dungeon];
}

void RoomHint(int type, int depth) {
    state.type = type;
    state.depth = depth;
    state.ticks = 0;
}

void UpdateTownAcoustics(CScene &scene, const float *eye, int main, int sub) {
    const int map = sub >= 0 ? sub : main;
    const int type = GetMapType(map);
    const bool interior = sub >= 0 || type == MAP_TYPE_GEORAMA_INTERIOR ||
                          type == MAP_TYPE_INTERIOR || type == MAP_TYPE_FUTURE_INTERIOR;
    const char *id = GetMapName(map, nullptr);
    const std::string_view name = id ? id : "";
    const bool train = name == "s07" || name == "s08" || name == "s37" || name == "s38";
    Update(scene, eye, main, sub, TownRoom(interior, train, state.type, state.depth), nullptr);
}

void UpdateDungeonAcoustics(CScene &scene, const float *eye, int dungeon, const CAutoMapGen &grid) {
    Update(scene, eye, dungeon, -2, DungeonRoom(dungeon), &grid);
}

void ResetAcoustics() {
    state.enabled = false;
    state.ticks = state.type = state.depth = 0;
    state.stats.walls = state.stats.doors = 0;
}

AcousticStats Acoustics() { return state.stats; }

bool WallBlocks(CCPoly *walls, int count, const float *eye, const float *source) {
    if (!count) return false;
    float a[4]{}, b[4]{}, hit[4]{};
    const float length = std::hypot(source[0]-eye[0], source[1]-eye[1], source[2]-eye[2]);
    if (!(length > 4.f)) return false;
    for (int j = 0; j < 3; ++j) {
        const float inset = (source[j] - eye[j]) * (2.f / length);
        a[j] = eye[j] + inset;
        b[j] = source[j] - inset;
    }
    a[3] = b[3] = 1;
    const int index = CheckHit(walls, count, a, b, hit, 0, 0);
    if (index >= 0 && audio::TraceEnabled()) {
        audio::Trace("room wall part=%u at=(%.1f,%.1f,%.1f) area=%d mask=%d",
                     unsigned(walls[index].parts_no), hit[0], hit[1], hit[2],
                     walls[index].area_kind, walls[index].ignore_mask);
    }
    return index >= 0;
}

// MinimapDoorOpen clears the wall on the corridor-facing edge. Link bits
// and wall bits use different orders. Ignore the other three sides.
bool DoorBlocks(const float *eye, const float *source, float x, float z, float width, float depth,
                unsigned link, unsigned walls) {
    int axis;
    switch (link) {
    case AUTOMAP_LINK_NEG_X: axis = 0; x -= width / 2; walls &= AUTOMAP_WALL_NEG_X; break;
    case AUTOMAP_LINK_POS_X: axis = 0; x += width / 2; walls &= AUTOMAP_WALL_POS_X; break;
    case AUTOMAP_LINK_NEG_Z: axis = 2; z -= depth / 2; walls &= AUTOMAP_WALL_NEG_Z; break;
    case AUTOMAP_LINK_POS_Z: axis = 2; z += depth / 2; walls &= AUTOMAP_WALL_POS_Z; break;
    default: return false;
    }
    if (!walls || source[axis] == eye[axis]) return false;
    const float t = ((axis == 0 ? x : z) - eye[axis]) / (source[axis] - eye[axis]);
    if (!(t > 0 && t < 1)) return false;
    const int side = 2 - axis;
    return std::abs(std::lerp(eye[side], source[side], t) - (side == 0 ? x : z)) <
           (side == 0 ? width : depth) / 2;
}

audio::Direction TraceSound(const SpatialMix &mix) {
    auto direction = mix.direction;
    if (!state.enabled || !direction.Positioned() || mix.volume <= 0) return direction;
    ++state.stats.traces;
    auto *eye = state.eye.data();
    auto *source = mix.source.data();
    for (int i = 0; i < state.stats.doors; ++i) {
        const auto &d = state.doors[i];
        if (DoorBlocks(eye, source, d.x, d.z, d.width, d.depth, d.link, d.walls)) {
            direction.occlusion = 1;
            break;
        }
    }
    if (!direction.occlusion && WallBlocks(state.walls.data(), state.stats.walls, eye, source))
        direction.occlusion = .85f;
    if (direction.occlusion) ++state.stats.blocked;
    if (audio::TraceEnabled())
        audio::Trace("room path eye=(%.1f,%.1f,%.1f) source=(%.1f,%.1f,%.1f) distance=%.1f occlusion=%.2f",
                     eye[0], eye[1], eye[2], source[0], source[1], source[2],
                     direction.distance, direction.occlusion);
    return direction;
}
} // namespace game_audio
