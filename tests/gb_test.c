#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "engine.h"
#include "mixer.h"
#include "gb.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: " __VA_ARGS__); printf("\n"); fails++; } } while (0)

static int find(GrossBeat *g, int kind, const char *nm)
{
    for (int i = 0; i < GB_SLOTS; i++)
        if (!strcmp(gb_slot_name(g, kind, i), nm)) return i;
    return -1;
}

static float speed(const GBSlot *s, float beat)
{
    float h = 0.001f, a = (1 - gb_eval(s, beat - h)) * 2, b = (1 - gb_eval(s, beat + h)) * 2;
    return 1 - (b - a) / (2 * h / 4);
}

static Project P;
static Mixer M;
static Transport T;

int main(void)
{
    GrossBeat g;
    gb_defaults(&g);
    GBSlot s;
    gb_slot_get(&g, 0, find(&g, 0, "1/2 Speed"), &s);
    CHECK(fabsf(speed(&s, 2) - 0.5f) < 0.01f, "1/2 Speed speed %f", speed(&s, 2));
    static const struct { const char *n; float at, want; } k_half[] = { { "1/2 Spd 2 Bt", 1.0f, 0.5f }, { "1/2 Spd 2 Bt", 3.0f, 0.5f },
        { "1/2 Spd 1 Bt", 0.5f, 0.5f }, { "1/2 Spd 1 Bt", 3.5f, 0.5f }, { "3/4 Speed", 2.0f, 0.75f }, { "1/4 Speed", 2.0f, 0.25f } };
    for (int i = 0; i < (int)(sizeof(k_half) / sizeof(k_half[0])); i++) {
        gb_slot_get(&g, 0, find(&g, 0, k_half[i].n), &s);
        CHECK(fabsf(speed(&s, k_half[i].at) - k_half[i].want) < 0.01f, "%s speed %f", k_half[i].n, speed(&s, k_half[i].at));
    }
    gb_slot_get(&g, 0, find(&g, 0, "X2 Speed"), &s);
    CHECK(fabsf(speed(&s, 2) - 2.0f) < 0.01f, "X2 Speed %f", speed(&s, 2));
    gb_slot_get(&g, 0, find(&g, 0, "Reverse"), &s);
    CHECK(fabsf(speed(&s, 2) + 1.0f) < 0.01f, "Reverse %f", speed(&s, 2));
    gb_slot_get(&g, 0, find(&g, 0, "Vinyl Stop"), &s);
    printf("Vinyl Stop speed: beat 0.1 %.2f  0.5 %.2f  0.99 %.2f  2.5 %.2f\n", speed(&s, 0.1f), speed(&s, 0.5f), speed(&s, 0.99f), speed(&s, 2.5f));
    CHECK(fabsf(speed(&s, 0.99f)) < 0.12f, "Vinyl Stop should reach 0 at beat 1");
    gb_slot_get(&g, 0, find(&g, 0, "Vinyl On"), &s);
    printf("Vinyl On speed: beat 0.01 %.2f  2 %.2f  3.99 %.2f\n", speed(&s, 0.01f), speed(&s, 2), speed(&s, 3.99f));
    CHECK(fabsf(speed(&s, 0.01f)) < 0.12f, "Vinyl On should start from 0");
    gb_slot_get(&g, 0, find(&g, 0, "1/8 Repeat"), &s);
    CHECK(gb_stairs_n(0.425f) == 32, "stairs 0.425 -> %d", gb_stairs_n(0.425f));

    float d0 = (1 - gb_eval(&s, 0.0f)) * 2, d5 = (1 - gb_eval(&s, 5 * 0.125f + 0.01f)) * 2;
    CHECK(fabsf((5 * 0.125f / 4 - d5) - (0 - d0)) < 0.002f, "1/8 Repeat replays the first 1/32 bar");
    gb_slot_get(&g, 1, find(&g, 1, "1/4 Bt Gate"), &s);
    CHECK(gb_eval(&s, 0.1f) > 0.99f && gb_eval(&s, 0.4f) < 0.01f, "1/4 Bt Gate on/off");
    CHECK(fabsf(gb_pulses(0.51f) - 16) < 0.1f, "pulses 0.51 -> %f", gb_pulses(0.51f));

    engine_default_project(&P);
    P.bpm = 120;
    P.numChannels = 1;
    memset(P.pat[0].steps, 0, sizeof(P.pat[0].steps));
    P.pat[0].lenSteps = 16;
    P.pat[0].steps[0][0].on = 1, P.pat[0].steps[0][0].vel = 100;
    P.ch[0].kit = KIT_NONE, P.ch[0].type = CH_SAMPLER, P.ch[0].mixTrack = 0, P.ch[0].vol = 100;
    P.mix[0].vol = 100;
    P.clipThresh = 100;
    P.gb.on = 1, P.gb.mix = 100, P.gb.timeSlot = (uint8_t)find(&P.gb, 0, "1/2 Speed");
    engine_rebuild_cache(&P);
    int rate = 44100, n = rate * 2;
    int16_t *tone = malloc(n * 2);
    for (int i = 0; i < n; i++) tone[i] = (int16_t)(12000 * sin(2 * M_PI * 1000 * i / rate));
    mixer_init(&M, rate);
    mixer_set_sample(&M, 0, tone, n, rate);
    mixer_set_clipper(&M, 100, 100);
    transport_start(&T);
    mixer_start_transport(&M);
    int frames = rate * 2;
    int16_t *out = malloc(frames * 4);
    for (int i = 0; i < frames; i += 256) mixer_render(&M, &P, &T, out + 2 * i, frames - i < 256 ? frames - i : 256);

    int z1 = 0, z2 = 0;
    for (int i = rate / 10; i < rate / 10 + rate / 2; i++) z1 += (out[2 * i] >= 0) != (out[2 * i + 2] >= 0);
    for (int i = rate + rate / 10; i < rate + rate / 10 + rate / 2; i++) z2 += (out[2 * i] >= 0) != (out[2 * i + 2] >= 0);
    printf("tone through 1/2 Speed: %d Hz at 0.1 s, %d Hz at 1.1 s (bar is 2 s)\n", z1, z2);
    CHECK(abs(z1 - 500) < 40 && abs(z2 - 500) < 40, "1/2 Speed render should be ~500 Hz all bar");
    FILE *f = fopen("/tmp/gb_render.raw", "wb");
    fwrite(out, 4, frames, f);
    fclose(f);
    printf(fails ? "%d FAILED\n" : "gb_test OK\n", fails);
    return fails != 0;
}
