/* Tiny segment synthesiser: square / triangle / noise with linear pitch sweep. */
#include <string.h>
#include "snd.h"

typedef enum { W_SIL, W_SQ, W_TRI, W_NOISE } wave_t;
typedef struct { uint16_t f0, f1, ms; uint8_t wave, amp; } seg_t;   /* amp 0..100 */

#define END { 0, 0, 0, 0, 0 }
static const seg_t s_click[]  = { { 2200, 1800, 12, W_SQ, 35 }, END };
static const seg_t s_glitch[] = { { 0, 0, 40, W_NOISE, 40 }, { 0, 0, 30, W_SIL, 0 }, { 0, 0, 25, W_NOISE, 50 },
                                  { 180, 90, 60, W_SQ, 30 }, { 0, 0, 35, W_NOISE, 35 }, END };
static const seg_t s_boot[]   = { { 523, 523, 90, W_TRI, 70 }, { 784, 784, 90, W_TRI, 70 },
                                  { 1047, 1047, 260, W_TRI, 70 }, END };
static const seg_t s_alert[]  = { { 1400, 2000, 90, W_SQ, 45 }, { 0, 0, 50, W_SIL, 0 },
                                  { 1400, 2000, 90, W_SQ, 45 }, END };
static const seg_t s_ok[]     = { { 880, 880, 80, W_SQ, 40 }, { 1320, 1320, 160, W_SQ, 40 }, END };
static const seg_t s_fail[]   = { { 300, 180, 420, W_SQ, 50 }, END };
static const seg_t s_beat[]   = { { 1000, 1000, 70, W_TRI, 70 }, END };
static const seg_t s_flat[]   = { { 1000, 1000, 1000, W_TRI, 70 }, END };

static const seg_t *const s_snd[SND_COUNT] = {
    [SND_CLICK] = s_click, [SND_GLITCH] = s_glitch, [SND_BOOT] = s_boot, [SND_ALERT] = s_alert,
    [SND_OK] = s_ok, [SND_FAIL] = s_fail, [SND_BEAT] = s_beat, [SND_FLAT] = s_flat,
};

#define RAMP 64   /* samples of fade in/out per segment: no clicks */

static void seg_begin(snd_voice_t *v)
{
    const seg_t *s = v->seg;
    v->pos = 0;
    v->len = (uint32_t)s->ms * SND_RATE / 1000;
}

void snd_voice_start(snd_voice_t *v, snd_id_t id, uint8_t volume)
{
    memset(v, 0, sizeof *v);
    v->noise = 0x1234567u;
    v->vol = volume > 100 ? 100 : volume;
    if ((unsigned)id >= SND_COUNT) return;
    v->seg = s_snd[id];
    seg_begin(v);
}

uint32_t snd_length(snd_id_t id)
{
    if ((unsigned)id >= SND_COUNT) return 0;
    uint32_t n = 0;
    for (const seg_t *s = s_snd[id]; s->ms; s++) n += (uint32_t)s->ms * SND_RATE / 1000;
    return n;
}

size_t snd_voice_fill(snd_voice_t *v, int16_t *out, size_t n)
{
    size_t k = 0;
    while (k < n && v->seg) {
        const seg_t *s = v->seg;
        if (!s->ms) { v->seg = NULL; break; }
        if (v->pos >= v->len) { v->seg = s + 1; seg_begin(v); continue; }

        /* frequency sweeps linearly over the segment */
        uint32_t f = s->f0 + (uint32_t)(((int32_t)s->f1 - (int32_t)s->f0) * (int32_t)v->pos / (int32_t)v->len);
        v->phase += (f << 16) / SND_RATE;
        int32_t x;   /* -32767..32767 */
        switch (s->wave) {
        case W_SQ:  x = (v->phase & 0x8000) ? 32767 : -32767; break;
        case W_TRI: { int32_t p = v->phase & 0xFFFF; x = p < 0x8000 ? -32767 + p * 2 : 32767 - (p - 0x8000) * 2; break; }
        case W_NOISE: v->noise = v->noise * 1103515245u + 12345u; x = (int32_t)(v->noise >> 16) - 32768; break;
        default: x = 0; break;
        }
        uint32_t env = 256;
        if (v->pos < RAMP) env = v->pos * 256 / RAMP;
        else if (v->len - v->pos <= RAMP) env = (v->len - v->pos) * 256 / RAMP;
        x = x * s->amp / 100 * v->vol / 100;
        out[k++] = (int16_t)(x * (int32_t)env / 256);
        v->pos++;
    }
    return k;
}
