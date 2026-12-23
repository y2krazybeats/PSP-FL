#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "quad.h"
#include "../syrum/synth.h"

#define QR 32000
#define TN 2048
#define PI2 6.28318530718f

enum { S_SINE, S_TRI, S_SAW, S_SQUARE, S_PULSE, S_CHOIR, S_ORGAN, S_GLASS, S_STRINGS, S_AIR, S_BELL, S_TINE, S_SYR0, S_COUNT = S_SYR0 + 10 };
static const char *const k_src[S_COUNT] = { "Sine", "Triangle", "Saw", "Square", "Pulse", "Choir", "Organ", "Glass", "Strings", "Air",
    "Bell", "Tine", "Basic WT", "PWM WT", "Formant WT", "Sweep WT", "Glass Bell", "Monster", "Sync", "Fold", "Bitstep", "8-Bit" };
static const char *const k_mode[QM_COUNT] = { "Pad", "Keys", "Bell", "Pluck" };

uint8_t *quad_params(Channel *c) { return (uint8_t *)c->slice; }
const uint8_t *quad_params_c(const Channel *c) { return (const uint8_t *)c->slice; }
int quad_layer_off(int layer, int field) { return 8 + layer * 8 + field; }
int quad_src_count(void) { return S_COUNT; }
const char *quad_src_name(int s) { return s >= 0 && s < S_COUNT ? k_src[s] : "?"; }
const char *quad_mode_name(int m) { return m >= 0 && m < QM_COUNT ? k_mode[m] : "?"; }

typedef struct {
    const char *name, *group;
    uint8_t mode, motion, lofi, noise, bright;
    uint8_t atk, dec, sus, rel, cut;
    struct { uint8_t src; int8_t oct, semi; uint8_t det, lvl, dec, pos; } l[QUAD_LAYERS];
} QPreset;

