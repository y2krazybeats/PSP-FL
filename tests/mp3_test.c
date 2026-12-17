#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "engine.h"
#include "mixer.h"
#include "export.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: " __VA_ARGS__); printf("\n"); fails++; } } while (0)

static Project P;
static Mixer M;

static int verify_mp3_file(const char *path, int expectRate, int expectBitr)
{
    static const int br1[16] = { 0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 0 };
    static const int br2[16] = { 0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160, 0 };
    static const int sr1[4] = { 44100, 48000, 32000, 0 };
    static const int sr2[4] = { 22050, 24000, 16000, 0 };

    FILE *f = fopen(path, "rb");
    if (!f) {
        CHECK(0, "cannot open %s", path);
        return 0;
    }
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    CHECK(sz > 100, "%s too small (%ld)", path, sz);
    unsigned char *buf = (unsigned char *)malloc((size_t)sz);
    if (!buf) {
        fclose(f);
        return 0;
    }
    size_t nr = fread(buf, 1, (size_t)sz, f);
    fclose(f);
    CHECK((long)nr == sz, "short read on %s", path);

    long pos = 0;
    int frames = 0;
    while (pos + 4 <= sz) {
        uint32_t h = ((uint32_t)buf[pos] << 24) | ((uint32_t)buf[pos + 1] << 16) | ((uint32_t)buf[pos + 2] << 8) | buf[pos + 3];
        if ((h >> 21) != 0x7FF) {
            CHECK(0, "%s: bad sync at %ld (0x%08X)", path, pos, (unsigned)h);
            break;
        }
        int ver = (int)((h >> 19) & 3);
        int lay = (int)((h >> 17) & 3);
        int bi = (int)((h >> 12) & 15);
        int si = (int)((h >> 10) & 3);
        int pad = (int)((h >> 9) & 1);
        int mpeg1 = (ver == 3);
        int br = mpeg1 ? br1[bi] : br2[bi];
        int sr = mpeg1 ? sr1[si] : sr2[si];
        CHECK(lay == 1, "%s: expected Layer III, got %d", path, lay);
        CHECK(sr == expectRate, "%s: rate %d != %d", path, sr, expectRate);
        CHECK(br == expectBitr, "%s: bitrate %d != %d", path, br, expectBitr);
        if (!sr || !br) break;
        int flen = ((mpeg1 ? 144000 : 72000) * br) / sr + pad;
        pos += flen;
        frames++;
    }
    CHECK(frames > 10, "%s: too few frames (%d)", path, frames);
    CHECK(pos == sz, "%s: frame length sum %ld != file size %ld", path, pos, sz);
    free(buf);
    return frames;
}

static void setup_project(int rate, int16_t **toneOut)
{
    engine_default_project(&P);
    P.bpm = 120;
    P.numChannels = 1;
    memset(P.pat[0].steps, 0, sizeof(P.pat[0].steps));
    P.pat[0].lenSteps = 16;
    P.pat[0].steps[0][0].on = 1;
    P.pat[0].steps[0][0].vel = 110;
    P.pat[0].steps[0][4].on = 1;
    P.pat[0].steps[0][4].vel = 95;
    P.ch[0].kit = KIT_NONE;
    P.ch[0].type = CH_SAMPLER;
    P.ch[0].mixTrack = 0;
    P.ch[0].vol = 100;
    P.mix[0].vol = 100;
    P.clipThresh = 100;
    engine_rebuild_cache(&P);

    int n = rate;
    int16_t *tone = (int16_t *)malloc((size_t)n * 2);
    for (int i = 0; i < n; i++) tone[i] = (int16_t)(14000 * sin(2.0 * M_PI * 440.0 * i / rate));
    mixer_init(&M, (uint32_t)rate);
    mixer_set_sample(&M, 0, tone, (uint32_t)n, (uint32_t)rate);
    mixer_set_clipper(&M, 100, 100);
    *toneOut = tone;
}

int main(void)
{
    char err[64];
    int16_t *tone = NULL;

    setup_project(44100, &tone);
    int rates44[] = { 128, 192, 320 };
    for (int i = 0; i < 3; i++) {
        char path[64];
        snprintf(path, sizeof(path), "mp3_test_44_%d.mp3", rates44[i]);
        int ok = export_mp3(&P, &M, path, 0, rates44[i], NULL, NULL, err, sizeof(err));
        CHECK(ok, "44.1 kHz %d kbps failed: %s", rates44[i], err);
        if (ok) {
            int fr = verify_mp3_file(path, 44100, rates44[i]);
            printf("44.1 kHz %d kbps: %d frames OK\n", rates44[i], fr);
            remove(path);
        }
    }
    mixer_free(&M);
    free(tone);

    setup_project(22050, &tone);
    CHECK(export_mp3_bitrate(22050, 320) == 160, "22 kHz clamp 320 -> 160");
    int ok22 = export_mp3(&P, &M, "mp3_test_22_160.mp3", 0, 320, NULL, NULL, err, sizeof(err));
    CHECK(ok22, "22.05 kHz clamped failed: %s", err);
    if (ok22) {
        int fr = verify_mp3_file("mp3_test_22_160.mp3", 22050, 160);
        printf("22.05 kHz 160 kbps (clamped from 320): %d frames OK\n", fr);
        remove("mp3_test_22_160.mp3");
    }
    mixer_free(&M);
    free(tone);

    printf(fails ? "%d FAILED\n" : "mp3_test OK\n", fails);
    return fails != 0;
}
