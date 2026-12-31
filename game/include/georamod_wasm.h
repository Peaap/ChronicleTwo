#ifndef GEORAMOD_WASM_H
#define GEORAMOD_WASM_H
/* Experimental GeoraMod wasm32 ABI 1. Little endian, default packing.
 * No pointer, handle or executable address crosses the exchange boundary. */
#ifndef CHRONICLE_PLUGIN_H
#define CT_HOST_BUILD
#include "chronicle_plugin.h"
#undef CT_HOST_BUILD
#endif

enum { GM_ABI = 1, GM_INIT = 1, GM_EVENT = 2, GM_RESULT = 3 };
typedef struct gm_exchange {
    uint32_t abi, phase, permissions, setting_count;
    int32_t settings[32]; /* manifest order, as in ct_setting.value */
    uint32_t state[8];    /* per profile and plugin, persisted on mode exit */
    uint32_t request_id, result;
    ct_event event;
    ct_command command;
} gm_exchange;
#ifdef __wasm__
static gm_exchange gm;
__attribute__((export_name("ct_exchange"))) uint32_t gm_address(void) {
    return (uint32_t)(uintptr_t)&gm;
}
#define GM_CALLBACK __attribute__((export_name("ct_dispatch"))) int32_t gm_dispatch(void)
#endif
#endif