static const QPreset k_pre[] = {
    { "Glass Cathedral", "Pads + Strings", QM_PAD, 55, 0, 6, 70, 70, 60, 127, 90, 110,
        { { S_GLASS, 0, 0, 18, 90, 0, 0 }, { S_SYR0 + 4, 1, 0, 24, 55, 0, 2 }, { S_SINE, -1, 0, 0, 60, 0, 0 }, { S_AIR, 0, 0, 0, 20, 0, 0 } } },
    { "Warm Blanket", "Pads + Strings", QM_PAD, 35, 10, 4, 40, 80, 60, 127, 90, 80,
        { { S_SAW, 0, 0, 30, 80, 0, 0 }, { S_TRI, -1, 0, 10, 70, 0, 0 }, { S_STRINGS, 0, 7, 20, 35, 0, 0 }, { S_SINE, -2, 0, 0, 40, 0, 0 } } },
    { "Night Drive", "Synth Long", QM_PAD, 70, 0, 8, 55, 50, 60, 120, 85, 95,
        { { S_SYR0 + 3, 0, 0, 22, 85, 0, 1 }, { S_SAW, 0, 0, 40, 60, 0, 0 }, { S_SQUARE, -1, 0, 10, 40, 0, 0 }, { S_AIR, 0, 0, 0, 25, 0, 0 } } },
    { "Choir Cloud", "Human Voices", QM_PAD, 45, 0, 10, 50, 90, 50, 127, 95, 90,
        { { S_CHOIR, 0, 0, 20, 90, 0, 0 }, { S_CHOIR, 1, 0, 26, 45, 0, 0 }, { S_SINE, -1, 0, 0, 40, 0, 0 }, { S_AIR, 0, 0, 0, 30, 0, 0 } } },
    { "Ice Sheet", "Pads + Strings", QM_PAD, 80, 0, 12, 85, 60, 70, 127, 95, 120,
        { { S_SYR0 + 4, 1, 0, 30, 70, 0, 4 }, { S_GLASS, 0, 0, 20, 70, 0, 0 }, { S_PULSE, 0, 12, 15, 30, 0, 0 }, { S_AIR, 0, 0, 0, 35, 0, 0 } } },
    { "Analog Dream", "Synth Long", QM_PAD, 40, 5, 3, 45, 60, 60, 127, 85, 85,
        { { S_SAW, 0, 0, 45, 80, 0, 0 }, { S_SAW, 0, 0, 25, 60, 0, 0 }, { S_PULSE, -1, 0, 12, 45, 0, 0 }, { S_SINE, -2, 0, 0, 30, 0, 0 } } },
    { "Dark Matter", "Textures", QM_PAD, 60, 15, 10, 20, 70, 70, 127, 100, 55,
        { { S_SYR0 + 5, -1, 0, 20, 80, 0, 3 }, { S_SAW, -1, 0, 30, 60, 0, 0 }, { S_SINE, -2, 0, 0, 70, 0, 0 }, { S_AIR, 0, 0, 0, 20, 0, 0 } } },
    { "Sunrise Strings", "Pads + Strings", QM_PAD, 30, 0, 2, 60, 70, 60, 127, 85, 100,
        { { S_STRINGS, 0, 0, 25, 90, 0, 0 }, { S_STRINGS, 1, 0, 30, 45, 0, 0 }, { S_SAW, -1, 0, 15, 40, 0, 0 }, { S_CHOIR, 0, 0, 10, 25, 0, 0 } } },
    { "Rhodes Haze", "Keyboards", QM_KEYS, 15, 10, 2, 45, 0, 80, 60, 50, 90,
        { { S_TINE, 0, 0, 4, 90, 60, 0 }, { S_SINE, 0, 0, 6, 70, 70, 0 }, { S_SINE, 1, 0, 0, 20, 30, 0 }, { S_AIR, 0, 0, 0, 0, 0, 0 } } },
    { "Music Box", "Bells + Vibes", QM_BELL, 0, 5, 0, 85, 0, 70, 50, 40, 120,
        { { S_BELL, 1, 0, 0, 80, 45, 0 }, { S_SINE, 1, 0, 0, 50, 40, 0 }, { S_SINE, 2, 0, 0, 20, 25, 0 }, { S_AIR, 0, 0, 0, 0, 0, 0 } } },
    { "Glass Bells", "Bells + Vibes", QM_BELL, 10, 0, 0, 90, 0, 80, 70, 60, 127,
        { { S_BELL, 0, 0, 6, 90, 75, 0 }, { S_GLASS, 1, 0, 10, 40, 50, 0 }, { S_SINE, 0, 0, 0, 40, 80, 0 }, { S_AIR, 0, 0, 0, 0, 0, 0 } } },
    { "Trap Bell", "Bells + Vibes", QM_BELL, 0, 0, 0, 80, 0, 60, 40, 40, 115,
        { { S_BELL, 0, 0, 0, 90, 55, 0 }, { S_SINE, 0, 0, 0, 60, 45, 0 }, { S_TRI, 1, 0, 0, 25, 30, 0 }, { S_AIR, 0, 0, 0, 0, 0, 0 } } },
    { "Crystal Pluck", "Synth Short", QM_PLUCK, 10, 0, 0, 85, 0, 45, 20, 40, 120,
        { { S_SAW, 0, 0, 12, 80, 35, 0 }, { S_SYR0 + 4, 1, 0, 8, 50, 25, 3 }, { S_SINE, 0, 0, 0, 50, 40, 0 }, { S_AIR, 0, 0, 0, 0, 0, 0 } } },
    { "Kalimba Drip", "Bells + Vibes", QM_PLUCK, 0, 10, 0, 65, 0, 45, 20, 40, 100,
        { { S_SINE, 0, 0, 0, 90, 30, 0 }, { S_BELL, 1, 0, 0, 30, 15, 0 }, { S_TRI, 0, 0, 0, 40, 25, 0 }, { S_AIR, 0, 0, 0, 0, 0, 0 } } },
    { "Vibe Keys", "Keyboards", QM_KEYS, 25, 0, 0, 70, 0, 70, 60, 50, 110,
        { { S_SINE, 0, 0, 3, 80, 65, 0 }, { S_SINE, 2, 0, 0, 30, 30, 0 }, { S_BELL, 0, 0, 0, 30, 40, 0 }, { S_AIR, 0, 0, 0, 0, 0, 0 } } },
    { "Harp Shimmer", "Synth Short", QM_PLUCK, 20, 0, 4, 80, 0, 55, 30, 60, 120,
        { { S_TRI, 0, 0, 8, 80, 55, 0 }, { S_GLASS, 1, 0, 14, 45, 45, 0 }, { S_SAW, 0, 0, 10, 30, 30, 0 }, { S_AIR, 0, 0, 0, 15, 20, 0 } } },
    { "Tape Keys", "Retro Land", QM_KEYS, 20, 60, 25, 40, 0, 80, 60, 50, 80,
        { { S_TINE, 0, 0, 6, 90, 60, 0 }, { S_SINE, 0, 0, 8, 60, 70, 0 }, { S_SINE, -1, 0, 0, 20, 50, 0 }, { S_AIR, 0, 0, 0, 0, 0, 0 } } },
    { "Dusty Pad", "Retro Land", QM_PAD, 40, 65, 35, 35, 70, 60, 127, 90, 70,
        { { S_STRINGS, 0, 0, 25, 80, 0, 0 }, { S_CHOIR, 0, 0, 15, 50, 0, 0 }, { S_TRI, -1, 0, 10, 40, 0, 0 }, { S_AIR, 0, 0, 0, 25, 0, 0 } } },
    { "Cassette Choir", "Retro Land", QM_PAD, 35, 75, 40, 40, 70, 60, 127, 90, 75,
        { { S_CHOIR, 0, 0, 18, 90, 0, 0 }, { S_CHOIR, -1, 0, 12, 40, 0, 0 }, { S_SINE, 0, 0, 0, 30, 0, 0 }, { S_AIR, 0, 0, 0, 20, 0, 0 } } },
    { "Warped Bell", "Retro Land", QM_BELL, 10, 80, 20, 50, 0, 70, 50, 50, 90,
        { { S_BELL, 0, 0, 0, 90, 60, 0 }, { S_SINE, 0, 0, 0, 50, 50, 0 }, { S_SINE, 1, 0, 0, 20, 30, 0 }, { S_AIR, 0, 0, 0, 0, 0, 0 } } },
    { "VHS Strings", "String Machines", QM_PAD, 30, 70, 30, 30, 60, 60, 127, 90, 70,
        { { S_STRINGS, 0, 0, 30, 90, 0, 0 }, { S_SAW, 1, 0, 25, 30, 0, 0 }, { S_SAW, -1, 0, 15, 40, 0, 0 }, { S_AIR, 0, 0, 0, 20, 0, 0 } } },
    { "Wobble Organ", "Organs", QM_PAD, 25, 85, 20, 45, 10, 40, 127, 40, 85,
        { { S_ORGAN, 0, 0, 6, 90, 0, 0 }, { S_ORGAN, 1, 0, 8, 40, 0, 0 }, { S_SINE, -1, 0, 0, 40, 0, 0 }, { S_AIR, 0, 0, 0, 10, 0, 0 } } },
    { "Basement Rhodes", "Retro Land", QM_KEYS, 15, 90, 30, 25, 0, 80, 60, 50, 65,
        { { S_TINE, 0, 0, 8, 90, 55, 0 }, { S_SINE, 0, 0, 10, 70, 70, 0 }, { S_TRI, -1, 0, 0, 20, 50, 0 }, { S_AIR, 0, 0, 0, 0, 0, 0 } } },
    { "Old Radio", "Retro Land", QM_PAD, 20, 100, 55, 15, 50, 60, 127, 80, 55,
        { { S_SQUARE, 0, 0, 10, 70, 0, 0 }, { S_CHOIR, 0, 0, 10, 50, 0, 0 }, { S_SAW, 0, 0, 20, 40, 0, 0 }, { S_AIR, 0, 0, 0, 40, 0, 0 } } },
    { "Arctic Haze", "Pads + Strings", QM_PAD, 75, 0, 10, 80, 80, 60, 127, 95, 115,
        { { S_GLASS, 0, 0, 20, 85, 0, 0 }, { S_SYR0 + 3, 1, 0, 26, 50, 0, 5 }, { S_SINE, -1, 0, 0, 45, 0, 0 }, { S_AIR, 0, 0, 0, 30, 0, 0 } } },
    { "Silk Strings", "Pads + Strings", QM_PAD, 25, 0, 2, 55, 60, 60, 127, 85, 95,
        { { S_STRINGS, 0, 0, 22, 90, 0, 0 }, { S_STRINGS, -1, 0, 26, 55, 0, 0 }, { S_TRI, 1, 0, 10, 25, 0, 0 }, { S_AIR, 0, 0, 0, 10, 0, 0 } } },
    { "Halo Drift", "Pads + Strings", QM_PAD, 60, 0, 8, 75, 85, 60, 127, 100, 110,
        { { S_CHOIR, 1, 0, 16, 70, 0, 0 }, { S_GLASS, 0, 0, 24, 65, 0, 0 }, { S_SINE, 0, 0, 0, 40, 0, 0 }, { S_AIR, 1, 0, 0, 35, 0, 0 } } },
    { "Slow Bloom", "Pads + Strings", QM_PAD, 45, 0, 4, 50, 100, 60, 127, 100, 90,
        { { S_SAW, 0, 0, 34, 80, 0, 0 }, { S_SYR0 + 1, 0, 0, 20, 60, 0, 3 }, { S_SINE, -1, 0, 0, 50, 0, 0 }, { S_AIR, 0, 0, 0, 15, 0, 0 } } },
    { "Evolving Glass", "Synth Long", QM_PAD, 95, 0, 6, 85, 60, 60, 127, 100, 120,
        { { S_SYR0 + 4, 0, 0, 18, 85, 0, 0 }, { S_SYR0 + 4, 1, 0, 22, 45, 0, 6 }, { S_GLASS, -1, 0, 10, 40, 0, 0 }, { S_AIR, 0, 0, 0, 20, 0, 0 } } },
    { "Neon Swell", "Synth Long", QM_PAD, 55, 5, 4, 65, 90, 60, 127, 95, 105,
        { { S_SAW, 0, 0, 40, 80, 0, 0 }, { S_SQUARE, 0, 7, 20, 40, 0, 0 }, { S_SAW, 1, 0, 30, 30, 0, 0 }, { S_SINE, -1, 0, 0, 50, 0, 0 } } },
    { "Poly Brass", "Synth Poly", QM_KEYS, 15, 0, 0, 60, 20, 80, 100, 50, 95,
        { { S_SAW, 0, 0, 24, 90, 80, 0 }, { S_PULSE, 0, 0, 16, 50, 70, 0 }, { S_SAW, -1, 0, 12, 50, 80, 0 }, { S_AIR, 0, 0, 0, 0, 0, 0 } } },
    { "Juno Chords", "Synth Poly", QM_KEYS, 30, 5, 2, 70, 5, 80, 90, 55, 105,
        { { S_SYR0 + 1, 0, 0, 28, 85, 75, 2 }, { S_SAW, 0, 0, 20, 55, 70, 0 }, { S_SINE, -1, 0, 0, 40, 75, 0 }, { S_AIR, 0, 0, 0, 0, 0, 0 } } },
    { "Soft Saw Poly", "Synth Poly", QM_KEYS, 20, 0, 0, 45, 10, 75, 95, 60, 85,
        { { S_SAW, 0, 0, 18, 85, 75, 0 }, { S_TRI, 0, 0, 10, 60, 75, 0 }, { S_SINE, 1, 0, 0, 20, 60, 0 }, { S_AIR, 0, 0, 0, 0, 0, 0 } } },
    { "Pizzicato Synth", "Synth Short", QM_PLUCK, 0, 0, 0, 70, 0, 40, 10, 35, 110,
        { { S_TRI, 0, 0, 6, 90, 30, 0 }, { S_SAW, 0, 0, 10, 40, 20, 0 }, { S_SINE, 1, 0, 0, 30, 25, 0 }, { S_AIR, 0, 0, 0, 0, 0, 0 } } },
    { "Digital Pluck", "Synth Short", QM_PLUCK, 10, 0, 0, 90, 0, 40, 10, 40, 127,
        { { S_SYR0 + 9, 0, 0, 0, 85, 30, 3 }, { S_SYR0 + 8, 1, 0, 0, 40, 20, 5 }, { S_SINE, 0, 0, 0, 40, 30, 0 }, { S_AIR, 0, 0, 0, 0, 0, 0 } } },
    { "Koto Pluck", "Synth Short", QM_PLUCK, 5, 0, 0, 75, 0, 50, 15, 45, 115,
        { { S_SAW, 0, 0, 4, 80, 40, 0 }, { S_BELL, 1, 0, 0, 40, 30, 0 }, { S_TRI, 0, 7, 0, 25, 25, 0 }, { S_AIR, 0, 0, 0, 0, 0, 0 } } },
    { "Sub Pad Bass", "Synth Bass", QM_PAD, 10, 0, 0, 20, 0, 60, 127, 40, 50,
        { { S_SINE, -2, 0, 0, 100, 0, 0 }, { S_SQUARE, -1, 0, 6, 35, 0, 0 }, { S_TRI, -1, 0, 0, 40, 0, 0 }, { S_AIR, 0, 0, 0, 0, 0, 0 } } },
    { "Warm Saw Bass", "Synth Bass", QM_KEYS, 5, 0, 0, 35, 0, 80, 100, 40, 60,
        { { S_SAW, -2, 0, 10, 90, 85, 0 }, { S_SINE, -2, 0, 0, 80, 90, 0 }, { S_SQUARE, -1, 0, 8, 30, 70, 0 }, { S_AIR, 0, 0, 0, 0, 0, 0 } } },
    { "Felt Piano", "Keyboards", QM_KEYS, 5, 10, 3, 35, 0, 80, 50, 50, 75,
        { { S_TINE, 0, 0, 2, 70, 60, 0 }, { S_SINE, 0, 0, 4, 80, 55, 0 }, { S_TRI, 1, 0, 0, 20, 35, 0 }, { S_AIR, 0, 0, 0, 5, 20, 0 } } },
    { "Wurly Grit", "Keyboards", QM_KEYS, 20, 20, 2, 50, 0, 75, 60, 45, 90,
        { { S_SQUARE, 0, 0, 4, 60, 60, 0 }, { S_TINE, 0, 0, 6, 80, 60, 0 }, { S_SINE, -1, 0, 0, 30, 60, 0 }, { S_AIR, 0, 0, 0, 0, 0, 0 } } },
    { "Dream EP", "Keyboards", QM_KEYS, 40, 0, 2, 70, 0, 85, 70, 70, 110,
        { { S_TINE, 0, 0, 6, 85, 70, 0 }, { S_GLASS, 1, 0, 12, 35, 55, 0 }, { S_SINE, 0, 0, 0, 50, 70, 0 }, { S_AIR, 0, 0, 0, 10, 40, 0 } } },
    { "Celesta Night", "Bells + Vibes", QM_BELL, 5, 0, 0, 85, 0, 70, 40, 50, 120,
        { { S_BELL, 1, 0, 0, 80, 50, 0 }, { S_SINE, 1, 0, 0, 60, 40, 0 }, { S_TRI, 2, 0, 0, 20, 25, 0 }, { S_AIR, 0, 0, 0, 0, 0, 0 } } },
    { "Steel Drum", "Bells + Vibes", QM_BELL, 0, 0, 0, 75, 0, 55, 30, 40, 110,
        { { S_SINE, 0, 0, 0, 85, 40, 0 }, { S_BELL, 0, 0, 0, 50, 35, 0 }, { S_SINE, 1, 7, 0, 30, 30, 0 }, { S_AIR, 0, 0, 0, 0, 0, 0 } } },
    { "Vibraphone", "Bells + Vibes", QM_BELL, 55, 0, 0, 70, 0, 80, 50, 60, 110,
        { { S_SINE, 0, 0, 0, 85, 70, 0 }, { S_BELL, 0, 0, 0, 40, 60, 0 }, { S_SINE, 2, 0, 0, 25, 40, 0 }, { S_AIR, 0, 0, 0, 0, 0, 0 } } },
    { "Bowl Ring", "Bells + Vibes", QM_BELL, 30, 0, 4, 75, 0, 100, 60, 90, 115,
        { { S_GLASS, 0, 0, 8, 80, 95, 0 }, { S_BELL, -1, 0, 0, 50, 90, 0 }, { S_SINE, 1, 0, 6, 30, 85, 0 }, { S_AIR, 0, 0, 0, 10, 60, 0 } } },
    { "Gospel Organ", "Organs", QM_PAD, 30, 5, 2, 60, 5, 40, 127, 35, 100,
        { { S_ORGAN, 0, 0, 4, 90, 0, 0 }, { S_ORGAN, 1, 0, 6, 50, 0, 0 }, { S_SINE, -1, 0, 0, 50, 0, 0 }, { S_SINE, 1, 7, 0, 20, 0, 0 } } },
    { "Cathedral Pipes", "Organs", QM_PAD, 15, 0, 6, 65, 30, 60, 127, 100, 105,
        { { S_ORGAN, 0, 0, 2, 85, 0, 0 }, { S_ORGAN, -1, 0, 2, 60, 0, 0 }, { S_CHOIR, 0, 0, 8, 30, 0, 0 }, { S_AIR, 0, 0, 0, 25, 0, 0 } } },
    { "Angel Ooh", "Human Voices", QM_PAD, 35, 0, 6, 60, 60, 60, 127, 95, 95,
        { { S_CHOIR, 0, 0, 14, 90, 0, 0 }, { S_CHOIR, 1, 0, 20, 40, 0, 0 }, { S_SINE, 0, 0, 0, 25, 0, 0 }, { S_AIR, 0, 0, 0, 25, 0, 0 } } },
    { "Formant Swell", "Human Voices", QM_PAD, 70, 0, 4, 55, 75, 60, 127, 90, 95,
        { { S_SYR0 + 2, 0, 0, 16, 85, 0, 2 }, { S_CHOIR, 0, 0, 12, 50, 0, 0 }, { S_SYR0 + 2, -1, 0, 10, 40, 0, 6 }, { S_AIR, 0, 0, 0, 15, 0, 0 } } },
    { "Air Ocean", "Textures", QM_PAD, 85, 10, 60, 70, 90, 60, 127, 100, 100,
        { { S_AIR, 0, 0, 0, 90, 0, 0 }, { S_GLASS, 1, 0, 20, 30, 0, 0 }, { S_SINE, -1, 0, 0, 30, 0, 0 }, { S_AIR, 1, 0, 0, 50, 0, 0 } } },
    { "Monster Drone", "Textures", QM_PAD, 80, 15, 20, 35, 70, 60, 127, 100, 60,
        { { S_SYR0 + 5, -1, 0, 24, 85, 0, 4 }, { S_SYR0 + 5, 0, 0, 30, 45, 0, 1 }, { S_SINE, -2, 0, 0, 50, 0, 0 }, { S_AIR, 0, 0, 0, 30, 0, 0 } } },
    { "Glitch Shimmer", "Textures", QM_PAD, 90, 20, 10, 85, 40, 60, 127, 95, 120,
        { { S_SYR0 + 8, 1, 0, 10, 60, 0, 2 }, { S_GLASS, 0, 0, 18, 70, 0, 0 }, { S_SYR0 + 9, 2, 0, 0, 25, 0, 5 }, { S_AIR, 0, 0, 0, 25, 0, 0 } } },
    { "Solina Glow", "String Machines", QM_PAD, 40, 25, 4, 55, 50, 60, 127, 90, 85,
        { { S_STRINGS, 0, 0, 34, 85, 0, 0 }, { S_SAW, 1, 0, 30, 40, 0, 0 }, { S_STRINGS, -1, 0, 28, 50, 0, 0 }, { S_AIR, 0, 0, 0, 10, 0, 0 } } },
    { "Orchestra Stab", "Hits + Bits", QM_PLUCK, 0, 0, 4, 70, 0, 60, 10, 50, 105,
        { { S_STRINGS, 0, 0, 20, 85, 45, 0 }, { S_SAW, 1, 0, 18, 60, 40, 0 }, { S_SAW, -1, 0, 12, 60, 45, 0 }, { S_CHOIR, 0, 0, 0, 30, 40, 0 } } },
    { "Brass Hit", "Hits + Bits", QM_PLUCK, 0, 0, 2, 65, 0, 55, 10, 45, 100,
        { { S_SAW, 0, 0, 14, 90, 40, 0 }, { S_PULSE, 0, 0, 10, 50, 35, 0 }, { S_SAW, -1, 0, 8, 60, 40, 0 }, { S_AIR, 0, 0, 0, 0, 0, 0 } } },
};
#define NPRE (int)(sizeof(k_pre) / sizeof(k_pre[0]))

