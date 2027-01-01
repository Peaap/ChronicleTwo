#ifndef GEORAMOD_STATE_H
#define GEORAMOD_STATE_H
/* Optional state channel. Enable read_state in the plugin approval entry.
 * Values are copies. No pointer in a page addresses game or plugin objects. */
#ifdef __wasm__
#include "georamod_wasm.h"
#else
#include "chronicle_plugin.h"
#endif

enum { CT_STATE_READY = 4u, CT_STATE_ROWS = 64, CT_STATE_BIND_V1 = 0xb101, GM_STATE_V1 = 5 };
enum ct_place_v1 {
    CT_BAG = 1, CT_OVERFLOW = 2, CT_QUICK = 3, CT_EQUIPPED = 4, CT_RIDEPOD_PART = 5
};
enum ct_character_v1 { CT_MAX = 0, CT_MONICA = 1, CT_RIDEPOD = 2, CT_TRANSFORMED = 3 };

typedef struct ct_world_v1 {
    int32_t map, interior, stage, floor; /* -1 when unavailable */
    int32_t chapter, progress, day, minute; /* minute of day */
    uint32_t back_room, trial;
} ct_world_v1;

typedef struct ct_vitals_v1 {
    float hp, max_hp; /* energy for the Ridepod */
    uint32_t conditions, defence; /* humans only */
} ct_vitals_v1;

typedef struct ct_player_v1 {
    int32_t character, money, medals, companion, transformation;
    uint32_t party_mask;
    ct_vitals_v1 vitals[3]; /* Max, Monica, Ridepod */
    int32_t actor_slot; /* -1 when no live player model is assigned */
    uint32_t has_pose;
    float x, y, z, yaw; /* game world units and radians */
} ct_player_v1;

typedef struct ct_slot_v1 {
    int32_t place, owner, slot; /* place-relative slot, owner -1 for shared storage */
    int32_t item, quantity, family;
    int32_t level, synthesis; /* -1 when not a weapon */
    float durability, max_durability, abs, max_abs;
} ct_slot_v1;

/* All occupied rows, ordered by location. The same revision is delivered in
 * consecutive pages on one game tick. Even an empty inventory has page 0. */
typedef struct ct_state_page_v1 {
    uint32_t size, mode;
    uint64_t mode_id, revision;
    uint32_t page, pages, count, total;
    uint32_t bag_capacity, overflow_capacity;
    ct_world_v1 world;
    ct_player_v1 player;
    ct_slot_v1 rows[CT_STATE_ROWS];
} ct_state_page_v1;

#if defined(__cplusplus)
static_assert(sizeof(ct_state_page_v1) == 3256, "Unexpected state packing");
#elif defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L
_Static_assert(sizeof(ct_state_page_v1) == 3256, "Unexpected state packing");
#endif

/* Reset on CT_MODE_BEGIN with {event.mode_id, 0, 0}. Discard on CT_MODE_END. */
typedef struct ct_state_cursor_v1 {
    uint64_t mode_id, revision;
    uint32_t next;
} ct_state_cursor_v1;

static inline int ct_state_accept_v1(ct_state_cursor_v1 *cursor, const ct_state_page_v1 *p) {
    if (!cursor || !p || p->size != sizeof(*p) || !cursor->mode_id || p->mode_id != cursor->mode_id ||
        !p->revision || p->count > CT_STATE_ROWS || p->page >= p->pages ||
        p->pages != (p->total ? (p->total - 1) / CT_STATE_ROWS + 1 : 1) ||
        p->count != (p->page + 1 == p->pages ? p->total - p->page * CT_STATE_ROWS : CT_STATE_ROWS))
        return 0;
    if (p->page == 0) {
        if (p->revision <= cursor->revision) return 0;
        cursor->revision = p->revision;
    } else if (p->revision != cursor->revision || p->page != cursor->next) return 0;
    cursor->next = p->page + 1;
    return 1;
}

#ifdef __wasm__
static ct_state_page_v1 gm_page;
/* Call from GM_INIT. Read gm_page only during GM_STATE_V1. */
static inline int gm_bind_state_v1(void) {
    if (gm.phase != GM_INIT || !(gm.permissions & CT_STATE_READY)) return 0;
    gm.command.size = sizeof(ct_command);
    gm.command.kind = CT_STATE_BIND_V1;
    gm.command.item = (int32_t)(uintptr_t)&gm_page;
    gm.command.quantity = sizeof(gm_page);
    return 1;
}
#else
typedef void (CT_CALL *ct_state_fn_v1)(const ct_state_page_v1 *);
#ifndef CT_HOST_BUILD
#ifdef __cplusplus
extern "C"
#endif
CT_EXPORT void CT_CALL ct_plugin_state_v1(const ct_state_page_v1 *page);
#endif
#endif
#endif
