/* Simulated online jams: real client engine + real room server, joined by a fake internet with
   lag, jitter, slow Wi-Fi and dropped connections. Runs thousands of random edits and checks that
   everybody ends up with the same song.  jam_sim [rooms] [seed] */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "jam.h"
#include "../server/jam_server.h"

static uint32_t s_seed = 1;
static uint32_t rnd(void) { s_seed ^= s_seed << 13, s_seed ^= s_seed >> 17, s_seed ^= s_seed << 5; return s_seed; }
static int rn(int n) { return (int)(rnd() % (uint32_t)n); }

typedef struct Pkt { uint32_t at, n, off; uint8_t *d; struct Pkt *next; } Pkt;
typedef struct { Pkt *head, *tail; uint32_t busy, last; } Pipe;
typedef struct { const char *name; int lag, jit, bps, dropEvery; } Net;

#define MAXP 4
#define FILES 24
typedef struct { char path[DSFL_PATH_MAX]; uint64_t h; uint32_t size, got; uint8_t *d; } File;
typedef struct {
    Jam *j; Project *p; int conn, id, joined; uint32_t retry, dropAt, blackout; Pipe up, dn;
    File f[FILES]; int nf; int plays; uint32_t playAt; int loads, events[12];
} Peer;
static Peer P[MAXP];
static uint32_t s_now;
static const Net *N;
static int s_restart, s_new;

static File *file(Peer *q, const char *path) { for (int i = 0; i < q->nf; i++) if (!strcmp(q->f[i].path, path)) return &q->f[i]; return NULL; }
static void op_applied(void *u, int k, const uint8_t *d, uint32_t n, const char *l) { (void)u, (void)k, (void)d, (void)n, (void)l; }
static void op_ch(void *u, int c) { (void)c; ((Peer *)u)->loads++; }
static void op_moved(void *u, int a, int b) { (void)u, (void)a, (void)b; }
static void op_ev(void *u, int e, const char *w) { (void)w; ((Peer *)u)->events[e]++; }
static void op_play(void *u, int on, int s, int p, int b, uint32_t in) { (void)s, (void)p, (void)b; Peer *q = u; if (on) q->plays++, q->playAt = s_now + in; }
static int op_id(void *u, const char *p, uint64_t *h, uint32_t *s) { File *f = file(u, p); if (!f || f->got < f->size) return 0; *h = f->h, *s = f->size; return 1; }
static int op_read(void *u, const char *p, uint32_t off, uint8_t *b, uint32_t n) { File *f = file(u, p); if (!f || off + n > f->size) return 0; memcpy(b, f->d + off, n); return 1; }
static void jpath(uint64_t h, const char *n, char *o) { snprintf(o, DSFL_PATH_MAX, "samples/Jam/%08x_%.60s", (unsigned)(h ^ (h >> 32)), n); }
static int op_have(void *u, uint64_t h, uint32_t s, const char *n, char *l) { char p[DSFL_PATH_MAX]; jpath(h, n, p); File *f = file(u, p); if (!f || f->got < f->size || f->size != s) return 0; strcpy(l, p); return 1; }
static int op_put(void *u, uint64_t h, uint32_t s, const char *n, uint32_t off, const uint8_t *d, uint32_t k, char *l)
{
    Peer *q = u; jpath(h, n, l); File *f = file(q, l);
    if (!f) { if (q->nf >= FILES) return 0; f = &q->f[q->nf++]; memset(f, 0, sizeof(*f)); strcpy(f->path, l); f->h = h, f->size = s, f->d = malloc(s); }
    if (off == 0) f->got = 0;
    if (off != f->got) return 0;
    memcpy(f->d + off, d, k); f->got += k;
    if (f->got < s) return 0;
    if (jam_hash64(JAM_HASH0, f->d, s) != h) { printf("BAD FILE\n"); f->got = 0; return 0; }
    return 1;
}
static void op_n(void *u) { (void)u; }
static const JamOps OPS = { op_applied, op_ch, op_moved, op_ev, op_play, op_id, op_read, op_have, op_put, op_n, op_n };

