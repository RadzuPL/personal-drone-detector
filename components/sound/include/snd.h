/*
 * UI sound effects, synthesised on the fly (no samples in flash).
 * snd_voice_* is portable (host tests); snd_start/snd_play drive the
 * on-board I2S DAC (PCM5101 on the Waveshare board) and exist on ESP only.
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    SND_CLICK,      /* button tap                    */
    SND_GLITCH,     /* boot: emblem glitch-in        */
    SND_BOOT,       /* boot: wordmark chime          */
    SND_ALERT,      /* new drone on the radar        */
    SND_OK,         /* LARP job succeeded            */
    SND_FAIL,       /* LARP job failed / aborted     */
    SND_BEAT,       /* biomonitor heartbeat          */
    SND_FLAT,       /* biomonitor flatline (1 s)     */
    SND_COUNT
} snd_id_t;

#define SND_RATE 22050

/* Renderer: fill() writes mono 16-bit samples, returns how many (0 = done). */
typedef struct {
    const void *seg;
    uint32_t pos, len;
    uint32_t phase;         /* 16.16 cycle fraction */
    uint32_t noise;
    uint8_t vol;            /* 0..100 */
} snd_voice_t;

void snd_voice_start(snd_voice_t *v, snd_id_t id, uint8_t volume);
size_t snd_voice_fill(snd_voice_t *v, int16_t *out, size_t n);
/** Total length of a sound in samples at SND_RATE. */
uint32_t snd_length(snd_id_t id);

/* Device side (ESP-IDF). The newest snd_play() cuts the current sound. */
bool snd_start(int pin_bck, int pin_ws, int pin_dout);
void snd_play(snd_id_t id);
void snd_set_volume(uint8_t percent);   /* 0 = mute */

#ifdef __cplusplus
}
#endif
