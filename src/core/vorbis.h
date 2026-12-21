#ifndef DSFL_VORBIS_H
#define DSFL_VORBIS_H
#include <stdint.h>

int vorbis_info_mem(const uint8_t *data, uint32_t len, int *channels, uint32_t *rate, uint32_t *frames);
uint32_t vorbis_decode_mono(const uint8_t *data, uint32_t len, int16_t *dst, uint32_t maxFrames, uint32_t decim);

#endif