static void add_file(Peer *q, const char *path, uint32_t size)
{
    File *f = &q->f[q->nf++]; memset(f, 0, sizeof(*f));
    snprintf(f->path, DSFL_PATH_MAX, "%.100s", path); f->size = f->got = size; f->d = malloc(size);
    for (uint32_t i = 0; i < size; i++) f->d[i] = (uint8_t)rnd();
    f->h = jam_hash64(JAM_HASH0, f->d, size);
}

static void pipe_put(Pipe *p, const uint8_t *d, uint32_t n)
{
    while (n) {
        uint32_t k = n > 1400 ? 1400 : n;
        Pkt *k1 = malloc(sizeof(*k1)); k1->d = malloc(k); memcpy(k1->d, d, k); k1->n = k, k1->off = 0, k1->next = NULL;
        if ((int32_t)(p->busy - s_now) < 0) p->busy = s_now;
        p->busy += k * 1000 / (uint32_t)N->bps;
        uint32_t at = p->busy + (uint32_t)(N->lag / 2) + (uint32_t)(N->jit ? rn(N->jit) : 0);
        if (N->jit && rn(100) < 2) at += (uint32_t)N->lag * 2; /* a lost packet: TCP sends it again */
        if ((int32_t)(at - p->last) < 0) at = p->last;
        k1->at = p->last = at;
        if (p->tail) p->tail->next = k1; else p->head = k1;
        p->tail = k1; d += k, n -= k;
    }
}
static Pkt *pipe_get(Pipe *p)
{
    Pkt *k = p->head;
    if (!k || (int32_t)(k->at - s_now) > 0) return NULL;
    p->head = k->next; if (!p->head) p->tail = NULL;
    return k;
}
static void pipe_clear(Pipe *p) { while (p->head) { Pkt *k = p->head; p->head = k->next; free(k->d), free(k); } memset(p, 0, sizeof(*p)); }

static void cut(Peer *q)
{
    if (q->conn >= 0) js_close(q->conn, s_now);
    q->conn = -1; pipe_clear(&q->up), pipe_clear(&q->dn);
    jam_disconnected(q->j); q->retry = s_now + 1000;
}

static uint32_t s_worstQ;
static void step(int players)
{
    s_now += 16;
    for (int i = 0; i < players; i++) {
        Peer *q = &P[i];
        if (!q->joined) continue;
        if (q->conn < 0 && s_now >= q->retry && s_now >= q->blackout && q->j->state == JAM_LOST) {
            q->conn = js_open(s_now); q->j->now = s_now; q->up.last = q->dn.last = q->up.busy = q->dn.busy = s_now; jam_connected(q->j);
        }
        if (q->conn >= 0 && q->dropAt && s_now >= q->dropAt) { cut(q); q->dropAt = s_now + (uint32_t)N->dropEvery / 2 + rnd() % (uint32_t)N->dropEvery; q->blackout = s_now + (uint32_t)rn(8000); }
        if (q->conn < 0) { q->j->now = s_now; continue; }
        jam_tick(q->j, s_now);
        /* like a socket: takes what fits */
        uint32_t inflight = 0; for (Pkt *k = q->up.head; k; k = k->next) inflight += k->n;
        uint32_t n = q->j->outN; if (n > 8192) n = 8192;
        if (inflight < 16384 && n) { pipe_put(&q->up, q->j->out, n); memmove(q->j->out, q->j->out + n, q->j->outN - n); q->j->outN -= n; }
        if (q->j->outN > s_worstQ) s_worstQ = q->j->outN;
        Pkt *k; int ok = 1;
        while (ok && (k = pipe_get(&q->up))) { ok = js_data(q->conn, k->d, k->n, s_now); free(k->d), free(k); }
        if (!ok) { printf("server dropped player %d\n", i); exit(1); }
    }
    js_tick(s_now);
    for (int i = 0; i < players; i++) {
        Peer *q = &P[i];
        if (q->conn < 0) continue;
        uint32_t inflight = 0; for (Pkt *k = q->dn.head; k; k = k->next) inflight += k->n;
        uint32_t n; const uint8_t *o = js_out(q->conn, &n);
        if (n > 16384) n = 16384;
        if (inflight < 32768 && n) pipe_put(&q->dn, o, n), js_sent(q->conn, n);
        Pkt *k; int ok = 1;
        while (ok && (k = pipe_get(&q->dn))) { ok = jam_rx(q->j, k->d, k->n); free(k->d), free(k); }
        if (!ok) { cut(q); if (q->j->state == JAM_FAILED) { printf("player %d refused: %d\n", i, q->j->err); exit(1); } }
        else if (js_dead(q->conn) && !js_out(q->conn, &n)[0]) cut(q);
    }
}

