/* Expeditions and party overhaul. Compiles against the public SDK alone. */
#include "georamod_party.h"
static unsigned draw(unsigned *state, unsigned bound) {
    unsigned x = (*state += 0x9e3779b9u);
    x = (x ^ (x >> 16)) * 0x85ebca6bu;
    x = (x ^ (x >> 13)) * 0xc2b2ae35u;
    return (x ^ (x >> 16)) % bound;
}
static int decide(gm_exchange *box) {
    const int32_t *a = box->settings;
    uint32_t *out = box->state;
    if (box->phase != GM_PARTY) return 1;
    switch (box->request_id) {
    case GM_BOARD: {
        static const unsigned char first[] = {9,10,12,26,11}, size[] = {1,1,14,10,1};
        unsigned seed = a[0], used = 0, total = 0;
        for (int i=0; i<5; ++i) total += a[2+i];
        for (int i=0; i<3 && total; ++i) {
            unsigned roll = draw(&seed,total);
            for (int k=0; k<5; ++k) {
                if (used & (1u<<k)) continue;
                unsigned w = a[k+2];
                if (roll >= w) { roll -= w; continue; }
                total -= w;
                used |= 1u<<k;
                unsigned job = first[k] + draw(&seed,size[k]);
                out[i] = a[1] & (1<<i) ? 45 : job;
                break;
            }
        }
        out[3] = 7;
        out[4] = 8;
        break;
    }
    case GM_LOCK: {
        unsigned seed = a[0]*0x9e3779b9u + a[1]*0x85ebca6bu;
        seed ^= seed >> 16;
        seed *= 0xc2b2ae35u;
        seed ^= seed >> 13;
        out[0] = a[2] == 7 ? 36 + seed%9 : (unsigned)a[2];
        break;
    }
    case GM_BONUS: out[0] = 2*a[0]; break;
    case GM_CAPACITY: out[0] = a[0] < 2; break;
    case GM_GREETING:
        out[0] = !(a[1]&1) ? 1 : a[0]>=5 && !(a[1]&2) ? 2 : a[0]>=15 && !(a[1]&4) ? 3 : 0;
        break;
    case GM_SPAWN:
        out[0] = a[3] ? a[0]==8 && a[2]==1 : a[0]>=2 && a[0]<8 && a[1]==1;
        break;
    case GM_CLEAR:
        out[0] = a[1] + (a[0] && a[1]<3);
        out[1] = a[2] - (!a[0] && !a[3] && a[2]>0);
        break;
    case GM_AP: {
        static const unsigned char rates[] = {100,3,25,2,100,25};
        if ((unsigned)a[0]>=sizeof rates) return 0;
        out[0] = rates[a[0]] * (unsigned)a[1];
        break;
    }
    case GM_SUPPORT: out[0] = a[0]==1; break;
    case GM_PERIOD: out[0] = (unsigned)a[0]*4 + a[1]/6; break;
    case GM_ASSIGN: out[0] = a[0]<26 && a[1]<3 && (a[2]<3 || !a[1]) && !a[3] && a[4]; break;
    case GM_TRAVELS: out[0] = a[1] || (a[2] && (a[0]==1 || a[0]==2)); break;
    case GM_CLAIM: out[0] = a[0]>=3 && !a[2] && !a[3] && a[4]; break;
    case GM_PROMOTE: out[0] = a[0]<26 && a[1]!=26 && a[2]<3 && !a[3] && a[4]; break;
    default: return 0;
    }
    return 1;
}
#ifdef __wasm__
GM_CALLBACK { return decide(&gm); }
#endif
