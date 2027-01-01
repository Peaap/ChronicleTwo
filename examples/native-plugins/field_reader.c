/* Same state reader for Windows and wasm32. Enable read_state in its approval entry.
 * Report the last complete revision of each visit. Never retain a page pointer. */
#include "georamod_state.h"
#ifndef __wasm__
#include <stdio.h>
static const ct_host *api;
static int logged_pose;
#endif

static ct_state_cursor_v1 cursor;
static uint32_t mode, map, floor_id, character, money, melee, ranged, repairs;
static int complete;

static void begin(const ct_event *event) {
    cursor.mode_id = event->mode_id;
    cursor.revision = 0;
    cursor.next = 0;
    complete = 0;
}

static int read_page(const ct_state_page_v1 *p) {
    if (!ct_state_accept_v1(&cursor, p)) return 0;
    if (p->page == 0) {
        complete = 0;
        mode = p->mode;
        map = (uint32_t)(mode == CT_DUNGEON ? p->world.stage : p->world.map);
        floor_id = (uint32_t)p->world.floor;
        character = (uint32_t)p->player.character;
        money = (uint32_t)p->player.money;
        melee = ranged = repairs = 0;
    }
    for (uint32_t i = 0; i < p->count; ++i) {
        const ct_slot_v1 *s = &p->rows[i];
        if (s->place == CT_EQUIPPED && s->owner == CT_MAX) {
            if (s->slot == 0) melee = (uint32_t)s->item;
            if (s->slot == 1) ranged = (uint32_t)s->item;
        }
        if (s->item == CT_GUN_REPAIR_POWDER) repairs += (uint32_t)s->quantity;
    }
    complete = p->page + 1 == p->pages;
    return 1;
}

#ifdef __wasm__
GM_CALLBACK {
    if (gm.phase == GM_INIT) return gm_bind_state_v1();
    if (gm.phase == GM_STATE_V1) return read_page(&gm_page);
    if (gm.phase == GM_EVENT && gm.event.kind == CT_MODE_BEGIN) begin(&gm.event);
    if (gm.phase == GM_EVENT && gm.event.kind == CT_MODE_END && complete) {
        /* Only the example's own eight profile words, never campaign data. */
        gm.state[0] = mode;
        gm.state[1] = map;
        gm.state[2] = floor_id;
        gm.state[3] = character;
        gm.state[4] = money;
        gm.state[5] = melee;
        gm.state[6] = ranged;
        gm.state[7] = repairs;
    }
    return 1;
}
#else
CT_EXPORT void CT_CALL ct_plugin_state_v1(const ct_state_page_v1 *page) {
    if (!read_page(page)) {
        api->log("reader: unexpected page");
        return;
    }
    if (!logged_pose && page->player.has_pose) {
        char line[144];
        const ct_player_v1 *p = &page->player;
        snprintf(line, sizeof(line), "reader: actor=%d position=(%.2f, %.2f, %.2f) yaw=%.3f",
                 p->actor_slot, p->x, p->y, p->z, p->yaw);
        api->log(line);
        logged_pose = 1;
    }
}

static void CT_CALL observe(const ct_event *event, ct_command *out) {
    (void)out;
    if (event->kind == CT_MODE_BEGIN) {
        begin(event);
        logged_pose = 0;
    }
    if (event->kind == CT_MODE_END && complete) {
        char line[192];
        snprintf(line, sizeof(line), "reader: mode=%u map=%d floor=%d character=%u money=%u melee=%u ranged=%u repairs=%u",
                 mode, (int32_t)map, (int32_t)floor_id, character, money, melee, ranged, repairs);
        api->log(line);
    }
}

CT_EXPORT int32_t CT_CALL ct_plugin_init(const ct_host *host, ct_plugin *out) {
    if (host->abi != CT_PLUGIN_ABI || !(host->permissions & CT_STATE_READY)) return 0;
    api = host;
    out->size = sizeof(*out);
    out->abi = CT_PLUGIN_ABI;
    out->id = "field_reader";
    out->on_event = observe;
    return 1;
}
#endif