static void edit(Peer *q, int busyPat)
{
    Project *p = q->p;
    int pt = busyPat >= 0 && rn(3) ? busyPat : rn(8), ch = rn(p->numChannels);
    switch (rn(16)) {
    case 0: case 1: case 2: case 3: { Step *s = &p->pat[pt].steps[ch][rn(32)]; s->on = s->on ? 0 : (uint8_t)(1 + rn(4)); s->vel = (uint8_t)rn(128); break; }
    case 4: case 5: case 6: { Note n; memset(&n, 0, sizeof(n)); n.start = (uint16_t)(rn(128) * 6), n.len = (uint16_t)(1 + rn(96)), n.key = (uint8_t)(40 + rn(40)), n.vel = (uint8_t)rn(128), n.ch = (uint8_t)ch, n.pat = (uint8_t)pt; n.flags = NOTE_SEL; engine_note_add(p, &n); break; }
    case 7: if (p->noteCount) engine_note_remove(p, rn(p->noteCount)); break;
    case 8: p->ch[ch].vol = (uint8_t)rn(128), p->ch[ch].prm[rn(SP_COUNT)] = (uint8_t)rn(128); break;
    case 9: engine_clip_add(p, rn(16), rn(32), pt); break;
    case 10: { int i = rn(DSFL_MAX_CLIPS); engine_clip_remove(p, i); break; }
    case 11: { MixTrack *m = &p->mix[rn(17)]; m->vol = (uint8_t)rn(128), m->eq[rn(3)] = (int8_t)(rn(25) - 12); if (!rn(4)) m->duckSrc = (uint8_t)(1 + ch); break; }
    case 12: p->bpm = (uint16_t)(60 + rn(140)); break;
    case 13: if (rn(3) == 0 && p->numChannels < 15) {
            int n = p->numChannels++; engine_init_channel(&p->ch[n], n); snprintf(p->ch[n].name, 20, "P%d new %d", q->id, s_new++); p->ch[n].type = (uint8_t)(rn(2) ? CH_SYNTH : CH_SAMPLER);
            if (p->ch[n].type == CH_SAMPLER) snprintf(p->ch[n].samplePath, DSFL_PATH_MAX, "%s", q->f[rn(3)].path);
            for (int k = 0; k < DSFL_PATTERNS; k++) engine_clear_channel(p, k, n);
            p->pat[pt].steps[n][0].on = 1; if (rn(2)) engine_clip_add_audio(p, rn(16), 40 + rn(20), n, 1);
        } break;
    case 14: if (!rn(6)) engine_auto_add(p, rn(16), 64 + rn(100), rn(AT_COUNT), rn(p->numChannels), 2); else for (int i = 0; i < DSFL_AUTOS; i++) if (p->autos[i].used && !rn(8)) p->autos[i].used = 0; break;
    case 15: if (p->ch[ch].type == CH_SAMPLER) { snprintf(p->ch[ch].samplePath, DSFL_PATH_MAX, "%s", q->f[rn(3)].path); } else p->pat[pt].lenSteps = (uint8_t)(16 * (1 + rn(4))); break;
    }
    /* automation writes into the song while it plays */
    if (!rn(3)) engine_apply_auto(p, (uint32_t)rn(200) * DSFL_TICKS_PER_BAR);
}

static int all_idle(int n)
{
    for (int i = 0; i < n; i++) if (!jam_idle(P[i].j) || jam_missing(P[i].j)) return 0;
    for (int i = 1; i < n; i++) if (P[i].j->lastSeq != P[0].j->lastSeq) return 0;
    return 1;
}
static uint32_t keyh(Peer *q, int k);
#include "../src/core/jam.c"
static uint32_t keyh(Peer *q, int k) { return key_hash(q->j, k); }

typedef struct { int rooms, fail; double settle, lat, latMax; int latN; double up, dn, secs; int moves, drops, desync, edits; double skew; int skewN; double skewMax; uint32_t files; } Res;

