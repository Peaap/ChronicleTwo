/* Integration fixture. Select commands by synthetic floor-clear level. */
#include "georamod_campaign.h"
static uint32_t counts[8];

static int32_t CT_CALL record(ct_campaign_v1 *data) {
    for (unsigned i = 0; i < 8; ++i) {
        if (data->phase == CT_CAMPAIGN_LOAD) counts[i] = data->words[i];
        else data->words[i] = counts[i];
    }
    return 1;
}

static void CT_CALL result(uint32_t id, uint32_t value) {
    if (value && value <= 7 && id) ++counts[value - 1];
    ++counts[7];
}

static void CT_CALL act(const ct_event *event, ct_command *out) {
    if (event->kind != CT_FLOOR_CLEAR) return;
    uint32_t n = (uint32_t)event->level;
    ct_command cmd = {sizeof(ct_command), CT_ADD_SUPPLY_V1, n, CT_GUN_REPAIR_POWDER, 2};
    switch (n) {
    case 2: cmd.request_id = 1; break;
    case 3: case 4:
        cmd.kind = CT_REMOVE_SUPPLY_V1;
        cmd.quantity = n == 3 ? 9 : 1;
        break;
    case 5: cmd = ct_equip_v1(n, 2, 0, 0); break;
    case 6: cmd = ct_equip_v1(n, 1, 0, 1); break;
    case 7: cmd = ct_equip_v1(n, 1, 65535, 0); break;
    case 8: cmd.item = 1; break;
    case 9: cmd = ct_equip_v1(n, 1, 0, 0); break;
    case 10: cmd = ct_add_registered_v1(n, 5111, 1); break;
    case 11: cmd = ct_add_registered_v1(n, 5112, 1); break;
    }
    *out = cmd;
}

#ifdef __wasm__
GM_CALLBACK {
    if (gm.phase == CT_CAMPAIGN_LOAD || gm.phase == CT_CAMPAIGN_STORE)
        return gm_campaign_v1(record);
    if (gm.phase == GM_EVENT) act(&gm.event, &gm.command);
    if (gm.phase == GM_RESULT) result(gm.request_id, gm.result);
    return 1;
}
#else
CT_EXPORT int32_t CT_CALL ct_plugin_campaign_v1(ct_campaign_v1 *data) { return record(data); }
CT_EXPORT int32_t CT_CALL ct_plugin_init(const ct_host *host, ct_plugin *out) {
    if (!(host->permissions & CT_CAMPAIGN_READY)) return 0;
    out->size = sizeof(*out);
    out->abi = CT_PLUGIN_ABI;
    out->id = "transaction_probe";
    out->on_event = act;
    out->on_result = result;
    return 1;
}
#endif
