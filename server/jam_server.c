#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/core/jam_proto.h"
#include "jam_server.h"

#define OUT_MAX (3u * 1024 * 1024)
#define ROOM_VALS (1024u * 1024) /* a full song is about 0.2 MB */
#define ROOM_BLOBS (48u * 1024 * 1024)
#define TOTAL_BLOBS (512u * 1024 * 1024)
#define BLOBS 64
#define EMPTY_MS (30u * 60 * 1000)
#define AWAY_MS (10u * 60 * 1000)
#define SILENT_MS 45000u
#define HELLO_MS 10000u
#define FLUSH_MS 3000u  /* how long a closed connection gets to read its last message */
#define ROOMS_PER_IP 4

typedef struct {
    uint8_t *d;
    uint32_t n, seq;
    uint8_t from, by; /* who changed it last, who made it */
} Val;

typedef struct {
    uint64_t h;
    uint32_t size, got, cap, asked;
    uint8_t *d;
    uint8_t used, offers, wants;
    int8_t up;
    uint32_t pos[JAM_SLOTS];
} Blob;

typedef struct {
    uint8_t used, waiting;
    char name[JAM_NAME];
    uint8_t token[JAM_TOKEN], pres[4];
    int conn;
    uint32_t left, epochSeq;
} Slot;

typedef struct {
    int used, ready, host, locked;
    char code[JAM_CODE];
    uint32_t epoch, seq, emptyAt, blobBytes, valBytes, ip;
    Slot s[JAM_SLOTS];
    Val v[JK_N];
    Blob b[BLOBS];
} Room;

typedef struct {
    int used, dead, bad;
    int room, slot;
    uint32_t last, born, deadAt, ip;
    uint8_t in[JAM_MAX_MSG + 128];
    uint32_t inN;
    uint8_t *out;
    uint32_t outN, outAt, outCap;
} Conn;

static Conn s_c[JS_MAXC];
static Room *s_r[JS_ROOMS];
static uint32_t (*s_rnd)(void);
static uint32_t s_blobs;

void js_init(uint32_t (*rnd)(void)) { s_rnd = rnd; }

static void blob_free(Room *r, Blob *b)
{
    s_blobs -= b->cap, r->blobBytes -= b->cap;
    free(b->d);
    memset(b, 0, sizeof(*b));
}

static void room_free(int i)
{
    Room *r = s_r[i];
    if (!r) return;
    for (int k = 0; k < JK_N; k++) free(r->v[k].d);
    for (int k = 0; k < BLOBS; k++) blob_free(r, &r->b[k]);
    free(r);
    s_r[i] = NULL;
}

void js_reset(void)
{
    for (int i = 0; i < JS_ROOMS; i++) room_free(i);
    for (int i = 0; i < JS_MAXC; i++) free(s_c[i].out), memset(&s_c[i], 0, sizeof(s_c[i]));
}

int js_open(uint32_t now)
{
    for (int i = 0; i < JS_MAXC; i++)
        if (!s_c[i].used) {
            memset(&s_c[i], 0, sizeof(s_c[i]));
            s_c[i].used = 1, s_c[i].room = -1, s_c[i].last = s_c[i].born = now;
            return i;
        }
    return -1;
}

void js_set_ip(int c, uint32_t ip) { s_c[c].ip = ip; }

static uint8_t *put(int ci, int type, uint32_t n)
{
    Conn *c = &s_c[ci];
    if (!c->used || c->dead) return NULL;
    uint32_t need = c->outN + n + 3;
    if (need - c->outAt > OUT_MAX) {
        c->dead = 1;
        return NULL;
    }
    if (c->outAt > 65536) memmove(c->out, c->out + c->outAt, c->outN - c->outAt), c->outN -= c->outAt, c->outAt = 0, need = c->outN + n + 3;
    if (need > c->outCap) {
        uint32_t cap = c->outCap ? c->outCap : 4096;
        while (cap < need) cap *= 2;
        uint8_t *o = realloc(c->out, cap);
        if (!o) {
            c->dead = 1;
            return NULL;
        }
        c->out = o, c->outCap = cap;
    }
    uint8_t *b = c->out + c->outN;
    jp16(b, n + 1), b[2] = (uint8_t)type;
    c->outN = need;
    return b + 3;
}

