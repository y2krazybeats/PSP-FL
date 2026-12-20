#ifndef DSFL_CHOP_H
#define DSFL_CHOP_H
#include <stdint.h>

int chop_even(uint32_t frames, int n, uint32_t *out);
int chop_detect(const int16_t *data, uint32_t frames, uint32_t rate, int max, uint32_t *out);
uint32_t chop_snap_zero(const int16_t *data, uint32_t frames, uint32_t pos, uint32_t radius);
int chop_insert(uint32_t *slices, int *n, int max, uint32_t pos, uint32_t totalFrames, uint32_t minGap);
int chop_split(uint32_t *slices, int *n, int max, int idx, uint32_t totalFrames, uint32_t minGap);
int chop_delete(uint32_t *slices, int *n, int idx);
int chop_move(uint32_t *slices, int n, int idx, int64_t delta, uint32_t totalFrames, uint32_t minGap);

#endif
