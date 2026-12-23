#include <stdio.h>
#include <string.h>
#include "pfl.h"
#include "skin.h"
#include "app.h"
#include "audio_ds.h"

#define PR_KX 3
#define PR_KW 36
#define PR_GX 40
#define PR_GW 432
#define PR_RY IN_Y
#define PR_GY (IN_Y + 11)
#define PR_KH 8
#define PR_ROWS 20
#define VEL_Y (PR_GY + PR_ROWS * PR_KH + 3)
#define VEL_H (IN_B + 1 - VEL_Y) /* down to the window border: no light strip above the hint bar */

static const char k_tinyChars[] = "0123456789C-ABDEFG#";
static const unsigned short k_tiny[] = {
    0x7B6F, 0x2C97, 0x73E7, 0x73CF, 0x5BC9, 0x79CF, 0x79EF, 0x7249, 0x7BEF, 0x7BCF,
    0x3923, 0x01C0, 0x2BED, 0x6BAE, 0x6B6E, 0x79A7, 0x79A4, 0x396B, 0x5F7D };
static int tiny_w(const char *t) { int n = (int)strlen(t); return n ? n * 4 - 1 : 0; }
static void tiny_text(Surf *s, int x, int y, const char *t, Col c)
{
    for (; *t; t++, x += 4) {
        const char *q = strchr(k_tinyChars, *t);
        if (!q || !*t) continue;
        int g = (int)(q - k_tinyChars);
        for (int r = 0; r < 5; r++)
            for (int col = 0; col < 3; col++)
                if (k_tiny[g] >> (14 - r * 3 - col) & 1) gfx_fill(s, x + col, y + r, 1, 1, c);
    }
}

#define N_SNAPS 6
static const int k_snaps[N_SNAPS] = { 1, 6, 12, 24, 48, 96 };
static const char *k_snapName[N_SNAPS] = { "off", "1/4 step", "1/2 step", "step", "1/2 beat", "beat" };
static int s_lastSnap = DSFL_TICKS_PER_STEP;

static int pat_ticks(App *a)
{
    int n = a->proj.pat[a->proj.curPat].lenSteps;
    return (n < 1 ? 16 : n) * DSFL_TICKS_PER_STEP;
}
#define N_ZOOMS 4
static const int k_zoomSteps[N_ZOOMS] = { 8, 16, 32, 64 };
static int vis_ticks(App *a)
{
    int t = pat_ticks(a), z = k_zoomSteps[a->prZoom >= 0 && a->prZoom < N_ZOOMS ? a->prZoom : 2] * DSFL_TICKS_PER_STEP;
    return t > z ? z : t;
}

static struct {
    int on, allKeys, aTick, aKey;
} s_box;

#define CLIP_MAX 512
static Note s_clip[CLIP_MAX];
static int s_clipN, s_clipSpan;
static uint8_t s_brushFlags;
static int s_holdT, s_holdNote;

static int is_mine(App *a, const Note *n) { return n->pat == a->proj.curPat && n->ch == a->sel; }

int roll_sel_count(App *a)
{
    int k = 0;
    for (int i = 0; i < a->proj.noteCount; i++)
        if (is_mine(a, &a->proj.notes[i]) && (a->proj.notes[i].flags & NOTE_SEL)) k++;
    return k;
}

void roll_sel_clear(App *a)
{
    for (int i = 0; i < a->proj.noteCount; i++) a->proj.notes[i].flags &= (uint8_t)~NOTE_SEL;
}

static void box_range(App *a, int *t0, int *t1, int *k0, int *k1)
{
    int snap = a->prSnap > 1 ? a->prSnap : DSFL_TICKS_PER_STEP;
    *t0 = s_box.aTick < a->prTick ? s_box.aTick : a->prTick;
    *t1 = (s_box.aTick > a->prTick ? s_box.aTick : a->prTick) + snap;
    *k0 = s_box.allKeys ? 0 : s_box.aKey < a->prKey ? s_box.aKey : a->prKey;
    *k1 = s_box.allKeys ? 127 : s_box.aKey > a->prKey ? s_box.aKey : a->prKey;
}

static void box_apply(App *a)
{
    int t0, t1, k0, k1;
    box_range(a, &t0, &t1, &k0, &k1);
    for (int i = 0; i < a->proj.noteCount; i++) {
        Note *n = &a->proj.notes[i];
        if (!is_mine(a, n)) continue;
        int in = n->key >= k0 && n->key <= k1 && n->start < t1 && n->start + n->len > t0;
        n->flags = (uint8_t)(in ? n->flags | NOTE_SEL : n->flags & ~NOTE_SEL);
    }
}

static int sel_or_under(App *a, int under, int i)
{
    const Note *n = &a->proj.notes[i];
    if (!is_mine(a, n)) return 0;
    return roll_sel_count(a) ? (n->flags & NOTE_SEL) != 0 : i == under;
}

