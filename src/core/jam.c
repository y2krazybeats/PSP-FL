#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "jam.h"

/* How it stays in sync: the server puts every change in one order and sends it to everyone.
   A PSP sends a piece of the song when it differs from what the room has. While its own change is
   on the way it ignores older changes to the same piece, because the server will put its own after
   them. So everybody ends up with the last change, without locks. */

#define SCANS 8

static uint8_t s_buf[JAM_MAX_MSG + 64];
static uint32_t s_acc[DSFL_PATTERNS][DSFL_CHANNELS];

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

typedef struct {
    uint8_t *b;
    uint32_t n;
} W;
static void w8(W *w, uint32_t v) { w->b[w->n++] = (uint8_t)v; }
static void w16(W *w, uint32_t v) { w8(w, v), w8(w, v >> 8); }
static void w32(W *w, uint32_t v) { w16(w, v), w16(w, v >> 16); }
static void wstr(W *w, const char *s, int n)
{
    int i = 0;
    for (; i < n - 1 && s[i]; i++) w8(w, (uint8_t)s[i]);
    for (; i < n; i++) w8(w, 0);
}
typedef struct {
    const uint8_t *b;
    uint32_t n, i;
    int bad;
} R;
static uint32_t r8(R *r)
{
    if (r->i < r->n) return r->b[r->i++];
    r->bad = 1;
    return 0;
}
static uint32_t r16(R *r) { uint32_t a = r8(r); return a | (r8(r) << 8); }
static uint32_t r32(R *r) { uint32_t a = r16(r); return a | (r16(r) << 16); }
static void rstr(R *r, char *d, int n)
{
    for (int i = 0; i < n; i++) {
        uint8_t c = (uint8_t)r8(r);
        d[i] = (char)(c && c < 32 ? '?' : c);
    }
    d[n - 1] = 0;
}

static inline uint32_t mix(uint32_t h, uint32_t w)
{
    h = (h ^ w) * 0x9E3779B1u;
    return h ^ (h >> 15);
}
static uint32_t hash_bytes(uint32_t h, const uint8_t *d, uint32_t n)
{
    uint32_t i = 0;
    for (; i + 4 <= n; i += 4) h = mix(h, jg32(d + i));
    for (; i < n; i++) h = mix(h, d[i]);
    return mix(h, n);
}

#define NOTE_REC 8
#define CLIP_REC 6
#define AUTO_REC (6 + AUTO_PTS * 2)

/* Notes and clips have no order that matters, so their hash doesn't depend on it either. */
static uint32_t hash_payload(int key, const uint8_t *d, uint32_t n)
{
    uint32_t h = 0;
    if (key >= JK_NOTE) {
        for (uint32_t i = 0; i + NOTE_REC <= n; i += NOTE_REC) h += mix(mix(7, jg32(d + i)), jg32(d + i + 4));
        return h;
    }
    if (key >= JK_STEP) {
        h = 11;
        for (uint32_t i = 0; i + 3 <= n; i += 3) h = mix(h, d[i] | ((uint32_t)d[i + 1] << 8) | ((uint32_t)d[i + 2] << 16));
        return h;
    }
    if (key >= JK_TRK && key < JK_MIX) {
        if (n < 19) return 0;
        h = hash_bytes(3, d, 17);
        uint32_t nc = jg16(d + 17), i = 19;
        for (; nc && i + CLIP_REC <= n; nc--, i += CLIP_REC) h += hash_bytes(5, d + i, CLIP_REC);
        for (; i + AUTO_REC <= n; i += AUTO_REC) h += hash_bytes(9, d + i, AUTO_REC);
        return h;
    }
    return hash_bytes(1, d, n);
}

static int automated(const Project *p, int target, int idx)
{
    for (int i = 0; i < DSFL_AUTOS; i++)
        if (p->autos[i].used && p->autos[i].target == target && p->autos[i].idx == idx) return 1;
    return 0;
}

static void note_rec(const Note *n, uint8_t *b)
{
    jp16(b, n->start), jp16(b + 2, n->len);
    b[4] = n->key, b[5] = n->vel, b[6] = (uint8_t)(n->flags & ~NOTE_SEL), b[7] = 0;
}

static int has_file(const Channel *c) { return (c->type == CH_SAMPLER || c->type == CH_SLICER); }

static int using_alias(const Jam *j, int ch)
{
    const Channel *c = &j->p->ch[ch];
    return j->snd[ch].on && has_file(c) && !strcmp(c->samplePath, j->snd[ch].local);
}

