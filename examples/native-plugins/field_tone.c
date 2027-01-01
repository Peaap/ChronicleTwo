/* Compile this file as either a native DLL or a freestanding wasm32 module.
 * Enable the accompanying content pack to provide audio/field_tone/cues.json. */
#ifdef __wasm__
#include "georamod_wasm.h"
#endif
#include "georamod_audio.h"

static uint32_t serial, active, ready;

static void CT_CALL respond(const ct_event *event, ct_command *out) {
    if (!ready) return;
    if (event->kind == CT_FLOOR_ENTER) {
        active = ++serial;
        *out = ct_audio_play(active, 1, 50, 0);
    } else if (active && event->kind == CT_FLOOR_CLEAR) {
        *out = ct_audio_update(active, 25, 100);
    } else if (active && event->kind == CT_FLOOR_EXIT) {
        *out = ct_audio_stop(active);
        active = 0;
    } else if (event->kind == CT_MODE_END) active = 0;
}

static void CT_CALL result(uint32_t handle, uint32_t code) {
    if (handle == active && code != CT_GRANTED) active = 0;
}

#ifdef __wasm__
GM_CALLBACK {
    if (gm.abi != GM_ABI) return 0;
    if (gm.phase == GM_INIT) ready = gm.permissions & CT_AUDIO_READY;
    if (gm.phase == GM_EVENT) respond(&gm.event, &gm.command);
    if (gm.phase == GM_RESULT) result(gm.request_id, gm.result);
    return 1;
}
#else
CT_EXPORT int32_t CT_CALL ct_plugin_init(const ct_host *host, ct_plugin *out) {
    if (host->abi != CT_PLUGIN_ABI) return 0;
    ready = host->permissions & CT_AUDIO_READY;
    ct_plugin plugin = {sizeof(ct_plugin), CT_PLUGIN_ABI, "field_tone", respond, result, 0};
    *out = plugin;
    return 1;
}
#endif