static void one(const Net *net, int players, int secs, uint32_t seed, Res *R)
{
    N = net; s_seed = seed * 2654435761u | 1; s_now = 1000; s_new = 0; js_reset(); js_init(rnd);
    static char base[4][40] = { "kits/A/Kick.wav", "kits/B/My Snare.wav", "samples/loop.wav", "samples/x.wav" };
    for (int i = 0; i < players; i++) {
        Peer *q = &P[i]; memset(q, 0, sizeof(*q)); q->id = i, q->conn = -1; q->j = calloc(1, sizeof(Jam)), q->p = calloc(1, sizeof(Project));
        engine_default_project(q->p); jam_init(q->j, q->p, &OPS, q);
        /* same file name, different sound on every PSP: the nasty case */
        for (int k = 0; k < 3; k++) add_file(q, base[k], (uint32_t)(2000 + rn(60000)));
        if (net->dropEvery) q->dropAt = s_now + 5000 + rnd() % (uint32_t)net->dropEvery;
    }
    uint8_t tok[8]; char nm[8];
    for (int k = 0; k < 30; k++) edit(&P[0], -1);
    uint32_t t0 = s_now, last = s_now; int left = -1;
    for (;;) {
        for (int i = 0; i < players; i++) if (!P[i].joined && (i == 0 || (P[0].j->code[0] && s_now > t0 + 300u * (uint32_t)i * (uint32_t)(1 + rn(3))))) {
                for (int b = 0; b < 8; b++) tok[b] = (uint8_t)rnd();
                snprintf(nm, sizeof(nm), "P%d", i); P[i].joined = 1; jam_begin(P[i].j, i ? JH_JOIN : JH_CREATE, nm, i ? P[0].j->code : "", tok);
            }
        if (s_restart && s_now - t0 >= 20000 && s_now - t0 < 20016) { for (int i = 0; i < players; i++) if (P[i].conn >= 0) cut(&P[i]), P[i].blackout = s_now + 1000 + (uint32_t)rn(6000); js_reset(); }
        step(players);
        int editing = s_now - t0 < (uint32_t)secs * 1000;
        if (editing) for (int i = 0; i < players; i++) if (P[i].joined && (P[i].j->state == JAM_LIVE || (P[i].j->state == JAM_LOST && P[i].j->epoch && !P[i].j->fresh && P[i].j->mode == JH_RESUME)) && !rn(12)) edit(&P[i], 0), R->edits++, last = s_now;
        if (!editing) { if (left < 0) { left = 0; for (int i = 0; i < players; i++) P[i].dropAt = 0; } if (s_now - last > 400 && all_idle(players)) break; }
        if (s_now - t0 > (uint32_t)secs * 1000 + 180000) { R->fail++; printf("  room %u never settled: ", seed); for (int i = 0; i < players; i++) printf("[st %d idle %d miss %d seq %u] ", P[i].j->state, jam_idle(P[i].j), jam_missing(P[i].j), P[i].j->lastSeq); puts(""); break; }
    }
    R->settle += (s_now - last) / 1000.0; R->rooms++;
    int bad = 0;
    for (int i = 1; i < players; i++) {
        if (P[i].p->numChannels != P[0].p->numChannels) bad = 1;
        for (int k = 0; k < JK_N && !bad; k++) if (keyh(&P[i], k) != keyh(&P[0], k)) { bad = 1; printf("  room %u: player %d differs at key %d\n", seed, i, k); }
        for (int c = 0; c < P[0].p->numChannels && !bad; c++) {
            uint64_t a = 1, b = 1; uint32_t x; if (P[0].p->ch[c].type != CH_SAMPLER || !P[0].p->ch[c].samplePath[0]) continue;
            op_id(&P[0], P[0].p->ch[c].samplePath, &a, &x), op_id(&P[i], P[i].p->ch[c].samplePath, &b, &x); if (a != b) bad = 1, printf("  room %u: channel %d plays another sound\n", seed, c);
        }
    }
    /* every channel anyone added must still be there (unless the rack filled up) */
    int full = 0, have = 0;
    for (int i = 0; i < players; i++) full += P[i].events[JEV_FULL];
    for (int c = 0; c < P[0].p->numChannels; c++) have += strstr(P[0].p->ch[c].name, " new ") != NULL;
    if (!full && have != s_new) bad = 1, printf("  room %u: %d channels added, %d left\n", seed, s_new, have);
    R->fail += bad;
    /* how long one edit takes to reach everybody */
    for (int t = 0; t < 4 && !bad; t++) {
        Step *s = &P[t % players].p->pat[0].steps[0][t]; s->on = (uint8_t)(s->on ? 0 : 1); int want = s->on; uint32_t a = s_now; int ok;
        P[t % players].p->ch[0].used = 1; do { step(players); ok = 1; for (int i = 0; i < players; i++) ok &= P[i].p->pat[0].steps[0][t].on == want; } while (!ok && s_now - a < 20000);
        double l = s_now - a; R->lat += l, R->latN++; if (l > R->latMax) R->latMax = l; for (int k = 0; k < 40; k++) step(players);
    }
    for (int k = 0; k < 600; k++) step(players);
    for (int i = 0; i < players; i++) P[i].plays = 0;
    jam_play_all(P[0].j, 1, 0, 0, 0); uint32_t a = s_now; int got;
    do { step(players); got = 1; for (int i = 0; i < players; i++) got &= P[i].plays > 0; } while (!got && s_now - a < 10000);
    uint32_t lo = ~0u, hi = 0; for (int i = 0; i < players; i++) { if (P[i].playAt < lo) lo = P[i].playAt; if (P[i].playAt > hi) hi = P[i].playAt; }
    if (got) { R->skew += hi - lo, R->skewN++; if (hi - lo > R->skewMax) R->skewMax = hi - lo; } else R->fail++, puts("  play for all missed someone");
    for (int i = 0; i < players; i++) {
        Peer *q = &P[i]; R->up += q->j->bytesOut, R->dn += q->j->bytesIn, R->secs += (s_now - t0) / 1000.0; R->moves += (int)q->j->moves, R->drops += q->events[JEV_LOST], R->desync += (int)q->j->desync;
        for (int k = 3; k < q->nf; k++) R->files++;
        for (int k = 0; k < q->nf; k++) free(q->f[k].d);
        pipe_clear(&q->up), pipe_clear(&q->dn); free(q->j), free(q->p);
    }
}