/* One piece of the song as bytes. Values an automation clip is moving are left out (0xFF / 0x80). */
static uint32_t key_get(Jam *j, int key, uint8_t *b)
{
    const Project *p = j->p;
    W w = { b, 0 };
    if (key == JK_SONG) {
        w16(&w, p->bpm), w8(&w, p->swing), w8(&w, p->clipThresh), w8(&w, p->clipPost);
        w8(&w, p->delayTime), w8(&w, p->delayFb), w8(&w, p->revSize), w8(&w, p->revDamp), w16(&w, p->plMute);
        wstr(&w, p->name, 16);
    } else if (key < JK_PATM) {
        int i = key - JK_CHAN;
        const Channel *c = &p->ch[i];
        wstr(&w, c->name, DSFL_LONG_NAME);
        w8(&w, automated(p, AT_CH_VOL, i) ? 0xFF : c->vol);
        w8(&w, automated(p, AT_CH_PAN, i) ? 0x80 : (uint8_t)c->pan);
        w8(&w, (uint8_t)c->pitch), w8(&w, c->mute), w8(&w, c->mixTrack), w8(&w, c->flags & 7);
        w8(&w, c->type), w8(&w, c->kit), w8(&w, c->preset);
        int cut = automated(p, AT_CH_CUT, i);
        for (int k = 0; k < SP_COUNT; k++) w8(&w, k == SP_CUT && cut ? 0xFF : c->prm[k]);
        w16(&w, c->srcBpm), w8(&w, c->arpMode), w8(&w, c->arpRate), w8(&w, c->arpOct), w8(&w, c->arpGate);
        w8(&w, c->nSlices), w8(&w, c->drive), w8(&w, (uint8_t)c->fine), w8(&w, c->color);
        const char *path = c->samplePath;
        uint64_t h = 0;
        uint32_t size = 0;
        if (using_alias(j, i)) path = j->snd[i].wire, h = j->snd[i].h, size = j->snd[i].size;
        else if (has_file(c) && path[0]) j->ops->file_id(j->u, path, &h, &size);
        w32(&w, (uint32_t)h), w32(&w, (uint32_t)(h >> 32)), w32(&w, size);
        int l = (int)strnlen(path, DSFL_PATH_MAX - 1);
        w8(&w, (uint32_t)l);
        for (int k = 0; k < l; k++) w8(&w, (uint8_t)path[k]);
        int ns = DSFL_SLICES;
        while (ns && !c->slice[ns - 1]) ns--;
        w8(&w, (uint32_t)ns);
        for (int k = 0; k < ns; k++) w32(&w, c->slice[k]);
    } else if (key < JK_TRK) {
        const Pattern *pt = &p->pat[key - JK_PATM];
        wstr(&w, pt->name, DSFL_LONG_NAME), w8(&w, pt->lenSteps), w8(&w, pt->color);
    } else if (key < JK_MIX) {
        int t = key - JK_TRK, nc = 0;
        w8(&w, p->trackColor[t]), wstr(&w, p->trackName[t], 16);
        w16(&w, 0);
        for (int i = 0; i < DSFL_MAX_CLIPS; i++) {
            const Clip *c = &p->clips[i];
            if (!c->used || c->track != t) continue;
            w8(&w, c->pat), w16(&w, c->bar), w8(&w, c->flags & CLIP_AUDIO), w8(&w, c->len), w8(&w, c->off);
            nc++;
        }
        jp16(b + 17, (uint32_t)nc);
        for (int i = 0; i < DSFL_AUTOS; i++) {
            const AutoClip *a = &p->autos[i];
            if (!a->used || a->track != t) continue;
            w8(&w, a->target), w8(&w, a->idx), w16(&w, a->bar), w8(&w, a->len), w8(&w, a->n);
            for (int k = 0; k < AUTO_PTS; k++) w8(&w, k < a->n ? a->pt[k].x : 0), w8(&w, k < a->n ? a->pt[k].y : 0);
        }
    } else if (key < JK_GB) {
        int i = key - JK_MIX;
        const MixTrack *m = &p->mix[i];
        const GBSet *g = &p->insGb[i];
        wstr(&w, m->name, DSFL_NAME_MAX);
        w8(&w, automated(p, AT_MIX_VOL, i) ? 0xFF : m->vol);
        w8(&w, automated(p, AT_MIX_PAN, i) ? 0x80 : (uint8_t)m->pan);
        w8(&w, m->mute);
        w8(&w, automated(p, AT_MIX_DLY, i) ? 0xFF : m->send);
        w8(&w, automated(p, AT_MIX_REV, i) ? 0xFF : m->rev);
        for (int k = 0; k < 3; k++) w8(&w, (uint8_t)m->eq[k]);
        w8(&w, m->duckSrc), w8(&w, m->duckAmt), w8(&w, m->duckRel);
        w8(&w, g->on), w8(&w, g->mix), w8(&w, g->timeSlot), w8(&w, g->volSlot), w8(&w, g->smooth);
    } else if (key == JK_GB) {
        const GrossBeat *g = &p->gb;
        w8(&w, g->on), w8(&w, g->mix), w8(&w, g->timeSlot), w8(&w, g->volSlot), w8(&w, g->smooth);
        int lane = GB_LANE_BARS;
        while (lane && !g->lane[lane - 1]) lane--;
        w8(&w, (uint32_t)lane);
        for (int i = 0; i < lane; i++) w8(&w, g->lane[i]);
        for (int i = 0; i < GB_EDITS; i++) {
            const GBEdit *e = &g->edit[i];
            if (!e->used) continue;
            w8(&w, e->kind), w8(&w, e->idx), wstr(&w, e->name, 16), w8(&w, e->n);
            for (int k = 0; k < e->n && k < GB_EDIT_PTS; k++) {
                uint32_t v;
                memcpy(&v, &e->pts[k].x, 4), w32(&w, v);
                memcpy(&v, &e->pts[k].y, 4), w32(&w, v);
                memcpy(&v, &e->pts[k].t, 4), w32(&w, v);
                w8(&w, e->pts[k].mode);
            }
        }
    } else if (key == JK_SYR) {
        uint32_t n = DSFL_SYR_BYTES;
        while (n && !p->syrum[n - 1]) n--;
        memcpy(b, p->syrum, n);
        w.n = n;
    } else if (key < JK_NOTE) {
        const Step *s = p->pat[(key - JK_STEP) / 16].steps[(key - JK_STEP) % 16];
        for (int i = 0; i < DSFL_MAX_STEPS; i++) w8(&w, s[i].on), w8(&w, s[i].vel), w8(&w, (uint8_t)s[i].pitch);
    } else {
        int pt = (key - JK_NOTE) / 16, ch = (key - JK_NOTE) % 16;
        for (int i = 0; i < p->noteCount; i++)
            if (p->notes[i].pat == pt && p->notes[i].ch == ch) note_rec(&p->notes[i], b + w.n), w.n += NOTE_REC;
    }
    return w.n;
}

static float r_f(R *r, float lo, float hi)
{
    uint32_t v = r32(r);
    float f;
    memcpy(&f, &v, 4);
    if (!(f >= lo)) return lo;
    return f > hi ? hi : f;
}