int quad_preset_count(void) { return NPRE; }
const char *quad_preset_name(int i) { return i >= 0 && i < NPRE ? k_pre[i].name : "Init"; }
const char *quad_preset_group(int i) { return i >= 0 && i < NPRE ? k_pre[i].group : ""; }

void quad_apply_preset(Channel *c, int i)
{
    if (i < 0 || i >= NPRE) i = 0;
    const QPreset *p = &k_pre[i];
    uint8_t *q = quad_params(c);
    memset(c->slice, 0, sizeof(c->slice));
    c->nSlices = 0;
    q[0] = 'Q';
    q[QG_MODE] = p->mode, q[QG_MOTION] = p->motion, q[QG_LOFI] = p->lofi, q[QG_NOISE] = p->noise, q[QG_BRIGHT] = p->bright;
    q[QG_PRESET] = (uint8_t)i;
    for (int l = 0; l < QUAD_LAYERS; l++) {
        q[quad_layer_off(l, QL_SRC)] = p->l[l].src;
        q[quad_layer_off(l, QL_OCT)] = (uint8_t)(p->l[l].oct + 2);
        q[quad_layer_off(l, QL_SEMI)] = (uint8_t)(p->l[l].semi + 12);
        q[quad_layer_off(l, QL_DET)] = p->l[l].det;
        q[quad_layer_off(l, QL_LVL)] = p->l[l].lvl;
        q[quad_layer_off(l, QL_DEC)] = p->l[l].dec;
        q[quad_layer_off(l, QL_POS)] = p->l[l].pos;
    }
    c->prm[SP_ATK] = p->atk, c->prm[SP_DEC] = p->dec, c->prm[SP_SUS] = p->sus, c->prm[SP_REL] = p->rel, c->prm[SP_CUT] = p->cut;
    snprintf(c->name, sizeof(c->name), "%.23s", p->name);
}

