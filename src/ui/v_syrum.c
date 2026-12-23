/* Syrum editor: a full-window wavetable synth panel (dark rack look).
   Pages: OSC (OSC A, OSC B, FILTER), MOD (ENV 1, ENV 2, LFO 1, LFO 2), FX (distortion, delay, reverb)
   and VOICE (voicing + keyboard). Triangle flips pages, X on a knob plays C4. */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "pfl.h"
#include "app.h"
#include "audio_ds.h"
#include "plugskin.h"
#include "syrum_host.h"
#include "../syrum/synth.h"
#include "../syrum/presets.h"

#define WX 2
#define WY (TB_H + 2)
#define WW (GW - 4)
#define WH (GH - HINT_H - WY) /* frame meets the hint bar: one edge, not two */
#define HDR 30
#define CT (WY + HDR + 2)
#define KH 41
#define ID_TAB 200
enum { PG_OSC, PG_MOD, PG_FX, PG_VOICE, NPG };
static const char *const k_tabs[NPG] = { "OSC", "MOD", "FX", "VOICE" };

#define C_GREEN_HI HEXC(0xD9F25A)
#define C_GREEN_LO HEXC(0x47B64A)
#define C_BLUE HEXC(0x4FA8FF)
#define C_BLUEFILL HEXC(0x2F6FB4)

static void close_ed(App *a)
{
    memcpy(a->proj.syrum, syrum_patch(), sizeof(SyrPatch));
    syrum_host_edit(0);
    a->overlay = OV_CHAN;
    a->dirty = 1;
}

static int addk(Cell *c, int n, int id, int x, int y, int w)
{
    SyrPatch *sp = syrum_patch();
    const SyrParamInfo *pi = &g_syrParams[id];
    Cell *k = &c[n];
    memset(k, 0, sizeof(*k));
    k->kind = pi->fmt == PF_LIST && (id == P_A_TBL || id == P_B_TBL || id == P_F_TYPE) ? CK_WIDE : CK_KNOB;
    k->id = id, k->label = pi->label;
    k->x = (int16_t)x, k->y = (int16_t)y, k->w = (int16_t)w, k->h = KH;
    k->v = sp->p[id], k->mn = pi->min, k->mx = pi->max, k->bip = pi->min < 0;
    syrum_param_format(id, sp->p[id], k->val, sizeof(k->val));
    return n + 1;
}

static int addsel(Cell *c, int n, int id, int x, int y, int w)
{
    n = addk(c, n, id, x, y, w);
    c[n - 1].kind = CK_WIDE, c[n - 1].h = 13;
    return n;
}

static int addtog(Cell *c, int n, int id, const char *lab, int x, int y, int w)
{
    n = addk(c, n, id, x, y, w);
    Cell *k = &c[n - 1];
    k->kind = CK_BTN, k->h = 11, k->label = lab, k->on = k->v != 0;
    return n;
}

