#ifndef CHRONICLE_PLUGIN_H
#define CHRONICLE_PLUGIN_H
/* GeoraMod SDK v1 for Chronicle Two on Windows x64.
 * Compile as C11 or C++ with default packing.
 * All callbacks are synchronous on the game thread. Copy any values needed later.
 * Only the ct_host table remains valid through shutdown. Never retain event or
 * response pointers, throw across the ABI, or run work in DllMain. */
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

#define CT_PLUGIN_ABI 1u
#define CT_EXPORT __declspec(dllexport)
#define CT_CALL __cdecl

enum ct_event_kind {
    CT_FLOOR_ENTER = 1,
    CT_FLOOR_EXIT = 2,
    CT_FLOOR_CLEAR = 3,
    CT_MONSTER_HP_LOST = 4,
    CT_LETHAL_HIT = 5,
    CT_MONSTER_DEFEATED = 6,
    CT_CHARACTER_DAMAGED = 7,
    CT_HIT_KO = 8,
    CT_DEATH = 9,
    CT_ITEM_ACQUIRED = 10,
    CT_ITEM_REMOVED = 11,
    CT_EQUIPMENT_CHANGED = 12,
    CT_REWARD_GRANTED = 13,
    CT_EXPEDITION_SENT = 14,
    CT_EXPEDITION_COLLECTED = 15,
    CT_BACK_ROOM_CLAIMED = 16,
    CT_FUSION_GAINED = 17,
    CT_FUSION_SPENT = 18,
    CT_SPECIALIST_FUSION = 19,
    CT_WEAPON_LEVEL = 20,
    CT_BUILD_UP = 21,
    CT_WEAPON_ABS = 22,
    CT_WEAR = 23,
    CT_REPAIR_USED = 24,
    CT_FP = 25,
    CT_SPHEDA_LOSS = 26,
    CT_SPHEDA_WIN = 27,
    CT_SPHEDA_MEDAL = 28,
    CT_SPHEDA_UNFINISHED = 29,
    CT_SPHEDA_RETRY = 30,
    CT_SPHEDA_REVISIT = 31,
    CT_SPHEDA_COURSE_READY = 32,
    CT_SPHEDA_PLAY_STOPPED = 33,
    CT_SPHEDA_STROKES_CONSUMED = 34,
    CT_AUTOSAVE_SUCCEEDED = 35,
    CT_AUTOSAVE_FAILED = 36,
    CT_ACTOR_SPAWNED = 37,
    CT_ACTOR_RETIRED = 38,
    CT_MODE_BEGIN = 1000,
    CT_MODE_END = 1001
};

enum ct_mode { CT_TOWN = 1, CT_DUNGEON = 2 };
enum ct_permission { CT_ALLOW_REWARD = 1 };
enum ct_command_kind { CT_NONE = 0, CT_GRANT_SUPPLY = 1 };
enum ct_supply {
    CT_RESURRECTION_POWDER = 0x111, CT_STAMINA_DRINK = 0x112,
    CT_REPAIR_POWDER = 0x126, CT_GUN_REPAIR_POWDER = 0x12a
};
enum ct_result {
    CT_GRANTED = 1, CT_DENIED = 2, CT_INVALID = 3, CT_QUEUE_FULL = 4,
    CT_REJECTED = 5, CT_CANCELLED = 6
};

typedef struct ct_event {
    uint32_t size, kind, mode, credited;
    uint64_t mode_id, generation;
    double amount;
    int32_t item, companion, monster, level, target;
    int32_t stage, floor, character, slot, job;
} ct_event;

/* Leave kind = CT_NONE for an observation. At most one response per event.
 * Supply commands are allowed on floor clear, credited defeat or Spheda win.
 * Each accepted request is scoped to the active mode. */
typedef struct ct_command {
    uint32_t size, kind, request_id;
    int32_t item, quantity;
} ct_command;

typedef struct ct_host {
    uint32_t size, abi, permissions;
    void (CT_CALL *log)(const char *message);
} ct_host;

/* Optional export ct_plugin_configure receives these values before init.
 * Copy before returning. Booleans are 0/1 and choices use zero-based indices.
 * Return 1 to accept. Existing ABI 1 plugins need no changes. */
enum ct_setting_type { CT_BOOL = 1, CT_INTEGER = 2, CT_CHOICE = 3 };
typedef struct ct_setting {
    const char *key;
    uint32_t type;
    int32_t value;
} ct_setting;
typedef int32_t (CT_CALL *ct_configure_fn)(const ct_setting *settings, uint32_t count);

typedef struct ct_plugin {
    uint32_t size, abi;
    const char *id;
    void (CT_CALL *on_event)(const ct_event *event, ct_command *response);
    void (CT_CALL *on_result)(uint32_t request_id, uint32_t result);
    void (CT_CALL *shutdown)(void);
} ct_plugin;

/* Export this single symbol. Return 1 on success, 0 to decline.
 * Set size = sizeof(ct_plugin), abi = CT_PLUGIN_ABI and a static, matching id.
 * Only on_event is mandatory. The host owns the output buffer. */
#ifndef CT_HOST_BUILD
CT_EXPORT int32_t CT_CALL ct_plugin_init(const ct_host *host, ct_plugin *out);
#endif

#ifdef __cplusplus
}
#endif
#endif