int main(int argc, char **argv)
{
    int rooms = argc > 1 ? atoi(argv[1]) : 40; uint32_t seed = argc > 2 ? (uint32_t)atoi(argv[2]) : 1;
    static const Net nets[] = { { "same city", 30, 8, 250000, 0 }, { "across the US", 90, 25, 150000, 0 }, { "US to Europe", 160, 40, 120000, 0 },
        { "US to Australia", 280, 80, 80000, 0 }, { "bad Wi-Fi, drops out", 200, 250, 30000, 15000 }, { "server restarts", 90, 25, 150000, 0 } };
    int fail = 0;
    printf("%-22s %-7s %5s %7s %6s %5s %6s | %10s %9s | %10s | %8s %8s\n", "connection", "players", "rooms", "edits", "drops", "moves", "sounds", "edit lands", "worst", "play skew", "up/s", "down/s");
    for (unsigned n = 0; n < sizeof(nets) / sizeof(nets[0]); n++)
        for (int pl = 2; pl <= 4; pl += 2) {
            Res r; memset(&r, 0, sizeof(r)); s_restart = !strcmp(nets[n].name, "server restarts");
            for (int k = 0; k < rooms; k++) one(&nets[n], pl, 40, seed + (uint32_t)k * 131 + n * 7 + (uint32_t)pl, &r);
            printf("%-22s %-7d %5d %7d %6d %5d %6u | %7.0f ms %6.0f ms | %4.0f/%3.0f ms | %6.0f B %6.0f B %s\n", nets[n].name, pl, r.rooms, r.edits, r.drops, r.moves, (unsigned)r.files,
                r.latN ? r.lat / r.latN : 0, r.latMax, r.skewN ? r.skew / r.skewN : 0, r.skewMax, r.up / r.secs, r.dn / r.secs, r.fail || r.desync ? "FAIL" : "ok");
            if (r.fail || r.desync) printf("   failures %d, mismatch alarms %d\n", r.fail, r.desync);
            fail += r.fail + r.desync; fflush(stdout);
        }
    printf(fail ? "\n%d PROBLEMS\n" : "\nEvery room ended with the same song on every PSP.\n", fail);
    return fail != 0;
}
