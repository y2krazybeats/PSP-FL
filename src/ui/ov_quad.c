#include <stdio.h>
#include <string.h>
#include "pfl.h"
#include "app.h"
#include "audio_ds.h"
#include "quad.h"
#include "plugskin.h"
#include <stdlib.h>
#include <math.h>

#define QW_X 2
#define QW_Y (TB_H + 2)
#define QW_W (GW - 4)
#define QW_H (GH - HINT_H - TB_H - 4)
#define QB (QW_Y + QW_H)
/* three columns, Omnisphere-style: controls | screen | controls */
#define CY 88
#define LX 8
#define CW 104
#define SX (LX + CW + 6)
#define SW (GW - 2 * SX)
#define RX (SX + SW + 6)
#define SH 108
#define TP_Y (CY + SH + 4) /* bottom centre panel (master tone / layer mix) */
#define TP_H (QB - 4 - TP_Y)
#define R1 98  /* row 1: selector boxes / buttons */
#define R2 136 /* row 2: knob cells (knob centre R2 + 20) */
#define R3 218 /* row 3: sliders / boxes level with the master tone row */

enum { Q_MODE = 1, Q_TABM, Q_TAB0, Q_TAB1, Q_TAB2, Q_TAB3, Q_SRC, Q_POS, Q_OCT, Q_SEMI, Q_DET, Q_LVL, Q_DEC, Q_MOTION, Q_LOFI, Q_NOISE,
    Q_BRIGHT, Q_PREV, Q_NEXT, Q_PLAY, Q_VIEW0, Q_VIEW1, Q_VOL, Q_MUTE, Q_SOLO };

static int s_page, s_sel, s_pending, s_idle, s_view;

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

static int first_content(void) { return 7; }

void quad_open(App *a)
{
    s_page = 0;
    s_sel = first_content();
    s_pending = 0;
    a->overlay = OV_QUAD;
}

static Cell *cell(Cell *c, int *n, int kind, int id, const char *lab, int x, int y, int w, int h)
{
    Cell *k = &c[(*n)++];
    memset(k, 0, sizeof(*k));
    k->kind = (uint8_t)kind, k->id = id, k->label = lab;
    k->x = (int16_t)x, k->y = (int16_t)y, k->w = (int16_t)w, k->h = (int16_t)h;
    return k;
}

static Cell *knob(Cell *c, int *n, int id, const char *lab, int v, int mn, int mx, int bip, int x, int y, int w)
{
    Cell *k = cell(c, n, CK_KNOB, id, lab, x, y, w, 41);
    k->v = v, k->mn = mn, k->mx = mx, k->bip = bip;
    return k;
}

static Cell *box(Cell *c, int *n, int id, const char *lab, int v, int mn, int mx, int x, int y, int w)
{
    Cell *k = cell(c, n, CK_WIDE, id, lab, x, y, w, 14);
    k->v = v, k->mn = mn, k->mx = mx;
    return k;
}