const uint8_t *js_out(int c, uint32_t *n)
{
    *n = s_c[c].outN - s_c[c].outAt;
    return s_c[c].out + s_c[c].outAt;
}
void js_sent(int c, uint32_t n)
{
    s_c[c].outAt += n;
    if (s_c[c].outAt >= s_c[c].outN) s_c[c].outAt = s_c[c].outN = 0;
}
int js_dead(int c) { return s_c[c].dead; }
/* Closed, and it had its time to read what was left. Some never do: they must not keep their place. */
int js_overdue(int c, uint32_t now) { return s_c[c].dead && s_c[c].deadAt && now - s_c[c].deadAt > FLUSH_MS; }

static int fail(int c, int why)
{
    uint8_t *b = put(c, JS_ERR, 1);
    if (b) b[0] = (uint8_t)why;
    s_c[c].dead = 1;
    return 1;
}

static void members(Room *r)
{
    for (int s = 0; s < JAM_SLOTS; s++) {
        if (!r->s[s].used || r->s[s].conn < 0) continue;
        uint8_t *b = put(r->s[s].conn, JS_MEMBERS, JAM_SLOTS * (JAM_NAME + 1));
        if (!b) continue;
        for (int k = 0; k < JAM_SLOTS; k++, b += JAM_NAME + 1) {
            b[0] = (uint8_t)((r->s[k].used ? JM_USED : 0) | (r->s[k].conn >= 0 ? JM_ONLINE : 0) | (r->s[k].used && k == r->host ? JM_HOST : 0) | (r->locked ? JM_LOCKED : 0));
            memcpy(b + 1, r->s[k].name, JAM_NAME);
        }
    }
}

/* The host is whoever opened the room. When they leave it for good, the next player takes over. */
static void pick_host(Room *r)
{
    if (r->s[r->host].used) return;
    for (int on = 1; on >= 0; on--)
        for (int k = 0; k < JAM_SLOTS; k++)
            if (r->s[k].used && (r->s[k].conn >= 0) >= on) {
                r->host = k;
                return;
            }
    r->locked = 0; /* nobody left who could unlock it */
}

static void need(Room *r, Blob *b, uint32_t now)
{
    if (b->got >= b->size) return;
    if (b->up >= 0 && r->s[b->up].used && r->s[b->up].conn >= 0 && now - b->asked < 20000) return;
    int was = b->up;
    b->up = -1;
    for (int k = 1; k <= JAM_SLOTS; k++) {
        int s = (was + k + JAM_SLOTS) % JAM_SLOTS;
        if (!((b->offers >> s) & 1) || r->s[s].conn < 0) continue;
        uint8_t *m = put(r->s[s].conn, JS_NEED, 12);
        if (!m) continue;
        jp32(m, (uint32_t)b->h), jp32(m + 4, (uint32_t)(b->h >> 32)), jp32(m + 8, b->got);
        b->up = (int8_t)s;
        b->asked = now;
        return;
    }
}

static void gone(int ci, int leave, uint32_t now)
{
    Conn *c = &s_c[ci];
    if (c->room < 0) return;
    Room *r = s_r[c->room];
    Slot *s = &r->s[c->slot];
    c->room = -1;
    if (s->conn != ci) return;
    s->conn = -1, s->left = now;
    if (leave) s->used = 0, pick_host(r);
    int any = 0;
    for (int k = 0; k < JAM_SLOTS; k++) any |= r->s[k].used && r->s[k].conn >= 0;
    if (!any) r->emptyAt = now;
    for (int k = 0; k < BLOBS; k++)
        if (r->b[k].used) {
            r->b[k].offers &= (uint8_t)~(1 << c->slot), r->b[k].wants &= (uint8_t)~(1 << c->slot);
            if (r->b[k].up == c->slot) r->b[k].up = -1, need(r, &r->b[k], now);
        }
    members(r);
}

void js_close(int c, uint32_t now)
{
    if (!s_c[c].used) return;
    gone(c, 0, now);
    free(s_c[c].out);
    memset(&s_c[c], 0, sizeof(s_c[c]));
}

static void send_set(int ci, int key, const Val *v)
{
    uint8_t *b = put(ci, JS_SET, v->n + 7);
    if (b) jp32(b, v->seq), jp16(b + 4, (uint32_t)key), b[6] = (uint8_t)(v->from | (v->by << 4)), memcpy(b + 7, v->d, v->n);
}