/* Puts a piece that came over the internet into the song. Every value is checked: it can come from anyone. */
int jam_key_set(Project *p, int key, const uint8_t *d, uint32_t n, const char *local)
{
    R r = { d, n, 0, 0 };
    if (key < 0 || key >= JK_N) return 0;
    if (key == JK_SONG) {
        if (n != 27) return 0;
        p->bpm = (uint16_t)engine_clamp_bpm((int)r16(&r));
        p->swing = (uint8_t)clampi((int)r8(&r), 0, 100);
        p->clipThresh = (uint8_t)clampi((int)r8(&r), 5, 100);
        p->clipPost = (uint8_t)clampi((int)r8(&r), 0, 100);
        p->delayTime = (uint8_t)clampi((int)r8(&r), 0, DELAY_TIMES - 1);
        p->delayFb = (uint8_t)clampi((int)r8(&r), 0, 90);
        p->revSize = (uint8_t)clampi((int)r8(&r), 0, 100);
        p->revDamp = (uint8_t)clampi((int)r8(&r), 0, 100);
        p->plMute = (uint16_t)r16(&r);
        rstr(&r, p->name, 16);
    } else if (key < JK_PATM) {
        Channel c = p->ch[key - JK_CHAN];
        rstr(&r, c.name, DSFL_LONG_NAME);
        uint32_t v = r8(&r);
        if (v != 0xFF) c.vol = v & 127;
        v = r8(&r);
        if (v != 0x80) c.pan = (int8_t)clampi((int8_t)v, -64, 63);
        c.pitch = (int8_t)engine_clamp_pitch((int8_t)r8(&r));
        c.mute = r8(&r) & 1;
        c.mixTrack = (uint8_t)clampi((int)r8(&r), 0, DSFL_MIX_INSERTS);
        c.flags = r8(&r) & 7;
        c.type = (uint8_t)clampi((int)r8(&r), 0, CH_TYPES - 1);
        c.kit = (uint8_t)r8(&r);
        if (c.kit >= KIT_COUNT) c.kit = KIT_NONE;
        c.preset = (uint8_t)r8(&r);
        for (int k = 0; k < SP_COUNT; k++) {
            v = r8(&r);
            if (v != 0xFF) c.prm[k] = v & 127;
        }
        c.srcBpm = (uint16_t)r16(&r);
        if (c.srcBpm > 300) c.srcBpm = 0;
        c.arpMode = (uint8_t)r8(&r), c.arpRate = (uint8_t)r8(&r);
        if (c.arpMode >= ARP_MODES) c.arpMode = 0;
        if (c.arpRate >= ARP_RATES) c.arpRate = 2;
        c.arpOct = (uint8_t)clampi((int)r8(&r), 1, 3), c.arpGate = (uint8_t)clampi((int)r8(&r), 10, 100);
        c.nSlices = (uint8_t)clampi((int)r8(&r), 0, DSFL_SLICES);
        c.drive = r8(&r) & 127, c.fine = (int8_t)clampi((int8_t)r8(&r), -50, 50);
        c.color = (uint8_t)r8(&r);
        if (c.color > DSFL_COLOURS) c.color = 0;
        for (int k = 0; k < 12; k++) r8(&r);
        int l = (int)r8(&r);
        if (l >= DSFL_PATH_MAX) return 0;
        char path[DSFL_PATH_MAX];
        memset(path, 0, sizeof(path));
        for (int k = 0; k < l; k++) path[k] = (char)r8(&r);
        memset(c.samplePath, 0, sizeof(c.samplePath));
        snprintf(c.samplePath, sizeof(c.samplePath), "%s", local ? local : path);
        if (!engine_path_ok(c.samplePath)) c.samplePath[0] = 0;
        int ns = (int)r8(&r);
        if (ns > DSFL_SLICES) return 0;
        for (int k = 0; k < DSFL_SLICES; k++) c.slice[k] = k < ns ? r32(&r) : 0;
        c.used = 1;
        if (r.bad || r.i != n) return 0;
        p->ch[key - JK_CHAN] = c;
    } else if (key < JK_TRK) {
        if (n != DSFL_LONG_NAME + 2) return 0;
        Pattern *pt = &p->pat[key - JK_PATM];
        rstr(&r, pt->name, DSFL_LONG_NAME);
        int s = (int)r8(&r);
        pt->lenSteps = (uint8_t)(s >= 16 && s <= DSFL_MAX_STEPS && s % 16 == 0 ? s : 16);
        pt->color = r8(&r) & 15;
    } else if (key < JK_MIX) {
        int t = key - JK_TRK;
        if (n < 19) return 0;
        uint32_t nc = jg16(d + 17);
        if (nc > DSFL_PL_BARS || 19 + nc * CLIP_REC > n || (n - 19 - nc * CLIP_REC) % AUTO_REC) return 0;
        p->trackColor[t] = (uint8_t)r8(&r);
        if (p->trackColor[t] > DSFL_COLOURS) p->trackColor[t] = 0;
        rstr(&r, p->trackName[t], 16);
        r16(&r);
        for (int i = 0; i < DSFL_MAX_CLIPS; i++)
            if (p->clips[i].used && p->clips[i].track == t) p->clips[i].used = 0;
        for (int i = 0; i < DSFL_AUTOS; i++)
            if (p->autos[i].used && p->autos[i].track == t) p->autos[i].used = 0;
        int at = 0;
        for (uint32_t k = 0; k < nc; k++) {
            Clip c;
            memset(&c, 0, sizeof(c));
            c.used = 1, c.track = (uint8_t)t;
            c.pat = (uint8_t)r8(&r), c.bar = (uint16_t)r16(&r), c.flags = r8(&r) & CLIP_AUDIO;
            c.len = (uint8_t)clampi((int)r8(&r), 0, 64), c.off = (uint8_t)r8(&r);
            if (c.pat >= ((c.flags & CLIP_AUDIO) ? DSFL_CHANNELS : DSFL_PATTERNS) || c.bar >= DSFL_PL_BARS) continue;
            while (at < DSFL_MAX_CLIPS && p->clips[at].used) at++;
            if (at < DSFL_MAX_CLIPS) p->clips[at] = c;
        }
        at = 0;
        while (r.i + AUTO_REC <= n) {
            AutoClip a;
            memset(&a, 0, sizeof(a));
            a.used = 1, a.track = (uint8_t)t;
            a.target = (uint8_t)r8(&r), a.idx = (uint8_t)r8(&r), a.bar = (uint16_t)r16(&r), a.len = (uint8_t)r8(&r), a.n = (uint8_t)r8(&r);
            for (int k = 0; k < AUTO_PTS; k++) a.pt[k].x = (uint8_t)r8(&r), a.pt[k].y = (uint8_t)r8(&r);
            if (a.target >= AT_COUNT || a.bar >= DSFL_PL_BARS || !a.len || a.n < 2 || a.n > AUTO_PTS) continue;
            if (a.target <= AT_CH_CUT ? a.idx >= DSFL_CHANNELS : a.idx > DSFL_MIX_INSERTS) continue;
            while (at < DSFL_AUTOS && p->autos[at].used) at++;
            if (at < DSFL_AUTOS) p->autos[at] = a;
        }
    } else if (key < JK_GB) {
        if (n != DSFL_NAME_MAX + 16) return 0;
        MixTrack *m = &p->mix[key - JK_MIX];
        GBSet *g = &p->insGb[key - JK_MIX];
        rstr(&r, m->name, DSFL_NAME_MAX);
        uint32_t v = r8(&r);
        if (v != 0xFF) m->vol = v & 127;
        v = r8(&r);
        if (v != 0x80) m->pan = (int8_t)clampi((int8_t)v, -64, 63);
        m->mute = r8(&r) & 1;
        v = r8(&r);
        if (v != 0xFF) m->send = v & 127;
        v = r8(&r);
        if (v != 0xFF) m->rev = v & 127;
        for (int k = 0; k < 3; k++) m->eq[k] = (int8_t)clampi((int8_t)r8(&r), -12, 12);
        m->duckSrc = (uint8_t)r8(&r);
        if (m->duckSrc > DSFL_CHANNELS) m->duckSrc = 0;
        m->duckAmt = r8(&r) & 127, m->duckRel = r8(&r) & 127;
        g->on = r8(&r) & 1, g->mix = (uint8_t)clampi((int)r8(&r), 0, 100);
        g->timeSlot = (uint8_t)clampi((int)r8(&r), 0, GB_SLOTS - 1), g->volSlot = (uint8_t)clampi((int)r8(&r), 0, GB_SLOTS - 1);
        g->smooth = (uint8_t)clampi((int)r8(&r), 0, 100);
    } else if (key == JK_GB) {
        static GrossBeat t;
        memset(&t, 0, sizeof(t));
        t.on = r8(&r) & 1, t.mix = (uint8_t)clampi((int)r8(&r), 0, 100);
        t.timeSlot = (uint8_t)clampi((int)r8(&r), 0, GB_SLOTS - 1), t.volSlot = (uint8_t)clampi((int)r8(&r), 0, GB_SLOTS - 1);
        t.smooth = (uint8_t)clampi((int)r8(&r), 0, 100);
        int lane = (int)r8(&r);
        for (int i = 0; i < lane; i++) {
            uint32_t v = r8(&r);
            if (i < GB_LANE_BARS) t.lane[i] = (uint8_t)(v <= GB_SLOTS ? v : 0);
        }
        for (int i = 0; i < GB_EDITS && r.i < n; i++) {
            GBEdit *e = &t.edit[i];
            e->used = 1, e->kind = r8(&r) & 1, e->idx = (uint8_t)clampi((int)r8(&r), 0, GB_SLOTS - 1);
            rstr(&r, e->name, 16);
            e->n = (uint8_t)r8(&r);
            if (e->n < 2 || e->n > GB_EDIT_PTS) return 0;
            for (int k = 0; k < e->n; k++) {
                e->pts[k].x = r_f(&r, 0, 4), e->pts[k].y = r_f(&r, 0, 1), e->pts[k].t = r_f(&r, -1, 1);
                e->pts[k].mode = (uint8_t)r8(&r);
                if (e->pts[k].mode > GBM_SMOOTH) e->pts[k].mode = GBM_CURVE;
            }
        }
        if (r.bad || r.i != n) return 0;
        p->gb = t;
    } else if (key == JK_SYR) {
        if (n > DSFL_SYR_BYTES) return 0;
        memset(p->syrum, 0, sizeof(p->syrum));
        memcpy(p->syrum, d, n);
    } else if (key < JK_NOTE) {
        if (n != DSFL_MAX_STEPS * 3) return 0;
        Step *s = p->pat[(key - JK_STEP) / 16].steps[(key - JK_STEP) % 16];
        for (int i = 0; i < DSFL_MAX_STEPS; i++) {
            s[i].on = (uint8_t)clampi((int)r8(&r), 0, DSFL_MAX_ROLL);
            s[i].vel = r8(&r) & 127;
            s[i].pitch = (int8_t)clampi((int8_t)r8(&r), -12, 12);
        }
    } else {
        int pt = (key - JK_NOTE) / 16, ch = (key - JK_NOTE) % 16;
        if (n % NOTE_REC) return 0;
        for (int i = p->noteCount - 1; i >= 0; i--)
            if (p->notes[i].pat == pt && p->notes[i].ch == ch) engine_note_remove(p, i);
        while (r.i + NOTE_REC <= n) {
            Note k;
            memset(&k, 0, sizeof(k));
            k.start = (uint16_t)r16(&r), k.len = (uint16_t)r16(&r);
            k.key = r8(&r) & 127, k.vel = r8(&r) & 127, k.flags = r8(&r) & NOTE_SLIDE;
            r8(&r);
            k.ch = (uint8_t)ch, k.pat = (uint8_t)pt;
            if (k.start < DSFL_MAX_STEPS * DSFL_TICKS_PER_STEP && k.len) engine_note_add(p, &k);
        }
    }
    return !r.bad;
}

