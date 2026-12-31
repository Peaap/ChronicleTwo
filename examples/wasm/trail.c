/* GeoraMod R13 example. Enable rewards explicitly to receive one powder
 * every N clears. The first two state words count clears and confirmed grants. */
#include "georamod_wasm.h"

GM_CALLBACK {
    if (gm.abi != GM_ABI) return 0;
    if (gm.phase == GM_INIT)
        return gm.setting_count == 1 && gm.settings[0] >= 1 && gm.settings[0] <= 20;
    if (gm.phase == GM_EVENT && gm.event.kind == CT_FLOOR_CLEAR) {
        uint32_t count = ++gm.state[0];
        if ((gm.permissions & CT_ALLOW_REWARD) && count % (uint32_t)gm.settings[0] == 0) {
            gm.command.kind = CT_GRANT_SUPPLY;
            gm.command.request_id = count;
            gm.command.item = CT_REPAIR_POWDER;
            gm.command.quantity = 1;
        }
    }
    if (gm.phase == GM_RESULT && gm.result == CT_GRANTED) ++gm.state[1];
    return 1;
}
