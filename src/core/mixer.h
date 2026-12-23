#ifndef DSFL_MIXER_H
#define DSFL_MIXER_H

#include <stdint.h>
#include "engine.h"

#define MIX_VOICES 24
#define MIX_CHUNK 128
#define MIX_CHOKE_SH 6
#define MIX_REL_SH 8
#define MIX_CLIP_TAB 4096
#define MIX_TRACKS (DSFL_MIX_INSERTS + 1)
#define MIX_PREVIEW DSFL_CHANNELS
#define MIX_METRO (DSFL_CHANNELS + 1)

#define MIX_ZONES 64

#define MIX_GB_INS 4

typedef struct {
    const int16_t *data;
    uint32_t frames;
    uint32_t rate;
} MixSample;

typedef struct {
    const int16_t *data;
    uint32_t frames, rate;
    uint32_t loopStart, loopEnd;
    uint8_t root, lo, hi, pad;
} MixZone;

enum { VK_SAMPLE = 0, VK_ROM, VK_SYNTH };
enum { ENV_ATTACK = 0, ENV_DECAY, ENV_SUSTAIN, ENV_RELEASE, ENV_DONE };

typedef struct {
    void (*noteOn)(int key, int vel);
    void (*noteOff)(int key);
    void (*allOff)(void);
    void (*render)(int16_t *lr, uint32_t n);
    int (*busy)(void);
    void (*reset)(void);
} MixExt;

#define MIX_EXT_NOTES 16

typedef struct {
    uint8_t on, key, hold, ch;
    uint32_t offAbs, left;
} ExtNote;

extern const MixExt *g_mixExt;
extern const void *g_mixExtOwner;

typedef struct {
    int32_t mst[2][MIX_CHUNK];
    int32_t trk[2][MIX_CHUNK];
    int32_t send[2][MIX_CHUNK];
    int32_t rsend[MIX_CHUNK];
    int32_t drv[2][MIX_CHUNK];
} MixScratch;

typedef struct {
    const int16_t *data;
    uint32_t len, idx, frac;
    uint32_t inc;
    int32_t incStep;
    uint32_t glideLeft;
    int32_t gainL, gainR;
    int32_t fade;
    uint8_t fadeSh;
    uint32_t offAbs;
    uint32_t born;
    uint8_t ch, track, active, kind;
    uint32_t loopStart, loopEnd;
    int32_t env;
    uint8_t envStage, vel;
    int8_t semis;
    uint8_t hold;
    uint32_t vibBase;
    uint32_t relAt;
    uint32_t p1, p2, inc2;
    uint32_t ratio2;
    int32_t low, band, lp;
    int32_t fa1, fa2, fa3;
    int16_t fIdx;
    uint32_t seed;
} Voice;

typedef struct {
    uint32_t rate;
    MixSample slot[DSFL_CHANNELS + 2];
    MixZone zone[DSFL_CHANNELS][MIX_ZONES];
    uint8_t zoneCount[DSFL_CHANNELS];
    Voice v[MIX_VOICES];
    uint32_t born;
    uint8_t synthVoices;
    uint8_t metroLevel;
    volatile int8_t vibCh;
    volatile uint8_t vibDepth;
    uint32_t vibPhase, vibInc;

    uint32_t tickLenQ16;
    uint32_t tickAccQ16;
    uint16_t lastBpm;
    const Project *proj;

    volatile uint8_t qHead, qTail;
    uint8_t q[32], qKind[32], qVel[32];
    int8_t qSemis[32];

    struct {
        uint8_t n, pos, vel;
        int8_t dir;
        int8_t note[8];
        uint32_t expire[8];
    } arp[DSFL_CHANNELS];
    uint32_t rng;

    volatile uint8_t xyOn, xyCut, xyRes, xyThrow;
    int32_t xyIc[2][2], xyA[3];
    int16_t xyIdx;

    int32_t masterQ8;
    int32_t postQ8;
    int16_t clipTab[MIX_CLIP_TAB + 2];
    uint8_t clipThresh, clipPost;

    MixScratch *scr, *ownScr;

    uint32_t (*clock)(void);
    volatile uint32_t prof[3];

    int16_t *dly[2];
    uint32_t dlyLen, dlyPos;
    uint32_t absNow;
    volatile int8_t repeatCh;
    volatile uint8_t repeatTicks, repeatVel;
    uint32_t freeTick;

    int16_t *rbuf;
    int16_t *comb[2][4], *ap[2][2];
    uint16_t combLen[2][4], apLen[2][2], combPos[2][4], apPos[2][2];
    int32_t combLp[2][4];
    uint8_t revPh;
    int32_t revIn, revPrev[2], revCur[2];
    uint32_t revTail;
    uint32_t dlyTail;

    int32_t eqs[MIX_TRACKS][2][2];

    volatile uint16_t peak[MIX_TRACKS][2];
    volatile uint8_t clipped;
    volatile uint8_t trig[DSFL_CHANNELS];
    int32_t duckEnv[MIX_TRACKS];
    uint8_t duckSeen[MIX_TRACKS], duckAtk[MIX_TRACKS];
    volatile uint8_t activeVoices;
    volatile uint8_t trackMeters;
    uint8_t maxVoices;

    ExtNote ext[MIX_EXT_NOTES];
    int16_t extBuf[MIX_CHUNK * 2];

    struct {
        int16_t *ring;
        uint32_t len, w, filled;
        float mix, gain, delay, xfOld, pos;
        int xf, xfLen;
        int8_t track;
    } gbi[MIX_GB_INS];
    int32_t *gbRing;
    uint32_t gbLen, gbW, gbFilled;
    float gbMix, gbGain, gbDelay, gbXfOld;
    int gbXf, gbXfLen, gbActive;
    float gbPos;
} Mixer;

void mixer_init(Mixer *m, uint32_t rate);
void mixer_free(Mixer *m);
int mixer_gb_alloc(Mixer *m);
int mixer_gb_ins_slot(Mixer *m, const Project *p, int track, int alloc);
float mixer_gb_ins_pos(Mixer *m, int track);
void mixer_set_sample(Mixer *m, int ch, const int16_t *data, uint32_t frames, uint32_t rate);
void mixer_set_zones(Mixer *m, int ch, const MixZone *z, int count);
void mixer_set_clipper(Mixer *m, int threshPct, int postPct);
void mixer_preview(Mixer *m, int ch, int semis);
void mixer_hold(Mixer *m, int ch, int semis, int vel, int on);
void mixer_stop_all(Mixer *m);
void mixer_start_transport(Mixer *m);
void mixer_render(Mixer *m, const Project *p, Transport *t, int16_t *out, uint32_t frames);
void mixer_take_peaks(Mixer *m, uint16_t out[MIX_TRACKS][2], int *clipped);
int mixer_ext_channel(const Project *p);
const void *mixer_ext_borrow(Mixer *m);
void mixer_ext_return(const void *owner);

#endif