static int build(App *a, Cell *c)
{
    Channel *ch = &a->proj.ch[a->sel];
    const uint8_t *q = quad_params(ch);
    int n = 0;
    cell(c, &n, CK_BTN, Q_PREV, "<", GW / 2 - 96, QW_Y + 19, 16, 16);
    cell(c, &n, CK_BTN, Q_NEXT, ">", GW / 2 + 80, QW_Y + 19, 16, 16);
    static const char *tabs[5] = { "MAIN", "A", "B", "C", "D" };
    int tw = 34, tx = GW / 2 - (5 * tw + 4 * 4) / 2;
    for (int i = 0; i < 5; i++) {
        Cell *k = cell(c, &n, CK_BTN, i ? Q_TAB0 + i - 1 : Q_TABM, tabs[i], tx + i * (tw + 4), QW_Y + 43, tw, 13);
        k->on = s_page == i;
    }
    Cell *k;
    int hw = (CW - 12) / 2; /* half-width box inside a column */
    if (s_page == 0) {
        k = box(c, &n, Q_MODE, "MODE", q[QG_MODE], 0, QM_COUNT - 1, LX + 6, R1, CW - 12);
        snprintf(k->val, sizeof(k->val), "%s", quad_mode_name(q[QG_MODE]));
        cell(c, &n, CK_BTN, Q_PLAY, "PLAY C4", RX + 6, R1, CW - 12, 14);
        cell(c, &n, CK_BTN, Q_VIEW0, "WAVE", SX + SW / 2 - 56, CY + 4, 54, 11)->on = s_view == 0;
        cell(c, &n, CK_BTN, Q_VIEW1, "LAYERS", SX + SW / 2 + 2, CY + 4, 54, 11)->on = s_view == 1;
        k = knob(c, &n, Q_MOTION, "MOTION", q[QG_MOTION], 0, 100, 0, LX + 6, R2, hw);
        snprintf(k->val, sizeof(k->val), "%d%%", q[QG_MOTION]);
        k = knob(c, &n, Q_LOFI, "LOFI", q[QG_LOFI], 0, 100, 0, LX + 6 + hw, R2, hw);
        snprintf(k->val, sizeof(k->val), q[QG_LOFI] ? "%d%%" : "off", q[QG_LOFI]);
        k = knob(c, &n, Q_BRIGHT, "BRIGHT", q[QG_BRIGHT], 0, 100, 0, SX + 8, R3, SW / 2 - 16);
        snprintf(k->val, sizeof(k->val), "%d%%", q[QG_BRIGHT]);
        k->h = 30;
        k = knob(c, &n, Q_NOISE, "NOISE", q[QG_NOISE], 0, 100, 0, SX + SW / 2 + 8, R3, SW / 2 - 16);
        snprintf(k->val, sizeof(k->val), q[QG_NOISE] ? "%d%%" : "off", q[QG_NOISE]);
        k->h = 30;
        k = knob(c, &n, Q_VOL, "LEVEL", ch->vol, 0, 127, 0, LX + 6, R3, CW - 12);
        snprintf(k->val, sizeof(k->val), "%d", ch->vol);
        k->h = 30;
        cell(c, &n, CK_BTN, Q_MUTE, "M", RX + 6, R3 + 11, hw - 2, 14)->on = ch->mute;
        cell(c, &n, CK_BTN, Q_SOLO, "S", RX + 8 + hw, R3 + 11, hw - 2, 14)->on = ch->solo;
        return n;
    }
    int L = s_page - 1;
    k = box(c, &n, Q_SRC, "SOURCE", q[quad_layer_off(L, QL_SRC)], 0, quad_src_count() - 1, LX + 6, R1, CW - 12);
    snprintf(k->val, sizeof(k->val), "%s", quad_src_name(k->v));
    cell(c, &n, CK_BTN, Q_PLAY, "PLAY C4", RX + 6, R1, CW - 12, 14);
    k = box(c, &n, Q_OCT, "OCTAVE", q[quad_layer_off(L, QL_OCT)] - 2, -2, 2, LX + 6, R2 + 15, hw - 2);
    snprintf(k->val, sizeof(k->val), "%+d", k->v);
    k = box(c, &n, Q_SEMI, "SEMI", q[quad_layer_off(L, QL_SEMI)] - 12, -12, 12, LX + 8 + hw, R2 + 15, hw - 2);
    snprintf(k->val, sizeof(k->val), "%+d", k->v);
    k = knob(c, &n, Q_LVL, "LEVEL", q[quad_layer_off(L, QL_LVL)], 0, 100, 0, RX + 6, R2, hw);
    snprintf(k->val, sizeof(k->val), k->v ? "%d%%" : "off", k->v);
    k = knob(c, &n, Q_DET, "DETUNE", q[quad_layer_off(L, QL_DET)], 0, 100, 0, RX + 6 + hw, R2, hw);
    snprintf(k->val, sizeof(k->val), "%d%%", k->v);
    k = knob(c, &n, Q_POS, "FRAME", q[quad_layer_off(L, QL_POS)], 0, 7, 0, LX + 6, R3, CW - 12);
    snprintf(k->val, sizeof(k->val), "%d/8", k->v + 1);
    k->h = 30;
    k = knob(c, &n, Q_DEC, "DECAY", q[quad_layer_off(L, QL_DEC)], 0, 100, 0, RX + 6, R3, CW - 12);
    snprintf(k->val, sizeof(k->val), q[QG_MODE] == QM_PAD ? "hold" : "%d%%", k->v);
    k->h = 30;
    return n;
}

/* ---------- drawing ---------- */

#define BL_TXT HEXC(0xE8ECFA)
#define BL_DIM HEXC(0xA9B4E2)
#define BL_HI HEXC(0x8EC0FF)
#define BL_GOLD HEXC(0xF2C94C)
#define BL_EDGE HEXC(0x141A3A)

/* Ringed planet mark: lit sphere with soft latitude bands, and a tilted ring with a gap that
   passes behind the planet at the top and in front of it at the bottom. Rendered once per size
   (2x2 supersampled) into a small cache, then blended each frame. */
#define PL_MAXW 96
#define PL_MAXH 48
typedef struct {
    int r, w, h;
    uint16_t col[PL_MAXW * PL_MAXH];
    uint8_t a[PL_MAXW * PL_MAXH];
} PlanetImg;

