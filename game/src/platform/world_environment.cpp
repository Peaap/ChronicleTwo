#include "common.h"
#include "platform/world_packs.hpp"
#include "scenesnd.hpp"
#include "mglib.hpp"
#include "mg_drawprim.hpp"
#include "render/primitive_submission.hpp"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <algorithm>

namespace dc2::packs {
namespace {
struct LightState {
    float direction[4][4], color[4][4], ambient[4];
    mgFOG_PARAM fog;
    int enabled;
};
LightState previous{};
bool applied = false;
uint64_t tick = 0;
const Environment *Current(CScene &scene) {
    const auto &scenes = Active().scenes;
    if (scenes.empty())
        return nullptr;
    const char *map = scene.GetMapName(scene.active_map);
    if (!map)
        return nullptr;
    auto it = scenes.find(map);
    return it == scenes.end() ? nullptr : &it->second;
}
} // namespace
void SceneTick() {
    ++tick;
}
void ResetEffects() {
    tick = 0;
}
void BeginLighting(CScene &scene) {
    const auto *env = Current(scene);
    if (!env || applied)
        return;
    mgGetLight(previous.direction, previous.color);
    mgGetAmbient(previous.ambient);
    previous.enabled = mgGetFogEnable();
    mgGetFogParam(&previous.fog);
    applied = true;
    auto light = previous;
    // The game's clock is in hours. Blend across dawn and dusk.
    float day = std::clamp((7.f - std::abs(scene.time - 12.f)) * .5f, 0.f, 1.f);
    for (int c = 0; c < 3; ++c) {
        float gain = (env->night[c] + (env->daylight[c] - env->night[c]) * day) * .01f;
        light.ambient[c] *= gain;
        for (int j = 0; j < 4; ++j)
            light.color[j][c] *= gain;
    }
    mgSetLight(light.direction, light.color);
    mgSetAmbient(light.ambient);
    if (env->farDistance) {
        mgFogEnable(1);
        mgSetFogParam(env->nearDistance, env->farDistance, env->fog[0], env->fog[1], env->fog[2], 255.f, 0.f);
    }
}
void EndLighting() {
    if (!applied)
        return;
    mgSetLight(previous.direction, previous.color);
    mgSetAmbient(previous.ambient);
    mgSetFogParam(&previous.fog);
    mgFogEnable(previous.enabled);
    applied = false;
}
void DrawEffects(CScene &scene) {
    const auto *env = Current(scene);
    if (!env || env->emitters.empty())
        return;
    // Evaluate from the simulation clock. Drawing a second pass does not
    // advance the effect or consume any campaign RNG.
    mgCDrawPrim prim;
    prim.Initialize(nullptr, nullptr);
    prim.AlphaBlendEnable(true);
    // The rim vertices are transparent. Flat shading copies the final
    // rim color across each triangle and makes the entire glow disappear.
    prim.Shading(1);
    prim.DepthTestEnable(false);
    prim.ZMask(MG_Z_MASK_MASKED);
    prim.Begin(MG_PRIM_TRIANGLE);
    std::vector<gfx::Vertex2D> vertices;
    size_t capacity = 0;
    for (const auto &e : env->emitters)
        capacity += 12 * e.count;
    vertices.reserve(capacity);
    for (const auto &e : env->emitters) {
        for (int i = 0; i < e.count; ++i) {
            float t = float((tick + uint64_t(i * e.lifetime / e.count)) % e.lifetime) / e.lifetime;
            float a = 2.39996f * i + t * 1.65f;
            float r = e.radius * std::sqrt((i + .5f) / e.count);
            float p[4] = {e.x + std::cos(a) * r, e.y + e.rise * t, e.z + std::sin(a) * r, 1};
            int projected[4];
            if (!mgTransWorldScreen(projected, p))
                continue;
            float x = projected[0] / 16.f, y = projected[1] / 16.f;
            float fade = std::sin(t * 3.14159265f);
            const float size = e.size * (.5f + .5f * fade);
            auto vertex = [&](float dx, float dy, int alpha) {
                prim.Color(e.color[0] / 2, e.color[1] / 2, e.color[2] / 2, alpha);
                uint8_t rgba[4];
                mgPortPrimColor(prim, rgba);
                vertices.push_back(mgPortPrimVertex(prim, x + dx * size, y + dy * size, 0, 0, 0, rgba));
            };
            constexpr float offset[][2] = {{0, -1}, {1, 0}, {0, 1}, {-1, 0}, {0, -1}};
            for (int j = 0; j < 4; ++j) {
                vertex(0, 0, int(128 * fade));
                vertex(offset[j][0], offset[j][1], 0);
                vertex(offset[j + 1][0], offset[j + 1][1], 0);
            }
        }
    }
    if (!vertices.empty())
        mgPortPrimSubmit(prim, gfx::Primitive::Triangles, vertices);
    prim.End();
    if (std::getenv("DC2_TRACE_NPCS") && tick % 60 == 0)
        std::fprintf(stderr, "world effect tick=%llu visible=%zu\n", static_cast<unsigned long long>(tick),
                     vertices.size() / 12);
}
} // namespace dc2::packs