static void snapshot(Room *r, int s)
{
    int ci = r->s[s].conn;
    uint32_t since = r->s[s].epochSeq;
    r->s[s].waiting = 0;
    put(ci, JS_SNAP, 0);
    for (int k = 0; k < JK_N; k++)
        if (r->v[k].d && r->v[k].seq > since) send_set(ci, k, &r->v[k]);
    for (int k = 0; k < JAM_SLOTS; k++)
        if (k != s && r->s[k].used) {
            uint8_t *b = put(ci, JS_PRES, 5);
            if (b) b[0] = (uint8_t)k, memcpy(b + 1, r->s[k].pres, 4);
        }
    uint8_t *b = put(ci, JS_LIVE, 4);
    if (b) jp32(b, r->seq);
}

static int room_empty(const Room *r)
{
    for (int k = 0; k < JAM_SLOTS; k++)
        if (r->s[k].conn >= 0) return 0;
    return 1;
}

/* A free place for a new room. One address gets a few rooms; more than that only replace its own empty ones,
   so nobody can fill the server or push other people's rooms out. */
static int room_place(uint32_t ip, uint32_t now)
{
    int mine = 0, place = -1, old = -1, oldMine = -1;
    for (int i = 0; i < JS_ROOMS; i++) {
        const Room *r = s_r[i];
        if (!r) {
            if (place < 0) place = i;
            continue;
        }
        int own = ip && r->ip == ip;
        mine += own;
        if (!room_empty(r)) continue;
        if (old < 0 || now - r->emptyAt > now - s_r[old]->emptyAt) old = i;
        if (own && (oldMine < 0 || now - r->emptyAt > now - s_r[oldMine]->emptyAt)) oldMine = i;
    }
    if (mine >= ROOMS_PER_IP) place = oldMine;
    else if (place < 0) place = old;
    if (place >= 0) room_free(place);
    return place;
}

static int hello(int ci, const uint8_t *b, uint32_t n, uint32_t now)
{
    Conn *c = &s_c[ci];
    const uint32_t want = 3 + JAM_NAME + JAM_CODE + JAM_TOKEN + 8;
    if (c->room >= 0 || n != want) return 0;
    if (b[0] != JAM_VERSION) return fail(ci, JE_VERSION);
    int mode = b[1], ri = -1;
    const char *code = (const char *)b + 3 + JAM_NAME;
    const uint8_t *tok = b + 3 + JAM_NAME + JAM_CODE;
    uint32_t epoch = jg32(tok + JAM_TOKEN), since = jg32(tok + JAM_TOKEN + 4);
    for (int i = 0; i < JS_ROOMS && code[0]; i++)
        if (s_r[i] && !memcmp(s_r[i]->code, code, JAM_CODE)) ri = i;
    if (mode == JH_CREATE && (ri < 0 || !code[0])) {
        ri = room_place(c->ip, now);
        if (ri < 0) return fail(ci, JE_BUSY);
        Room *r = calloc(1, sizeof(Room));
        if (!r) return fail(ci, JE_BUSY);
        for (int k = 0; k < JAM_SLOTS; k++) r->s[k].conn = -1;
        r->used = 1, r->ip = c->ip, r->emptyAt = now;
        r->epoch = s_rnd() | 1;
        int ok = code[0] != 0;
        for (int k = 0; k < JAM_CODE; k++) ok &= code[k] >= 'A' && code[k] <= 'Z';
        if (ok) memcpy(r->code, code, JAM_CODE);
        else {
            /* no I, L or O: they look like 1 and 0 on a small screen */
            static const char al[] = "ABCDEFGHJKMNPQRSTUVWXYZ";
            int dup;
            do {
                for (int k = 0; k < JAM_CODE; k++) r->code[k] = al[s_rnd() % (sizeof(al) - 1)];
                dup = 0;
                for (int i = 0; i < JS_ROOMS; i++) dup |= s_r[i] && !memcmp(s_r[i]->code, r->code, JAM_CODE);
            } while (dup);
        }
        s_r[ri] = r;
        since = 0;
    } else if (ri < 0) return fail(ci, JE_NOROOM);

    Room *r = s_r[ri];
    int s = -1, back = 0;
    for (int k = 0; k < JAM_SLOTS; k++)
        if (r->s[k].used && !memcmp(r->s[k].token, tok, JAM_TOKEN)) s = k, back = 1;
    if (s < 0 && r->locked) return fail(ci, JE_LOCKED);
    if (s < 0)
        for (int k = 0; k < JAM_SLOTS && s < 0; k++)
            if (!r->s[k].used) s = k;
    if (s < 0) {
        uint32_t old = 0;
        for (int k = 0; k < JAM_SLOTS; k++)
            if (r->s[k].conn < 0 && now - r->s[k].left >= old) old = now - r->s[k].left, s = k;
    }
    if (s < 0) return fail(ci, JE_FULL);
    Slot *sl = &r->s[s];
    if (sl->used && sl->conn >= 0) {
        s_c[sl->conn].room = -1;
        s_c[sl->conn].dead = 1;
    }
    if (!back) {
        /* taking an absent player's place doesn't make you the host */
        sl->used = 0, pick_host(r);
        memset(sl, 0, sizeof(*sl)), sl->pres[2] = 0xFF;
    }
    sl->used = 1, sl->conn = ci;
    memcpy(sl->name, b + 3, JAM_NAME);
    memcpy(sl->token, tok, JAM_TOKEN);
    pick_host(r);
    sl->epochSeq = mode == JH_RESUME && epoch == r->epoch ? since : 0;
    c->room = ri, c->slot = s;
    uint8_t *w = put(ci, JS_WELCOME, 7 + JAM_CODE);
    if (!w) return 0;
    jp32(w, r->epoch), w[4] = (uint8_t)s, w[5] = (uint8_t)r->ready, w[6] = 0;
    memcpy(w + 7, r->code, JAM_CODE);
    if (r->ready || mode != JH_JOIN) snapshot(r, s);
    else sl->waiting = 1;
    members(r);
    return 1;
}