static void planet_build(PlanetImg *im, int r)
{
    const float ringIn = 1.38f, ringOut = 2.05f, flat = 0.30f, tilt = -0.28f;
    im->r = r;
    im->w = (int)(r * ringOut * 2.0f) + 4;
    im->h = (int)(r * 2.0f) + 4;
    if (im->w > PL_MAXW) im->w = PL_MAXW;
    if (im->h > PL_MAXH) im->h = PL_MAXH;
    float cx = im->w / 2.0f, cy = im->h / 2.0f, ct = cosf(tilt), st = sinf(tilt);
    const float L[3] = { -0.55f, -0.62f, 0.56f };
    for (int y = 0; y < im->h; y++)
        for (int x = 0; x < im->w; x++) {
            float R = 0, G = 0, B = 0, A = 0;
            for (int sy = 0; sy < 2; sy++)
                for (int sx = 0; sx < 2; sx++) {
                    float px = x + 0.25f + sx * 0.5f - cx, py = y + 0.25f + sy * 0.5f - cy;
                    /* ring coordinates (rotate, then undo the flattening) */
                    float u = px * ct + py * st, v = (-px * st + py * ct) / flat;
                    float rr = sqrtf(u * u + v * v) / r;
                    int onRing = rr > ringIn && rr < ringOut && !(rr > 1.66f && rr < 1.73f);
                    float ringA = 0;
                    float rc[3] = { 0, 0, 0 };
                    if (onRing) {
                        float t = (rr - ringIn) / (ringOut - ringIn);
                        float band = 0.55f + 0.45f * sinf(t * 19.0f);
                        ringA = (0.55f + 0.35f * band) * (t < 0.08f ? t / 0.08f : t > 0.9f ? (1 - t) / 0.1f : 1);
                        rc[0] = 0.62f + 0.25f * band, rc[1] = 0.70f + 0.22f * band, rc[2] = 0.95f;
                    }
                    int front = v > 0;
                    float d2 = (px * px + py * py) / (float)(r * r);
                    float pr = 0, pg = 0, pb = 0, pa = 0;
                    if (d2 < 1) {
                        float nx = px / r, ny = py / r, nz = sqrtf(1 - d2);
                        float lit = nx * L[0] + ny * L[1] + nz * L[2];
                        lit = lit < 0 ? 0 : lit;
                        float lat = ny * ct - nx * st;
                        float band = 0.5f + 0.5f * sinf(lat * 9.0f + 0.6f) * 0.6f + 0.2f * sinf(lat * 23.0f);
                        float base[3] = { 0.30f + 0.18f * band, 0.40f + 0.18f * band, 0.82f + 0.10f * band };
                        float sh = 0.16f + 0.92f * lit;
                        float rim = powf(1 - nz, 3.0f) * 0.55f;
                        float spec = powf(lit, 24.0f) * 0.35f;
                        /* ring shadow band across the planet just above the ring line */
                        float rv = (-px * st + py * ct) / r;
                        float shadow = (rv > -0.18f && rv < -0.02f) ? 0.72f : 1.0f;
                        pr = (base[0] * sh * shadow + rim * 0.45f + spec);
                        pg = (base[1] * sh * shadow + rim * 0.60f + spec);
                        pb = (base[2] * sh * shadow + rim * 1.00f + spec);
                        pa = 1;
                    }
                    float cr, cg, cb, ca;
                    if (pa > 0 && !(onRing && front)) {
                        cr = pr, cg = pg, cb = pb, ca = 1;
                    } else if (onRing && (front || pa == 0)) {
                        if (pa > 0) {
                            cr = rc[0] * ringA + pr * (1 - ringA), cg = rc[1] * ringA + pg * (1 - ringA), cb = rc[2] * ringA + pb * (1 - ringA), ca = 1;
                        } else
                            cr = rc[0], cg = rc[1], cb = rc[2], ca = ringA;
                    } else
                        cr = cg = cb = ca = 0;
                    R += cr * ca, G += cg * ca, B += cb * ca, A += ca;
                }
            int i = y * im->w + x;
            if (A <= 0.001f) {
                im->a[i] = 0;
                continue;
            }
            float inv = 1.0f / A;
            int ir = (int)(fminf(R * inv, 1) * 255), ig = (int)(fminf(G * inv, 1) * 255), ib = (int)(fminf(B * inv, 1) * 255);
            im->col[i] = HEXC((ir << 16) | (ig << 8) | ib);
            im->a[i] = (uint8_t)(A / 4.0f * 16 + 0.5f);
        }
}