static void copy_sel(App *a, int under)
{
    int lo = 1 << 30, hi = 0;
    s_clipN = 0;
    for (int i = 0; i < a->proj.noteCount && s_clipN < CLIP_MAX; i++)
        if (sel_or_under(a, under, i)) {
            Note n = a->proj.notes[i];
            n.flags &= (uint8_t)~NOTE_SEL;
            s_clip[s_clipN++] = n;
            if (n.start < lo) lo = n.start;
            if (n.start + n.len > hi) hi = n.start + n.len;
        }
    for (int i = 0; i < s_clipN; i++) s_clip[i].start = (uint16_t)(s_clip[i].start - lo);
    s_clipSpan = s_clipN ? hi - lo : 0;
}

static int grow_pattern(App *a, int endTick)
{
    Pattern *pt = &a->proj.pat[a->proj.curPat];
    int need = (endTick + DSFL_TICKS_PER_STEP - 1) / DSFL_TICKS_PER_STEP;
    if (need > DSFL_MAX_STEPS) need = DSFL_MAX_STEPS;
    need = (need + 15) / 16 * 16;
    if (need > DSFL_MAX_STEPS) need = DSFL_MAX_STEPS;
    if (need > pt->lenSteps) {
        pt->lenSteps = (uint8_t)need;
        return 1;
    }
    return 0;
}

static int paste_at(App *a, const Note *src, int n, int at, int ch)
{
    Project *p = &a->proj;
    int added = 0, maxT = DSFL_MAX_STEPS * DSFL_TICKS_PER_STEP;
    roll_sel_clear(a);
    for (int i = 0; i < n; i++) {
        Note k = src[i];
        int st = at + k.start;
        if (st >= maxT) continue;
        if (st + k.len > maxT) k.len = (uint16_t)(maxT - st);
        k.start = (uint16_t)st;
        k.pat = p->curPat;
        k.ch = (uint8_t)ch;
        k.flags = (uint8_t)((k.flags & ~NOTE_SEL) | NOTE_SEL);
        if (engine_note_at(p, p->curPat, ch, st, k.key) >= 0 && p->notes[engine_note_at(p, p->curPat, ch, st, k.key)].start == st) continue;
        if (engine_note_add(p, &k) < 0) break;
        grow_pattern(a, st + k.len);
        added++;
    }
    return added;
}
static int tx(App *a, int tick) { return PR_GX + (tick - a->prScroll) * PR_GW / vis_ticks(a); }
static int ky(App *a, int key) { return PR_GY + (a->prLowKey + PR_ROWS - 1 - key) * PR_KH; }

void roll_enter(App *a)
{
    Project *p = &a->proj;
    int ch = a->sel, pat = p->curPat, steps = 0;
    for (int st = 0; st < DSFL_MAX_STEPS && !steps; st++) steps = p->pat[pat].steps[ch][st].on;
    if (!p->notesIn[pat][ch] && !steps) {
        for (int i = 0; i < DSFL_PATTERNS; i++)
            if (p->notesIn[i][ch]) {
                act_set_pattern(a, i);
                char b[48];
                snprintf(b, sizeof(b), "Pattern: %s", p->pat[i].name);
                app_status(a, b);
                break;
            }
        pat = p->curPat;
    }
    int lo = 127, hi = -1, first = -1, fkey = 60;
    for (int i = 0; i < p->noteCount; i++) {
        const Note *n = &p->notes[i];
        if (n->pat != pat || n->ch != ch) continue;
        if (n->key < lo) lo = n->key;
        if (n->key > hi) hi = n->key;
        if (first < 0 || n->start < first) first = n->start, fkey = n->key;
    }
    if (hi < 0) return;

    int vt = vis_ticks(a);
    a->prTick = first;
    a->prScroll = first - first % vt;
    int mid = (lo + hi) / 2;
    if (hi - lo >= PR_ROWS - 2) {
        int ks[64], n = 0;
        for (int i = 0; i < p->noteCount && n < 64; i++) {
            const Note *q = &p->notes[i];
            if (q->pat == pat && q->ch == ch && q->start < a->prScroll + vt) ks[n++] = q->key;
        }
        for (int i = 1; i < n; i++)
            for (int j = i; j > 0 && ks[j] < ks[j - 1]; j--) { int t = ks[j]; ks[j] = ks[j - 1]; ks[j - 1] = t; }
        if (n) mid = ks[n / 2];
        int best = 999;
        for (int i = 0; i < p->noteCount; i++) {
            const Note *q = &p->notes[i];
            if (q->pat != pat || q->ch != ch || q->start > first + DSFL_TICKS_PER_STEP) continue;
            int d = q->key > mid ? q->key - mid : mid - q->key;
            if (d < best) best = d, fkey = q->key;
        }
    }
    int low = mid - PR_ROWS / 2;
    if (low < 0) low = 0;
    if (low > 128 - PR_ROWS) low = 128 - PR_ROWS;
    a->prLowKey = low;
    a->prKey = fkey;
}

static int note_here(App *a) { return engine_note_at(&a->proj, a->proj.curPat, a->sel, a->prTick, a->prKey); }