static Blob *find_blob(Room *r, uint64_t h)
{
    for (int k = 0; k < BLOBS; k++)
        if (r->b[k].used && r->b[k].h == h) return &r->b[k];
    return NULL;
}
static Blob *add_blob(Room *r, uint64_t h)
{
    Blob *b = find_blob(r, h);
    for (int k = 0; k < BLOBS && !b; k++)
        /* a sound nobody has or waits for can make room */
        if (!r->b[k].used || (!r->b[k].d && !r->b[k].offers && !r->b[k].wants)) {
            b = &r->b[k];
            memset(b, 0, sizeof(*b));
            b->used = 1, b->h = h, b->up = -1;
        }
    return b;
}
/* Memory is taken as a sound arrives, never on somebody's word. Sounds of empty rooms go first. */
static int blob_grow(Room *r, Blob *b, uint32_t want)
{
    if (want <= b->cap) return 1;
    uint32_t cap = b->cap ? b->cap : 32768;
    while (cap < want) cap *= 2;
    if (cap > b->size) cap = b->size;
    uint32_t more = cap - b->cap;
    if (r->blobBytes + more > ROOM_BLOBS) return 0;
    while (s_blobs + more > TOTAL_BLOBS) {
        Room *old = NULL;
        for (int i = 0; i < JS_ROOMS; i++)
            if (s_r[i] && s_r[i]->blobBytes && room_empty(s_r[i]) && (!old || (int32_t)(s_r[i]->emptyAt - old->emptyAt) < 0)) old = s_r[i];
        if (!old) return 0;
        for (int k = 0; k < BLOBS; k++) blob_free(old, &old->b[k]);
    }
    uint8_t *d = realloc(b->d, cap);
    if (!d) return 0;
    b->d = d, b->cap = cap;
    r->blobBytes += more, s_blobs += more;
    return 1;
}

static uint64_t get64(const uint8_t *b) { return jg32(b) | ((uint64_t)jg32(b + 4) << 32); }

