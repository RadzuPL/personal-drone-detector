/* Host test for the sound synth: lengths, termination, level, ramps. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "snd.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static void wav(const char *path, const int16_t *s, size_t n)
{
    FILE *f = fopen(path, "wb");
    if (!f) return;
    uint32_t d = (uint32_t)(n * 2), r = SND_RATE, br = SND_RATE * 2, sz = 36 + d;
    uint16_t pcm = 1, ch = 1, ba = 2, bits = 16;
    fwrite("RIFF", 1, 4, f); fwrite(&sz, 4, 1, f); fwrite("WAVEfmt ", 1, 8, f);
    uint32_t fl = 16; fwrite(&fl, 4, 1, f);
    fwrite(&pcm, 2, 1, f); fwrite(&ch, 2, 1, f); fwrite(&r, 4, 1, f); fwrite(&br, 4, 1, f);
    fwrite(&ba, 2, 1, f); fwrite(&bits, 2, 1, f);
    fwrite("data", 1, 4, f); fwrite(&d, 4, 1, f); fwrite(s, 2, n, f);
    fclose(f);
}

int main(int argc, char **argv)
{
    static const char *const names[SND_COUNT] = { "click", "glitch", "boot", "alert", "ok", "fail", "beat", "flat" };
    for (int id = 0; id < SND_COUNT; id++) {
        uint32_t len = snd_length((snd_id_t)id);
        CHECK(len > 0 && len <= SND_RATE * 2, "%s length %u", names[id], len);
        int16_t *buf = calloc(len + 1000, sizeof *buf);
        snd_voice_t v;
        snd_voice_start(&v, (snd_id_t)id, 100);
        size_t total = 0, n;
        while ((n = snd_voice_fill(&v, buf + total, 100)) > 0) total += n;
        CHECK(total == len, "%s rendered %zu of %u", names[id], total, len);
        CHECK(snd_voice_fill(&v, buf, 10) == 0, "%s keeps playing", names[id]);
        int peak = 0;
        for (size_t i = 0; i < total; i++) peak = abs(buf[i]) > peak ? abs(buf[i]) : peak;
        CHECK(peak > 4000, "%s too quiet (%d)", names[id], peak);
        CHECK(abs(buf[0]) < 2000 && abs(buf[total - 1]) < 2000, "%s starts/ends with a click", names[id]);
        /* volume scales */
        int16_t half[64];
        snd_voice_start(&v, (snd_id_t)id, 0);
        snd_voice_fill(&v, half, 64);
        int z = 0;
        for (int i = 0; i < 64; i++) z |= half[i];
        CHECK(z == 0, "%s not silent at volume 0", names[id]);
        if (argc > 1) {
            char p[256];
            snprintf(p, sizeof p, "%s/snd_%s.wav", argv[1], names[id]);
            wav(p, buf, total);
        }
        free(buf);
    }
    printf("snd tests: %s (%d failures)\n", fails ? "FAILED" : "OK", fails);
    return fails != 0;
}