static float s_sin[TN];
static void sin_init(void)
{
    static int done;
    if (done) return;
    for (int i = 0; i < TN; i++) s_sin[i] = sinf(PI2 * i / TN);
    done = 1;
}

static float formant(float hz, float c, float bw) { float d = (hz - c) / bw; return 1.0f / (1.0f + d * d); }

static int harmonic(int src, int pos, int h, float f0, float *ac, float *as)
{
    *ac = 0, *as = 0;
    float hz = f0 * h;
    switch (src) {
    case S_SINE: *as = h == 1; break;
    case S_TRI: if (h & 1) *as = (((h - 1) / 2) & 1 ? -1.0f : 1.0f) / (float)(h * h); break;
    case S_SAW: *as = 1.0f / h; break;
    case S_SQUARE: if (h & 1) *as = 1.0f / h; break;
    case S_PULSE: *as = sinf(3.14159265f * h * 0.25f) / h; break;
    case S_CHOIR:
        *as = (formant(hz, 700, 130) + 0.7f * formant(hz, 1220, 140) + 0.35f * formant(hz, 2600, 220) + 0.15f / h) * (h == 1 ? 0.6f : 1.0f);
        break;
    case S_ORGAN: {
        static const float db[9] = { 0, 1.0f, 0.8f, 0.6f, 0.5f, 0, 0.35f, 0, 0.3f };
        *as = h < 9 ? db[h] : 0;
        break;
    }
    case S_GLASS: *as = h == 1 ? 1.0f : h == 3 ? 0.45f : h == 5 ? 0.25f : h == 9 ? 0.12f : h == 13 ? 0.06f : 0; break;
    case S_STRINGS: *as = (1.0f / h) * (0.4f + formant(hz, 1500, 900) + 0.5f * formant(hz, 3200, 1200)); break;
    default:
        if (src >= S_SYR0 && src < S_COUNT && h <= 127) {
            int t = src - S_SYR0;
            *ac = syrum_stock_spectrum(t, pos, 0)[h - 1] / 4096.0f;
            *as = syrum_stock_spectrum(t, pos, 1)[h - 1] / 4096.0f;
        }
        break;
    }
    return *ac != 0 || *as != 0;
}

