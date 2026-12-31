/* GeoraMod SDK v1 sample. Build a standalone DLL against the public header. */
#include "chronicle_plugin.h"
#include <stdio.h>
#include <string.h>

static const ct_host *host;
static uint32_t clears;
static int32_t quantity = 1, announce = 1, supply = CT_REPAIR_POWDER;

#ifdef __cplusplus
extern "C"
#endif
CT_EXPORT int32_t CT_CALL ct_plugin_configure(const ct_setting *settings, uint32_t count) {
    for (uint32_t i = 0; i < count; ++i) {
        const ct_setting *s = settings + i;
        if (!strcmp(s->key, "announce") && s->type == CT_BOOL) announce = s->value;
        else if (!strcmp(s->key, "quantity") && s->type == CT_INTEGER && s->value >= 1 && s->value <= 9)
            quantity = s->value;
        else if (!strcmp(s->key, "supply") && s->type == CT_CHOICE && s->value <= 1)
            supply = s->value ? CT_GUN_REPAIR_POWDER : CT_REPAIR_POWDER;
        else return 0;
    }
    return 1;
}

static void CT_CALL record(const ct_event *event, ct_command *reply) {
    char text[144];
    if (event->kind == CT_MODE_BEGIN) {
        clears = 0;
        host->log(event->mode == CT_DUNGEON ? "journal: dungeon" : "journal: town");
    } else if (event->kind == CT_FLOOR_ENTER) {
        snprintf(text, sizeof text, "journal: stage %d floor %d", event->stage, event->floor);
        host->log(text);
    } else if (event->kind == CT_FLOOR_CLEAR) {
        if (announce) host->log("journal: floor cleared");
        if (++clears == 1 && (host->permissions & CT_ALLOW_REWARD)) {
            reply->kind = CT_GRANT_SUPPLY;
            reply->request_id = 1;
            reply->item = supply;
            reply->quantity = quantity;
        }
    } else if (event->kind == CT_FLOOR_EXIT) {
        host->log("journal: floor exit");
    } else if (event->kind == CT_MODE_END) {
        host->log("journal: leave");
    }
}

static void CT_CALL result(uint32_t request, uint32_t status) {
    if (request == 1)
        host->log(status == CT_GRANTED ? "journal: repair powder granted" : "journal: reward not applied");
}

static void CT_CALL stop(void) {
    host->log("journal: shutdown");
    host = NULL;
}

CT_EXPORT int32_t CT_CALL ct_plugin_init(const ct_host *api, ct_plugin *plugin) {
    if (!api || api->abi != CT_PLUGIN_ABI || api->size < sizeof(ct_host)) return 0;
    host = api;
    char config[96];
    snprintf(config, sizeof config, "journal settings: announce=%d quantity=%d supply=%d",
             announce, quantity, supply);
    host->log(config);
    plugin->size = sizeof(ct_plugin);
    plugin->abi = CT_PLUGIN_ABI;
    plugin->id = "field_journal";
    plugin->on_event = record;
    plugin->on_result = result;
    plugin->shutdown = stop;
    return 1;
}
