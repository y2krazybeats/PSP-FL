#define STB_VORBIS_NO_STDIO
#define STB_VORBIS_NO_PUSHDATA_API
#if defined(__GNUC__)
#pragma GCC diagnostic ignored "-Wunused-value"
#pragma GCC diagnostic ignored "-Wunused-variable"
#pragma GCC diagnostic ignored "-Wunused-but-set-variable"
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wmaybe-uninitialized"
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wimplicit-fallthrough"
#pragma GCC diagnostic ignored "-Wmisleading-indentation"
#pragma GCC diagnostic ignored "-Wstrict-aliasing"
#endif
#include "stb_vorbis.h"
#include "vorbis.h"

int vorbis_info_mem(const uint8_t *data, uint32_t len, int *channels, uint32_t *rate, uint32_t *frames)
{
    int err = 0;
    stb_vorbis *v = stb_vorbis_open_memory(data, (int)len, &err, NULL);
    if (!v) return 0;
    stb_vorbis_info in = stb_vorbis_get_info(v);
    *channels = in.channels;
    *rate = in.sample_rate;
    *frames = stb_vorbis_stream_length_in_samples(v);
    stb_vorbis_close(v);
    return *channels > 0 && *rate > 0;
}

uint32_t vorbis_decode_mono(const uint8_t *data, uint32_t len, int16_t *dst, uint32_t maxFrames, uint32_t decim)
{
    int err = 0;
    stb_vorbis *v = stb_vorbis_open_memory(data, (int)len, &err, NULL);
    if (!v) return 0;
    int ch = stb_vorbis_get_info(v).channels;
    if (ch < 1) ch = 1;
    if (decim < 1) decim = 1;
    static short buf[4096];
    int per = (int)(sizeof(buf) / sizeof(buf[0])) / ch;
    uint32_t out = 0, phase = 0;
    int32_t acc = 0;
    while (out < maxFrames) {
        int got = stb_vorbis_get_samples_short_interleaved(v, ch, buf, per * ch);
        if (got <= 0) break;
        for (int i = 0; i < got && out < maxFrames; i++) {
            int32_t s = 0;
            for (int c = 0; c < ch; c++) s += buf[i * ch + c];
            acc += s / ch;
            if (++phase == decim) {
                dst[out++] = (int16_t)(acc / (int32_t)decim);
                acc = 0;
                phase = 0;
            }
        }
    }
    stb_vorbis_close(v);
    return out;
}