static int on_msg(int ci, int type, const uint8_t *b, uint32_t n, uint32_t now)
{
    Conn *c = &s_c[ci];
    if (type == JC_HELLO) return hello(ci, b, n, now);
    if (c->room < 0) return 0;
    Room *r = s_r[c->room];
    int me = c->slot;
    switch (type) {
    case JC_SET: {
        if (n < 4) return 0;
        int key = (int)jg16(b);
        if (key >= JK_N || r->s[me].waiting || n - 4 > JAM_VAL_MAX) return 0;
        Val *v = &r->v[key];
        int ok = !((b[3] & JSET_CREATE) && v->d);
        if (ok) {
            if (r->valBytes - v->n + (n - 4) > ROOM_VALS) return 0;
            uint8_t *d = realloc(v->d, n - 4 ? n - 4 : 1);
            if (!d) return 0;
            if (!v->d) v->by = (uint8_t)me;
            memcpy(d, b + 4, n - 4);
            r->valBytes += n - 4 - v->n;
            v->d = d, v->n = n - 4, v->seq = ++r->seq, v->from = (uint8_t)me;
        }
        uint8_t *a = put(ci, JS_ACK, 8);
        if (a) jp32(a, r->seq), a[4] = b[0], a[5] = b[1], a[6] = b[2], a[7] = (uint8_t)ok;
        if (ok)
            for (int k = 0; k < JAM_SLOTS; k++)
                if (k != me && r->s[k].used && r->s[k].conn >= 0 && !r->s[k].waiting) send_set(r->s[k].conn, key, v);
        break;
    }
    case JC_READY:
        if (r->ready) break;
        r->ready = 1;
        for (int k = 0; k < JAM_SLOTS; k++)
            if (r->s[k].used && r->s[k].conn >= 0 && r->s[k].waiting) snapshot(r, k);
        break;
    case JC_PRES:
        if (n < 4) return 0;
        memcpy(r->s[me].pres, b, 4);
        /* fall through */
    case JC_PLAY:
        if (type == JC_PLAY && n < 5) return 0;
        for (int k = 0; k < JAM_SLOTS; k++) {
            if (!r->s[k].used || r->s[k].conn < 0 || r->s[k].waiting) continue;
            if (type == JC_PRES && k == me) continue;
            uint8_t *m = put(r->s[k].conn, type == JC_PRES ? JS_PRES : JS_PLAY, type == JC_PRES ? 5 : 10);
            if (!m) continue;
            m[0] = (uint8_t)me;
            memcpy(m + 1, b, type == JC_PRES ? 4 : 5);
            if (type == JC_PLAY) jp32(m + 6, now + (b[0] ? 700 : 0));
        }
        break;
    case JC_PING: {
        if (n < 4) return 0;
        uint8_t *m = put(ci, JS_PONG, 8);
        if (m) memcpy(m, b, 4), jp32(m + 4, now);
        break;
    }
    case JC_OFFER: {
        if (n < 12) return 0;
        uint32_t size = jg32(b + 8);
        if (!size || size > JAM_BLOB_MAX) break;
        Blob *f = add_blob(r, get64(b));
        if (!f) break;
        if (!f->size || !f->offers) {
            /* nobody else says otherwise: start over with this size */
            if (f->size != size && f->got < f->size) f->got = 0;
            if (!f->got && f->size != size) {
                s_blobs -= f->cap, r->blobBytes -= f->cap;
                free(f->d);
                f->d = NULL, f->cap = 0, f->size = size;
            }
        }
        if (f->size != size) break;
        f->offers |= (uint8_t)(1 << me);
        need(r, f, now);
        break;
    }
    case JC_BDATA: {
        if (n < 13) return 0;
        Blob *f = find_blob(r, get64(b));
        uint32_t off = jg32(b + 8), k = n - 12;
        /* only from the player it was asked from, or a friend could spoil somebody else's sound */
        if (!f || f->up != me || off != f->got || k > f->size - f->got) break;
        if (!blob_grow(r, f, f->got + k)) {
            f->up = -1, f->offers = 0;
            break;
        }
        memcpy(f->d + off, b + 12, k);
        f->got += k, f->asked = now;
        if (f->got == f->size && jam_hash64(JAM_HASH0, f->d, f->size) != f->h) f->got = 0, f->offers &= (uint8_t)~(1 << me), f->up = -1, need(r, f, now);
        break;
    }
    case JC_WANT: {
        if (n < 8) return 0;
        Blob *f = add_blob(r, get64(b));
        if (f) f->wants |= (uint8_t)(1 << me), f->pos[me] = 0;
        break;
    }
    case JC_CHECK:
        if (n < 8 || jg32(b) != r->seq) break;
        for (int k = 0; k < JAM_SLOTS; k++)
            if (k != me && r->s[k].used && r->s[k].conn >= 0 && !r->s[k].waiting) {
                uint8_t *m = put(r->s[k].conn, JS_CHECK, 8);
                if (m) memcpy(m, b, 8);
            }
        break;
    case JC_LOCK:
        if (n < 1) return 0;
        if (me != r->host) break;
        r->locked = b[0] != 0;
        members(r);
        break;
    case JC_KICK: {
        if (n < 1) return 0;
        int k = b[0];
        if (me != r->host || k >= JAM_SLOTS || k == me || !r->s[k].used) break;
        r->locked = 1; /* or they'd walk right back in with the code */
        int kc = r->s[k].conn;
        if (kc >= 0) gone(kc, 1, now), fail(kc, JE_KICKED);
        else r->s[k].used = 0, members(r);
        break;
    }
    case JC_LEAVE: gone(ci, 1, now); c->dead = 1; break;
    default: return 0;
    }
    return 1;
}