static void orb(Surf *s, int cx, int cy, int r)
{
    static PlanetImg cache[2];
    PlanetImg *im = cache[0].r == r ? &cache[0] : cache[1].r == r ? &cache[1] : NULL;
    if (!im) {
        im = cache[0].r ? &cache[1] : &cache[0];
        planet_build(im, r);
    }
    int x0 = cx - im->w / 2, y0 = cy - im->h / 2;
    for (int y = 0; y < im->h; y++)
        for (int x = 0; x < im->w; x++) {
            int i = y * im->w + x;
            if (im->a[i]) gfx_pixel_blend(s, x0 + x, y0 + y, im->col[i], im->a[i]);
        }
    audit_obj(x0, y0 + im->h / 2 - r, im->w, 2 * r, "(planet)");
}

static void label(Surf *s, int x, int y, int w, const char *t, int foc)
{
    ui_text_box(s, F_SMALL, x, y, w, 10, t, foc ? C_FOCUS : BL_DIM, AL_C);
}

static void fader(Surf *s, const Cell *k, int foc)
{
    /* label left, value right on one line; a thin track and a small cap 8 px below it */
    int tx = k->x + 4, tw = k->w - 8, ty = k->y + 18, rng = k->mx - k->mn ? k->mx - k->mn : 1;
    gfx_fill(s, tx, ty - 1, tw, 3, HEXC(0x141A44));
    gfx_fill(s, tx, ty - 1, (k->v - k->mn) * tw / rng, 3, foc ? C_FOCUS : HEXC(0x6E95F0));
    int hx = tx + (k->v - k->mn) * (tw - 8) / rng;
    gfx_fill(s, hx - 1, ty - 6, 10, 13, foc ? C_FOCUS : BL_EDGE);
    gfx_fill(s, hx, ty - 5, 8, 11, HEXC(0xD9DEEA));
    gfx_hline(s, hx + 1, ty, 6, HEXC(0x5A6280));
    audit_obj(hx - 1, ty - 6, 10, 13, "(fader)");
    ui_text_box(s, F_SMALL, k->x + 2, k->y - 2, k->w / 2 - 2, 10, k->label, foc ? C_FOCUS : BL_DIM, AL_L);
    ui_text_box(s, F_SMALL, k->x + k->w / 2, k->y - 2, k->w / 2 - 2, 10, k->val, foc ? C_FOCUS : BL_TXT, AL_R);
}

static void btn(Surf *s, const Cell *k, int foc)
{
    gfx_fill(s, k->x, k->y, k->w, k->h, foc ? C_FOCUS : BL_EDGE);
    if (k->on) gfx_grad(s, k->x + 1, k->y + 1, k->w - 2, k->h - 2, HEXC(0xBFD4FF), HEXC(0x7FA2F0));
    else gfx_grad(s, k->x + 1, k->y + 1, k->w - 2, k->h - 2, HEXC(0xE6E9F0), HEXC(0xA7AEBF));
    ui_text_box(s, F_SMALL, k->x + 1, k->y, k->w - 2, k->h, k->label, BL_EDGE, AL_C);
}

static void minitab(Surf *s, const Cell *k, int foc)
{
    gfx_fill(s, k->x, k->y, k->w, k->h, foc ? C_FOCUS : k->on ? HEXC(0x4E68C8) : HEXC(0x1B2252));
    gfx_fill(s, k->x + 1, k->y + 1, k->w - 2, k->h - 2, k->on ? HEXC(0x4E68C8) : HEXC(0x1B2252));
    ui_text_box(s, F_SMALL, k->x, k->y, k->w, k->h, k->label, k->on ? BL_TXT : BL_DIM, AL_C);
}

/* flat panel under the screen with a small centred title, same look as the side columns */
static void tone_panel(Surf *s, const char *title)
{
    gfx_fill(s, SX, TP_Y, SW, TP_H, BL_EDGE);
    gfx_fill(s, SX + 1, TP_Y + 1, SW - 2, TP_H - 2, HEXC(0x2B3B84));
    gfx_hline(s, SX + 1, TP_Y + 1, SW - 2, HEXC(0x4A5FB4));
    audit_panel(SX, TP_Y, SW, TP_H, "tone panel");
    ui_text_box(s, F_SMALL, SX + 4, TP_Y + 3, SW - 8, 10, title, BL_DIM, AL_C);
}

static void layer_bar(Surf *s, int x, int y, int w, int lvl)
{
    gfx_fill(s, x, y, w, 4, HEXC(0x1A2250));
    if (lvl) gfx_fill(s, x, y, lvl * w / 100, 4, BL_HI);
    audit_obj(x, y, w, 4, "(bar)");
}

static void column(Surf *s, int x)
{
    gfx_fill(s, x, CY, CW, QB - 4 - CY, BL_EDGE);
    gfx_fill(s, x + 1, CY + 1, CW - 2, QB - 6 - CY, HEXC(0x2B3B84));
    gfx_hline(s, x + 1, CY + 1, CW - 2, HEXC(0x4A5FB4));
    audit_border(x, CY, CW, QB - 4 - CY, 0, "quad column");
    audit_panel(x, CY, CW, QB - 4 - CY, "column");
}

