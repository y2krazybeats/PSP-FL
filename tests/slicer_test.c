#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "chop.h"
#include "engine.h"
#include "mixer.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: " __VA_ARGS__); printf("\n"); fails++; } } while (0)

static Project P;
static Mixer M;
static Transport T;

static int zero_crossings(const int16_t *stereo, int start, int count)
{
    int z = 0;
    for (int i = start; i < start + count; i++) z += (stereo[2 * i] >= 0) != (stereo[2 * (i + 1)] >= 0);
    return z;
}

int main(void)
{
    /* 1. chop_even / chop_insert / chop_split / chop_delete / chop_move */
    uint32_t sl[DSFL_SLICES];
    memset(sl, 0, sizeof(sl));
    int n = chop_even(40000, 4, sl);
    CHECK(n == 4 && sl[0] == 0 && sl[1] == 10000 && sl[2] == 20000 && sl[3] == 30000, "chop_even(40000, 4)");

    /* Split slice 1 ([10000..20000]) -> inserts 15000 at index 2 */
    int idx = chop_split(sl, &n, DSFL_SLICES, 1, 40000, 128);
    CHECK(idx == 2 && n == 5 && sl[2] == 15000 && sl[3] == 20000, "chop_split(1) -> idx=%d n=%d sl[2]=%u", idx, n, sl[2]);

    /* Move slice 2 forward and verify neighbor clamping */
    CHECK(chop_move(sl, n, 2, 1000, 40000, 128) == 1 && sl[2] == 16000, "chop_move +1000 -> %u", sl[2]);
    CHECK(chop_move(sl, n, 2, 999999, 40000, 128) == 1 && sl[2] == 20000 - 128, "chop_move clamp hi -> %u", sl[2]);
    CHECK(chop_move(sl, n, 2, -999999, 40000, 128) == 1 && sl[2] == 10000 + 128, "chop_move clamp lo -> %u", sl[2]);
    CHECK(chop_move(sl, n, 0, 500, 40000, 128) == 0 && sl[0] == 0, "slice 0 anchored");

    /* Delete slice 0 fails, delete slice 2 succeeds */
    CHECK(chop_delete(sl, &n, 0) == 0 && n == 5, "cannot delete slice 0");
    CHECK(chop_delete(sl, &n, 2) == 1 && n == 4 && sl[2] == 20000 && sl[3] == 30000, "chop_delete(2) restores 4 slices");

    /* Insert duplicate / too close rejected */
    CHECK(chop_insert(sl, &n, DSFL_SLICES, 10050, 40000, 128) == -1 && n == 4, "reject marker within minGap");

    /* 2. Zero-crossing snap */
    int16_t sine[200];
    for (int i = 0; i < 200; i++) sine[i] = (int16_t)(20000.0 * sin(2.0 * M_PI * i / 40.0));
    /* Zero crossings at i = 0, 20, 40, 60, ...; pos 103 should snap to 100 */
    uint32_t snapped = chop_snap_zero(sine, 200, 103, 12);
    CHECK(snapped == 100 || snapped == 101, "zero crossing snap near 100 -> %u", snapped);

    /* 3. engine_slicer_dump */
    engine_default_project(&P);
    P.pat[0].lenSteps = 16;
    P.ch[0].type = CH_SLICER;
    P.ch[0].nSlices = 4;
    P.ch[0].slice[0] = 0;
    P.ch[0].slice[1] = 10000;
    P.ch[0].slice[2] = 20000;
    P.ch[0].slice[3] = 30000;
    int placed = engine_slicer_dump(&P, 0, 0, 40000);
    CHECK(placed == 4, "engine_slicer_dump placed %d notes", placed);
    CHECK(P.notesIn[0][0] == 4, "notesIn cache updated (%u)", P.notesIn[0][0]);
    for (int s = 0; s < 16; s++) CHECK(P.pat[0].steps[0][s].on == 0, "steps cleared on dump");
    int found = 0;
    for (int i = 0; i < P.noteCount; i++) {
        const Note *nt = &P.notes[i];
        if (nt->pat == 0 && nt->ch == 0) {
            int k = nt->key - DSFL_ROOT_KEY;
            CHECK(k >= 0 && k < 4, "dumped key C4+%d", k);
            CHECK(nt->start == (uint16_t)(k * 4 * DSFL_TICKS_PER_STEP), "note %d start %u", k, nt->start);
            CHECK(nt->len == (uint16_t)(4 * DSFL_TICKS_PER_STEP), "note %d len %u", k, nt->len);
            found++;
        }
    }
    CHECK(found == 4, "found 4 dumped notes");

    /* 4. Mixer CH_SLICER pitch shifts slice without changing which slice plays + mixer_voice_pos */
    int rate = 44100;
    int sliceLen = rate / 2;
    int total = sliceLen * 2;
    int16_t *buf = (int16_t *)malloc((size_t)total * sizeof(int16_t));
    /* Slice 0 = 400 Hz, Slice 1 = 1000 Hz */
    for (int i = 0; i < sliceLen; i++) buf[i] = (int16_t)(16000.0 * sin(2.0 * M_PI * 400.0 * i / rate));
    for (int i = 0; i < sliceLen; i++) buf[sliceLen + i] = (int16_t)(16000.0 * sin(2.0 * M_PI * 1000.0 * i / rate));

    engine_default_project(&P);
    P.numChannels = 1;
    P.bpm = 120;
    P.clipThresh = 100;
    P.mix[0].vol = 100;
    P.ch[0].type = CH_SLICER;
    P.ch[0].kit = KIT_NONE;
    P.ch[0].mixTrack = 0;
    P.ch[0].vol = 100;
    P.ch[0].pitch = 12; /* +1 octave: slice 0 (400 Hz) should play at ~800 Hz, NOT jump to slice 1! */
    P.ch[0].prm[SP_ATK] = 0;
    P.ch[0].prm[SP_DEC] = 0;
    P.ch[0].prm[SP_SUS] = 127;
    P.ch[0].prm[SP_REL] = 8;
    P.ch[0].prm[SP_CUT] = 127;
    P.ch[0].nSlices = 2;
    P.ch[0].slice[0] = 0;
    P.ch[0].slice[1] = (uint32_t)sliceLen;

    MixZone z[2];
    memset(z, 0, sizeof(z));
    z[0].data = buf;
    z[0].frames = (uint32_t)sliceLen;
    z[0].rate = (uint32_t)rate;
    z[0].root = z[0].lo = z[0].hi = DSFL_ROOT_KEY;
    z[1].data = buf + sliceLen;
    z[1].frames = (uint32_t)sliceLen;
    z[1].rate = (uint32_t)rate;
    z[1].root = z[1].lo = z[1].hi = DSFL_ROOT_KEY + 1;

    mixer_init(&M, (uint32_t)rate);
    mixer_set_sample(&M, 0, buf, (uint32_t)total, (uint32_t)rate);
    mixer_set_zones(&M, 0, z, 2);
    mixer_set_clipper(&M, 100, 100);
    memset(&T, 0, sizeof(T));

    int outFrames = rate / 5;
    int16_t *out = (int16_t *)malloc((size_t)outFrames * 4);
    mixer_preview(&M, 0, 0); /* Trigger slice 0 (semis=0 -> C4) with channel pitch +12 */
    for (int i = 0; i < outFrames; i += 256)
        mixer_render(&M, &P, &T, out + 2 * i, (uint32_t)(outFrames - i < 256 ? outFrames - i : 256));

    uint32_t pos = 0;
    CHECK(mixer_voice_pos(&M, 0, buf, (uint32_t)total, &pos) == 1, "mixer_voice_pos active during slice 0");
    CHECK(pos < (uint32_t)sliceLen, "slice 0 playhead stays in slice 0 (%u < %d)", pos, sliceLen);

    /* Frequency of slice 0 (400 Hz) pitched +12 st should be ~800 Hz (NOT 1000 Hz or 2000 Hz) */
    int win = rate / 10;
    int zc = zero_crossings(out, rate / 40, win);
    int estHz = zc * 5; /* zc in 0.1s = 2 * freq * 0.1 = freq / 5 */
    CHECK(abs(estHz - 800) < 60, "pitched slice 0 expected ~800 Hz, got %d Hz", estHz);

    /* Now trigger slice 1 (semis=1) with pitch 0 -> should play ~1000 Hz and playhead >= sliceLen */
    P.ch[0].pitch = 0;
    mixer_stop_all(&M);
    mixer_preview(&M, 0, 1);
    for (int i = 0; i < outFrames; i += 256)
        mixer_render(&M, &P, &T, out + 2 * i, (uint32_t)(outFrames - i < 256 ? outFrames - i : 256));
    CHECK(mixer_voice_pos(&M, 0, buf, (uint32_t)total, &pos) == 1 && pos >= (uint32_t)sliceLen,
        "slice 1 playhead in slice 1 (%u >= %d)", pos, sliceLen);
    zc = zero_crossings(out, rate / 40, win);
    estHz = zc * 5;
    CHECK(abs(estHz - 1000) < 60, "slice 1 expected ~1000 Hz, got %d Hz", estHz);

    free(out);
    free(buf);
    mixer_free(&M);
    printf(fails ? "%d FAILED\n" : "slicer_test OK\n", fails);
    return fails != 0;
}
