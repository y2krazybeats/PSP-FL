#if defined(__GNUC__)
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wimplicit-fallthrough"
#pragma GCC diagnostic ignored "-Wmaybe-uninitialized"
#pragma GCC diagnostic ignored "-Wunused-variable"
#pragma GCC diagnostic ignored "-Wunused-but-set-variable"
#pragma GCC diagnostic ignored "-Wshadow"
#endif
#define MINIMP3_IMPLEMENTATION
#define MINIMP3_NO_SIMD
#include <string.h>
#include "minimp3.h"
#include "mp3.h"

static uint32_t id3_skip(const uint8_t *d, uint32_t n)
{
    uint32_t off = 0;
    while (off + 10 <= n && !memcmp(d + off, "ID3", 3)) {
        uint32_t sz = ((uint32_t)(d[off + 6] & 0x7F) << 21) | ((uint32_t)(d[off + 7] & 0x7F) << 14) |
                      ((uint32_t)(d[off + 8] & 0x7F) << 7) | (uint32_t)(d[off + 9] & 0x7F);
        off += 10 + sz + ((d[off + 5] & 0x10) ? 10 : 0);
    }
    return off < n ? off : n;
}

int mp3_looks_like(const uint8_t *b, uint32_t n)
{
    if (n >= 3 && !memcmp(b, "ID3", 3)) return 1;
    /* frame sync + layer III, valid bitrate and sample-rate bits */
    return n >= 4 && b[0] == 0xFF && (b[1] & 0xE6) == 0xE2 && (b[2] & 0xF0) != 0xF0 && (b[2] & 0x0C) != 0x0C;
}

static mp3dec_t s_dec;

/* Encoder delay / padding from the Xing or Info frame (LAME, FFmpeg and most encoders write it),
   so a drum hit starts on time and loops have no gap. skip and total are in source samples. */
static void gapless(const uint8_t *d, uint32_t n, uint32_t *skip, uint32_t *total)
{
    *skip = 529 + 576; /* decoder delay + the usual encoder delay when there's no tag */
    *total = 0;
    if (n < 4 || d[0] != 0xFF) return;
    uint32_t spf = (d[1] & 0x08) ? 1152 : 576;
    uint32_t look = n < 200 ? n : 200;
    for (uint32_t x = 4; x + 16 <= look; x++) {
        if (memcmp(d + x, "Xing", 4) && memcmp(d + x, "Info", 4)) continue;
        uint32_t fl = (uint32_t)d[x + 4] << 24 | (uint32_t)d[x + 5] << 16 | (uint32_t)d[x + 6] << 8 | d[x + 7];
        uint32_t frames = 0, q = x + 8;
        if (fl & 1) {
            if (q + 4 > n) return;
            frames = (uint32_t)d[q] << 24 | (uint32_t)d[q + 1] << 16 | (uint32_t)d[q + 2] << 8 | d[q + 3];
            q += 4;
        }
        if (fl & 2) q += 4;
        if (fl & 4) q += 100;
        if (fl & 8) q += 4;
        uint32_t delay = 576, pad = 0;
        if (q + 24 <= n) {
            const uint8_t *e = d + q + 21;
            delay = (uint32_t)e[0] << 4 | e[1] >> 4;
            pad = (uint32_t)(e[1] & 15) << 8 | e[2];
            if (delay > 4096 || pad > 4096) delay = 576, pad = 0;
        }
        /* the tag frame itself decodes as one frame of silence */
        *skip = spf + delay + 529;
        if (frames && frames * spf > delay + pad) *total = frames * spf - delay - pad;
        return;
    }
}

int mp3_info_mem(const uint8_t *data, uint32_t len, int *channels, uint32_t *rate, uint32_t *frames)
{
    uint32_t off = id3_skip(data, len), total = 0, skip, want;
    gapless(data + off, len - off, &skip, &want);
    int ch = 0, hz = 0, good = 0;
    mp3dec_init(&s_dec);
    while (off < len) {
        mp3dec_frame_info_t fi;
        int n = mp3dec_decode_frame(&s_dec, data + off, (int)(len - off), NULL, &fi);
        if (!fi.frame_bytes) break;
        off += (uint32_t)fi.frame_bytes;
        if (n <= 0) continue;
        if (!good) ch = fi.channels, hz = fi.hz;
        good++;
        total += (uint32_t)n;
    }
    total = total > skip ? total - skip : 0;
    if (want && want < total) total = want;
    *channels = ch;
    *rate = (uint32_t)hz;
    *frames = total;
    return good > 0 && ch > 0 && hz > 0;
}

uint32_t mp3_decode_mono(const uint8_t *data, uint32_t len, int16_t *dst, uint32_t maxFrames, uint32_t decim)
{
    static mp3d_sample_t pcm[MINIMP3_MAX_SAMPLES_PER_FRAME];
    uint32_t off = id3_skip(data, len), out = 0, phase = 0, skip, want;
    int32_t acc = 0;
    if (decim < 1) decim = 1;
    gapless(data + off, len - off, &skip, &want);
    if (want && want / decim < maxFrames) maxFrames = want / decim;
    mp3dec_init(&s_dec);
    while (off < len && out < maxFrames) {
        mp3dec_frame_info_t fi;
        int n = mp3dec_decode_frame(&s_dec, data + off, (int)(len - off), pcm, &fi);
        if (!fi.frame_bytes) break;
        off += (uint32_t)fi.frame_bytes;
        int ch = fi.channels > 0 ? fi.channels : 1;
        for (int i = 0; i < n && out < maxFrames; i++) {
            if (skip) {
                skip--;
                continue;
            }
            int32_t s = 0;
            for (int c = 0; c < ch; c++) s += pcm[i * ch + c];
            acc += s / ch;
            if (++phase == decim) {
                dst[out++] = (int16_t)(acc / (int32_t)decim);
                acc = 0;
                phase = 0;
            }
        }
    }
    return out;
}