static int build(App *a, Cell *c)
{
    int n = 0;
    for (int i = 0; i < NPG; i++) {
        memset(&c[n], 0, sizeof(Cell));
        c[n].kind = CK_BTN, c[n].id = ID_TAB + i, c[n].label = k_tabs[i], c[n].on = i == a->syPage;
        c[n].x = (int16_t)(WX + 78 + i * 50), c[n].y = WY + 3, c[n].w = 48, c[n].h = HDR - 6;
        n++;
    }
    n = addk(c, n, P_MASTER, WX + WW - 90, WY + 3, 70);
    c[n - 1].h = HDR - 6;
    switch (a->syPage) {
    case PG_OSC:
        for (int o = 0; o < 2; o++) {
            int px = WX + 4 + o * 158, b = o ? P_B_ON : P_A_ON;
            n = addtog(c, n, b + (P_A_ON - P_A_ON), o ? "OSC B" : "OSC A", px + 2, CT + 1, 70);
            n = addsel(c, n, b + (P_A_TBL - P_A_ON), px + 5, CT + 16, 144);
            static const int r1[4] = { P_A_WT, P_A_UNI, P_A_DET, P_A_BLEND }, r2[4] = { P_A_OCT, P_A_SEMI, P_A_FINE, P_A_PHASE },
                             r3[2] = { P_A_PAN, P_A_LVL };
            static const char *const l1[4] = { "POS", "UNI", "DET", "BLEND" };
            for (int i = 0; i < 4; i++) {
                n = addk(c, n, b + r1[i] - P_A_ON, px + 3 + i * 37, CT + 66, 37);
                c[n - 1].label = l1[i];
            }
            for (int i = 0; i < 4; i++) n = addk(c, n, b + r2[i] - P_A_ON, px + 3 + i * 37, CT + 107, 37);
            for (int i = 0; i < 2; i++) n = addk(c, n, b + r3[i] - P_A_ON, px + 3 + (i + 1) * 37, CT + 148, 37);
        }
        {
            int fx = WX + 4 + 2 * 158;
            n = addtog(c, n, P_F_ON, "FILTER", fx + 2, CT + 1, 70);
            n = addsel(c, n, P_F_TYPE, fx + 5, CT + 16, 142);
            static const int f1[3] = { P_F_CUT, P_F_RES, P_F_DRIVE }, f2[3] = { P_F_FAT, P_F_MIX, P_F_KEY };
            for (int i = 0; i < 3; i++) n = addk(c, n, f1[i], fx + 2 + i * 49, CT + 66, 49);
            for (int i = 0; i < 3; i++) n = addk(c, n, f2[i], fx + 2 + i * 49, CT + 107, 49);
        }
        break;
    case PG_MOD: {
        static const int q[4][5] = { { P_E1_A, P_E1_H, P_E1_D, P_E1_S, P_E1_R }, { P_E2_A, P_E2_D, P_E2_S, P_E2_R, P_E2_AMT },
            { P_L1_SHAPE, P_L1_RATE, P_L1_DEPTH, P_L1_DEST, P_L1_RISE }, { P_L2_SHAPE, P_L2_RATE, P_L2_DEPTH, P_L2_DEST, P_L2_RISE } };
        for (int g = 0; g < 4; g++) {
            int qx = WX + 4 + (g & 1) * 236, qy = CT + (g >> 1) * 99;
            for (int i = 0; i < 5; i++) n = addk(c, n, q[g][i], qx + 1 + i * 46, qy + 50, 46);
        }
        break;
    }
    case PG_FX: {
        static const int r[3][4] = { { P_D_MODE, P_D_DRIVE, P_D_TONE, P_D_MIX }, { P_DL_TIME, P_DL_FDBK, P_DL_TONE, P_DL_MIX },
            { P_RV_SIZE, P_RV_DAMP, P_RV_WIDTH, P_RV_MIX } };
        for (int g = 0; g < 3; g++) {
            int rx = WX + 108, ry = CT + g * 66;
            for (int i = 0; i < 4; i++) n = addk(c, n, r[g][i], rx + 92 + i * 66, ry + 14, 66);
        }
        break;
    }
    default: {
        static const int v[4] = { P_POLY, P_LEGATO, P_GLIDE, P_VELO };
        for (int i = 0; i < 4; i++) n = addk(c, n, v[i], WX + 10 + i * 70, CT + 22, 70);
        break;
    }
    }
    return n;
}

/* ---------- displays ---------- */

static void wt_stack(Surf *s, int osc, int x, int y, int w, int h, int on)
{
    pk_screen(s, x, y, w, h, PK_DARK);
    pk_grid(s, x + 1, y + 1, w - 2, h - 2, 8, 4, HEXC(0x1A1F23));
    const int dx = 5, dy = 3, nf = SYR_FRAMES;
    int fw = w - 10 - (nf - 1) * dx, amp = (h - 8 - (nf - 1) * dy) / 2;
    int cur = syrum_wt_pos(osc) >> 8;
    static int16_t v[160], ys[160];
    for (int f = nf - 1; f >= 0; f--) {
        int ox = x + 5 + f * dx, base = y + h - 4 - amp - f * dy;
        syrum_frame_view(osc, f, v, fw);
        for (int i = 0; i < fw; i++) ys[i] = (int16_t)(base - v[i] * amp / 32768);
        int hi = f == cur;
        Col line = !on ? HEXC(0x4A5257) : hi ? C_GREEN_HI : gfx_mix(HEXC(0x1E3B22), C_GREEN_LO, 16 - f * 2);
        pk_poly(s, ys, fw, ox, base, line, hi && on ? C_GREEN_HI : 0, 3);
    }
}

