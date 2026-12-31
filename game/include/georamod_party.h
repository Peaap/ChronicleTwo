#ifndef GEORAMOD_PARTY_H
#define GEORAMOD_PARTY_H
#include "georamod_wasm.h"
/* Optional synchronous policy ABI. Inputs are by value in settings[], outputs
 * in state[]. No plugin state, commands or mutable game objects are shared. */
enum { GM_PARTY = 4 }; /* gm.phase, request_id selects a query */
enum gm_party_query {
    GM_BOARD = 1,   /* period,taken,5 category weights -> 5 job IDs, 45 = taken */
    GM_LOCK,        /* period,member,offer -> locked job */
    GM_BONUS,       /* best clears -> ABS percent */
    GM_CAPACITY,    /* away -> may send */
    GM_GREETING,    /* completed,seen -> greeting */
    GM_SPAWN,       /* chapter,car,mine unlocked,at mine -> spawn */
    GM_CLEAR,       /* travelling,clears,remaining,active -> clears,remaining */
    GM_AP,          /* reason,count -> percent */
    GM_SUPPORT,     /* role -> contributes passive */
    GM_PERIOD,      /* day,whole hour -> rotation */
    GM_ASSIGN,      /* member,role,requested,active,recruited -> may assign */
    GM_TRAVELS,     /* role,active,recruited -> travels */
    GM_CLAIM,       /* job,choice,remaining,active,recruited -> claimable */
    GM_PROMOTE      /* member,current active,role,active,recruited -> may promote */
};
enum gm_ap_reason { GM_TRAIN, GM_CLOCK, GM_MEAL, GM_KILL, GM_BOSS, GM_FLOOR };
#endif