/* Sound files go out in small bits, smallest first, only when the player's line is free, so edits never wait long. */
static void feed(int ci)
{
    Conn *c = &s_c[ci];
    if (c->room < 0 || c->dead || c->outN - c->outAt > 6000) return;
    Room *r = s_r[c->room];
    Blob *f = NULL;
    for (int k = 0; k < BLOBS; k++) {
        Blob *b = &r->b[k];
        if (b->used && ((b->wants >> c->slot) & 1) && b->d && b->got >= b->size) {
            if (b->pos[c->slot]) {
                f = b; /* finish the one that's under way */
                break;
            }
            if (!f || b->size < f->size) f = b;
        }
    }
    if (!f) return;
    uint32_t at = f->pos[c->slot], n = f->size - at;
    if (n > JAM_BLOB_CHUNK) n = JAM_BLOB_CHUNK;
    uint8_t *m = put(ci, JS_BLOB, 16 + n);
    if (!m) return;
    jp32(m, (uint32_t)f->h), jp32(m + 4, (uint32_t)(f->h >> 32)), jp32(m + 8, f->size), jp32(m + 12, at);
    memcpy(m + 16, f->d + at, n);
    f->pos[c->slot] = at + n;
    if (at + n >= f->size) f->wants &= (uint8_t)~(1 << c->slot);
}

int js_data(int ci, const uint8_t *d, uint32_t n, uint32_t now)
{
    Conn *c = &s_c[ci];
    if (!c->used || c->dead) return 0;
    c->last = now;
    while (n) {
        uint32_t k = sizeof(c->in) - c->inN;
        if (k > n) k = n;
        memcpy(c->in + c->inN, d, k);
        c->inN += k, d += k, n -= k;
        uint32_t i = 0;
        while (c->inN - i >= 3) {
            uint32_t l = jg16(c->in + i);
            if (!l || l > JAM_MAX_MSG + 64) return 0;
            if (c->inN - i < l + 2) break;
            if (!on_msg(ci, c->in[i + 2], c->in + i + 3, l - 1, now)) return 0;
            if (c->dead) return 1;
            i += l + 2;
        }
        memmove(c->in, c->in + i, c->inN - i);
        c->inN -= i;
        if (!k) return 0;
    }
    return 1;
}

void js_tick(uint32_t now)
{
    for (int i = 0; i < JS_MAXC; i++) {
        if (!s_c[i].used) continue;
        if (s_c[i].room < 0 ? now - s_c[i].born > HELLO_MS : now - s_c[i].last > SILENT_MS) s_c[i].dead = 1;
        if (s_c[i].dead && !s_c[i].deadAt) s_c[i].deadAt = now ? now : 1;
        for (int k = 0; k < 4; k++) feed(i);
    }
    static uint32_t slow;
    if (now - slow < 1000 && now >= slow) return;
    slow = now;
    for (int i = 0; i < JS_ROOMS; i++) {
        Room *r = s_r[i];
        if (!r) continue;
        int any = 0, ch = 0;
        for (int k = 0; k < JAM_SLOTS; k++) {
            if (r->s[k].used && r->s[k].conn >= 0) any = 1;
            else if (r->s[k].used && now - r->s[k].left > AWAY_MS) r->s[k].used = 0, ch = 1;
        }
        if (ch) pick_host(r), members(r);
        for (int k = 0; k < BLOBS; k++)
            if (r->b[k].used && r->b[k].size) need(r, &r->b[k], now);
        if (!any && now - r->emptyAt > EMPTY_MS) room_free(i);
    }
}

void js_stats(int *rooms, int *players, uint32_t *bytes)
{
    *rooms = *players = 0;
    for (int i = 0; i < JS_ROOMS; i++) *rooms += s_r[i] != NULL;
    for (int i = 0; i < JS_MAXC; i++) *players += s_c[i].used && s_c[i].room >= 0;
    *bytes = s_blobs;
}