static void filter_view(Surf *s, int x, int y, int w, int h)
{
    SyrPatch *sp = syrum_patch();
    pk_screen(s, x, y, w, h, PK_DARK);
    pk_grid(s, x + 1, y + 1, w - 2, h - 2, 6, 4, HEXC(0x1A1F23));
    int type = sp->p[P_F_TYPE], on = sp->p[P_F_ON];
    float fc = 20.0f * powf(1000.0f, sp->p[P_F_CUT] / 127.0f), q = 0.7f + sp->p[P_F_RES] / 127.0f * 9.0f;
    static int16_t ys[200];
    int n = w - 2 > 200 ? 200 : w - 2;
    for (int i = 0; i < n; i++) {
        float f = 20.0f * powf(1000.0f, (float)i / (n - 1)), r = f / fc, g;
        float d = sqrtf((1 - r * r) * (1 - r * r) + (r / q) * (r / q));
        switch (type) {
        case FT_LP24: g = 1.0f / (d * d) ; break;
        case FT_HP12: g = r * r / d; break;
        case FT_BP12: g = (r / q) / d; break;
        case FT_NOTCH: g = fabsf(1 - r * r) / d; break;
        default: g = 1.0f / d; break;
        }
        float db = 20.0f * log10f(g + 1e-5f);
        if (db < -36) db = -36;
        if (db > 18) db = 18;
        ys[i] = (int16_t)(y + 3 + (18 - db) * (h - 6) / 54.0f);
    }
    pk_poly(s, ys, n, x + 1, y + h - 2, on ? C_BLUE : HEXC(0x4A5257), on ? C_BLUEFILL : 0, 6);
}

static void env_view(Surf *s, int x, int y, int w, int h, int a, int hd, int d, int su, int r, int amp)
{
    pk_screen(s, x, y, w, h, PK_DARK);
    pk_grid(s, x + 1, y + 1, w - 2, h - 2, 8, 3, HEXC(0x1A2430));
    int segs[4] = { a + 6, hd + 1, d + 6, r + 6 }, hold = 26, tot = segs[0] + segs[1] + segs[2] + segs[3];
    int pw = w - 6 - hold, base = y + h - 3, top = y + 4;
    int sy = base - su * (base - top) / 127;
    int x0 = x + 3, xa = x0 + segs[0] * pw / tot, xh = xa + segs[1] * pw / tot, xd = xh + segs[2] * pw / tot, xs = xd + hold,
        xr = x + w - 3;
    static int16_t ys[240];
    int n = xr - x0;
    if (n > 240) n = 240;
    for (int i = 0; i < n; i++) {
        int px = x0 + i;
        float yy;
        if (px < xa) yy = base - (float)(px - x0) / (xa - x0 + 1) * (base - top);
        else if (px < xh) yy = top;
        else if (px < xd) {
            float t = (float)(px - xh) / (xd - xh + 1);
            yy = sy - (sy - top) * expf(-4 * t);
        } else if (px < xs) yy = sy;
        else {
            float t = (float)(px - xs) / (xr - xs + 1);
            yy = base - (base - sy) * expf(-4 * t);
        }
        ys[i] = (int16_t)yy;
    }
    pk_poly(s, ys, n, x0, base, C_BLUE, C_BLUEFILL, 5);
    int nodes[5][2] = { { x0, base }, { xa, top }, { xh, top }, { xd, sy }, { xs, sy } };
    for (int i = 0; i < 5; i++) gfx_disc(s, nodes[i][0], nodes[i][1], 2, HEXC(0x9FD0FF));
    if (amp >= 0) {
        int st, lv = syrum_env_view(amp, &st);
        if (st < 5 && lv > 0) {
            int px = st == 0 ? xa : st == 1 ? xh : st == 2 ? xd : st == 3 ? (xd + xs) / 2 : (xs + xr) / 2;
            gfx_disc(s, px, base - (lv > 32767 ? 32767 : lv) * (base - top) / 32767, 2, HEXC(0xFFFFFF));
        }
    }
}