static void build_table(float *t, int src, int pos, float f0, float maxHz, float bright)
{
    memset(t, 0, sizeof(float) * TN);
    float fc = 600.0f * powf(30.0f, bright / 100.0f);
    for (int h = 1; h <= 127 && f0 * h < maxHz; h++) {
        float ac, as;
        if (!harmonic(src, pos, h, f0, &ac, &as)) continue;
        float r = f0 * h / fc, g = 1.0f / (1.0f + r * r);
        ac *= g, as *= g;
        for (int i = 0; i < TN; i++) {
            int k = (h * i) & (TN - 1);
            t[i] += as * s_sin[k] + ac * s_sin[(k + TN / 4) & (TN - 1)];
        }
    }
    float pk = 1e-6f;
    for (int i = 0; i < TN; i++) pk = fabsf(t[i]) > pk ? fabsf(t[i]) : pk;
    for (int i = 0; i < TN; i++) t[i] /= pk;
}

static inline float tab(const float *t, uint32_t ph)
{
    uint32_t i = ph >> 21;
    float fr = (float)(ph & 0x1FFFFF) * (1.0f / 2097152.0f);
    float a = t[i], b = t[(i + 1) & (TN - 1)];
    return a + (b - a) * fr;
}

static inline float sinq(uint32_t ph) { return s_sin[ph >> 21]; }

