/* People who misbehave: the room server must stay up, keep its limits, and only let the host lock or remove. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/core/jam_proto.h"
#include "../server/jam_server.h"

static uint32_t s_seed = 99, s_now = 1000;
static uint32_t rnd(void) { s_seed ^= s_seed << 13, s_seed ^= s_seed >> 17, s_seed ^= s_seed << 5; return s_seed; }
static int s_bad;
static void ok(const char *what, int yes) { printf("%s %s\n", yes ? "ok  " : "FAIL", what); s_bad += !yes; }

static uint8_t s_m[JAM_MAX_MSG + 200];
static int say(int c, int type, const uint8_t *b, uint32_t n)
{
    jp16(s_m, n + 1), s_m[2] = (uint8_t)type;
    if (n) memmove(s_m + 3, b, n);
    return js_data(c, s_m, n + 3, s_now);
}
/* reads everything waiting; returns the last message of that type (NULL = none) */
static uint8_t s_got[JAM_MAX_MSG + 200];
static uint32_t s_gotN, s_big;
static const uint8_t *hear(int c, int type)
{
    uint32_t n, i = 0;
    const uint8_t *o = js_out(c, &n);
    int found = 0;
    while (i + 3 <= n) {
        uint32_t l = jg16(o + i);
        if (l > s_big) s_big = l;
        if (o[i + 2] == type && l + 1 < sizeof(s_got)) memcpy(s_got, o + i + 3, l - 1), s_gotN = l - 1, found = 1;
        i += l + 2;
    }
    js_sent(c, n);
    return found ? s_got : NULL;
}
static int enter(int mode, const char *code, uint32_t tok, uint32_t ip)
{
    uint8_t b[3 + JAM_NAME + JAM_CODE + JAM_TOKEN + 8] = { JAM_VERSION, (uint8_t)mode };
    int c = js_open(s_now);
    if (c < 0) return -1;
    js_set_ip(c, ip);
    strcpy((char *)b + 3, "x");
    if (code) memcpy(b + 3 + JAM_NAME, code, JAM_CODE);
    jp32(b + 3 + JAM_NAME + JAM_CODE, tok), jp32(b + 7 + JAM_NAME + JAM_CODE, tok * 7 + 1);
    say(c, JC_HELLO, b, sizeof(b));
    return c;
}
static int refused(int c) { const uint8_t *e = hear(c, JS_ERR); return e ? e[0] : 0; }
static void bye(int c) { js_close(c, s_now); }
static void wait_ms(uint32_t ms) { for (uint32_t t = 0; t < ms; t += 500) s_now += 500, js_tick(s_now); }
static void code_of(int c, char *code) { const uint8_t *w = hear(c, JS_WELCOME); memset(code, 0, JAM_CODE + 1); if (w) memcpy(code, w + 7, JAM_CODE); }

