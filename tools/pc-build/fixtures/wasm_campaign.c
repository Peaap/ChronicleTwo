/* A typical observer plus a fixed-size histogram for an activity heatmap. */
#include "georamod_wasm.h"
static volatile uint32_t bins[8192];
GM_CALLBACK {
    if (gm.phase == GM_INIT)
        return gm.setting_count == 3 && gm.settings[0] > 0 && gm.settings[0] <= 160;
    if (gm.phase != GM_EVENT) return 1;
    if (gm.event.kind == CT_MODE_BEGIN) { ++gm.state[4]; return 1; }
    if (gm.event.kind == CT_MODE_END) return 1;
    uint32_t kind = gm.event.kind;
    uint32_t award = (uint32_t)gm.event.amount + kind;
    uint32_t index = (kind * 128 + (uint32_t)gm.event.item) & 8191;
    for (int i = 0; i < gm.settings[0]; ++i) {
        bins[(index + i) & 8191] += award;
        gm.state[2] += award;
    }
    ++gm.state[0];
    gm.state[1] += (uint32_t)gm.event.generation;
    gm.state[3] += (uint32_t)gm.event.stage;
    if (gm.settings[1]) gm.state[5] += gm.event.credited;
    if (kind > 10u * (uint32_t)gm.settings[2]) ++gm.state[6];
    gm.state[7] += (uint32_t)gm.event.level;
    return 1;
}