static float lfo_shape(int sh, float t)
{
    t -= floorf(t);
    switch (sh) {
    case LS_TRI: return t < 0.5f ? 4 * t - 1 : 3 - 4 * t;
    case LS_SAW: return 1 - 2 * t;
    case LS_RAMP: return 2 * t - 1;
    case LS_SQUARE: return t < 0.5f ? 1 : -1;
    case LS_SH: {
        static const float r[8] = { 0.6f, -0.4f, 0.9f, -0.8f, 0.1f, 0.7f, -0.2f, -0.9f };
        return r[(int)(t * 8) & 7];
    }
    default: return sinf(t * 6.2832f);
    }
}

static void lfo_view(Surf *s, int i, int x, int y, int w, int h)
{
    SyrPatch *sp = syrum_patch();
    int sh = sp->p[P_L1_SHAPE + i * LFO_STRIDE], on = sp->p[P_L1_DEST + i * LFO_STRIDE] != LD_OFF;
    pk_screen(s, x, y, w, h, PK_DARK);
    pk_grid(s, x + 1, y + 1, w - 2, h - 2, 8, 2, HEXC(0x1A2430));
    static int16_t ys[240];
    int n = w - 6 > 240 ? 240 : w - 6, mid = y + h / 2, amp = h / 2 - 4;
    for (int k = 0; k < n; k++) ys[k] = (int16_t)(mid - lfo_shape(sh, 2.0f * k / n) * amp);
    pk_poly(s, ys, n, x + 3, mid, on ? C_BLUE : HEXC(0x4A6278), on ? C_BLUEFILL : 0, 4);
    if (on) {
        float ph = syrum_lfo_phase(i) / 4294967296.0f;
        int px = (int)(ph * n / 2);
        gfx_disc(s, x + 3 + px, mid - (int)(lfo_shape(sh, ph) * amp), 2, HEXC(0xFFFFFF));
    }
}

static void fx_view(Surf *s, int g, int x, int y, int w, int h)
{
    SyrPatch *sp = syrum_patch();
    pk_screen(s, x, y, w, h, PK_DARK);
    static const Col col[3] = { HEXC(0xE0645C), HEXC(0xB07CF0), HEXC(0x7CD45A) };
    int mix = sp->p[g == 0 ? P_D_MIX : g == 1 ? P_DL_MIX : P_RV_MIX];
    Col c = mix ? col[g] : HEXC(0x4A5257);
    static int16_t ys[100];
    int n = w - 4 > 100 ? 100 : w - 4, base = y + h - 3;
    if (g == 0) {
        float dr = 1 + sp->p[P_D_DRIVE] / 127.0f * 8;
        int mode = sp->p[P_D_MODE], mid = y + h / 2, amp = h / 2 - 3;
        for (int i = 0; i < n; i++) {
            float t = 2.0f * i / (n - 1) - 1, o;
            if (mode == DM_HARD) o = fmaxf(-1, fminf(1, t * dr));
            else if (mode == DM_FOLD) o = sinf(t * dr * 1.57f);
            else if (mode == DM_CRUSH) o = roundf(t * (9 - dr)) / (9 - dr + 0.001f);
            else o = tanhf(t * dr);
            ys[i] = (int16_t)(mid - o * amp);
        }
        pk_poly(s, ys, n, x + 2, mid, c, 0, 0);
    } else if (g == 1) {
        float fb = 0.15f + sp->p[P_DL_FDBK] / 127.0f * 0.8f, lv = 1;
        int gap = 6 + sp->p[P_DL_TIME] * 14 / 127;
        for (int px = x + 4; px < x + w - 3 && lv > 0.05f; px += gap, lv *= fb) {
            int hh = (int)(lv * (h - 6));
            gfx_fill(s, px, base - hh, 3, hh, c);
        }
    } else {
        float len = 0.15f + sp->p[P_RV_SIZE] / 127.0f;
        for (int i = 0; i < n; i++) {
            float t = (float)i / n, e = expf(-t / (len * 0.4f));
            int hh = (int)(e * (h - 6) * (0.55f + 0.45f * ((i * 37 % 11) / 10.0f)));
            ys[i] = (int16_t)(base - hh);
        }
        pk_poly(s, ys, n, x + 2, base, c, c, 4);
    }
}

