#ifndef DSFL_MP3_H
#define DSFL_MP3_H
#include <stdint.h>

/* MP3 in memory (minimp3, public domain). Skips an ID3v2 tag at the start. */
int mp3_info_mem(const uint8_t *data, uint32_t len, int *channels, uint32_t *rate, uint32_t *frames);
uint32_t mp3_decode_mono(const uint8_t *data, uint32_t len, int16_t *dst, uint32_t maxFrames, uint32_t decim);
/* 1 if these bytes start like an MP3 file (ID3 tag or an MPEG audio frame). */
int mp3_looks_like(const uint8_t *b, uint32_t n);

#endif