static uint32_t phase_inc(double hz, int pad, uint32_t L)
{
    if (pad) {
        double cyc = floor(hz * L / QR + 0.5);
        return (uint32_t)(cyc * 4294967296.0 / L);
    }
    return (uint32_t)(hz / QR * 4294967296.0);
}

static inline float softclip(float x)
{
    if (x > 3.0f) return 1.0f;
    if (x < -3.0f) return -1.0f;
    return x * (27.0f + x * x) / (27.0f + 9.0f * x * x);
}

static double key_hz(int key) { return 261.6256 * pow(2.0, (key - DSFL_ROOT_KEY) / 12.0); }

static uint32_t s_rng = 22222;
static inline float rnd(void)
{
    s_rng = s_rng * 1664525u + 1013904223u;
    return (int32_t)s_rng / 2147483648.0f;
}

static const float k_bellR[5] = { 1.0f, 2.76f, 5.40f, 8.93f, 13.34f };
static const float k_bellA[5] = { 1.0f, 0.6f, 0.35f, 0.2f, 0.1f };
static const float k_tineR[4] = { 1.0f, 2.0f, 3.0f, 14.0f };
static const float k_tineA[4] = { 1.0f, 0.3f, 0.1f, 0.25f };

static float *s_tabA, *s_tabB, *s_tabD, *s_mix;

