#include <stdio.h>
#include <string.h>
#include "pfl.h"
#include "app.h"
#include "audio_ds.h"
#include "quad.h"
#include "plugskin.h"
#include <math.h>

#define QW_X 2
#define QW_Y (TB_H + 2)
#define QW_W (GW - 4)
#define QW_H (GH - HINT_H - TB_H - 4)
#define QB (QW_Y + QW_H)
/* three columns, Omnisphere-style: controls | screen | controls */
#define CY 84
#define LX 8
#define CW 104
#define SX (LX + CW + 6)
#define SW (GW - 2 * SX)
#define RX (SX + SW + 6)
#define SH 112
#define R1 94  /* row 1: selector boxes / buttons */
#define R2 132 /* row 2: knob cells (knob centre R2 + 20) */
#define R3 210 /* row 3: sliders / boxes level with the master tone row */

enum { Q_MODE = 1, Q_TABM, Q_TAB0, Q_TAB1, Q_TAB2, Q_TAB3, Q_SRC, Q_POS, Q_OCT, Q_SEMI, Q_DET, Q_LVL, Q_DEC, Q_MOTION, Q_LOFI, Q_NOISE,
    Q_BRIGHT, Q_PREV, Q_NEXT, Q_PLAY, Q_VIEW0, Q_VIEW1, Q_VOL, Q_MUTE, Q_SOLO };

static int s_page, s_sel, s_pending, s_idle, s_view = 1;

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
    cell(c, &n, CK_BTN, Q_PREV, "<", GW / 2 - 96, QW_Y + 19, 16, 15);
    cell(c, &n, CK_BTN, Q_NEXT, ">", GW / 2 + 80, QW_Y + 19, 16, 15);
    static const char *tabs[5] = { "MAIN", "A", "B", "C", "D" };
    int tw = 34, tx = GW / 2 - (5 * tw + 4 * 4) / 2;
    for (int i = 0; i < 5; i++) {
        Cell *k = cell(c, &n, CK_BTN, i ? Q_TAB0 + i - 1 : Q_TABM, tabs[i], tx + i * (tw + 4), QW_Y + 39, tw, 13);
        k->on = s_page == i;
    }
    Cell *k;
    int hw = (CW - 12) / 2; /* half-width box inside a column */
    if (s_page == 0) {
        k = box(c, &n, Q_MODE, "MODE", q[QG_MODE], 0, QM_COUNT - 1, LX + 6, R1, CW - 12);
        snprintf(k->val, sizeof(k->val), "%s", quad_mode_name(q[QG_MODE]));
        cell(c, &n, CK_BTN, Q_PLAY, "PLAY C4", RX + 6, R1, CW - 12, 16);
        cell(c, &n, CK_BTN, Q_VIEW0, "NOTES", SX + SW / 2 - 56, CY + 4, 54, 11)->on = s_view == 0;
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
        cell(c, &n, CK_BTN, Q_MUTE, "M", RX + 6, R3 + 12, hw - 3, 16)->on = ch->mute;
        cell(c, &n, CK_BTN, Q_SOLO, "S", RX + 9 + hw, R3 + 12, hw - 3, 16)->on = ch->solo;
        return n;
    }
    int L = s_page - 1;
    k = box(c, &n, Q_SRC, "SOURCE", q[quad_layer_off(L, QL_SRC)], 0, quad_src_count() - 1, LX + 6, R1, CW - 12);
    snprintf(k->val, sizeof(k->val), "%s", quad_src_name(k->v));
    cell(c, &n, CK_BTN, Q_PLAY, "PLAY C4", RX + 6, R1, CW - 12, 16);
    k = box(c, &n, Q_OCT, "OCTAVE", q[quad_layer_off(L, QL_OCT)] - 2, -2, 2, LX + 6, R2 + 13, hw - 2);
    snprintf(k->val, sizeof(k->val), "%+d", k->v);
    k = box(c, &n, Q_SEMI, "SEMI", q[quad_layer_off(L, QL_SEMI)] - 12, -12, 12, LX + 8 + hw, R2 + 13, hw - 2);
    snprintf(k->val, sizeof(k->val), "%+d", k->v);
    k = knob(c, &n, Q_LVL, "LEVEL", q[quad_layer_off(L, QL_LVL)], 0, 100, 0, RX + 6, R2, hw);
    snprintf(k->val, sizeof(k->val), k->v ? "%d%%" : "off", k->v);
    k = knob(c, &n, Q_DET, "DETUNE", q[quad_layer_off(L, QL_DET)], 0, 100, 0, RX + 6 + hw, R2, hw);
    snprintf(k->val, sizeof(k->val), "%d%%", k->v);
    k = box(c, &n, Q_POS, "FRAME", q[quad_layer_off(L, QL_POS)], 0, 7, LX + 6, R3 + 10, CW - 12);
    snprintf(k->val, sizeof(k->val), "%d / 8", k->v + 1);
    k = knob(c, &n, Q_DEC, "DECAY", q[quad_layer_off(L, QL_DEC)], 0, 100, 0, RX + 6, R3 - 2, CW - 12);
    snprintf(k->val, sizeof(k->val), q[QG_MODE] == QM_PAD ? "hold" : "%d%%", k->v);
    return n;
}

