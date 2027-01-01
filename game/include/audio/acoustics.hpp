#pragma once

#include "audio/spatializer.hpp"
#include <cstdint>

class CScene;
class CAutoMapGen;
struct CCPoly;

namespace game_audio {
struct SpatialMix;
struct AcousticStats {
    std::uint64_t updates{}, traces{}, blocked{}, limited{};
    int walls{}, doors{};
};
AcousticStats Acoustics();
audio::Room DungeonRoom(int dungeon);
audio::Room TownRoom(bool interior, bool train, int type, int depth);
void RoomHint(int type, int depth);
void UpdateTownAcoustics(CScene &scene, const float *eye, int main, int sub);
void UpdateDungeonAcoustics(CScene &scene, const float *eye, int dungeon, const CAutoMapGen &grid);
void ResetAcoustics();
audio::Direction TraceSound(const SpatialMix &mix);
bool WallBlocks(CCPoly *walls, int count, const float *eye, const float *source);
bool DoorBlocks(const float *eye, const float *source, float x, float z, float width, float depth,
                unsigned link, unsigned walls);
} // namespace game_audio
