#ifndef DSFL_WAV_H
#define DSFL_WAV_H

#include <stdint.h>

typedef enum {
    WAV_OK = 0,
    WAV_ERR_OPEN,
    WAV_ERR_NOT_WAV,
    WAV_ERR_FORMAT,
    WAV_ERR_EMPTY,
    WAV_ERR_TOO_BIG,
    WAV_ERR_NOMEM,
    WAV_ERR_READ,
    WAV_ERR_MP3
} WavResult;

typedef struct {
    int16_t *data;
    uint32_t bytes;
    uint32_t frames;
    uint32_t rate;
} WavSample;

WavResult wav_probe(const char *path, uint32_t *outBytes, uint32_t *outRate);

WavResult wav_load(const char *path, uint32_t maxBytes, WavSample *out);

const char *wav_error_str(WavResult r);

/* Load at 1/d of the sample rate (at least); 1 = normal. Used to fit very long samples. */
void wav_set_min_decim(int d);

uint32_t wav_cycle_len(const char *path);

#endif