/* ---------- drawing ---------- */

#define BL_TXT HEXC(0xE8ECFA)
#define BL_DIM HEXC(0xA9B4E2)
#define BL_HI HEXC(0x8EC0FF)
#define BL_GOLD HEXC(0xF2C94C)
#define BL_EDGE HEXC(0x141A3A)

static void orb(Surf *s, int cx, int cy, int r)
{
    for (int i = r; i > 0; i--) {
        int t = (r - i) * 16 / r;
        int o = (r - i) / 3;
        gfx_disc(s, cx - o, cy - o, i, gfx_mix(HEXC(0x141C4A), HEXC(0xB9CCFF), t));
    }
    for (int k = 0; k < 90; k++) {
        float a = k * 0.0698f;
        gfx_pixel_blend(s, cx + (int)(cosf(a) * (r + 6)), cy + (int)(sinf(a) * (r + 6) * 0.32f), BL_HI, 9);
    }
    audit_obj(cx - r - 6, cy - r, 2 * r + 13, 2 * r + 1, "(orb)");
}

static void label(Surf *s, int x, int y, int w, const char *t, int foc)
{
    ui_text_box(s, F_SMALL, x, y, w, 10, t, foc ? C_FOCUS : BL_DIM, AL_C);
}

static void fader(Surf *s, const Cell *k, int foc)
{
    int tx = k->x + 4, tw = k->w - 8, ty = k->y + 18, rng = k->mx - k->mn ? k->mx - k->mn : 1;
    gfx_fill(s, tx, ty - 1, tw, 4, HEXC(0x10163A));
    gfx_fill(s, tx, ty, (k->v - k->mn) * tw / rng, 2, BL_HI);
    int hx = tx + (k->v - k->mn) * (tw - 8) / rng;
    gfx_fill(s, hx - 1, ty - 7, 10, 16, BL_EDGE);
    gfx_grad(s, hx, ty - 6, 8, 14, HEXC(0xE6E9F0), HEXC(0x9AA2B4));
    gfx_hline(s, hx + 1, ty + 1, 6, HEXC(0x2A3060));
    audit_obj(hx - 1, ty - 7, 10, 16, "(fader)");
    ui_text_box(s, F_SMALL, k->x, k->y - 2, k->w / 2, 10, k->label, foc ? C_FOCUS : BL_TXT, AL_L);
    ui_text_box(s, F_SMALL, k->x + k->w / 2, k->y - 2, k->w / 2, 10, k->val, BL_HI, AL_R);
    if (foc) ui_focus(s, k->x - 2, k->y - 4, k->w + 4, k->h + 4);
}

static void btn(Surf *s, const Cell *k, int foc)
{
    gfx_fill(s, k->x, k->y, k->w, k->h, BL_EDGE);
    if (k->on) gfx_grad(s, k->x + 1, k->y + 1, k->w - 2, k->h - 2, HEXC(0xBFD4FF), HEXC(0x7FA2F0));
    else gfx_grad(s, k->x + 1, k->y + 1, k->w - 2, k->h - 2, HEXC(0xE6E9F0), HEXC(0xA7AEBF));
    ui_text_box(s, F_SMALL, k->x + 1, k->y, k->w - 2, k->h, k->label, BL_EDGE, AL_C);
    if (foc) ui_focus(s, k->x - 2, k->y - 2, k->w + 4, k->h + 4);
}

static void minitab(Surf *s, const Cell *k, int foc)
{
    gfx_fill(s, k->x, k->y, k->w, k->h, k->on ? HEXC(0x4E68C8) : HEXC(0x1B2252));
    ui_text_box(s, F_SMALL, k->x, k->y, k->w, k->h, k->label, k->on ? BL_TXT : BL_DIM, AL_C);
    if (foc) ui_focus(s, k->x - 1, k->y - 1, k->w + 2, k->h + 2);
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
    gfx_grad(s, x + 1, CY + 1, CW - 2, QB - 6 - CY, HEXC(0x34468E), HEXC(0x26346F));
    gfx_hline(s, x + 1, CY + 1, CW - 2, HEXC(0x5D72C2));
    audit_border(x, CY, CW, QB - 4 - CY, 0, "quad column");
}