void roll_draw(App *a, Surf *s)
{
    Project *p = &a->proj;
    Channel *c = &p->ch[a->sel];
    char t[48], right[64], kn[8];
    int si = 0;
    for (int i = 0; i < N_SNAPS; i++)
        if (k_snaps[i] == a->prSnap) si = i;
    snprintf(t, sizeof(t), "Piano roll - %s", c->name);
    int nsel = roll_sel_count(a);
    if (nsel) snprintf(right, sizeof(right), "%s   snap %s   %d selected", p->pat[p->curPat].name, k_snapName[si], nsel);
    else snprintf(right, sizeof(right), "%s   snap %s   stamp %s", p->pat[p->curPat].name, k_snapName[si],
        chord_name(a->chord >= 0 && a->chord < chord_count() ? a->chord : 0));
    ui_window(s, WIN_X, WIN_Y, WIN_W, WIN_H, t, right);
    int vt = vis_ticks(a), pt = pat_ticks(a);

    gfx_fill(s, PR_GX, PR_RY, PR_GW, 10, HEXC(0x2B3337));
    gfx_fill(s, PR_KX, PR_RY, PR_KW, 10, HEXC(0x2B3337));
    for (int r = 0; r < PR_ROWS; r++) {
        int key = a->prLowKey + PR_ROWS - 1 - r, y = PR_GY + r * PR_KH;
        int blk = key_black(key);
        gfx_fill(s, PR_KX, y, PR_KW, PR_KH, KEYC(HEXC(0xE8EBED)));
        gfx_hline(s, PR_KX, y + PR_KH - 1, PR_KW, KEYC(HEXC(0xB9C0C5)));
        int cur = key == a->prKey;

        if (cur && !blk) gfx_fill(s, PR_KX, y, PR_KW, PR_KH - 1, KEYC(gfx_mix(HEXC(0xE8EBED), C_ACCENT, 9)));
        if (blk) gfx_fill(s, PR_KX, y + 1, 22, PR_KH - 2, KEYC(cur ? gfx_mix(HEXC(0x22272A), C_ACCENT, 10) : HEXC(0x22272A)));
        if (cur) audit_obj(PR_KX, blk ? y + 1 : y, blk ? 22 : PR_KW, blk ? PR_KH - 2 : PR_KH - 1, "(key cursor)");

        gfx_fill(s, PR_GX, y, PR_GW, PR_KH, blk ? HEXC(0x2B383E) : HEXC(0x34444B));
        gfx_hline(s, PR_GX, y + PR_KH - 1, PR_GW, key % 12 == 0 ? HEXC(0x56696F) : HEXC(0x1F2A30));
    }
    for (int r = 0; r < PR_ROWS; r++) {
        int key = a->prLowKey + PR_ROWS - 1 - r;
        if (key % 12 == 0) {
            key_name(key, kn);
            int w = tiny_w(kn), x = PR_KX + (PR_KW - w) / 2, y = PR_GY + r * PR_KH + 1;
            tiny_text(s, x, y, kn, KEYC(key == a->prKey ? HEXC(0x5A3410) : HEXC(0x5F6A71)));
            audit_inside(x, y, w, 5, PR_KX, PR_GY + r * PR_KH, PR_KW, PR_KH - 1, 1, "octave label");
        }
    }
    for (int tk = a->prScroll; tk < a->prScroll + vt; tk += DSFL_TICKS_PER_STEP) {
        int x = tx(a, tk);
        Col cl = tk % DSFL_TICKS_PER_BAR == 0 ? HEXC(0x667A83) : tk % (DSFL_TICKS_PER_STEP * 4) == 0 ? HEXC(0x4A5E67) : HEXC(0x222D33);
        gfx_vline(s, x, PR_GY, PR_ROWS * PR_KH, cl);
        if (tk % DSFL_TICKS_PER_BAR == 0) {
            snprintf(t, sizeof(t), "%d", tk / DSFL_TICKS_PER_BAR + 1);
            ui_text_box(s, F_SMALL, x + 5, PR_RY, 20, 10, t, C_TEXT, AL_L);
        } else if (tk % (DSFL_TICKS_PER_STEP * 4) == 0) gfx_vline(s, x, PR_RY + 6, 4, HEXC(0x6E7A82));
    }
    if (pt < a->prScroll + vt) gfx_blend(s, tx(a, pt), PR_GY, PR_GX + PR_GW - tx(a, pt), PR_ROWS * PR_KH, HEXC(0x000000), 8);

    int under = note_here(a);
    gfx_fill(s, PR_KX, VEL_Y, PR_KW, VEL_H, HEXC(0x2B3337));
    ui_text_box(s, F_SMALL, PR_KX + 4, VEL_Y, PR_KW - 6, 12, "VEL", HEXC(0x9AA6AD), AL_L);
    gfx_fill(s, PR_GX, VEL_Y, PR_GW, VEL_H, HEXC(0x252D31));

    for (int i = 0; i < p->noteCount; i++) {
        const Note *n = &p->notes[i];
        if (n->pat != p->curPat || n->ch == a->sel) continue;
        if (n->start + n->len <= a->prScroll || n->start >= a->prScroll + vt) continue;
        if (n->key < a->prLowKey || n->key >= a->prLowKey + PR_ROWS) continue;
        int x0 = tx(a, n->start), x1 = tx(a, n->start + n->len);
        if (x0 < PR_GX) x0 = PR_GX;
        if (x1 > PR_GX + PR_GW) x1 = PR_GX + PR_GW;
        if (x1 - x0 < 2) continue;
        int y = ky(a, n->key);
        gfx_blend(s, x0, y + 1, x1 - x0, PR_KH - 3, C_GHOST, 6);
        gfx_hline(s, x0, y + 1, x1 - x0, gfx_mix(C_GHOST, HEXC(0xFFFFFF), 4));
    }
    for (int i = 0; i < p->noteCount; i++) {
        Note *n = &p->notes[i];
        if (n->pat != p->curPat || n->ch != a->sel) continue;
        if (n->start + n->len <= a->prScroll || n->start >= a->prScroll + vt) continue;
        int x0 = tx(a, n->start), x1 = tx(a, n->start + n->len);
        if (x0 < PR_GX) x0 = PR_GX;
        if (x1 > PR_GX + PR_GW) x1 = PR_GX + PR_GW;
        int sl = (n->flags & NOTE_SEL) != 0;
        Col fc = i == under ? HEXC(0xF2827A) : sl ? HEXC(0xF7B55E) : HEXC(0x93D66B);
        Col dk = i == under ? HEXC(0x8E3C36) : sl ? HEXC(0x8A5A1E) : HEXC(0x4B7A33);
        int vh = (VEL_H - 8) * n->vel / 127;
        gfx_vline(s, x0 + 1, VEL_Y + VEL_H - 1 - vh, vh, fc);
        gfx_disc(s, x0 + 1, VEL_Y + VEL_H - 1 - vh, 2, fc);
        if (n->key < a->prLowKey || n->key >= a->prLowKey + PR_ROWS) continue;
        int y = ky(a, n->key);
        gfx_round(s, x0, y, x1 - x0, PR_KH - 1, dk);
        gfx_grad(s, x0 + 1, y + 1, x1 - x0 - 2, PR_KH - 3, gfx_mix(fc, HEXC(0xFFFFFF), 3), fc);
        if (n->flags & NOTE_SLIDE) gfx_tri(s, x1 - 6, y + 1, 4, PR_KH - 3, 0, HEXC(0x1E2427));
    }
    if (s_box.on) {
        int t0, t1, k0, k1;
        box_range(a, &t0, &t1, &k0, &k1);
        if (t0 < a->prScroll) t0 = a->prScroll;
        if (t1 > a->prScroll + vt) t1 = a->prScroll + vt;
        int top = k1 >= a->prLowKey + PR_ROWS ? PR_GY : ky(a, k1), bot = k0 < a->prLowKey ? PR_GY + PR_ROWS * PR_KH : ky(a, k0) + PR_KH;
        if (t1 > t0 && bot > top) {
            int x0 = tx(a, t0), x1 = tx(a, t1);
            gfx_blend(s, x0, top, x1 - x0, bot - top, C_ACCENT, 3);
            gfx_rect(s, x0, top, x1 - x0, bot - top, C_ACCENT);
            gfx_blend(s, x0, PR_RY, x1 - x0, 10, C_ACCENT, 8);
        }
    }
    int cx = tx(a, a->prTick), cw = tx(a, a->prTick + a->prSnap) - cx;
    if (a->prKey >= a->prLowKey && a->prKey < a->prLowKey + PR_ROWS) ui_focus(s, cx - 1, ky(a, a->prKey) - 1, (cw < 3 ? 3 : cw) + 2, PR_KH + 1);
    if (a->tr.playing && !p->songMode) {
        int tk = (int)(a->tr.tick % (uint32_t)pt);
        if (tk >= a->prScroll && tk < a->prScroll + vt) {
            gfx_vline(s, tx(a, tk), PR_GY, PR_ROWS * PR_KH, HEXC(0x9BE070));
            gfx_tri(s, tx(a, tk) - 3, PR_RY + 4, 7, 5, 2, HEXC(0x9BE070));
        }
    }
    if (under >= 0) {
        Note *n = &p->notes[under];
        snprintf(t, sizeof(t), "%s  len %d.%d  vel %d", key_name(n->key, kn), n->len / DSFL_TICKS_PER_STEP,
            (n->len % DSFL_TICKS_PER_STEP) * 10 / DSFL_TICKS_PER_STEP, n->vel);
        int w = ui_tw(F_SMALL, t) + 10;
        gfx_round(s, PR_GX + PR_GW - w - 2, VEL_Y + 2, w, 12, HEXC(0x1B2124));
        ui_text_box(s, F_SMALL, PR_GX + PR_GW - w + 3, VEL_Y + 2, w - 10, 12, t, C_TEXT, AL_L);
    }
}

