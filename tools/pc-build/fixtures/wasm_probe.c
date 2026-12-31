#include "georamod_wasm.h"
GM_CALLBACK {
    if (gm.phase == GM_INIT) return 1;
    if (gm.phase == GM_RESULT) {
        if (gm.result <= CT_CANCELLED) gm.state[gm.result]++;
        return 1;
    }
#ifdef SPIN
    for (;;) { __asm__ volatile(""); }
#elif defined(TRAP)
    __builtin_trap();
#elif defined(BOUNDS)
    *(volatile unsigned int *)(uintptr_t)65536 = 1;
#elif defined(GROW)
    if (__builtin_wasm_memory_grow(0, 1) != (uint32_t)-1) return 0;
#elif defined(COMMANDS)
    const ct_event *event = &gm.event;
    if (event->kind == CT_FLOOR_CLEAR || event->kind == CT_REWARD_GRANTED ||
        event->kind == CT_MONSTER_DEFEATED || event->kind == CT_FLOOR_ENTER) {
        gm.command.kind = CT_GRANT_SUPPLY;
        gm.command.quantity = event->level == 2 ? 10 : 1;
        gm.command.item = event->level == 1 ? 0x131 : CT_GUN_REPAIR_POWDER;
        gm.command.request_id = event->kind;
    }
#else
    if (gm.event.kind <= 32) gm.state[1] |= 1u << (gm.event.kind - 1);
    else if (gm.event.kind <= 38) gm.state[2] |= 1u << (gm.event.kind - 33);
    gm.state[3] = gm.settings[0];
    gm.state[4] += gm.event.kind == CT_MODE_BEGIN;
    gm.state[5] += gm.event.kind == CT_MODE_END;
    gm.state[6] += gm.event.kind == CT_ACTOR_SPAWNED;
    gm.state[7] += gm.event.kind == CT_FLOOR_ENTER;
#endif
    ++gm.state[0];
    return 1;
}