void quad_draw(App *a, Surf *s)
{
    Channel *ch = &a->proj.ch[a->sel];
    const uint8_t *q = quad_params(ch);
    Cell c[24];
    int n = build(a, c);
    if (s_sel >= n) s_sel = n - 1;
    audit_overlay(QW_X, QW_Y, QW_W, QW_H);
    gfx_fill(s, QW_X, QW_Y, QW_W, QW_H, HEXC(0x0D1128));
    gfx_fill(s, QW_X + 1, QW_Y + 1, QW_W - 2, QW_H - 2, HEXC(0x34479A));
    audit_border(QW_X, QW_Y, QW_W, QW_H, 0, "quad window");
    /* header: subtitle | centred title | orb mark */
    gfx_grad(s, QW_X + 1, QW_Y + 1, QW_W - 2, 38, HEXC(0x1B2148), HEXC(0x29336C));
    gfx_hline(s, QW_X + 1, QW_Y + 39, QW_W - 2, HEXC(0x5D72C2));
    ui_text_box(s, F_BODY, SX, QW_Y + 2, SW, 15, "Q U A D R O S P H E R E", BL_TXT, AL_C);
    int pr = q[QG_PRESET];
    int bx = GW / 2 - 98, bw = 196;
    gfx_round_aa(s, bx, QW_Y + 19, bw, 16, 3, s_sel < 2 ? C_FOCUS : HEXC(0x5D72C2));
    gfx_round_aa(s, bx + 1, QW_Y + 20, bw - 2, 14, 3, HEXC(0x0E1330));
    char t[48];
    snprintf(t, sizeof(t), "%s%s", quad_preset_name(pr), s_pending ? " *" : "");
    ui_text_box(s, F_SMALL, bx + 20, QW_Y + 20, bw - 40, 14, ui_fit(F_SMALL, t, bw - 42), BL_TXT, AL_C);
    for (int i = 0; i < 2; i++) {
        const Cell *k = &c[i];
        gfx_tri(s, k->x + 6, k->y + 4, 4, 7, i ? 0 : 1, s_sel == i ? C_FOCUS : BL_HI);
        audit_obj(k->x + 6, k->y + 4, 4, 7, "(arrow)");
    }
    for (int i = 2; i < 7; i++) {
        const Cell *k = &c[i];
        gfx_fill(s, k->x, k->y, k->w, k->h, s_sel == i ? C_FOCUS : HEXC(0x10163A));
        gfx_fill(s, k->x + 1, k->y + 1, k->w - 2, k->h - 2, k->on ? HEXC(0x9DBBFF) : HEXC(0x26306C));
        ui_text_box(s, F_SMALL, k->x + 1, k->y, k->w - 2, k->h, k->label, k->on ? HEXC(0x10163A) : HEXC(0xC5CEF2), AL_C);
        int lit = i == 2 ? s_page == 0 : q[quad_layer_off(i - 3, QL_LVL)] != 0;
        gfx_fill(s, k->x + 8, k->y + k->h + 2, k->w - 16, 2, lit ? BL_GOLD : HEXC(0x3A4380));
        audit_obj(k->x + 8, k->y + k->h + 2, k->w - 16, 2, "(tab led)");
    }
    column(s, LX);
    column(s, RX);
    pk_screen(s, SX, CY, SW, SH, PK_BLUE);
    if (s_page == 0) {
        if (s_view == 0) {
            /* the sound itself: all four layers summed, with each layer as a faint trace behind */
            int wx = SX + 8, ww = SW - 104, mid = CY + 18 + (SH - 22) / 2, amp = (SH - 22) / 2 - 4;
            for (int i = 1; i < 4; i++) gfx_vline(s, wx + i * ww / 4, CY + 18, SH - 22, HEXC(0x18205A));
            gfx_hline(s, wx, mid, ww, HEXC(0x18205A));
            static int16_t lw[QUAD_LAYERS][160], ys[160];
            static int32_t sum[160];
            int m = ww > 160 ? 160 : ww, tot = 0;
            memset(sum, 0, sizeof(sum));
            for (int L = 0; L < QUAD_LAYERS; L++) {
                int lv = q[quad_layer_off(L, QL_LVL)];
                /* noise layers ("Air") would only scribble over the shape, so they're left out */
                if (!lv || !strcmp(quad_src_name(q[quad_layer_off(L, QL_SRC)]), "Air")) continue;
                quad_layer_view(ch, L, lw[L], m);
                tot += lv;
                for (int i = 0; i < m; i++) sum[i] += lw[L][i] * lv / 100;
            }
            int32_t pk = 1;
            for (int i = 0; i < m; i++) pk = abs(sum[i]) > pk ? abs(sum[i]) : pk;
            for (int i = 0; i < m; i++) {
                int32_t a3 = (sum[i > 0 ? i - 1 : i] + 2 * sum[i] + sum[i < m - 1 ? i + 1 : i]) / 4;
                ys[i] = (int16_t)(mid - (int64_t)a3 * amp / pk);
            }
            if (tot) pk_poly(s, ys, m, wx, mid, HEXC(0xDDE8FF), HEXC(0x4D7BFF), 4);
            orb(s, SX + SW - 46, CY + 18 + (SH - 22) / 2, 19);
        } else {
            for (int L = 0; L < QUAD_LAYERS; L++) {
                int ly = CY + 22 + L * 21, lv = q[quad_layer_off(L, QL_LVL)];
                gfx_fill(s, SX + 8, ly, SW - 16, 18, L & 1 ? HEXC(0x121840) : HEXC(0x151C4A));
                char ln[3] = { (char)('A' + L), 0, 0 };
                ui_text_box(s, F_SMALL, SX + 12, ly + 3, 10, 12, ln, lv ? BL_GOLD : BL_DIM, AL_C);
                ui_text_box(s, F_SMALL, SX + 28, ly + 3, 96, 12, quad_src_name(q[quad_layer_off(L, QL_SRC)]), lv ? BL_TXT : BL_DIM, AL_L);
                layer_bar(s, SX + 128, ly + 7, SW - 172, lv);
                snprintf(t, sizeof(t), lv ? "%d%%" : "off", lv);
                ui_text_box(s, F_SMALL, SX + SW - 42, ly + 3, 32, 12, t, lv ? BL_HI : BL_DIM, AL_R);
            }
        }
        label(s, LX + 6, R1 + 17, CW - 12, "MODE", s_sel < n && c[s_sel].id == Q_MODE);
        /* envelope shape for the mode, drawn instead of words */
        int m = q[QG_MODE] < QM_COUNT ? q[QG_MODE] : 0;
        int ex = RX + 6, ew = CW - 12, ey = R2 + 4, eh = 24;
        pk_screen(s, ex, ey, ew, eh, PK_BLUE);
        static const float shp[QM_COUNT][4] = { { 0.30f, 0.15f, 1.00f, 0.30f }, { 0.04f, 0.45f, 0.35f, 0.20f },
            { 0.02f, 0.70f, 0.00f, 0.25f }, { 0.02f, 0.22f, 0.00f, 0.10f } };
        static int16_t ev[120];
        int en = ew - 8 > 120 ? 120 : ew - 8, base = ey + eh - 4, top = ey + 4;
        float A = shp[m][0], D = shp[m][1], S = shp[m][2], Rl = shp[m][3], hold = 1 - A - D - Rl;
        if (hold < 0.1f) hold = 0.1f;
        for (int i = 0; i < en; i++) {
            float t2 = (float)i / (en - 1) * (A + D + hold + Rl), y;
            if (t2 < A) y = t2 / A;
            else if (t2 < A + D) y = 1 - (1 - S) * (t2 - A) / D;
            else if (t2 < A + D + hold) y = S;
            else y = S * (1 - (t2 - A - D - hold) / Rl);
            ev[i] = (int16_t)(base - y * (base - top));
        }
        pk_poly(s, ev, en, ex + 4, base, BL_HI, HEXC(0x4D7BFF), 4);
        label(s, RX + 6, R2 + 31, CW - 12, s_pending ? "UPDATING" : "ENVELOPE", 0);
        label(s, RX + 6, R1 + 17, CW - 12, "PREVIEW", s_sel < n && c[s_sel].id == Q_PLAY);
        tone_panel(s, "MASTER TONE");
        int hw = (CW - 12) / 2;
        label(s, RX + 6, R3 - 2, hw - 2, "MUTE", s_sel < n && c[s_sel].id == Q_MUTE);
        label(s, RX + 8 + hw, R3 - 2, hw - 2, "SOLO", s_sel < n && c[s_sel].id == Q_SOLO);
    } else {
        int L = s_page - 1;
        for (int i = 1; i < 8; i++) gfx_vline(s, SX + i * SW / 8, CY + 16, SH - 17, HEXC(0x18205A));
        gfx_hline(s, SX + 1, CY + 16 + (SH - 17) / 2, SW - 2, HEXC(0x18205A));
        gfx_fill(s, SX + 1, CY + 1, SW - 2, 14, HEXC(0x1B2252));
        snprintf(t, sizeof(t), "LAYER %c", 'A' + L);
        ui_text_box(s, F_SMALL, SX + 6, CY + 2, 70, 12, t, BL_GOLD, AL_L);
        ui_text_box(s, F_SMALL, SX + 76, CY + 2, SW - 152, 12, quad_src_name(q[quad_layer_off(L, QL_SRC)]), BL_TXT, AL_C);
        snprintf(t, sizeof(t), "frame %d/8", q[quad_layer_off(L, QL_POS)] + 1);
        ui_text_box(s, F_SMALL, SX + SW - 76, CY + 2, 70, 12, t, BL_DIM, AL_R);
        static int16_t wv[300], ys[300];
        int m = SW - 8, mid = CY + 16 + (SH - 17) / 2, amp = (SH - 17) / 2 - 6;
        quad_layer_view(ch, L, wv, m);
        int lv = q[quad_layer_off(L, QL_LVL)];
        for (int i = 0; i < m; i++) ys[i] = (int16_t)(mid - wv[i] * amp / 32768);
        pk_poly(s, ys, m, SX + 4, mid, lv ? HEXC(0xDDE8FF) : HEXC(0x56619A), lv ? HEXC(0x4D7BFF) : 0, 4);
        tone_panel(s, "LAYER MIX");
        int cw = (SW - 16) / 4;
        for (int k = 0; k < QUAD_LAYERS; k++) {
            int cx = SX + 8 + k * cw, cy2 = TP_Y + 17, lv2 = q[quad_layer_off(k, QL_LVL)];
            gfx_fill(s, cx + 2, cy2, cw - 4, 27, k == L ? HEXC(0x8EC0FF) : BL_EDGE);
            gfx_fill(s, cx + 3, cy2 + 1, cw - 6, 25, k == L ? HEXC(0x34468E) : HEXC(0x1E275E));
            char ln[3] = { (char)('A' + k), 0, 0 };
            ui_text_box(s, F_SMALL, cx + 3, cy2 + 2, cw - 6, 11, ln, lv2 ? BL_GOLD : BL_DIM, AL_C);
            layer_bar(s, cx + 8, cy2 + 17, cw - 16, lv2);
        }
        label(s, LX + 6, R1 + 17, CW - 12, "SOURCE", s_sel < n && c[s_sel].id == Q_SRC);
        label(s, LX + 6, R2 + 31, (CW - 12) / 2 - 2, "OCTAVE", s_sel < n && c[s_sel].id == Q_OCT);
        label(s, LX + 8 + (CW - 12) / 2, R2 + 31, (CW - 12) / 2 - 2, "SEMI", s_sel < n && c[s_sel].id == Q_SEMI);
        label(s, RX + 6, R1 + 17, CW - 12, "PREVIEW", s_sel < n && c[s_sel].id == Q_PLAY);
    }
    for (int i = 7; i < n; i++) {
        const Cell *k = &c[i];
        int foc = i == s_sel;
        if (k->id == Q_BRIGHT || k->id == Q_NOISE || k->id == Q_VOL || k->id == Q_POS || k->id == Q_DEC) fader(s, k, foc);
        else if (k->id == Q_VIEW0 || k->id == Q_VIEW1) minitab(s, k, foc);
        else if (k->kind == CK_KNOB) pk_kcell(s, k, foc, PK_BLUE, 0);
        else if (k->kind == CK_WIDE) pk_select(s, k, foc, PK_BLUE);
        else btn(s, k, foc);
    }
}