static void place(App *a)
{
    Project *p = &a->proj;
    int8_t iv[5];
    int ci = a->chord >= 0 && a->chord < chord_count() ? a->chord : 0;
    int n = chord_notes(ci, iv);
    hist_push(a);
    int pt = pat_ticks(a);
    app_lock();
    for (int i = 0; i < n; i++) {
        int key = a->prKey + iv[i];
        if (key > 127) continue;
        if (engine_note_at(p, p->curPat, a->sel, a->prTick, key) >= 0) continue;
        Note nt;
        memset(&nt, 0, sizeof(nt));
        nt.start = (uint16_t)a->prTick;
        nt.len = (uint16_t)(a->prTick + a->prLen > pt ? pt - a->prTick : a->prLen);
        nt.key = (uint8_t)key;
        nt.vel = (uint8_t)a->prVel;
        nt.flags = (uint8_t)(i == 0 ? s_brushFlags & NOTE_SLIDE : 0);
        nt.ch = (uint8_t)a->sel;
        nt.pat = p->curPat;
        engine_note_add(p, &nt);
    }
    app_unlock();
    if (!a->tr.playing)
        for (int i = 0; i < n; i++) audio_trigger(a->sel, a->prKey + iv[i] - DSFL_ROOT_KEY);
}

static void legato(App *a)
{
    Project *p = &a->proj;
    int any = roll_sel_count(a), pt = pat_ticks(a), done = 0;
    for (int i = 0; i < p->noteCount; i++) {
        Note *n = &p->notes[i];
        if (!is_mine(a, n) || (any && !(n->flags & NOTE_SEL))) continue;
        int next = -1;
        for (int j = 0; j < p->noteCount; j++) {
            const Note *m = &p->notes[j];
            if (!is_mine(a, m)) continue;
            if (m->start > n->start && (next < 0 || m->start < next)) next = m->start;
        }
        if (next > n->start && next <= pt && next - n->start != n->len) n->len = (uint16_t)(next - n->start), done++;
    }
    char b[48];
    if (done) snprintf(b, sizeof(b), "Legato: %d note%s now end where the next starts", done, done == 1 ? "" : "s");
    else snprintf(b, sizeof(b), "Nothing to stretch - no later note");
    app_status(a, b);
}