static uint32_t key_hash(Jam *j, int key)
{
    static uint8_t b[JAM_MAX_MSG];
    return hash_payload(key, b, key_get(j, key, b));
}

/* The song every room starts from, so only what differs from it is ever sent. */
void jam_blank(Project *p)
{
    memset(p, 0, sizeof(*p));
    engine_default_project(p);
    p->noteCount = 0;
    memset(p->clips, 0, sizeof(p->clips));
    memset(p->autos, 0, sizeof(p->autos));
    for (int i = 0; i < DSFL_CHANNELS; i++) engine_init_channel(&p->ch[i], i);
    for (int i = 0; i < DSFL_PATTERNS; i++) engine_init_pattern(&p->pat[i], i);
    p->numChannels = 1;
    p->songMode = 0;
    engine_rebuild_cache(p);
}

void jam_channel_move(Project *p, int from, int to)
{
    p->ch[to] = p->ch[from];
    engine_init_channel(&p->ch[from], from);
    for (int i = 0; i < p->noteCount; i++)
        if (p->notes[i].ch == from) p->notes[i].ch = (uint8_t)to;
    for (int k = 0; k < DSFL_PATTERNS; k++) {
        memcpy(p->pat[k].steps[to], p->pat[k].steps[from], sizeof(p->pat[k].steps[to]));
        memset(p->pat[k].steps[from], 0, sizeof(p->pat[k].steps[from]));
        for (int s = 0; s < DSFL_MAX_STEPS; s++) p->pat[k].steps[from][s].vel = 100;
    }
    for (int i = 0; i < DSFL_MAX_CLIPS; i++)
        if (p->clips[i].used && (p->clips[i].flags & CLIP_AUDIO) && p->clips[i].pat == from) p->clips[i].pat = (uint8_t)to;
    for (int i = 0; i < DSFL_AUTOS; i++)
        if (p->autos[i].used && p->autos[i].target <= AT_CH_CUT && p->autos[i].idx == from) p->autos[i].idx = (uint8_t)to;
    for (int m = 0; m <= DSFL_MIX_INSERTS; m++)
        if (p->mix[m].duckSrc == from + 1) p->mix[m].duckSrc = (uint8_t)(to + 1);
    if (p->numChannels <= to) p->numChannels = (uint8_t)(to + 1);
    engine_rebuild_cache(p);
}

/* ---- sending ---- */

static uint8_t *msg(Jam *j, int type, uint32_t n)
{
    if (j->outN + n + 3 > sizeof(j->out)) return NULL;
    uint8_t *b = j->out + j->outN;
    jp16(b, n + 1);
    b[2] = (uint8_t)type;
    j->outN += n + 3;
    j->bytesOut += n + 3;
    return b + 3;
}

static void event(Jam *j, int ev, const char *who) { j->ops->event(j->u, ev, who ? who : ""); }

void jam_init(Jam *j, Project *p, const JamOps *ops, void *u)
{
    memset(j, 0, sizeof(*j));
    j->p = p, j->ops = ops, j->u = u;
}

/* What the room has for every piece nobody sent: the empty song. With onlyUnseen, just the
   pieces that were not in the last catch-up (the server lost them). */
static void base_from_blank(Jam *j, int onlyUnseen)
{
    Project *b = (Project *)malloc(sizeof(Project)), *keep = j->p;
    if (!b) return;
    jam_blank(b);
    j->p = b;
    int on[DSFL_CHANNELS];
    for (int i = 0; i < DSFL_CHANNELS; i++) on[i] = j->snd[i].on, j->snd[i].on = 0;
    for (int k = 0; k < JK_N; k++) {
        if (onlyUnseen && j->seen[k]) continue;
        j->sh[k] = key_hash(j, k);
        if (onlyUnseen && k >= JK_CHAN && k < JK_PATM && ((j->known >> (k - JK_CHAN)) & 1)) j->sh[k] ^= 1;
    }
    for (int i = 0; i < DSFL_CHANNELS; i++) j->snd[i].on = (uint8_t)on[i];
    j->p = keep;
    free(b);
}