static void rerender(App *a)
{
    app_status(a, "Rendering Quadrosphere...");
    ui_frame_present(a);
    if (audio_draw_update(a->sel)) app_status(a, "Quadrosphere updated");
    else app_status(a, "Not enough memory to render");
    s_pending = 0;
}

static void set(App *a, int id, int v)
{
    uint8_t *q = quad_params(&a->proj.ch[a->sel]);
    int L = s_page > 0 ? s_page - 1 : 0;
    switch (id) {
    case Q_MODE: q[QG_MODE] = (uint8_t)clampi(v, 0, QM_COUNT - 1); break;
    case Q_SRC: q[quad_layer_off(L, QL_SRC)] = (uint8_t)clampi(v, 0, quad_src_count() - 1); break;
    case Q_POS: q[quad_layer_off(L, QL_POS)] = (uint8_t)clampi(v, 0, 7); break;
    case Q_OCT: q[quad_layer_off(L, QL_OCT)] = (uint8_t)(clampi(v, -2, 2) + 2); break;
    case Q_SEMI: q[quad_layer_off(L, QL_SEMI)] = (uint8_t)(clampi(v, -12, 12) + 12); break;
    case Q_DET: q[quad_layer_off(L, QL_DET)] = (uint8_t)clampi(v, 0, 100); break;
    case Q_LVL: q[quad_layer_off(L, QL_LVL)] = (uint8_t)clampi(v, 0, 100); break;
    case Q_DEC: q[quad_layer_off(L, QL_DEC)] = (uint8_t)clampi(v, 0, 100); break;
    case Q_MOTION: q[QG_MOTION] = (uint8_t)clampi(v, 0, 100); break;
    case Q_LOFI: q[QG_LOFI] = (uint8_t)clampi(v, 0, 100); break;
    case Q_NOISE: q[QG_NOISE] = (uint8_t)clampi(v, 0, 100); break;
    case Q_BRIGHT: q[QG_BRIGHT] = (uint8_t)clampi(v, 0, 100); break;
    case Q_VOL: a->proj.ch[a->sel].vol = (uint8_t)clampi(v, 0, 127); return;
    default: return;
    }
    s_pending = 1;
    s_idle = 0;
}

