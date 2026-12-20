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
#define VEL_H (IN_B - VEL_Y)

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
static int vis_ticks(App *a)
{
    int t = pat_ticks(a);
    return t > 32 * DSFL_TICKS_PER_STEP ? 32 * DSFL_TICKS_PER_STEP : t;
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
    if (hi < 0) {
        if (p->ch[ch].type == CH_SLICER) {
            a->prLowKey = DSFL_ROOT_KEY - 2;
            a->prKey = DSFL_ROOT_KEY;
        }
        return;
    }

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
    snprintf(right, sizeof(right), "%s   snap %s   stamp %s", p->pat[p->curPat].name, k_snapName[si],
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
        Col fc = i == under ? HEXC(0xF2827A) : HEXC(0x93D66B), dk = i == under ? HEXC(0x8E3C36) : HEXC(0x4B7A33);
        int vh = (VEL_H - 8) * n->vel / 127;
        gfx_vline(s, x0 + 1, VEL_Y + VEL_H - 1 - vh, vh, fc);
        gfx_disc(s, x0 + 1, VEL_Y + VEL_H - 1 - vh, 2, fc);
        if (n->key < a->prLowKey || n->key >= a->prLowKey + PR_ROWS) continue;
        int y = ky(a, n->key);
        gfx_round(s, x0, y, x1 - x0, PR_KH - 1, dk);
        gfx_grad(s, x0 + 1, y + 1, x1 - x0 - 2, PR_KH - 3, gfx_mix(fc, HEXC(0xFFFFFF), 3), fc);
        if (n->flags & NOTE_SLIDE) gfx_tri(s, x1 - 6, y + 1, 4, PR_KH - 3, 0, HEXC(0x1E2427));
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
        if (c->type == CH_SLICER && n->key >= DSFL_ROOT_KEY && n->key < DSFL_ROOT_KEY + c->nSlices)
            snprintf(t, sizeof(t), "S%d (%s)  len %d.%d  vel %d", n->key - DSFL_ROOT_KEY + 1, key_name(n->key, kn),
                n->len / DSFL_TICKS_PER_STEP, (n->len % DSFL_TICKS_PER_STEP) * 10 / DSFL_TICKS_PER_STEP, n->vel);
        else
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
        nt.ch = (uint8_t)a->sel;
        nt.pat = p->curPat;
        engine_note_add(p, &nt);
    }
    app_unlock();
    if (!a->tr.playing)
        for (int i = 0; i < n; i++) audio_trigger(a->sel, a->prKey + iv[i] - DSFL_ROOT_KEY);
}

void roll_input(App *a, In *in)
{
    Project *p = &a->proj;
    int pt = pat_ticks(a), vt = vis_ticks(a);
    int under = note_here(a);
    if (in->L) {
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
        if (under >= 0) {
            Note *n = &p->notes[under];
            int dk = (in->rep & BT_UP) ? 1 : (in->rep & BT_DOWN) ? -1 : 0;
            int dt = (in->rep & BT_RIGHT) ? a->prSnap : (in->rep & BT_LEFT) ? -a->prSnap : 0;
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
                act_select_channel(a, ch);
                app_status(a, p->ch[ch].name);
            }
        }
        if (in->down & BT_CRO && under >= 0) {
            hist_push(a);
            p->notes[under].flags ^= NOTE_SLIDE;
            app_status(a, p->notes[under].flags & NOTE_SLIDE ? "Slide on (glides into this note)" : "Slide off");
        }
    } else {
        if (in->rep & BT_UP && a->prKey < 127) a->prKey++;
        if (in->rep & BT_DOWN && a->prKey > 0) a->prKey--;
        if (in->rep & BT_RIGHT) a->prTick = a->prTick + a->prSnap >= pt ? 0 : a->prTick + a->prSnap;
        if (in->rep & BT_LEFT) a->prTick = a->prTick - a->prSnap < 0 ? pt - a->prSnap : a->prTick - a->prSnap;
        if (in->down & BT_CRO) {
            if (under >= 0) {
                if (!a->tr.playing) audio_trigger(a->sel, p->notes[under].key - DSFL_ROOT_KEY);
                a->prLen = p->notes[under].len;
                a->prVel = p->notes[under].vel;
            } else place(a);
        }
        if (in->down & BT_CIR && under >= 0) {
            hist_push(a);
            app_lock();
            engine_note_remove(p, under);
            app_unlock();
        }
        if (in->down & BT_TRI) {
            a->overlay = OV_CHORD;
            if (a->chord < 0 || a->chord >= chord_count()) a->chord = 0;
        }
    }
    under = note_here(a);
    if (in->stickX || in->stickY) {
        if (under >= 0) {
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
    if (a->prKey < a->prLowKey) a->prLowKey = a->prKey;
    if (a->prKey >= a->prLowKey + PR_ROWS) a->prLowKey = a->prKey - PR_ROWS + 1;
    if (a->prTick < a->prScroll) a->prScroll = a->prTick - a->prTick % vt;
    if (a->prTick >= a->prScroll + vt) a->prScroll = a->prTick - a->prTick % vt;
    if (a->prTick >= pt) a->prTick = 0, a->prScroll = 0;
}