static void keyboard(Surf *s, int x, int y, int w, int h)
{
    static const int wn[7] = { 0, 2, 4, 5, 7, 9, 11 };
    int nw = 21, kw = w / nw, ox = x + (w - kw * nw) / 2;
    gfx_fill(s, ox - 1, y - 1, kw * nw + 2, h + 2, HEXC(0x08090A));
    for (int i = 0; i < nw; i++) {
        int note = 48 + (i / 7) * 12 + wn[i % 7], kx = ox + i * kw;
        int lit = syrum_held(note);
        gfx_grad(s, kx, y, kw - 1, h, lit ? HEXC(0x8CC6FF) : HEXC(0xF2F4F5), lit ? C_BLUE : HEXC(0xC6CBCF));
        if (i % 7 == 0) {
            char t[4];
            snprintf(t, sizeof(t), "C%d", 3 + i / 7);
            ui_text_box(s, F_SMALL, kx, y + h - 12, kw - 1, 11, t, HEXC(0x5A646B), AL_C);
        }
    }
    for (int i = 0; i < nw; i++) {
        int k = i % 7;
        if (k == 2 || k == 6) continue;
        int note = 48 + (i / 7) * 12 + wn[k] + 1, kx = ox + i * kw + kw - kw / 3;
        int lit = syrum_held(note);
        gfx_grad(s, kx, y, kw * 2 / 3, h * 6 / 10, lit ? C_BLUE : HEXC(0x2A2E32), lit ? C_BLUEFILL : HEXC(0x0D0F11));
    }
    audit_obj(ox - 1, y - 1, kw * nw + 2, h * 6 / 10 + 1, "(keyboard)");
}

static const char *preset_cat(const char *name)
{
    static char last[16], cat[24];
    static SyrPatch tmp;
    if (strncmp(last, name, sizeof(last))) {
        snprintf(last, sizeof(last), "%s", name);
        snprintf(cat, sizeof(cat), "Your sound");
        for (int i = 0; i < syrum_preset_count(); i++) {
            syrum_preset_get(i, &tmp);
            if (!strncmp(tmp.name, name, sizeof(tmp.name))) {
                snprintf(cat, sizeof(cat), "%s", syrum_preset_category(i));
                break;
            }
        }
    }
    return cat;
}