void jam_begin(Jam *j, int mode, const char *name, const char *code, const uint8_t token[JAM_TOKEN])
{
    Project *p = j->p;
    const JamOps *ops = j->ops;
    void *u = j->u;
    jam_init(j, p, ops, u);
    j->mode = mode;
    snprintf(j->name, sizeof(j->name), "%s", name);
    snprintf(j->code, sizeof(j->code), "%s", code ? code : "");
    memcpy(j->token, token, JAM_TOKEN);
    j->rtt = -1;
    j->state = JAM_LOST;
    base_from_blank(j, 0);
}

void jam_connected(Jam *j)
{
    j->inN = j->outN = 0;
    memset(j->pend, 0, sizeof(j->pend));
    for (int i = 0; i < DSFL_CHANNELS; i++) j->up[i].sending = 0, j->up[i].used = 0;
    uint8_t *b = msg(j, JC_HELLO, 3 + JAM_NAME + JAM_CODE + JAM_TOKEN + 8);
    b[0] = JAM_VERSION, b[1] = (uint8_t)j->mode, b[2] = 0;
    memset(b + 3, 0, JAM_NAME + JAM_CODE);
    memcpy(b + 3, j->name, strlen(j->name));
    memcpy(b + 3 + JAM_NAME, j->code, strlen(j->code));
    memcpy(b + 3 + JAM_NAME + JAM_CODE, j->token, JAM_TOKEN);
    jp32(b + 3 + JAM_NAME + JAM_CODE + JAM_TOKEN, j->epoch);
    jp32(b + 7 + JAM_NAME + JAM_CODE + JAM_TOKEN, j->lastSeq);
    j->state = JAM_HELLO;
    j->lastRx = j->now;
}

void jam_disconnected(Jam *j)
{
    if (j->state == JAM_OFF || j->state == JAM_FAILED) return;
    if (j->state == JAM_LIVE) event(j, JEV_LOST, "");
    j->state = JAM_LOST;
    j->inN = j->outN = 0;
    j->rtt = -1;
}

void jam_leave(Jam *j)
{
    if (j->state >= JAM_WAIT && j->state <= JAM_LIVE) msg(j, JC_LEAVE, 0);
    j->state = JAM_OFF;
}

static int refs_unknown(const Jam *j, int key)
{
    const Project *p = j->p;
#define UNK(c) (!((j->known >> (c)) & 1))
    if (key >= JK_NOTE) return UNK((key - JK_NOTE) % 16);
    if (key >= JK_STEP) return UNK((key - JK_STEP) % 16);
    if (key >= JK_TRK && key < JK_MIX) {
        for (int i = 0; i < DSFL_MAX_CLIPS; i++)
            if (p->clips[i].used && p->clips[i].track == key - JK_TRK && (p->clips[i].flags & CLIP_AUDIO) &&
                p->clips[i].pat < p->numChannels && UNK(p->clips[i].pat)) return 1;
        for (int i = 0; i < DSFL_AUTOS; i++)
            if (p->autos[i].used && p->autos[i].track == key - JK_TRK && p->autos[i].target <= AT_CH_CUT &&
                p->autos[i].idx < p->numChannels && UNK(p->autos[i].idx)) return 1;
    }
    if (key >= JK_MIX && key < JK_GB) {
        int s = p->mix[key - JK_MIX].duckSrc;
        if (s && s <= p->numChannels && UNK(s - 1)) return 1;
    }
    return 0;
}

static void offer(Jam *j, int ch)
{
    const Channel *c = &j->p->ch[ch];
    uint64_t h = 0;
    uint32_t size = 0;
    if (!has_file(c) || !c->samplePath[0] || !engine_path_ok(c->samplePath)) return;
    if (!j->ops->file_id(j->u, c->samplePath, &h, &size) || !size || size > JAM_BLOB_MAX) return;
    int slot = -1;
    for (int i = 0; i < DSFL_CHANNELS; i++) {
        if (j->up[i].used && j->up[i].h == h) return;
        if (!j->up[i].used || !j->up[i].sending) slot = slot < 0 || !j->up[i].used ? i : slot;
    }
    if (slot < 0) return;
    uint8_t *b = msg(j, JC_OFFER, 12);
    if (!b) return;
    jp32(b, (uint32_t)h), jp32(b + 4, (uint32_t)(h >> 32)), jp32(b + 8, size);
    memset(&j->up[slot], 0, sizeof(j->up[slot]));
    j->up[slot].used = 1, j->up[slot].h = h, j->up[slot].size = size;
    snprintf(j->up[slot].path, DSFL_PATH_MAX, "%s", c->samplePath);
}

static void consider(Jam *j, int key, uint32_t h)
{
    if (h == j->sh[key] && !(key >= JK_CHAN && key < JK_PATM && !((j->known >> (key - JK_CHAN)) & 1))) return;
    j->dirtySeen = 1;
    if (j->pend[key]) return;
    if (refs_unknown(j, key)) return;
    uint32_t n = key_get(j, key, s_buf);
    if (j->outN + n + 7 > JAM_BUF - 2048) return;
    uint8_t *b = msg(j, JC_SET, n + 4);
    if (!b) return;
    int create = key >= JK_CHAN && key < JK_PATM && !((j->known >> (key - JK_CHAN)) & 1);
    j->tag[key]++;
    jp16(b, (uint32_t)key), b[2] = j->tag[key], b[3] = create ? JSET_CREATE : 0;
    memcpy(b + 4, s_buf, n);
    j->pend[key] = 1;
    j->sent[key] = hash_payload(key, s_buf, n);
    j->sets++;
}

static void look(Jam *j, int key) { consider(j, key, key_hash(j, key)); }

