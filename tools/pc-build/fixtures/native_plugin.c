/* Negative and lifecycle fixture. Build outside the release tree. */
#include "chronicle_plugin.h"
#include <stdio.h>

static const ct_host *host;
static void CT_CALL callback(const ct_event *event, ct_command *out) {
    if (event->kind == CT_MODE_BEGIN) host->log("probe: begin");
    if (event->kind == CT_MODE_END) host->log("probe: end");
    if (event->kind == CT_FLOOR_CLEAR || event->kind == CT_REWARD_GRANTED ||
        event->kind == CT_MONSTER_DEFEATED || event->kind == CT_FLOOR_ENTER) {
        out->kind = CT_GRANT_SUPPLY;
        out->quantity = event->level == 2 ? 10 : 1;
        out->item = event->level == 1 ? 0x131 : CT_GUN_REPAIR_POWDER;
        out->request_id = event->kind;
    }
}
static void CT_CALL complete(uint32_t request, uint32_t result) {
    char msg[80];
    snprintf(msg, sizeof msg, "probe: request %u status %u", request, result);
    host->log(msg);
}
static void CT_CALL stop(void) { host->log("probe: shutdown"); }
CT_EXPORT int32_t CT_CALL ct_plugin_init(const ct_host *api, ct_plugin *out) {
    host = api;
    host->log("probe: init");
    out->size = sizeof(ct_plugin);
#ifdef BAD_ABI
    out->abi = 123;
#else
    out->abi = CT_PLUGIN_ABI;
#endif
    out->id = "probe";
    out->on_event = callback;
    out->on_result = complete;
    out->shutdown = stop;
    return 1;
}