static void header(App *a, Surf *s, const Cell *c, int sel)
{
    SyrPatch *sp = syrum_patch();
    gfx_grad(s, WX + 1, WY + 1, WW - 2, HDR, HEXC(0x23272C), HEXC(0x181B1E));
    gfx_hline(s, WX + 1, WY + HDR + 1, WW - 2, HEXC(0x0B0D0F));
    /* wordmark: a small wave + SYRUM */
    /* wordmark: one sine cycle sitting on the same centre line as the letters, 4 px before them */
    int lx = WX + 9, ly = WY + 7, mid = ly + 8;
    for (int i = 0; i < 12; i++) {
        int y0 = mid - (int)lroundf(sinf(i * 0.5236f) * 5), y1 = mid - (int)lroundf(sinf((i + 1) * 0.5236f) * 5);
        gfx_line(s, lx + i, y0, lx + i + 1, y1, C_BLUE);
    }
    gfx_text_big(s, F_TITLE, lx + 17, ly, "SYRUM", 1, HEXC(0xFFFFFF), HEXC(0xB9C3CC), HEXC(0x0B0D0F), 0);
    audit_obj(lx, ly, 63, 17, "(wordmark)");
    for (int i = 0; i < NPG; i++) {
        const Cell *t = &c[i];
        int on = t->on;
        gfx_grad(s, t->x, t->y, t->w, t->h, on ? HEXC(0x30363D) : HEXC(0x1E2226), on ? HEXC(0x262B31) : HEXC(0x181B1E));
        gfx_rect(s, t->x, t->y, t->w, t->h, sel == i ? C_FOCUS : HEXC(0x0B0D0F));
        int cx = t->x + t->w / 2;
        if (on) {
            /* round glow: soft rings fading out from the lit LED, no box */
            for (int g = 4; g >= 3; g--) gfx_disc(s, cx, t->y + 5, g, gfx_mix(on ? HEXC(0x30363D) : HEXC(0x1E2226), C_BLUE, g == 4 ? 4 : 8));
            gfx_disc(s, cx, t->y + 5, 2, HEXC(0xBFE2FF));
        } else gfx_disc(s, cx, t->y + 5, 2, HEXC(0x3A4148));
        audit_obj(cx - 4, t->y + 1, 9, 9, "(tab led)");
        ui_text_box(s, F_SMALL, t->x + 1, t->y + 10, t->w - 2, t->h - 11, t->label, on ? HEXC(0xFFFFFF) : HEXC(0x7E8890), AL_C);
    }
    int px = WX + 282, pw = WX + WW - 94 - px;
    pk_screen(s, px, WY + 3, pw, HDR - 6, PK_DARK);
    ui_text_box(s, F_SMALL, px + 5, WY + 4, pw - 10, 11, ui_fit(F_SMALL, sp->name, pw - 12), HEXC(0x5DB3F2), AL_L);
    if (sel > NPG && c[sel].id < ID_TAB) {
        char rd[40];
        snprintf(rd, sizeof(rd), "%s  %s", g_syrParams[c[sel].id].label, c[sel].val);
        ui_text_box(s, F_SMALL, px + 5, WY + 14, pw - 10, 11, ui_fit(F_SMALL, rd, pw - 12), HEXC(0xDCE3E8), AL_L);
    } else
        ui_text_box(s, F_SMALL, px + 5, WY + 14, pw - 10, 11, ui_fit(F_SMALL, preset_cat(sp->name), pw - 12), HEXC(0x7A848C), AL_L);
    const Cell *m = &c[NPG];
    pk_kcell(s, m, sel == NPG, PK_DARK, 1);
    int l, r;
    syrum_meter(&l, &r);
    for (int k = 0; k < 2; k++) {
        int v = k ? r : l, mx = WX + WW - 16 + k * 6;
        gfx_meter(s, mx, WY + 5, 4, HDR - 9, v * 100 / 26000);
    }
    audit_obj(WX + WW - 16, WY + 5, 10, HDR - 9, "(meter)");
    (void)a;
}