int main(void)
{
    static uint8_t big[JAM_MAX_MSG + 64];
    char code[JAM_CODE + 1], code2[JAM_CODE + 1];
    int rooms, players;
    uint32_t bytes;
    js_init(rnd);

    /* size of one piece */
    int a = enter(JH_CREATE, NULL, 1, 10);
    code_of(a, code);
    ok("codes are 6 letters", strlen(code) == 6);
    say(a, JC_READY, big, 0);
    jp16(big, 100);
    int in = say(a, JC_SET, big, 4 + JAM_VAL_MAX), b = enter(JH_JOIN, code, 2, 11);
    s_big = 0, hear(b, 0);
    ok("the biggest piece still fits what a PSP accepts", in && s_big > JAM_VAL_MAX && s_big <= JAM_MAX_MSG + 64);
    int z = enter(JH_JOIN, code, 3, 12);
    ok("a bigger one is turned away", !say(z, JC_SET, big, 4 + JAM_VAL_MAX + 1));
    bye(z), bye(b);

    /* song memory */
    uint32_t took = 0;
    int cut = 0;
    for (int k = 0; k < JK_N && !cut; k++) {
        jp16(big, (uint32_t)k);
        if (say(a, JC_SET, big, 4 + JAM_VAL_MAX)) took += JAM_VAL_MAX;
        else cut = 1;
        hear(a, 0);
    }
    ok("one room can't take more than 1 MB of song", cut && took <= 1024 * 1024);
    bye(a);

    /* rooms per address */
    js_reset();
    int host = enter(JH_CREATE, NULL, 500, 77);
    code_of(host, code);
    for (uint32_t i = 0; i < 300; i++) bye(enter(JH_CREATE, NULL, 1000 + i, 66));
    js_stats(&rooms, &players, &bytes);
    ok("one address can't fill the server with rooms", rooms <= 5);
    b = enter(JH_JOIN, code, 501, 78);
    ok("other people's rooms stay", !refused(b));
    say(host, JC_READY, big, 0);

    /* sounds that were only promised */
    for (int r = 0; r < 4; r++) {
        int c = enter(JH_CREATE, NULL, 3000 + (uint32_t)r, 66 + (uint32_t)r);
        for (int k = 0; k < 64; k++) jp32(big, rnd()), jp32(big + 4, rnd()), jp32(big + 8, JAM_BLOB_MAX), say(c, JC_OFFER, big, 12);
        bye(c);
    }
    js_stats(&rooms, &players, &bytes);
    ok("promised sounds take no memory", bytes == 0);
    static uint8_t snd[5000];
    for (int i = 0; i < 5000; i++) snd[i] = (uint8_t)rnd();
    uint64_t h = jam_hash64(JAM_HASH0, snd, sizeof(snd));
    jp32(big, (uint32_t)h), jp32(big + 4, (uint32_t)(h >> 32));
    say(b, JC_WANT, big, 8);
    jp32(big + 8, sizeof(snd)), say(host, JC_OFFER, big, 12);
    ok("the server asks for a real sound", hear(host, JS_NEED) != NULL);
    jp32(big + 8, 0), memset(big + 12, 0, 1000), say(b, JC_BDATA, big, 1012);
    for (uint32_t off = 0; off < sizeof(snd); off += 1000) jp32(big + 8, off), memcpy(big + 12, snd + off, 1000), say(host, JC_BDATA, big, 1012);
    static uint8_t rec[5000];
    uint32_t have = 0;
    for (int i = 0; i < 40; i++) {
        s_now += 20, js_tick(s_now);
        uint32_t n, p = 0;
        const uint8_t *o = js_out(b, &n);
        while (p + 3 <= n) {
            uint32_t l = jg16(o + p);
            if (o[p + 2] == JS_BLOB) memcpy(rec + jg32(o + p + 15), o + p + 19, l - 17), have += l - 17;
            p += l + 2;
        }
        js_sent(b, n);
    }
    ok("it arrives whole, even when a friend sends junk in between", have == sizeof(snd) && !memcmp(rec, snd, sizeof(snd)));

    /* lock and remove */
    uint8_t one = 1, zero = 0;
    say(b, JC_LOCK, &one, 1);
    const uint8_t *m = hear(host, JS_MEMBERS);
    ok("only the host can lock", !m || !(m[0] & JM_LOCKED));
    say(b, JC_KICK, &zero, 1);
    ok("only the host can remove", !js_dead(host));
    say(host, JC_LOCK, &one, 1);
    int c = enter(JH_JOIN, code, 700, 90);
    ok("a locked room refuses new people", refused(c) == JE_LOCKED);
    bye(c);
    c = enter(JH_CREATE, code, 701, 90);
    ok("also when they ask in another way", refused(c) == JE_LOCKED);
    bye(c);
    bye(b), b = enter(JH_RESUME, code, 501, 78);
    ok("a friend who dropped out gets back in", !refused(b));
    say(host, JC_LOCK, &zero, 1), say(host, JC_KICK, &one, 1);
    ok("a removed player is told", refused(b) == JE_KICKED && js_dead(b));
    bye(b);
    b = enter(JH_JOIN, code, 501, 78);
    ok("and can't come back", refused(b) == JE_LOCKED);
    bye(b);

    /* an absent host's place */
    say(host, JC_LOCK, &zero, 1);
    int f[3];
    for (int i = 0; i < 3; i++) f[i] = enter(JH_JOIN, code, 800 + (uint32_t)i, 91);
    bye(host), s_now += 1000;
    c = enter(JH_JOIN, code, 900, 92);
    m = hear(c, JS_MEMBERS);
    ok("a stranger taking the host's place isn't the host", m && !(m[0] & JM_HOST) && ((m[13] | m[26] | m[39]) & JM_HOST));
    bye(c);
    for (int i = 0; i < 3; i++) bye(f[i]);

    /* time limits */
    js_reset();
    c = js_open(s_now);
    int gone = 0;
    for (int i = 0; i < 30 && !gone; i++) { uint8_t t = (uint8_t)(i ? 0 : 40); js_data(c, &t, 1, s_now); wait_ms(1000); gone = js_dead(c); }
    ok("a connection that never says hello is closed", gone);
    bye(c);
    c = enter(JH_CREATE, NULL, 5, 5); /* never reads, says nothing */
    wait_ms(44000);
    ok("a quiet player gets 45 seconds", !js_dead(c));
    wait_ms(6000);
    ok("and then loses the place, read or not", js_dead(c) && js_overdue(c, s_now));
    bye(c);
    c = enter(JH_CREATE, NULL, 6, 5), code_of(c, code2);
    s_now = 0xFFFFFFF0u; /* the clock wraps after 49 days */
    bye(c), c = enter(JH_CREATE, NULL, 7, 5), wait_ms(20000);
    ok("nobody is thrown out when the clock wraps", !js_dead(c));
    js_reset();
    puts(s_bad ? "FAILED" : "jam server: ok");
    return s_bad != 0;
}