void quad_input(App *a, In *in)
{
    Channel *ch = &a->proj.ch[a->sel];
    if (ch->type != CH_QUAD) {
        a->overlay = OV_NONE;
        return;
    }
    Cell c[24];
    int n = build(a, c);
    if (in->down & BT_CIR) {
        if (s_pending) rerender(a);
        a->overlay = OV_CHAN;
        return;
    }
    if (in->down & BT_TRI) {
        s_page = (s_page + 1) % (QUAD_LAYERS + 1);
        s_sel = first_content();
        return;
    }
    In nav = *in;
    if (in->L || in->R) nav.rep = 0;
    s_sel = cells_nav(c, n, s_sel, &nav);
    Cell *k = &c[s_sel];
    int d = ui_knob_delta(in, k->mn, k->mx);
    if (d && (k->kind == CK_KNOB || k->kind == CK_WIDE)) {
        if (!s_pending && k->id != Q_VOL) hist_push(a);
        set(a, k->id, k->v + d);
    } else if (s_pending && ++s_idle == 40) rerender(a);
    if (!(in->down & BT_CRO)) return;
    switch (k->id) {
    case Q_TABM: s_page = 0; break;
    case Q_VIEW0: s_view = 0; break;
    case Q_VIEW1: s_view = 1; break;
    case Q_MUTE: hist_push(a), ch->mute ^= 1; break;
    case Q_SOLO: hist_push(a), ch->solo ^= 1; break;
    case Q_OCT: case Q_SEMI: case Q_POS: break;
    case Q_TAB0: case Q_TAB1: case Q_TAB2: case Q_TAB3: s_page = k->id - Q_TAB0 + 1; break;
    case Q_SRC:
        if (!s_pending) hist_push(a);
        set(a, Q_SRC, k->v >= k->mx ? 0 : k->v + 1);
        break;
    case Q_MODE:
        hist_push(a);
        set(a, Q_MODE, (k->v + 1) % QM_COUNT);
        rerender(a);
        break;
    case Q_PREV:
    case Q_NEXT: {
        hist_push(a);
        int cnt = quad_preset_count(), cur = quad_params(ch)[QG_PRESET];
        int i = (cur + (k->id == Q_NEXT ? 1 : cnt - 1)) % cnt;
        app_lock();
        quad_apply_preset(ch, i);
        app_unlock();
        rerender(a);
        app_status(a, quad_preset_name(i));
        if (!a->tr.playing) audio_trigger(a->sel, 0);
        break;
    }
    default:
        if (s_pending) rerender(a);
        if (!a->tr.playing) audio_trigger(a->sel, 0);
        break;
    }
}

int quad_touch(App *a, In *in)
{
    Cell c[24];
    int n = build(a, c);
    static int drag = -1, v0;
    if (in->tUp) {
        drag = -1;
        return 1;
    }
    if (in->tDown) {
        if (in->tx < QW_X || in->tx >= QW_X + QW_W || in->ty < QW_Y || in->ty >= QW_Y + QW_H) {
            if (s_pending) rerender(a);
            a->overlay = OV_CHAN;
            return 1;
        }
        int i = cells_hit(c, n, in->tx, in->ty);
        if (i < 0) return 1;
        s_sel = i;
        if (c[i].kind == CK_KNOB) {
            drag = i, v0 = c[i].v;
            if (!s_pending) hist_push(a);
            return 1;
        }
        In f;
        memset(&f, 0, sizeof(f));
        f.down = BT_CRO;
        quad_input(a, &f);
        return 1;
    }
    if (drag >= 0 && drag < n && c[drag].kind == CK_KNOB) {
        int range = c[drag].mx - c[drag].mn;
        set(a, c[drag].id, v0 + (in->tsy - in->ty) * range / 80);
    }
    return 1;
}
