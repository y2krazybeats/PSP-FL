/* Throws broken and random messages at the client engine and the room server. */
#include <stdio.h>
#include <stdlib.h>
#include "../src/core/jam.c"
#include "../server/jam_server.h"
static uint32_t s = 7;
static uint32_t rnd(void) { s ^= s << 13, s ^= s >> 17, s ^= s << 5; return s; }
static void a1(void *u, int k, const uint8_t *d, uint32_t n, const char *l) { static Project q; (void)u; if (k >= 0 && d) jam_key_set(&q, k, d, n, l); }
static void a2(void *u, int c) { (void)u, (void)c; }
static void a3(void *u, int a, int b) { (void)u, (void)a, (void)b; }
static void a4(void *u, int e, const char *w) { (void)u, (void)e; if (strlen(w) > 200) abort(); }
static void a5(void *u, int o, int g, int p, int b, uint32_t in) { (void)u, (void)o, (void)g, (void)p, (void)b, (void)in; }
static int a6(void *u, const char *p, uint64_t *h, uint32_t *z) { (void)u, (void)h, (void)z; return strlen(p) > 500; }
static int a7(void *u, const char *p, uint32_t o, uint8_t *b, uint32_t n) { (void)u, (void)p, (void)o, (void)b, (void)n; return 0; }
static int a8(void *u, uint64_t h, uint32_t z, const char *n, char *l) { (void)u, (void)h, (void)z, (void)n, (void)l; return 0; }
static int a9(void *u, uint64_t h, uint32_t z, const char *n, uint32_t o, const uint8_t *d, uint32_t k, char *l) { (void)u, (void)h, (void)n, (void)d; if (o + k > z) abort(); snprintf(l, DSFL_PATH_MAX, "samples/Jam/x"); return o + k == z; }
static void a0(void *u) { (void)u; }
static const JamOps O = { a1, a2, a3, a4, a5, a6, a7, a8, a9, a0, a0 };
static void sane(const Project *p)
{
    if (p->numChannels > 16 || p->noteCount > DSFL_MAX_NOTES || p->bpm < 60 || p->bpm > 200) abort();
    for (int i = 0; i < p->noteCount; i++) if (p->notes[i].ch > 15 || p->notes[i].pat > 31 || p->notes[i].key > 127) abort();
    for (int i = 0; i < DSFL_MAX_CLIPS; i++) if (p->clips[i].used && (p->clips[i].track > 15 || p->clips[i].pat > 31)) abort();
    for (int i = 0; i < 16; i++) if (p->ch[i].type >= CH_TYPES || p->ch[i].mixTrack > 16 || strnlen(p->ch[i].samplePath, 128) > 127) abort();
    for (int i = 0; i < 32; i++) if (p->pat[i].lenSteps > 64 || p->pat[i].lenSteps < 16) abort();
}
int main(int argc, char **argv)
{
    int N = argc > 1 ? atoi(argv[1]) : 2000;
    static Jam j; static Project p; static uint8_t m[JAM_MAX_MSG + 200], real[JAM_MAX_MSG + 64];
    uint8_t tok[8] = { 1 };
    for (int r = 0; r < N; r++) {
        engine_default_project(&p); jam_init(&j, &p, &O, NULL); jam_begin(&j, (int)(rnd() % 2), "X", "ABCDEF", tok); jam_connected(&j);
        for (int k = 0; k < 120; k++) {
            uint32_t n = rnd() % 10 ? rnd() % 700 : rnd() % 6000; int t = 65 + (int)(rnd() % 14);
            for (uint32_t i = 0; i < n; i++) m[3 + i] = (uint8_t)rnd();
            if (k == 0) { t = JS_WELCOME, n = 7 + JAM_CODE; m[7] = 1; }
            if (k == 1) t = JS_SNAP, n = 0;
            if (k == 20) t = JS_LIVE, n = 4;
            if (t == JS_SET || rnd() % 2) { /* a real piece with a few bytes changed */
                t = JS_SET; int key = (int)(rnd() % JK_N); if (rnd() % 3 == 0) key = (int)(rnd() % JK_STEP);
                n = key_get(&j, key, real); memcpy(m + 10, real, n);
                for (uint32_t c = rnd() % 6; c && n; c--) m[10 + rnd() % n] = (uint8_t)rnd();
                if (rnd() % 12 == 0) n = rnd() % (n + 1);
                jp32(m + 3, (uint32_t)k), jp16(m + 7, (uint32_t)key), m[9] = (uint8_t)rnd(), n += 7;
            }
            jp16(m, n + 1), m[2] = (uint8_t)t;
            if (!jam_rx(&j, m, n + 3)) { if (j.state == JAM_FAILED) break; jam_connected(&j); j.state = JAM_LIVE; }
            jam_tick(&j, (uint32_t)(r * 100 + k * 16)); if (j.outN > 20000) j.outN = 0;
            sane(&p);
        }
    }
    puts("client: ok");
    js_init(rnd);
    for (int r = 0; r < N * 4; r++) {
        int c = js_open((uint32_t)r * 50); if (c < 0) { for (int i = 0; i < JS_MAXC; i++) js_close(i, (uint32_t)r); continue; }
        for (int k = 0; k < 30; k++) {
            uint32_t n = rnd() % 300; int t = 1 + (int)(rnd() % 14);
            for (uint32_t i = 0; i < n; i++) m[3 + i] = (uint8_t)rnd();
            if (k == 0) { t = JC_HELLO, n = 3 + JAM_NAME + JAM_CODE + JAM_TOKEN + 8; m[3] = JAM_VERSION, m[4] = (uint8_t)(rnd() % 3); memcpy(m + 6 + JAM_NAME, "ABCDEF", JAM_CODE); }
            if (t == JC_SET && n > 4) jp16(m + 3, rnd() % (JK_N + 2));
            if (t == JC_OFFER || t == JC_BDATA || t == JC_WANT) { memset(m + 3, 0, 8); m[3] = (uint8_t)(rnd() % 3); if (n < 12) n = 12; if (t == JC_OFFER) jp32(m + 11, rnd() % 5000); else jp32(m + 11, rnd() % 2 ? 0 : rnd() % 400); }
            jp16(m, n + 1), m[2] = (uint8_t)t;
            uint32_t cut = rnd() % 5 ? n + 3 : rnd() % (n + 3);
            if (!js_data(c, m, cut, (uint32_t)r * 50) || js_dead(c)) { js_close(c, (uint32_t)r * 50); break; }
            js_tick((uint32_t)r * 50); uint32_t o; js_out(c, &o); js_sent(c, o);
        }
        if (rnd() % 3 == 0) js_close((int)(rnd() % JS_MAXC), (uint32_t)r * 50);
    }
    js_reset();
    puts("server: ok");
    return 0;
}