/* A little of the song every frame, all of it 7 times a second. */
static void scan(Jam *j)
{
    Project *p = j->p;
    int f = j->phase;
    if (f == 0) j->dirtySeen = 0;
    for (int pt = f * 4; pt < f * 4 + 4; pt++)
        for (int c = 0; c < p->numChannels; c++) {
            const Step *s = p->pat[pt].steps[c];
            uint32_t h = 11;
            for (int i = 0; i < DSFL_MAX_STEPS; i++) h = mix(h, s[i].on | ((uint32_t)s[i].vel << 8) | ((uint32_t)(uint8_t)s[i].pitch << 16));
            consider(j, JK_STEP + pt * 16 + c, h);
        }
    switch (f) {
    case 0:
        for (int i = 0; i < p->numChannels; i++) look(j, JK_CHAN + i);
        break;
    case 1: {
        memset(s_acc, 0, sizeof(s_acc));
        uint8_t b[8];
        for (int i = 0; i < p->noteCount; i++) {
            const Note *n = &p->notes[i];
            note_rec(n, b);
            s_acc[n->pat][n->ch] += mix(mix(7, jg32(b)), jg32(b + 4));
        }
        for (int pt = 0; pt < DSFL_PATTERNS; pt++)
            for (int c = 0; c < p->numChannels; c++) consider(j, JK_NOTE + pt * 16 + c, s_acc[pt][c]);
        break;
    }
    case 2: case 3: case 4: case 5:
        for (int i = (f - 2) * 4; i < (f - 1) * 4; i++) look(j, JK_TRK + i);
        break;
    case 6:
        for (int i = 0; i <= DSFL_MIX_INSERTS; i++) look(j, JK_MIX + i);
        for (int i = 0; i < DSFL_PATTERNS; i++) look(j, JK_PATM + i);
        break;
    case 7:
        look(j, JK_SONG), look(j, JK_GB), look(j, JK_SYR);
        for (int i = 0; i < p->numChannels; i++)
            if ((j->known >> i) & 1) offer(j, i);
        break;
    }
    j->phase = (f + 1) % SCANS;
    if (j->phase == 0) {
        int pend = 0;
        for (int k = 0; k < JK_N; k++) pend |= j->pend[k];
        j->cleanRun = j->dirtySeen || pend ? 0 : j->cleanRun + 1;
        if (!j->ready && j->cleanRun >= 1 && msg(j, JC_READY, 0)) j->ready = 1;
    }
}

/* Small sounds first, so a kick never waits for a long loop. */
static void uploads(Jam *j)
{
    for (int burst = 0; burst < 4 && j->outN < 4096; burst++) {
        int i = -1;
        for (int k = 0; k < DSFL_CHANNELS; k++)
            if (j->up[k].used && j->up[k].sending && (i < 0 || j->up[k].size < j->up[i].size)) i = k;
        if (i < 0) return;
        uint32_t n = j->up[i].size - j->up[i].off;
        if (n > JAM_BLOB_CHUNK) n = JAM_BLOB_CHUNK;
        static uint8_t t[JAM_BLOB_CHUNK];
        if (!n || !j->ops->file_read(j->u, j->up[i].path, j->up[i].off, t, n)) {
            j->up[i].sending = 0;
            continue;
        }
        uint8_t *b = msg(j, JC_BDATA, 12 + n);
        if (!b) return;
        jp32(b, (uint32_t)j->up[i].h), jp32(b + 4, (uint32_t)(j->up[i].h >> 32)), jp32(b + 8, j->up[i].off);
        memcpy(b + 12, t, n);
        j->up[i].off += n;
        if (j->up[i].off >= j->up[i].size) j->up[i].sending = 0;
    }
}

/* ---- receiving ---- */

static const char *base_of(const char *p)
{
    const char *b = p;
    for (; *p; p++)
        if (*p == '/' || *p == '\\' || *p == ':') b = p + 1;
    return b;
}

static void want(Jam *j, int ch)
{
    uint8_t *b = msg(j, JC_WANT, 8);
    if (b) jp32(b, (uint32_t)j->snd[ch].h), jp32(b + 4, (uint32_t)(j->snd[ch].h >> 32));
}

/* Where the sound of an incoming channel is on this PSP: same file, one we got before, or still to come. */
static const char *localize(Jam *j, int ch, const uint8_t *d, uint32_t n)
{
    const uint32_t at = DSFL_LONG_NAME + 9 + SP_COUNT + 10;
    j->snd[ch].on = 0;
    if (n < at + 14) return NULL;
    int type = d[DSFL_LONG_NAME + 6], l = d[at + 12];
    if ((type != CH_SAMPLER && type != CH_SLICER) || !l || at + 13 + (uint32_t)l > n || l >= DSFL_PATH_MAX) return NULL;
    char path[DSFL_PATH_MAX];
    memcpy(path, d + at + 13, (size_t)l);
    path[l] = 0;
    uint64_t h = jg32(d + at) | ((uint64_t)jg32(d + at + 4) << 32), mh = 0;
    uint32_t size = jg32(d + at + 8), ms = 0;
    j->snd[ch].on = 1, j->snd[ch].missing = 0, j->snd[ch].h = h, j->snd[ch].size = size;
    snprintf(j->snd[ch].wire, DSFL_PATH_MAX, "%s", path);
    char *lo = j->snd[ch].local;
    memset(lo, 0, DSFL_PATH_MAX);
    if (engine_path_ok(path) && path[0] && j->ops->file_id(j->u, path, &mh, &ms) && mh == h && ms == size) snprintf(lo, DSFL_PATH_MAX, "%s", path);
    else if (!size || size > JAM_BLOB_MAX) j->snd[ch].missing = 2;
    else if (!j->ops->blob_have(j->u, h, size, base_of(path), lo)) {
        lo[0] = 0;
        j->snd[ch].missing = 1;
        want(j, ch);
    }
    return lo;
}

static int needs_reload(const Channel *a, const Channel *b)
{
    return a->type != b->type || a->kit != b->kit || a->preset != b->preset || strcmp(a->samplePath, b->samplePath) ||
        ((a->flags ^ b->flags) & CH_FLAG_REV) || a->nSlices != b->nSlices || memcmp(a->slice, b->slice, sizeof(a->slice));
}

static void apply(Jam *j, int key, const uint8_t *d, uint32_t n)
{
    Project *p = j->p;
    int ch = key >= JK_CHAN && key < JK_PATM ? key - JK_CHAN : -1;
    const char *local = NULL;
    Channel old;
    if (ch >= 0) old = p->ch[ch], local = localize(j, ch, d, n);
    j->ops->lock(j->u);
    int grew = ch >= 0 && p->numChannels <= ch;
    if (grew) p->numChannels = (uint8_t)(ch + 1);
    jam_key_set(p, key, d, n, local);
    j->ops->unlock(j->u);
    j->applied++;
    j->ops->applied(j->u, key, d, n, local);
    if (ch >= 0 && (grew || j->fresh || needs_reload(&old, &p->ch[ch]))) j->ops->channel(j->u, ch);
}

/* Someone else took this channel number first: ours goes to the end of the rack. */
static void make_room(Jam *j, int n)
{
    Project *p = j->p;
    int m = p->numChannels;
    if (m >= DSFL_CHANNELS) {
        event(j, JEV_FULL, p->ch[n].name);
        return;
    }
    j->ops->lock(j->u);
    jam_channel_move(p, n, m);
    j->ops->unlock(j->u);
    j->snd[m] = j->snd[n];
    j->snd[n].on = 0;
    j->pend[JK_CHAN + n] = 0;
    j->tag[JK_CHAN + n]++;
    j->moves++;
    j->ops->moved(j->u, n, m);
    event(j, JEV_MOVED, p->ch[m].name);
}