static void duplicate(App *a, int under)
{
    Project *p = &a->proj;
    if (!roll_sel_count(a) && under < 0) {
        for (int i = 0; i < p->noteCount; i++)
            if (is_mine(a, &p->notes[i])) p->notes[i].flags |= NOTE_SEL;
    }
    static Note tmp[CLIP_MAX];
    int n = 0, lo = 1 << 30, hi = 0;
    for (int i = 0; i < p->noteCount && n < CLIP_MAX; i++)
        if (sel_or_under(a, under, i)) {
            tmp[n++] = p->notes[i];
            if (p->notes[i].start < lo) lo = p->notes[i].start;
            if (p->notes[i].start + p->notes[i].len > hi) hi = p->notes[i].start + p->notes[i].len;
        }
    if (!n) {
        app_status(a, "No notes to duplicate");
        return;
    }
    int g = a->prSnap > 1 ? a->prSnap : DSFL_TICKS_PER_STEP;
    if (n > 1 || hi - lo > DSFL_TICKS_PER_STEP * 4) g = hi - lo > DSFL_TICKS_PER_BAR ? DSFL_TICKS_PER_BAR : DSFL_TICKS_PER_STEP * 4;
    int span = (hi - lo + g - 1) / g * g;
    for (int i = 0; i < n; i++) tmp[i].start = (uint16_t)(tmp[i].start - lo);
    int at = lo + span;
    if (at >= DSFL_MAX_STEPS * DSFL_TICKS_PER_STEP) {
        app_status(a, "Pattern is full (64 steps)");
        return;
    }
    int added = paste_at(a, tmp, n, at, a->sel);
    a->prTick = at;
    char b[48];
    snprintf(b, sizeof(b), "Duplicated %d note%s", added, added == 1 ? "" : "s");
    app_status(a, b);
}

static void cut_here(App *a)
{
    Project *p = &a->proj;
    int any = roll_sel_count(a), cuts = 0, n0 = p->noteCount;
    for (int i = 0; i < n0; i++) {
        Note *n = &p->notes[i];
        if (!is_mine(a, n)) continue;
        if (any ? !(n->flags & NOTE_SEL) : n->key != a->prKey) continue;
        if (a->prTick <= n->start || a->prTick >= n->start + n->len) continue;
        Note r = *n;
        r.start = (uint16_t)a->prTick;
        r.len = (uint16_t)(n->start + n->len - a->prTick);
        r.flags &= (uint8_t)~NOTE_SLIDE;
        n->len = (uint16_t)(a->prTick - n->start);
        if (engine_note_add(p, &r) >= 0) cuts++;
    }
    app_status(a, cuts ? "Cut at the cursor" : "Put the cursor inside a note to cut it");
}

static int move_sel(App *a, int dk, int dt)
{
    Project *p = &a->proj;
    int pt = pat_ticks(a);
    for (int i = 0; i < p->noteCount; i++) {
        const Note *n = &p->notes[i];
        if (!is_mine(a, n) || !(n->flags & NOTE_SEL)) continue;
        if (n->key + dk < 0 || n->key + dk > 127 || n->start + dt < 0 || n->start + dt + n->len > pt) return 0;
    }
    for (int i = 0; i < p->noteCount; i++) {
        Note *n = &p->notes[i];
        if (!is_mine(a, n) || !(n->flags & NOTE_SEL)) continue;
        n->key = (uint8_t)(n->key + dk);
        n->start = (uint16_t)(n->start + dt);
    }
    return 1;
}