void syr_draw(App *a, Surf *s)
{
    if (!syrum_host_ready()) {
        ui_dialog(s, 120, 90, 240, 80, "Syrum");
        ui_text_c(s, F_SMALL, 120, 240, 124, "Syrum isn't running", C_TEXT);
        return;
    }
    syrum_host_edit(1);
    SyrPatch *sp = syrum_patch();
    audit_overlay(WX, WY, WW, WH);
    gfx_fill(s, WX, WY, WW, WH, HEXC(0x0B0D0F));
    gfx_grad(s, WX + 1, WY + 1, WW - 2, WH - 2, HEXC(0x2C3137), HEXC(0x1F2327));
    audit_border(WX, WY, WW, WH, 0, "syrum window");
    Cell c[40];
    int n = build(a, c);
    if (a->sySel >= n) a->sySel = n - 1;
    header(a, s, c, a->sySel);
    char t[40];
    switch (a->syPage) {
    case PG_OSC:
        for (int o = 0; o < 2; o++) {
            int px = WX + 4 + o * 158;
            pk_panel(s, px, CT, 154, WH - HDR - 5, "", PK_DARK);
            wt_stack(s, o, px + 5, CT + 31, 144, 33, sp->p[o ? P_B_ON : P_A_ON]);
            int pos = syrum_wt_pos(o);
            snprintf(t, sizeof(t), "%d/%d", (pos >> 8) + 1, SYR_FRAMES);
            ui_text_box(s, F_SMALL, px + 105, CT + 34, 40, 10, t, HEXC(0x8E989F), AL_R);
        }
        {
            int fx = WX + 4 + 2 * 158;
            pk_panel(s, fx, CT, WW - 8 - 2 * 158, WH - HDR - 5, "", PK_DARK);
            filter_view(s, fx + 5, CT + 31, 142, 33);
            snprintf(t, sizeof(t), "VOICES  %d", syrum_voices());
            ui_text_box(s, F_SMALL, fx + 8, CT + 156, 70, 12, t, HEXC(0x9AA5AE), AL_L);
            int cut = syrum_cutoff_view();
            ui_text_box(s, F_SMALL, fx + 8, CT + 172, 44, 12, "CUTOFF", HEXC(0x9AA5AE), AL_L);
            gfx_fill(s, fx + 54, CT + 176, 88, 4, HEXC(0x15181B));
            gfx_fill(s, fx + 54, CT + 176, (cut > 127 ? 127 : cut < 0 ? 0 : cut) * 88 / 127, 4, C_BLUE);
            audit_obj(fx + 54, CT + 176, 88, 4, "(bar)");
        }
        break;
    case PG_MOD: {
        static const char *const nm[4] = { "ENV 1  -  AMP", "ENV 2", "LFO 1", "LFO 2" };
        SyrPatch *p = sp;
        for (int g = 0; g < 4; g++) {
            int qx = WX + 4 + (g & 1) * 236, qy = CT + (g >> 1) * 99;
            pk_panel(s, qx, qy, 232, 96, nm[g], PK_DARK);
            if (g == 0) env_view(s, qx + 4, qy + 16, 224, 32, p->p[P_E1_A], p->p[P_E1_H], p->p[P_E1_D], p->p[P_E1_S], p->p[P_E1_R], 0);
            else if (g == 1) env_view(s, qx + 4, qy + 16, 224, 32, p->p[P_E2_A], 0, p->p[P_E2_D], p->p[P_E2_S], p->p[P_E2_R], 1);
            else lfo_view(s, g - 2, qx + 4, qy + 16, 224, 32);
        }
        break;
    }
    case PG_FX: {
        static const char *const nm[3] = { "DISTORTION", "DELAY", "REVERB" };
        static const Col col[3] = { HEXC(0xE0645C), HEXC(0xB07CF0), HEXC(0x7CD45A) };
        static const int mixp[3] = { P_D_MIX, P_DL_MIX, P_RV_MIX };
        pk_panel(s, WX + 4, CT, 100, WH - HDR - 5, "FX RACK", PK_DARK);
        for (int g = 0; g < 3; g++) {
            int on = sp->p[mixp[g]] != 0, ly = CT + 22 + g * 20;
            gfx_fill(s, WX + 9, ly, 90, 16, HEXC(0x1E2226));
            gfx_fill(s, WX + 12, ly + 5, 8, 6, on ? col[g] : HEXC(0x3A4148));
            audit_obj(WX + 12, ly + 5, 8, 6, "(fx led)");
            ui_text_box(s, F_SMALL, WX + 25, ly, 72, 16, nm[g], on ? HEXC(0xDCE3E8) : HEXC(0x6E7880), AL_L);
            int rx = WX + 108, ry = CT + g * 66;
            pk_panel(s, rx, ry, WW - 112, 62, NULL, PK_DARK);
            gfx_fill(s, rx + 5, ry + 5, 82, 14, on ? col[g] : HEXC(0x3A4148));
            ui_text_box(s, F_SMALL, rx + 5, ry + 5, 82, 14, nm[g], HEXC(0x111315), AL_C);
            fx_view(s, g, rx + 5, ry + 22, 82, 35);
        }
        break;
    }
    default: {
        pk_panel(s, WX + 4, CT, WW - 8, 70, "VOICING", PK_DARK);
        int bx = WX + 300, bw = WW - 8 - 300;
        pk_screen(s, bx, CT + 20, bw, 42, PK_DARK);
        snprintf(t, sizeof(t), "%d / %d", syrum_voices(), SYR_VOICES);
        ui_text_box(s, F_SMALL, bx + 6, CT + 23, 80, 12, "PLAYING", HEXC(0x7A848C), AL_L);
        ui_text_box(s, F_SMALL, bx + 6, CT + 23, bw - 12, 12, t, HEXC(0x5DB3F2), AL_R);
        ui_text_box(s, F_SMALL, bx + 6, CT + 37, 80, 12, "MODE", HEXC(0x7A848C), AL_L);
        ui_text_box(s, F_SMALL, bx + 6, CT + 37, bw - 12, 12, sp->p[P_LEGATO] ? "legato" : sp->p[P_POLY] <= 1 ? "mono" : "poly",
            HEXC(0x5DB3F2), AL_R);
        pk_panel(s, WX + 4, CT + 74, WW - 8, WH - HDR - 79, "KEYS  -  X plays C4", PK_DARK);
        keyboard(s, WX + 10, CT + 92, WW - 20, WH - HDR - 101);
        break;
    }
    }
    for (int i = 0; i < n; i++) {
        if (i < NPG + 1) continue;
        const Cell *k = &c[i];
        int foc = i == a->sySel;
        if (k->kind == CK_KNOB) pk_kcell(s, k, foc, PK_DARK, 0);
        else if (k->kind == CK_WIDE) pk_select(s, k, foc, PK_DARK);
        else pk_toggle(s, k, foc, PK_DARK);
    }
}