static void on_set(Jam *j, const uint8_t *b, uint32_t n)
{
    if (n < 7) return;
    uint32_t seq = jg32(b);
    int key = (int)jg16(b + 4), mine;
    const uint8_t *d = b + 7, b6 = b[6];
    n -= 7;
    if (key >= JK_N) return;
    /* while catching up the pieces come in any order: only the end of it counts as "seen" */
    if (j->state == JAM_LIVE) j->lastSeq = seq;
    j->seen[key] = 1;
    j->cleanRun = 0;
    uint32_t h = hash_payload(key, d, n);
    int ch = key >= JK_CHAN && key < JK_PATM ? key - JK_CHAN : -1, moved = 0;
    mine = !j->fresh && (((b6 >> 4) == j->slot && !j->rebase) || h == j->sent[key]);
    if (ch >= 0 && !((j->known >> ch) & 1)) {
        if (!mine && !j->fresh && ch < j->p->numChannels) make_room(j, ch), moved = 1;
        j->known |= (uint16_t)(1u << ch);
        if (mine) j->sh[key] = j->sent[key]; /* our own new channel made it, only the answer got lost */
        else moved = 1;
    }
    if (j->pend[key] && j->state == JAM_LIVE) {
        /* ours lands after this one; remember theirs in case the line drops before ours gets there */
        j->sh[key] = h;
        return;
    }
    int dirty = !j->fresh && !moved && key_hash(j, key) != j->sh[key];
    j->sh[key] = h;
    if (!dirty) apply(j, key, d, n);
}

static JamMember *member(Jam *j, int s) { return s < JAM_SLOTS ? &j->m[s] : NULL; }

static void on_members(Jam *j, const uint8_t *b, uint32_t n)
{
    if (n < JAM_SLOTS * (JAM_NAME + 1)) return;
    for (int s = 0; s < JAM_SLOTS; s++, b += JAM_NAME + 1) {
        JamMember *m = &j->m[s];
        char nm[JAM_NAME + 1];
        for (int i = 0; i < JAM_NAME; i++) nm[i] = (char)(b[1 + i] && (b[1 + i] < 32 || b[1 + i] > 126) ? '?' : b[1 + i]);
        nm[JAM_NAME] = 0;
        int used = (b[0] & JM_USED) != 0, on = (b[0] & JM_ONLINE) != 0, same = m->used && !strcmp(m->name, nm);
        if (s != j->slot && j->state == JAM_LIVE && j->met) {
            if (used && on && !same) event(j, JEV_JOINED, nm);
            else if (used && on && !m->online) event(j, JEV_BACK, nm);
            else if (used && !on && m->online) event(j, JEV_DROPPED, nm);
            else if (!used && m->used) event(j, JEV_LEFT, m->name);
        }
        if (!same) memset(m, 0, sizeof(*m)), m->ch = 0xFF;
        memcpy(m->name, nm, sizeof(nm));
        m->used = (uint8_t)used, m->online = (uint8_t)on;
        if (b[0] & JM_HOST) j->host = (uint8_t)s;
        j->locked = (b[0] & JM_LOCKED) != 0;
    }
    j->met = 1;
}

int jam_is_host(const Jam *j) { return j->host == j->slot; }
void jam_lock(Jam *j, int on)
{
    uint8_t *b = j->state == JAM_LIVE && jam_is_host(j) ? msg(j, JC_LOCK, 1) : NULL;
    if (b) b[0] = (uint8_t)(on != 0);
}
void jam_kick(Jam *j, int slot)
{
    uint8_t *b = j->state == JAM_LIVE && jam_is_host(j) && slot != j->slot ? msg(j, JC_KICK, 1) : NULL;
    if (b) b[0] = (uint8_t)slot;
}

static void on_blob(Jam *j, const uint8_t *b, uint32_t n)
{
    if (n < 17) return;
    uint64_t h = jg32(b) | ((uint64_t)jg32(b + 4) << 32);
    uint32_t size = jg32(b + 8), off = jg32(b + 12);
    char local[DSFL_PATH_MAX];
    const char *name = NULL;
    for (int c = 0; c < DSFL_CHANNELS; c++)
        if (j->snd[c].on && j->snd[c].missing == 1 && j->snd[c].h == h && j->snd[c].size == size) name = base_of(j->snd[c].wire);
    if (!name || off > size || n - 16 > size - off) return;
    j->dlAt = j->now;
    j->dlGot = off + n - 16, j->dlSize = size;
    if (!j->ops->blob_put(j->u, h, size, name, off, b + 16, n - 16, local)) return;
    j->dlGot = j->dlSize = 0;
    for (int c = 0; c < DSFL_CHANNELS; c++) {
        if (!j->snd[c].on || j->snd[c].missing != 1 || j->snd[c].h != h) continue;
        int using = using_alias(j, c);
        snprintf(j->snd[c].local, DSFL_PATH_MAX, "%s", local);
        j->snd[c].missing = 0;
        if (!using) {
            j->snd[c].on = 0;
            continue;
        }
        j->ops->lock(j->u);
        snprintf(j->p->ch[c].samplePath, DSFL_PATH_MAX, "%s", local);
        j->ops->unlock(j->u);
        j->ops->applied(j->u, JK_CHAN + c, NULL, 0, local);
        j->ops->channel(j->u, c);
        event(j, JEV_SOUND, j->p->ch[c].name);
    }
}