void roll_input(App *a, In *in)
{
    Project *p = &a->proj;
    int pt = pat_ticks(a), vt = vis_ticks(a);
    int under = note_here(a);
    int nsel = roll_sel_count(a);

    if (s_box.on && !in->R) {
        s_box.on = 0;
        int k = roll_sel_count(a);
        copy_sel(a, -1);
        char b[64];
        if (k) snprintf(b, sizeof(b), "%d selected + copied   (\x13+\x11 paste, \x12+\x11 duplicate)", k);
        else snprintf(b, sizeof(b), "Nothing in the box");
        app_status(a, b);
    }
    if (in->R && (in->stickX || in->stickY)) {
        if (!s_box.on) {
            s_box.on = 1;
            s_box.aTick = a->prTick;
            s_box.aKey = a->prKey;
            roll_sel_clear(a);
        }
        s_box.allKeys = in->L;
        int snap = a->prSnap > 1 ? a->prSnap : DSFL_TICKS_PER_STEP;
        int t = a->prTick + in->stickX * snap, k = a->prKey - in->stickY;
        if (t < 0) t = 0;
        if (t > pt - snap) t = pt - snap;
        if (k < 0) k = 0;
        if (k > 127) k = 127;
        a->prTick = t, a->prKey = k;
        box_apply(a);
        goto follow;
    }
    if (in->L && in->R && (in->down & BT_SQU)) {
        for (int i = 0; i < p->noteCount; i++)
            if (is_mine(a, &p->notes[i])) p->notes[i].flags |= NOTE_SEL;
        copy_sel(a, -1);
        char b[48];
        snprintf(b, sizeof(b), "All %d notes selected + copied", roll_sel_count(a));
        app_status(a, b);
        return;
    }
    if (in->L) {
        if (in->stickX) {
            static int acc;
            acc += in->stickX;
            if (acc >= 2 || acc <= -2) {
                int z = a->prZoom + (acc > 0 ? -1 : 1);
                acc = 0;
                if (z >= 0 && z < N_ZOOMS) {
                    a->prZoom = z;
                    char b[32];
                    snprintf(b, sizeof(b), "Zoom: %d steps", k_zoomSteps[z] * DSFL_TICKS_PER_STEP < pt ? k_zoomSteps[z] : pt / DSFL_TICKS_PER_STEP);
                    app_status(a, b);
                }
            }
            vt = vis_ticks(a);
            a->prScroll = a->prTick - a->prTick % vt;
        }
        if (in->down & BT_SQU) {
            hist_push(a);
            app_lock();
            duplicate(a, under);
            app_unlock();
            goto follow;
        }
        if (in->down & BT_TRI) {
            hist_push(a);
            app_lock();
            legato(a);
            app_unlock();
            return;
        }
        if (in->rep & BT_UP && a->prKey + 12 <= 127) a->prKey += 12, a->prLowKey += 12;
        if (in->rep & BT_DOWN && a->prKey - 12 >= 0) a->prKey -= 12, a->prLowKey -= 12;
        int si = 0;
        for (int i = 0; i < N_SNAPS; i++)
            if (k_snaps[i] == a->prSnap) si = i;
        if (in->rep & BT_LEFT && si > 0) a->prSnap = k_snaps[--si];
        if (in->rep & BT_RIGHT && si < N_SNAPS - 1) a->prSnap = k_snaps[++si];
        if (in->down & BT_CRO) {
            if (a->prSnap > 1) s_lastSnap = a->prSnap, a->prSnap = 1;
            else a->prSnap = s_lastSnap;
            for (int i = 0; i < N_SNAPS; i++)
                if (k_snaps[i] == a->prSnap) si = i;
        }
        if (a->prSnap > 1) {
            s_lastSnap = a->prSnap;
            a->prTick -= a->prTick % a->prSnap;
        }
        if (in->down & (BT_LEFT | BT_RIGHT | BT_CRO)) app_status(a, a->prSnap > 1 ? k_snapName[si] : "Snap off: notes move freely");
        if (a->prLowKey < 0) a->prLowKey = 0;
        if (a->prLowKey > 128 - PR_ROWS) a->prLowKey = 128 - PR_ROWS;
        return;
    }
    if (in->R) {
        if (in->down & BT_SQU) {
            if (!s_clipN) app_status(a, "Clipboard is empty - select notes with \x13+\x06 first");
            else {
                hist_push(a);
                app_lock();
                int n = paste_at(a, s_clip, s_clipN, a->prTick, a->sel);
                app_unlock();
                char b[64];
                if (n) snprintf(b, sizeof(b), "Pasted %d note%s", n, n == 1 ? "" : "s");
                else snprintf(b, sizeof(b), "Those notes are already here - move the cursor first");
                app_status(a, b);
            }
            return;
        }
        if (in->down & BT_TRI) {
            hist_push(a);
            app_lock();
            cut_here(a);
            app_unlock();
            return;
        }
        int dk = (in->rep & BT_UP) ? 1 : (in->rep & BT_DOWN) ? -1 : 0;
        int dt = (in->rep & BT_RIGHT) ? a->prSnap : (in->rep & BT_LEFT) ? -a->prSnap : 0;
        if (nsel && (dk || dt)) {
            if (in->down & (BT_UP | BT_DOWN | BT_LEFT | BT_RIGHT)) hist_push(a);
            app_lock();
            int ok = move_sel(a, dk, dt);
            app_unlock();
            if (ok) {
                a->prKey = a->prKey + dk < 0 ? 0 : a->prKey + dk > 127 ? 127 : a->prKey + dk;
                a->prTick = a->prTick + dt < 0 ? 0 : a->prTick + dt >= pt ? pt - 1 : a->prTick + dt;
                if (dk && !a->tr.playing) audio_trigger(a->sel, a->prKey - DSFL_ROOT_KEY);
            }
        } else if (under >= 0) {
            Note *n = &p->notes[under];
            if (dk || dt) {
                if (in->down & (BT_UP | BT_DOWN | BT_LEFT | BT_RIGHT)) hist_push(a);
                int nk = n->key + dk, ns = n->start + dt;
                if (nk >= 0 && nk <= 127 && ns >= 0 && ns + n->len <= pt) {
                    app_lock();
                    n->key = (uint8_t)nk;
                    n->start = (uint16_t)ns;
                    app_unlock();
                    a->prKey = nk;
                    a->prTick = ns;
                    if (dk && !a->tr.playing) audio_trigger(a->sel, nk - DSFL_ROOT_KEY);
                }
            }
        } else {
            int ch = a->sel;
            if (in->rep & BT_UP) ch = (ch + p->numChannels - 1) % p->numChannels;
            if (in->rep & BT_DOWN) ch = (ch + 1) % p->numChannels;
            if (ch != a->sel) {
                roll_sel_clear(a);
                act_select_channel(a, ch);
                app_status(a, p->ch[ch].name);
            }
            /* nothing to move: left / right still move the cursor */
            if (in->rep & BT_RIGHT) a->prTick = a->prTick + a->prSnap >= pt ? 0 : a->prTick + a->prSnap;
            if (in->rep & BT_LEFT) a->prTick = a->prTick - a->prSnap < 0 ? pt - a->prSnap : a->prTick - a->prSnap;
        }
        if (in->down & BT_CRO && under >= 0) {
            hist_push(a);
            p->notes[under].flags ^= NOTE_SLIDE;
            app_status(a, p->notes[under].flags & NOTE_SLIDE ? "Slide on (glides into this note)" : "Slide off");
        }
        goto follow;
    }
    if (in->rep & BT_UP && a->prKey < 127) a->prKey++;
    if (in->rep & BT_DOWN && a->prKey > 0) a->prKey--;
    if (in->rep & BT_RIGHT) a->prTick = a->prTick + a->prSnap >= pt ? 0 : a->prTick + a->prSnap;
    if (in->rep & BT_LEFT) a->prTick = a->prTick - a->prSnap < 0 ? pt - a->prSnap : a->prTick - a->prSnap;
    if (in->down & BT_CRO) {
        s_holdT = 0;
        s_holdNote = under;
        if (under >= 0) {
            if (!a->tr.playing) audio_trigger(a->sel, p->notes[under].key - DSFL_ROOT_KEY);
            if (!g_set.noteCopyHold) {
                a->prLen = p->notes[under].len;
                a->prVel = p->notes[under].vel;
                s_brushFlags = p->notes[under].flags & NOTE_SLIDE;
            }
        } else if (nsel) {
            roll_sel_clear(a);
            app_status(a, "Selection cleared");
        } else place(a);
    }
    if ((in->held & BT_CRO) && g_set.noteCopyHold && s_holdNote >= 0 && s_holdNote == under && ++s_holdT == 20) {
        a->prLen = p->notes[under].len;
        a->prVel = p->notes[under].vel;
        s_brushFlags = p->notes[under].flags & NOTE_SLIDE;
        char b[64];
        snprintf(b, sizeof(b), "Note copied (len %d.%d) - \x0E on an empty spot places it", a->prLen / DSFL_TICKS_PER_STEP,
            (a->prLen % DSFL_TICKS_PER_STEP) * 10 / DSFL_TICKS_PER_STEP);
        app_status(a, b);
    }
    if (in->down & BT_CIR) {
        if (nsel) {
            hist_push(a);
            app_lock();
            for (int i = p->noteCount - 1; i >= 0; i--)
                if (is_mine(a, &p->notes[i]) && (p->notes[i].flags & NOTE_SEL)) engine_note_remove(p, i);
            app_unlock();
            char b[40];
            snprintf(b, sizeof(b), "%d note%s deleted", nsel, nsel == 1 ? "" : "s");
            app_status(a, b);
        } else if (under >= 0) {
            hist_push(a);
            app_lock();
            engine_note_remove(p, under);
            app_unlock();
        }
    }
    if (in->down & BT_TRI) {
        a->overlay = OV_CHORD;
        if (a->chord < 0 || a->chord >= chord_count()) a->chord = 0;
    }
    under = note_here(a);
    nsel = roll_sel_count(a);
    if (in->stickX || in->stickY) {
        if (nsel) {
            app_lock();
            for (int i = 0; i < p->noteCount; i++) {
                Note *n = &p->notes[i];
                if (!is_mine(a, n) || !(n->flags & NOTE_SEL)) continue;
                int l = n->len + in->stickX * 6, v = n->vel - in->stickY * 2;
                if (l < 6) l = 6;
                if (n->start + l > pt) l = pt - n->start;
                n->len = (uint16_t)l;
                n->vel = (uint8_t)(v < 1 ? 1 : v > 127 ? 127 : v);
            }
            app_unlock();
        } else if (under >= 0) {
            Note *n = &p->notes[under];
            int l = n->len + in->stickX * 6;
            if (l < 6) l = 6;
            if (n->start + l > pt) l = pt - n->start;
            int v = n->vel - in->stickY * 2;
            app_lock();
            n->len = (uint16_t)l;
            n->vel = (uint8_t)(v < 1 ? 1 : v > 127 ? 127 : v);
            app_unlock();
            a->prLen = n->len;
            a->prVel = n->vel;
        } else {
            a->prLen += in->stickX * 6;
            if (a->prLen < 6) a->prLen = 6;
            if (a->prLen > pt) a->prLen = pt;
            a->prVel -= in->stickY * 2;
            a->prVel = a->prVel < 1 ? 1 : a->prVel > 127 ? 127 : a->prVel;
        }
    }
follow:
    pt = pat_ticks(a);
    vt = vis_ticks(a);
    if (a->prKey < a->prLowKey) a->prLowKey = a->prKey;
    if (a->prKey >= a->prLowKey + PR_ROWS) a->prLowKey = a->prKey - PR_ROWS + 1;
    if (a->prTick < a->prScroll) a->prScroll = a->prTick - a->prTick % vt;
    if (a->prTick >= a->prScroll + vt) a->prScroll = a->prTick - a->prTick % vt;
    if (a->prTick >= pt) a->prTick = 0, a->prScroll = 0;
}

