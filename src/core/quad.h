#ifndef DSFL_QUAD_H
#define DSFL_QUAD_H
#include <stdint.h>
#include "engine.h"
#include "mixer.h"

#define QUAD_LAYERS 4
enum { QM_PAD = 0, QM_KEYS, QM_BELL, QM_PLUCK, QM_COUNT };
enum { QL_SRC = 0, QL_OCT, QL_SEMI, QL_DET, QL_LVL, QL_DEC, QL_POS, QL_N };
enum { QG_MODE = 1, QG_MOTION, QG_LOFI, QG_NOISE, QG_BRIGHT, QG_PRESET };

uint8_t *quad_params(Channel *c);
const uint8_t *quad_params_c(const Channel *c);
int quad_layer_off(int layer, int field);
int quad_src_count(void);
const char *quad_src_name(int s);
const char *quad_mode_name(int m);
int quad_preset_count(void);
const char *quad_preset_name(int i);
const char *quad_preset_group(int i);
void quad_apply_preset(Channel *c, int i);
int quad_render(const Channel *c, MixZone *z, int maxZones, uint32_t *bytes);
void quad_layer_view(const Channel *c, int layer, int16_t *out, int n);

#endif
