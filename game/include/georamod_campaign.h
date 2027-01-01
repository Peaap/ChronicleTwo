#ifndef GEORAMOD_CAMPAIGN_H
#define GEORAMOD_CAMPAIGN_H
/* Optional ABI 1 extensions. Each permission is approved independently. */
#ifdef __wasm__
#include "georamod_wasm.h"
#else
#include "chronicle_plugin.h"
#endif

enum { CT_CAMPAIGN_READY = 8u, CT_ALLOW_INVENTORY = 16u, CT_ALLOW_EQUIPMENT = 32u };
enum { CT_CAMPAIGN_LOAD = 6, CT_CAMPAIGN_STORE = 7, CT_CAMPAIGN_WORDS = 8 };
enum { CT_CAMPAIGN_ACK_V1 = 0xc001 };
typedef struct ct_campaign_v1 {
    uint32_t size, phase, source_schema, target_schema;
    uint32_t words[CT_CAMPAIGN_WORDS];
} ct_campaign_v1;

/* On LOAD, source_schema == 0 means a fresh record. Migrate older data
 * before returning 1. STORE must be repeatable, even if a save fails.
 * Returning 0 leaves the previous record intact and suspends the plugin. */
typedef int32_t (CT_CALL *ct_campaign_fn_v1)(ct_campaign_v1 *);
#ifdef __wasm__
/* The host sends a temporary exchange. The usual profile words are untouched. */
static inline int gm_campaign_v1(ct_campaign_fn_v1 handle) {
    ct_campaign_v1 data = {sizeof(ct_campaign_v1), gm.phase, gm.request_id, gm.result, {0}};
    for (unsigned i = 0; i < CT_CAMPAIGN_WORDS; ++i) data.words[i] = gm.state[i];
    if (handle(&data) != 1) return 0;
    gm.command.size = sizeof(ct_command);
    gm.command.kind = CT_CAMPAIGN_ACK_V1;
    gm.command.request_id = gm.result;
    for (unsigned i = 0; i < CT_CAMPAIGN_WORDS; ++i) gm.state[i] = data.words[i];
    return 1;
}
#elif !defined(CT_HOST_BUILD)
#ifdef __cplusplus
extern "C"
#endif
CT_EXPORT int32_t CT_CALL ct_plugin_campaign_v1(ct_campaign_v1 *data);
#endif

/* Send on an eligible gameplay event. Use increasing nonzero IDs per mode.
 * The inventory operations use ct_supply IDs and quantities from 1 to 9.
 * Equip uses an expected item ID, zero-based main bag slot and character.
 * The host resolves the destination slot from the item type. */
enum { CT_ADD_SUPPLY_V1 = 0xc101, CT_REMOVE_SUPPLY_V1 = 0xc102, CT_EQUIP_V1 = 0xc103,
       CT_ADD_REGISTERED_V1 = 0xc104 };
/* R18. Requires CT_ALLOW_INVENTORY and a matching package metadata.id.
 * The host resolves the definition and adds 1–9 copies atomically. */
static inline ct_command ct_add_registered_v1(uint32_t request, int32_t item, int32_t quantity) {
    ct_command cmd = {sizeof(ct_command), CT_ADD_REGISTERED_V1, request, item, quantity};
    return cmd;
}
enum { CT_DUPLICATE_V1 = 7 };
static inline ct_command ct_equip_v1(uint32_t request, int32_t item, int32_t slot, int32_t character) {
    const int32_t packed = slot >= 0 && slot < 65536 && character >= 0 && character <= 1
        ? slot | (character << 16) : -1;
    ct_command cmd = {sizeof(ct_command), CT_EQUIP_V1, request, item, packed};
    return cmd;
}
#endif
