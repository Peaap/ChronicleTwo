/* Compile this same event counter as a native DLL and a Wasm guest. */
#ifdef __wasm__
#include "georamod_wasm.h"
GM_CALLBACK {
    if (gm.phase == GM_EVENT) ++gm.state[0];
    return 1;
}
#else
#include "chronicle_plugin.h"
static volatile uint32_t count;
static void CT_CALL count_event(const ct_event *event, ct_command *response) {
    (void)event;
    (void)response;
    ++count;
}
CT_EXPORT int32_t CT_CALL ct_plugin_init(const ct_host *host, ct_plugin *out) {
    (void)host;
    out->size = sizeof(*out);
    out->abi = CT_PLUGIN_ABI;
    out->id = "baseline";
    out->on_event = count_event;
    return 1;
}
#endif