static const char *group_note(const char *g)
{
    static const struct { const char *g, *t; } k[] = { { "Pads + Strings", "Lush bed for chords and drones." },
        { "Synth Long", "Slow, moving tones. Hold them." }, { "Synth Poly", "Polyphonic synth for chords." },
        { "Synth Short", "Tight plucks for fast parts." }, { "Synth Bass", "Low end. Play single notes." },
        { "Keyboards", "Electric keys and pianos." }, { "Bells + Vibes", "Bright bells. Play sparsely." },
        { "Organs", "Tonewheel to cathedral pipes." }, { "Human Voices", "Choirs and breathy vowels." },
        { "Textures", "Evolving beds for mood." }, { "String Machines", "Vintage ensemble strings." },
        { "Retro Land", "Worn tape and dusty gear." }, { "Hits + Bits", "Stabs and one-shot accents." } };
    for (size_t i = 0; i < sizeof(k) / sizeof(k[0]); i++)
        if (!strcmp(k[i].g, g)) return k[i].t;
    return "Four layers, one patch.";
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
    gfx_grad(s, QW_X + 1, QW_Y + 1, QW_W - 2, QW_H - 2, HEXC(0x4257AC), HEXC(0x26346F));
    audit_border(QW_X, QW_Y, QW_W, QW_H, 0, "quad window");
    /* header: subtitle | centred title | orb mark */
    gfx_grad(s, QW_X + 1, QW_Y + 1, QW_W - 2, 36, HEXC(0x1B2148), HEXC(0x29336C));
    gfx_hline(s, QW_X + 1, QW_Y + 37, QW_W - 2, HEXC(0x5D72C2));
    ui_text_box(s, F_SMALL, LX, QW_Y + 3, CW, 11, "4-LAYER SYNTH", BL_DIM, AL_L);
    ui_text_box(s, F_BODY, SX, QW_Y + 1, SW, 15, "Q U A D R O S P H E R E", BL_TXT, AL_C);
    orb(s, RX + CW - 14, QW_Y + 18, 9);
    int pr = q[QG_PRESET];
    int bx = GW / 2 - 98, bw = 196;
    gfx_round_aa(s, bx, QW_Y + 18, bw, 17, 3, HEXC(0x5D72C2));
    gfx_round_aa(s, bx + 1, QW_Y + 19, bw - 2, 15, 3, HEXC(0x0E1330));
    char t[48];
    snprintf(t, sizeof(t), "%s%s", quad_preset_name(pr), s_pending ? " *" : "");
    ui_text_box(s, F_SMALL, bx + 20, QW_Y + 19, bw - 40, 15, ui_fit(F_SMALL, t, bw - 42), BL_TXT, AL_C);
    for (int i = 0; i < 2; i++) {
        const Cell *k = &c[i];
        gfx_tri(s, k->x + 6, k->y + 4, 4, 7, i ? 0 : 1, s_sel == i ? C_FOCUS : BL_HI);
        audit_obj(k->x + 6, k->y + 4, 4, 7, "(arrow)");
        if (s_sel == i) ui_focus(s, k->x, k->y, k->w, k->h);
    }
    for (int i = 2; i < 7; i++) {
        const Cell *k = &c[i];
        gfx_fill(s, k->x, k->y, k->w, k->h, HEXC(0x10163A));
        gfx_fill(s, k->x + 1, k->y + 1, k->w - 2, k->h - 2, k->on ? HEXC(0x9DBBFF) : HEXC(0x26306C));
        ui_text_box(s, F_SMALL, k->x + 1, k->y, k->w - 2, k->h, k->label, k->on ? HEXC(0x10163A) : HEXC(0xC5CEF2), AL_C);
        int lit = i == 2 ? s_page == 0 : q[quad_layer_off(i - 3, QL_LVL)] != 0;
        gfx_fill(s, k->x + 8, k->y + k->h + 2, k->w - 16, 2, lit ? BL_GOLD : HEXC(0x3A4380));
        audit_obj(k->x + 8, k->y + k->h + 2, k->w - 16, 2, "(tab led)");
        if (s_sel == i) ui_focus(s, k->x - 1, k->y - 1, k->w + 2, k->h + 2);
    }
    column(s, LX);
    column(s, RX);
    pk_screen(s, SX, CY, SW, SH, PK_BLUE);
    if (s_page == 0) {
        if (s_view == 0) {
            ui_text_box(s, F_BODY, SX + 6, CY + 20, SW - 70, 14, ui_fit(F_BODY, quad_preset_name(pr), SW - 72), BL_TXT, AL_C);
            ui_text_box(s, F_SMALL, SX + 6, CY + 36, SW - 70, 11, quad_preset_group(pr), BL_HI, AL_C);
            ui_text_box(s, F_SMALL, SX + 6, CY + 48, SW - 70, 11, "Quadrosphere factory patch", BL_DIM, AL_C);
            orb(s, SX + SW - 34, CY + 40, 18);
            gfx_hline(s, SX + 10, CY + 70, SW - 20, HEXC(0x2A3A80));
            ui_text_box(s, F_SMALL, SX + 10, CY + 74, SW - 20, 11, group_note(quad_preset_group(pr)), BL_TXT, AL_C);
            snprintf(t, sizeof(t), "%s mode  -  motion %d%%  -  lofi %d%%", quad_mode_name(q[QG_MODE]), q[QG_MOTION], q[QG_LOFI]);
            ui_text_box(s, F_SMALL, SX + 10, CY + 88, SW - 20, 11, ui_fit(F_SMALL, t, SW - 22), BL_DIM, AL_C);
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
        label(s, LX + 6, R1 + 16, CW - 12, "MODE", s_sel < n && c[s_sel].id == Q_MODE);
        static const char *const help[QM_COUNT][2] = { { "Loops while", "the note is held" }, { "Decays like", "electric keys" },
            { "Rings out", "like a bell" }, { "Short and", "snappy" } };
        int m = q[QG_MODE] < QM_COUNT ? q[QG_MODE] : 0;
        int on = 0;
        for (int L = 0; L < QUAD_LAYERS; L++) on += q[quad_layer_off(L, QL_LVL)] != 0;
        pk_screen(s, RX + 6, R2 + 6, CW - 12, 30, PK_BLUE);
        ui_text_box(s, F_SMALL, RX + 6, R2 + 8, CW - 12, 12, help[m][0], BL_TXT, AL_C);
        ui_text_box(s, F_SMALL, RX + 6, R2 + 21, CW - 12, 12, help[m][1], BL_TXT, AL_C);
        snprintf(t, sizeof(t), "%d of 4 layers on", on);
        label(s, RX + 6, R2 + 39, CW - 12, s_pending ? "updating..." : t, 0);
        ui_text_box(s, F_SMALL, SX, CY + SH + 2, SW, 10, "MASTER TONE", BL_DIM, AL_C);
        int hw = (CW - 12) / 2;
        label(s, RX + 6, R3, hw - 3, "MUTE", 0);
        label(s, RX + 9 + hw, R3, hw - 3, "SOLO", 0);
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
        ui_text_box(s, F_SMALL, SX, CY + SH + 2, SW, 10, "LAYER MIX", BL_DIM, AL_C);
        int cw = (SW - 16) / 4;
        for (int k = 0; k < QUAD_LAYERS; k++) {
            int cx = SX + 8 + k * cw, cy2 = R3 + 4, lv2 = q[quad_layer_off(k, QL_LVL)];
            gfx_fill(s, cx + 2, cy2, cw - 4, 30, k == L ? HEXC(0x8EC0FF) : BL_EDGE);
            gfx_fill(s, cx + 3, cy2 + 1, cw - 6, 28, k == L ? HEXC(0x34468E) : HEXC(0x1E275E));
            char ln[3] = { (char)('A' + k), 0, 0 };
            ui_text_box(s, F_SMALL, cx + 3, cy2 + 2, cw - 6, 11, ln, lv2 ? BL_GOLD : BL_DIM, AL_C);
            layer_bar(s, cx + 8, cy2 + 19, cw - 16, lv2);
        }
        label(s, LX + 6, R1 + 16, CW - 12, "SOURCE", s_sel < n && c[s_sel].id == Q_SRC);
        label(s, LX + 6, R2 + 29, (CW - 12) / 2 - 2, "OCTAVE", s_sel < n && c[s_sel].id == Q_OCT);
        label(s, LX + 8 + (CW - 12) / 2, R2 + 29, (CW - 12) / 2 - 2, "SEMI", s_sel < n && c[s_sel].id == Q_SEMI);
        label(s, LX + 6, R3 + 26, CW - 12, "FRAME", s_sel < n && c[s_sel].id == Q_POS);
    }
    for (int i = 7; i < n; i++) {
        const Cell *k = &c[i];
        int foc = i == s_sel;
        if (k->id == Q_BRIGHT || k->id == Q_NOISE || k->id == Q_VOL) fader(s, k, foc);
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
