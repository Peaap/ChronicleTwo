/* Exercise binding validation and attempts to write during an observation. */
#include "georamod_state.h"
static unsigned pages;
GM_CALLBACK {
    if (gm.phase == GM_INIT) {
        if (!gm_bind_state_v1()) return 0;
#if PROBE == 1
        gm.command.item = (int32_t)(uintptr_t)&gm;
#elif PROBE == 2
        gm.command.item = 65528;
#elif PROBE == 3
        gm.command.item += 1;
#elif PROBE == 4
        gm.command.kind = CT_NONE;
#endif
    } else if (gm.phase == GM_STATE_V1) {
        ++pages;
        gm.state[0] = 999;
        gm.command = (ct_command){sizeof(ct_command), CT_GRANT_SUPPLY, 1, CT_REPAIR_POWDER, 1};
        gm_page.player.money = -1;
    } else if (gm.phase == GM_EVENT && gm.event.kind == CT_MODE_END) {
        gm.state[1] = pages;
    }
    return 1;
}
