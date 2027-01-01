#ifndef GEORAMOD_AUDIO_H
#define GEORAMOD_AUDIO_H
/* Optional ABI 1 extension. For Wasm include georamod_wasm.h first.
 * Return one command from an event. The request ID is a plugin-local
 * voice handle. Use increasing nonzero IDs for new plays until shutdown.
 * Gain is 0..100 percent. Pan is -100 (left) to 100 (right). */
#include "chronicle_plugin.h"

#define CT_AUDIO_API_VERSION 1u
enum { CT_AUDIO_READY = 2u };
enum { CT_AUDIO_PLAY_V1 = 0xa701, CT_AUDIO_UPDATE_V1, CT_AUDIO_STOP_V1 };

static inline int32_t ct_audio_mix(int32_t gain, int32_t pan) {
    if (gain < 0 || gain > 100 || pan < -100 || pan > 100) return -1;
    return gain * 201 + pan + 100;
}
static inline ct_command ct_audio_play(uint32_t handle, int32_t cue, int32_t gain, int32_t pan) {
    ct_command cmd = {sizeof(ct_command), CT_AUDIO_PLAY_V1, handle, cue, ct_audio_mix(gain, pan)};
    return cmd;
}
static inline ct_command ct_audio_update(uint32_t handle, int32_t gain, int32_t pan) {
    ct_command cmd = {sizeof(ct_command), CT_AUDIO_UPDATE_V1, handle, 0, ct_audio_mix(gain, pan)};
    return cmd;
}
static inline ct_command ct_audio_stop(uint32_t handle) {
    ct_command cmd = {sizeof(ct_command), CT_AUDIO_STOP_V1, handle, 0, 0};
    return cmd;
}
#endif