static int on_msg(Jam *j, int type, const uint8_t *b, uint32_t n)
{
    switch (type) {
    case JS_WELCOME: {
        if (n < 7 + JAM_CODE) return 0;
        uint32_t ep = jg32(b);
        j->fresh = j->mode == JH_JOIN;
        if (j->epoch && ep != j->epoch) j->rebase = 1;
        memset(j->seen, 0, sizeof(j->seen));
        j->epoch = ep;
        j->slot = b[4] < JAM_SLOTS ? b[4] : 0;
        memcpy(j->code, b + 7, JAM_CODE);
        j->ready = b[5];
        j->state = JAM_WAIT;
        break;
    }
    case JS_ERR:
        if (n >= 1 && b[0] == JE_NOROOM && j->mode == JH_RESUME) {
            /* the server restarted and forgot the room: open it again with the same code */
            j->mode = JH_CREATE;
            j->lastSeq = 0;
            return 0;
        }
        j->err = n >= 1 ? b[0] : JE_BAD;
        j->state = JAM_FAILED;
        return 0;
    case JS_SNAP:
        if (j->fresh) {
            j->ops->lock(j->u);
            jam_blank(j->p);
            j->ops->unlock(j->u);
            j->known = 0;
            j->ops->applied(j->u, -1, NULL, 0, NULL);
        }
        j->state = JAM_SNAP;
        break;
    case JS_SET:
        if (j->state != JAM_SNAP && j->state != JAM_LIVE) break;
        on_set(j, b, n);
        break;
    case JS_LIVE:
        if (n < 4) return 0;
        j->lastSeq = jg32(b);
        j->state = JAM_LIVE;
        j->fresh = 0;
        j->mode = JH_RESUME;
        if (j->rebase) base_from_blank(j, 1), j->rebase = 0;
        j->phase = 0, j->cleanRun = 0;
        for (int c = 0; c < DSFL_CHANNELS; c++)
            if (j->snd[c].on && j->snd[c].missing == 1) want(j, c);
        event(j, JEV_LIVE, "");
        break;
    case JS_ACK: {
        if (n < 8) return 0;
        int key = (int)jg16(b + 4);
        if (key >= JK_N) return 0;
        j->lastSeq = jg32(b);
        if (!j->pend[key] || j->tag[key] != b[6]) break;
        j->pend[key] = 0;
        if (!b[7]) break;
        j->sh[key] = j->sent[key];
        if (key >= JK_CHAN && key < JK_PATM) j->known |= (uint16_t)(1u << (key - JK_CHAN));
        break;
    }
    case JS_MEMBERS: on_members(j, b, n); break;
    case JS_PRES: {
        JamMember *m = n >= 5 ? member(j, b[0]) : NULL;
        if (m) m->scr = b[1], m->pat = b[2], m->ch = b[3], m->playing = b[4];
        break;
    }
    case JS_PLAY:
        if (n >= 10) {
            uint32_t at = jg32(b + 6);
            int32_t in = j->clockOk ? (int32_t)(at + j->clockOff - j->now) : 600 - (j->rtt > 0 ? j->rtt / 2 : 0);
            j->ops->play(j->u, b[1], b[2], b[3], (int)jg16(b + 4), (uint32_t)clampi(in, 0, 3000));
        }
        break;
    case JS_PONG:
        if (n >= 8) {
            int r = (int)(j->now - jg32(b));
            if (r < 0 || r > 60000) break;
            j->rtt = r;
            if (!j->clockOk || r <= j->bestRtt) j->bestRtt = r, j->clockOff = j->now - (uint32_t)(r / 2) - jg32(b + 4), j->clockOk = 1;
            else j->bestRtt++;
        }
        break;
    case JS_NEED: {
        if (n < 12) return 0;
        uint64_t h = jg32(b) | ((uint64_t)jg32(b + 4) << 32);
        for (int i = 0; i < DSFL_CHANNELS; i++)
            if (j->up[i].used && j->up[i].h == h && jg32(b + 8) <= j->up[i].size) j->up[i].sending = 1, j->up[i].off = jg32(b + 8);
        break;
    }
    case JS_BLOB: on_blob(j, b, n); break;
    case JS_CHECK:
        if (n >= 8 && j->state == JAM_LIVE && jg32(b) == j->lastSeq && jam_idle(j) && jg32(b + 4) != jam_digest(j)) {
            /* should never happen; if it does, fetch the whole song again. Not more than once a minute:
               the other side of this comparison is somebody else's word. */
            if (j->desync && j->now - j->resyncAt < 60000) break;
            j->desync++, j->resyncAt = j->now;
            j->lastSeq = 0;
            return 0;
        }
        break;
    }
    return 1;
}

/* Returns 0 when the connection should be closed. */
int jam_rx(Jam *j, const uint8_t *d, uint32_t n)
{
    j->bytesIn += n;
    j->lastRx = j->now;
    while (n) {
        uint32_t k = sizeof(j->in) - j->inN;
        if (k > n) k = n;
        memcpy(j->in + j->inN, d, k);
        j->inN += k, d += k, n -= k;
        uint32_t i = 0;
        while (j->inN - i >= 3) {
            uint32_t l = jg16(j->in + i);
            if (!l || l > JAM_MAX_MSG + 64) return 0;
            if (j->inN - i < l + 2) break;
            if (!on_msg(j, j->in[i + 2], j->in + i + 3, l - 1)) return 0;
            i += l + 2;
        }
        memmove(j->in, j->in + i, j->inN - i);
        j->inN -= i;
        if (!k) return 0;
    }
    return 1;
}

void jam_presence(Jam *j, int scr, int pat, int ch, int playing)
{
    j->me.scr = (uint8_t)scr, j->me.pat = (uint8_t)pat, j->me.ch = (uint8_t)ch, j->me.playing = (uint8_t)playing;
}

void jam_play_all(Jam *j, int on, int song, int pat, int bar)
{
    if (j->state != JAM_LIVE) return;
    uint8_t *b = msg(j, JC_PLAY, 5);
    if (b) b[0] = (uint8_t)on, b[1] = (uint8_t)song, b[2] = (uint8_t)pat, jp16(b + 3, (uint32_t)bar);
}

int jam_idle(const Jam *j)
{
    if (j->state != JAM_LIVE || j->cleanRun < 2) return 0;
    for (int k = 0; k < JK_N; k++)
        if (j->pend[k]) return 0;
    return 1;
}

uint32_t jam_digest(const Jam *j)
{
    uint32_t h = j->known;
    for (int k = 0; k < JK_N; k++) h = mix(h, j->sh[k]);
    return h;
}

int jam_missing(const Jam *j)
{
    int n = 0;
    for (int c = 0; c < j->p->numChannels; c++) n += j->snd[c].on && j->snd[c].missing == 1 && using_alias(j, c);
    return n;
}

void jam_tick(Jam *j, uint32_t now)
{
    j->now = now;
    if (j->state < JAM_WAIT || j->state > JAM_LIVE) return;
    if (now - j->lastPing >= (j->clockOk ? 3000u : 500u)) {
        uint8_t *b = j->outN < 8192 ? msg(j, JC_PING, 4) : NULL;
        if (b) jp32(b, now), j->lastPing = now;
    }
    if (j->state != JAM_LIVE) return;
    scan(j);
    uploads(j);
    if (now - j->dlAt > 15000) {
        /* nothing came for a while: ask again */
        j->dlAt = now;
        for (int c = 0; c < DSFL_CHANNELS; c++)
            if (j->snd[c].on && j->snd[c].missing == 1) want(j, c);
    }
    JamMember *m = &j->m[j->slot];
    if (now - j->lastPres >= 400 && (m->scr != j->me.scr || m->pat != j->me.pat || m->ch != j->me.ch || m->playing != j->me.playing)) {
        uint8_t *b = msg(j, JC_PRES, 4);
        if (b) {
            b[0] = m->scr = j->me.scr, b[1] = m->pat = j->me.pat, b[2] = m->ch = j->me.ch, b[3] = m->playing = j->me.playing;
            j->lastPres = now;
        }
    }
    if (now - j->lastCheck >= 5000 && jam_idle(j)) {
        uint8_t *b = msg(j, JC_CHECK, 8);
        if (b) jp32(b, j->lastSeq), jp32(b + 4, jam_digest(j)), j->lastCheck = now;
    }
}
