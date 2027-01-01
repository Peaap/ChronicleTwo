/* Field Ledger. Schema 1 counted clears in word 0. Schema 2 uses word 0
 * for credited defeats and moves the old clear count to word 1. */
#include "georamod_campaign.h"

static uint32_t clears, defeats, version;

static int32_t CT_CALL record(ct_campaign_v1 *data) {
    if (data->target_schema > 2 || data->source_schema > data->target_schema) return 0;
    if (data->phase == CT_CAMPAIGN_LOAD) {
        version = data->target_schema;
        clears = data->words[data->source_schema == 2 ? 1 : 0];
        defeats = data->source_schema == 2 ? data->words[0] : 0;
    } else if (data->phase != CT_CAMPAIGN_STORE) return 0;
    data->words[0] = version == 2 ? defeats : clears;
    if (version == 2) data->words[1] = clears;
    return 1;
}

static void CT_CALL count_event(const ct_event *event, ct_command *out) {
    (void)out;
    if (event->kind == CT_FLOOR_CLEAR && clears < UINT32_MAX) ++clears;
    if (version == 2 && event->kind == CT_MONSTER_DEFEATED && event->credited &&
        defeats < UINT32_MAX) ++defeats;
}

#ifdef __wasm__
GM_CALLBACK {
    if (gm.phase == GM_INIT) return (gm.permissions & CT_CAMPAIGN_READY) != 0;
    if (gm.phase == CT_CAMPAIGN_LOAD || gm.phase == CT_CAMPAIGN_STORE)
        return gm_campaign_v1(record);
    if (gm.phase == GM_EVENT) count_event(&gm.event, &gm.command);
    return 1;
}
#else
CT_EXPORT int32_t CT_CALL ct_plugin_campaign_v1(ct_campaign_v1 *data) {
    return record(data);
}

CT_EXPORT int32_t CT_CALL ct_plugin_init(const ct_host *host, ct_plugin *out) {
    if (host->abi != CT_PLUGIN_ABI || !(host->permissions & CT_CAMPAIGN_READY)) return 0;
    out->size = sizeof(*out);
    out->abi = CT_PLUGIN_ABI;
    out->id = "field_ledger";
    out->on_event = count_event;
    return 1;
}
#endif