static int s_drag = -1, s_dragT0, s_dragK0, s_dragTouchT, s_dragTouchK, s_delNote = -1;

void roll_touch(App *a, In *in)
{
    Project *p = &a->proj;
    int vt = vis_ticks(a), pt = pat_ticks(a);
    if (in->tUp) {
        if (s_delNote >= 0 && s_delNote < p->noteCount && !in->tMoved) {
            hist_push(a);
            app_lock();
            engine_note_remove(p, s_delNote);
            app_unlock();
        }
        s_drag = s_delNote = -1;
        return;
    }
    int x = in->tx, y = in->ty;
    if (x < PR_GX && y >= PR_GY && y < PR_GY + PR_ROWS * PR_KH) {
        if (in->tDown && !a->tr.playing) audio_trigger(a->sel, a->prLowKey + PR_ROWS - 1 - (y - PR_GY) / PR_KH - DSFL_ROOT_KEY);
        return;
    }
    if (x < PR_GX || x >= PR_GX + PR_GW) return;
    int tick = a->prScroll + (x - PR_GX) * vt / PR_GW;
    if (tick >= pt) tick = pt - 1;
    if (a->prSnap > 1) tick -= tick % a->prSnap;
    if (y >= PR_RY && y < PR_GY) {
        if (in->tDown) a->prTick = tick;
        return;
    }
    if (y < PR_GY || y >= PR_GY + PR_ROWS * PR_KH) return;
    int key = a->prLowKey + PR_ROWS - 1 - (y - PR_GY) / PR_KH;
    if (in->tDown) {
        int rawTick = a->prScroll + (x - PR_GX) * vt / PR_GW;
        int under = engine_note_at(p, p->curPat, a->sel, rawTick, key);
        a->prKey = key;
        a->prTick = under >= 0 ? p->notes[under].start : tick;
        s_delNote = under >= 0 && in->tDouble ? under : -1;
        if (under < 0) {
            if (roll_sel_count(a)) roll_sel_clear(a);
            place(a);
            under = engine_note_at(p, p->curPat, a->sel, a->prTick, key);
        } else {
            if (!a->tr.playing) audio_trigger(a->sel, key - DSFL_ROOT_KEY);
            a->prLen = p->notes[under].len;
            a->prVel = p->notes[under].vel;
            hist_push(a);
        }
        s_drag = under;
        if (under >= 0) s_dragT0 = p->notes[under].start, s_dragK0 = p->notes[under].key;
        s_dragTouchT = tick, s_dragTouchK = key;
        return;
    }
    if (in->tHeld && in->tMoved && s_drag >= 0 && s_drag < p->noteCount) {
        Note *n = &p->notes[s_drag];
        int nt = s_dragT0 + (tick - s_dragTouchT), nk = s_dragK0 + (key - s_dragTouchK);
        if (nt < 0) nt = 0;
        if (nt + n->len > pt) nt = pt - n->len;
        nk = nk < 0 ? 0 : nk > 127 ? 127 : nk;
        if (nt != n->start || nk != n->key) {
            int ok = nk != n->key;
            app_lock();
            n->start = (uint16_t)nt;
            n->key = (uint8_t)nk;
            app_unlock();
            a->prTick = nt, a->prKey = nk;
            if (ok && !a->tr.playing) audio_trigger(a->sel, nk - DSFL_ROOT_KEY);
        }
    }
}