static int render_zone(const uint8_t *q, int root, int16_t **out, uint32_t *frames, uint32_t *loopEnd)
{
    int mode = q[QG_MODE] < QM_COUNT ? q[QG_MODE] : 0, pad = mode == QM_PAD;
    float motion = q[QG_MOTION] / 100.0f, lofi = q[QG_LOFI] / 100.0f, noise = q[QG_NOISE] / 100.0f, bright = q[QG_BRIGHT];
    uint32_t L = pad ? QR * 2 : QR * 3;
    float *mix = s_mix;
    memset(mix, 0, sizeof(float) * L);
    double f0 = key_hz(root);
    uint32_t wobInc = pad ? (uint32_t)(2.0 * 4294967296.0 / L) : (uint32_t)(0.9 / QR * 4294967296.0);
    uint32_t loopInc = (uint32_t)(4294967296.0 / L);
    float wobDepth = lofi * 0.006f;
    for (int l = 0; l < QUAD_LAYERS; l++) {
        int src = q[quad_layer_off(l, QL_SRC)];
        float lvl = q[quad_layer_off(l, QL_LVL)] / 100.0f;
        if (lvl <= 0 || src >= S_COUNT) continue;
        int oct = q[quad_layer_off(l, QL_OCT)] - 2, semi = q[quad_layer_off(l, QL_SEMI)] - 12;
        int pos = q[quad_layer_off(l, QL_POS)] & 7;
        float det = q[quad_layer_off(l, QL_DET)] / 100.0f;
        float dec = q[quad_layer_off(l, QL_DEC)] / 100.0f;
        double fl = f0 * pow(2.0, oct + semi / 12.0);
        if (fl > 12000 || fl < 8) continue;
        float tau = 0.08f + dec * dec * 4.0f;
        if (mode == QM_PLUCK) tau *= 0.6f;
        float kd = pad ? 1.0f : expf(-1.0f / (QR * tau));
        if (src == S_AIR) {
            float lp = 0, a = 0.02f + bright / 200.0f, g = lvl, e = 1.0f;
            for (uint32_t i = 0; i < L; i++) {
                lp += a * (rnd() - lp);
                mix[i] += lp * g * e;
                e *= kd;
            }
            continue;
        }
        if (src == S_BELL || src == S_TINE) {
            int np = src == S_BELL ? 5 : 4;
            for (int k = 0; k < np; k++) {
                float r = src == S_BELL ? k_bellR[k] : k_tineR[k], a = (src == S_BELL ? k_bellA[k] : k_tineA[k]) * lvl;
                double fk = fl * r * (1.0 + det * 0.002 * k);
                if (fk >= 15000) continue;
                float tk = tau / (1.0f + k * (src == S_TINE && k == 3 ? 12.0f : 0.8f));
                float kk = pad ? 1.0f : expf(-1.0f / (QR * tk)), e = 1.0f;
                uint32_t ph = 0, inc = phase_inc(fk, pad, L), wph = 0;
                for (uint32_t i = 0; i < L; i++) {
                    float w = wobDepth * sinq(wph);
                    mix[i] += a * e * sinq(ph);
                    ph += inc + (uint32_t)(int32_t)(inc * w);
                    wph += wobInc;
                    e *= kk;
                }
            }
            continue;
        }
        build_table(s_tabA, src, pos, (float)fl, 15000.0f, bright);
        int morph = src >= S_SYR0 && motion > 0;
        if (morph) build_table(s_tabB, src, pos + 2 > 7 ? 7 : pos + 2, (float)fl, 15000.0f, bright);
        int dark = mode == QM_PLUCK || mode == QM_KEYS;
        if (dark) build_table(s_tabD, src, pos, (float)fl, 15000.0f, bright * 0.3f);
        float kb = dark ? expf(-1.0f / (QR * tau * (mode == QM_PLUCK ? 0.12f : 0.4f))) : 1.0f;
        int nv = det > 0 ? 3 : 1;
        for (int v = 0; v < nv; v++) {
            double cents = nv == 1 ? 0 : (v - 1) * det * 30.0;
            uint32_t inc = phase_inc(fl * pow(2.0, cents / 1200.0), pad, L);
            float g = lvl / (nv == 1 ? 1.0f : 1.6f), e = 1.0f, b = 1.0f;
            uint32_t ph = (uint32_t)(s_rng & 0xFFC00000u), wph = 0, mph = (uint32_t)v << 30, tph = 0;
            rnd();
            for (uint32_t i = 0; i < L; i++) {
                float wob = wobDepth * sinq(wph) + (pad ? motion * 0.0015f * sinq(mph) : 0);
                float s = tab(s_tabA, ph);
                if (morph) {
                    float t = (float)(tph >> 8) * (1.0f / 16777216.0f);
                    float m = (1.0f - fabsf(2.0f * t - 1.0f)) * motion;
                    s += (tab(s_tabB, ph) - s) * m;
                }
                if (dark) {
                    float d = tab(s_tabD, ph);
                    s = d + (s - d) * b;
                    b *= kb;
                }
                mix[i] += s * g * e;
                e *= kd;
                ph += inc + (uint32_t)(int32_t)(inc * wob);
                wph += wobInc;
                mph += loopInc;
                tph += loopInc;
            }
        }
    }
    if (noise > 0) {
        float e = 1.0f, k = pad ? 1.0f : expf(-1.0f / (QR * 1.5f));
        for (uint32_t i = 0; i < L; i++) {
            mix[i] += rnd() * noise * 0.08f * e;
            e *= k;
        }
    }
    if (!pad)
        for (uint32_t i = 0; i < L && i < 64; i++) mix[i] *= i / 64.0f;
    float pk = 1e-6f;
    for (uint32_t i = 0; i < L; i++) pk = fabsf(mix[i]) > pk ? fabsf(mix[i]) : pk;
    float drive = 1.0f + lofi * 2.5f, norm = lofi > 0 ? 1.0f / softclip(drive) : 1.0f;
    int bits = 16 - (int)(lofi * 7.0f);
    float steps = (float)(1 << (bits - 1));
    int16_t *d = (int16_t *)malloc(L * 2 + 4);
    if (!d) return 0;
    for (uint32_t i = 0; i < L; i++) {
        float x = mix[i] / pk;
        if (lofi > 0) x = softclip(x * drive) * norm;
        if (bits < 16) x = floorf(x * steps + 0.5f) / steps;
        int v = (int)(x * 24000.0f);
        d[i] = (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
    }
    *out = d;
    *frames = L;
    *loopEnd = pad ? L : 0;
    return 1;
}

int quad_render(const Channel *c, MixZone *z, int maxZones, uint32_t *bytes)
{
    const uint8_t *q = quad_params_c(c);
    *bytes = 0;
    if (q[0] != 'Q') return 0;
    sin_init();
    if (!s_mix) {
        s_tabA = (float *)malloc(sizeof(float) * TN);
        s_tabB = (float *)malloc(sizeof(float) * TN);
        s_tabD = (float *)malloc(sizeof(float) * TN);
        s_mix = (float *)malloc(sizeof(float) * QR * 3);
        if (!s_tabA || !s_tabB || !s_tabD || !s_mix) {
            free(s_tabA), free(s_tabB), free(s_tabD), free(s_mix);
            s_tabA = s_tabB = s_tabD = s_mix = NULL;
            return 0;
        }
    }
    s_rng = 22222;
    int nz = 0;
    for (int root = 24; root <= 96 && nz < maxZones; root += 12) {
        int16_t *d;
        uint32_t fr, le;
        if (!render_zone(q, root, &d, &fr, &le)) {
            for (int k = 0; k < nz; k++) free((void *)z[k].data);
            *bytes = 0;
            return 0;
        }
        MixZone *m = &z[nz++];
        memset(m, 0, sizeof(*m));
        m->data = d;
        m->frames = fr;
        m->rate = QR;
        m->loopStart = 0;
        m->loopEnd = le;
        m->root = (uint8_t)root;
        m->lo = (uint8_t)(root == 24 ? 0 : root - 6);
        m->hi = (uint8_t)(root + 12 > 96 ? 127 : root + 5);
        *bytes += fr * 2;
    }
    return nz;
}

void quad_layer_view(const Channel *c, int layer, int16_t *out, int n)
{
    const uint8_t *q = quad_params_c(c);
    sin_init();
    static float t[TN];
    int src = q[quad_layer_off(layer, QL_SRC)];
    memset(out, 0, sizeof(int16_t) * n);
    if (q[0] != 'Q' || src == S_AIR) {
        if (src == S_AIR)
            for (int i = 0; i < n; i++) out[i] = (int16_t)(rnd() * 12000);
        return;
    }
    if (src == S_BELL || src == S_TINE) {
        for (int i = 0; i < n; i++) {
            float s = 0;
            for (int k = 0; k < (src == S_BELL ? 5 : 4); k++)
                s += (src == S_BELL ? k_bellA[k] : k_tineA[k]) * sinf(PI2 * (src == S_BELL ? k_bellR[k] : k_tineR[k]) * i / n);
            out[i] = (int16_t)(s * 14000);
        }
        return;
    }
    build_table(t, src, q[quad_layer_off(layer, QL_POS)] & 7, 130.0f, 15000.0f, q[QG_BRIGHT]);
    for (int i = 0; i < n; i++) out[i] = (int16_t)(t[(i * TN / n) & (TN - 1)] * 28000);
}