static void set_param(int id, int v)
{
    SyrPatch *sp = syrum_patch();
    const SyrParamInfo *pi = &g_syrParams[id];
    v = v < pi->min ? pi->min : v > pi->max ? pi->max : v;
    if (v != sp->p[id]) {
        sp->p[id] = (int8_t)v;
        syrum_changed(id);
    }
}

static void press(App *a, const Cell *k)
{
    if (k->id >= ID_TAB) {
        a->syPage = k->id - ID_TAB;
        return;
    }
    if (k->kind == CK_BTN) set_param(k->id, !k->v);
    else if (k->kind == CK_WIDE) set_param(k->id, k->v >= k->mx ? k->mn : k->v + 1);
}

void syr_input(App *a, In *in)
{
    if (!syrum_host_ready()) {
        if (in->down & (BT_CIR | BT_CRO)) a->overlay = OV_NONE;
        return;
    }
    if (in->down & BT_CIR) {
        close_ed(a);
        return;
    }
    if (in->down & BT_TRI) {
        a->syPage = (a->syPage + 1) % NPG;
        a->sySel = NPG + 1;
    }
    Cell c[40];
    int n = build(a, c);
    In nav = *in;
    if (in->L || in->R) nav.rep = 0;
    a->sySel = cells_nav(c, n, a->sySel, &nav);
    Cell *k = &c[a->sySel];
    if (k->id < ID_TAB) {
        int d = ui_knob_delta(in, k->mn, k->mx);
        if (d) set_param(k->id, k->v + d);
    }
    if (k->kind == CK_KNOB) {
        if (in->down & BT_CRO) audio_hold(a->sel, 0, 100, 1);
        if (in->up & BT_CRO) audio_hold(a->sel, 0, 0, 0);
    } else if (in->down & BT_CRO) {
        int pg = a->syPage;
        press(a, k);
        if (a->syPage != pg) a->sySel = a->sySel < NPG ? a->sySel : NPG + 1;
    }
}

int syr_touch(App *a, In *in)
{
    if (!syrum_host_ready()) return 1;
    Cell c[40];
    int n = build(a, c);
    static int drag = -1, v0;
    if (in->tUp) {
        drag = -1;
        return 1;
    }
    if (in->tDown) {
        if (in->ty < WY) return 0;
        int i = cells_hit(c, n, in->tx, in->ty);
        if (i < 0) return 1;
        a->sySel = i;
        if (c[i].kind == CK_KNOB) {
            drag = i, v0 = c[i].v;
            return 1;
        }
        press(a, &c[i]);
        return 1;
    }
    if (drag >= 0 && drag < n && in->tHeld) {
        int range = c[drag].mx - c[drag].mn;
        set_param(c[drag].id, v0 + (in->tsy - in->ty) * range / 80);
    }
    return 1;
}
