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
#define CY 86

enum { Q_MODE = 1, Q_TABM, Q_TAB0, Q_TAB1, Q_TAB2, Q_TAB3, Q_SRC, Q_POS, Q_OCT, Q_SEMI, Q_DET, Q_LVL, Q_DEC, Q_MOTION, Q_LOFI, Q_NOISE,
    Q_BRIGHT, Q_PREV, Q_NEXT, Q_PLAY };

static int s_page, s_sel, s_pending, s_idle;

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

static int build(App *a, Cell *c)
{
    const uint8_t *q = quad_params(&a->proj.ch[a->sel]);
    int n = 0;
    cell(c, &n, CK_BTN, Q_PREV, "<", 146, QW_Y + 18, 16, 15);
    cell(c, &n, CK_BTN, Q_NEXT, ">", 318, QW_Y + 18, 16, 15);
    static const char *tabs[5] = { "MAIN", "A", "B", "C", "D" };
    int tx = GW / 2 - 98;
    for (int i = 0; i < 5; i++) {
        int w = i ? 34 : 44;
        Cell *k = cell(c, &n, CK_BTN, i ? Q_TAB0 + i - 1 : Q_TABM, tabs[i], tx, QW_Y + 40, w, 13);
        k->on = s_page == i;
        tx += w + 4;
    }
    Cell *k;
    if (s_page == 0) {
        k = cell(c, &n, CK_WIDE, Q_MODE, "Mode", 14, CY + 10, 92, 14);
        k->v = q[QG_MODE], k->mx = QM_COUNT - 1;
        snprintf(k->val, sizeof(k->val), "%s", quad_mode_name(q[QG_MODE]));
        k = cell(c, &n, CK_BTN, Q_PLAY, "PLAY C4", 376, CY + 10, 88, 16);
        k = knob(c, &n, Q_MOTION, "MOTION", q[QG_MOTION], 0, 100, 0, 10, CY + 46, 50);
        snprintf(k->val, sizeof(k->val), "%d%%", q[QG_MOTION]);
        k = knob(c, &n, Q_LOFI, "LOFI", q[QG_LOFI], 0, 100, 0, 60, CY + 46, 50);
        snprintf(k->val, sizeof(k->val), q[QG_LOFI] ? "%d%%" : "off", q[QG_LOFI]);
        k = knob(c, &n, Q_BRIGHT, "BRIGHT", q[QG_BRIGHT], 0, 100, 0, 126, CY + 128, 104);
        snprintf(k->val, sizeof(k->val), "%d%%", q[QG_BRIGHT]);
        k->h = 30;
        k = knob(c, &n, Q_NOISE, "NOISE", q[QG_NOISE], 0, 100, 0, 250, CY + 128, 104);
        snprintf(k->val, sizeof(k->val), q[QG_NOISE] ? "%d%%" : "off", q[QG_NOISE]);
        k->h = 30;
        return n;
    }
    int L = s_page - 1;
    k = cell(c, &n, CK_WIDE, Q_SRC, "Source", 8, CY + 104, 300, 14);
    k->v = q[quad_layer_off(L, QL_SRC)], k->mx = quad_src_count() - 1;
    snprintf(k->val, sizeof(k->val), "%s", quad_src_name(k->v));
    int rx = 318, w = 50, y1 = CY + 20, y2 = CY + 62;
    k = knob(c, &n, Q_LVL, "LEVEL", q[quad_layer_off(L, QL_LVL)], 0, 100, 0, rx, y1, w);
    snprintf(k->val, sizeof(k->val), k->v ? "%d%%" : "off", k->v);
    k = knob(c, &n, Q_DET, "DETUNE", q[quad_layer_off(L, QL_DET)], 0, 100, 0, rx + w, y1, w);
    snprintf(k->val, sizeof(k->val), "%d%%", k->v);
    k = knob(c, &n, Q_POS, "FRAME", q[quad_layer_off(L, QL_POS)], 0, 7, 0, rx + 2 * w, y1, w);
    snprintf(k->val, sizeof(k->val), "%d", k->v + 1);
    k = knob(c, &n, Q_OCT, "OCT", q[quad_layer_off(L, QL_OCT)] - 2, -2, 2, 1, rx, y2, w);
    snprintf(k->val, sizeof(k->val), "%+d", k->v);
    k = knob(c, &n, Q_SEMI, "SEMI", q[quad_layer_off(L, QL_SEMI)] - 12, -12, 12, 1, rx + w, y2, w);
    snprintf(k->val, sizeof(k->val), "%+d", k->v);
    k = knob(c, &n, Q_DEC, "DECAY", q[quad_layer_off(L, QL_DEC)], 0, 100, 0, rx + 2 * w, y2, w);
    snprintf(k->val, sizeof(k->val), q[QG_MODE] == QM_PAD ? "hold" : "%d%%", k->v);
    cell(c, &n, CK_BTN, Q_PLAY, "PLAY C4", rx + 4, QB - 26, 142, 16);
    return n;
}

/* ---------- drawing ---------- */

#define BL_TXT HEXC(0xE8ECFA)
#define BL_DIM HEXC(0xA9B4E2)
#define BL_HI HEXC(0x8EC0FF)
#define BL_GOLD HEXC(0xF2C94C)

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

static void fader(Surf *s, const Cell *k, int foc)
{
    int tx = k->x + 4, tw = k->w - 8, ty = k->y + 18;
    gfx_fill(s, tx, ty - 1, tw, 4, HEXC(0x10163A));
    gfx_fill(s, tx, ty, (k->v - k->mn) * tw / (k->mx - k->mn ? k->mx - k->mn : 1), 2, BL_HI);
    int hx = tx + (k->v - k->mn) * (tw - 8) / (k->mx - k->mn ? k->mx - k->mn : 1);
    gfx_fill(s, hx - 1, ty - 7, 10, 16, HEXC(0x141A3A));
    gfx_grad(s, hx, ty - 6, 8, 14, HEXC(0xE6E9F0), HEXC(0x9AA2B4));
    gfx_hline(s, hx + 1, ty + 1, 6, HEXC(0x2A3060));
    audit_obj(hx - 1, ty - 7, 10, 16, "(fader)");
    ui_text_box(s, F_SMALL, k->x, k->y - 2, k->w / 2, 10, k->label, foc ? C_FOCUS : BL_TXT, AL_L);
    ui_text_box(s, F_SMALL, k->x + k->w / 2, k->y - 2, k->w / 2, 10, k->val, BL_HI, AL_R);
    if (foc) ui_focus(s, k->x - 2, k->y - 4, k->w + 4, k->h + 4);
}

static void btn(Surf *s, const Cell *k, int foc)
{
    gfx_fill(s, k->x, k->y, k->w, k->h, HEXC(0x141A3A));
    gfx_grad(s, k->x + 1, k->y + 1, k->w - 2, k->h - 2, HEXC(0xE6E9F0), HEXC(0xA7AEBF));
    ui_text_box(s, F_SMALL, k->x + 1, k->y, k->w - 2, k->h, k->label, HEXC(0x141A3A), AL_C);
    if (foc) ui_focus(s, k->x - 2, k->y - 2, k->w + 4, k->h + 4);
}

static void layer_bar(Surf *s, int x, int y, int w, int lvl)
{
    gfx_fill(s, x, y, w, 4, HEXC(0x1A2250));
    gfx_fill(s, x, y, lvl * w / 100, 4, lvl ? BL_HI : HEXC(0x1A2250));
    audit_obj(x, y, w, 4, "(bar)");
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
    gfx_grad(s, QW_X + 1, QW_Y + 1, QW_W - 2, 34, HEXC(0x1B2148), HEXC(0x29336C));
    gfx_hline(s, QW_X + 1, QW_Y + 35, QW_W - 2, HEXC(0x5D72C2));
    ui_text_box(s, F_SMALL, 10, QW_Y + 3, 120, 11, "4-LAYER SYNTH", BL_DIM, AL_L);
    ui_text_box(s, F_BODY, 140, QW_Y + 1, 200, 15, "Q U A D R O S P H E R E", BL_TXT, AL_C);
    orb(s, GW - 26, QW_Y + 17, 9);
    /* preset bar */
    int pr = q[QG_PRESET];
    gfx_round_aa(s, 144, QW_Y + 17, 192, 17, 3, HEXC(0x5D72C2));
    gfx_round_aa(s, 145, QW_Y + 18, 190, 15, 3, HEXC(0x0E1330));
    char t[48];
    snprintf(t, sizeof(t), "%s%s", quad_preset_name(pr), s_pending ? " *" : "");
    ui_text_box(s, F_SMALL, 166, QW_Y + 18, 148, 15, ui_fit(F_SMALL, t, 146), BL_TXT, AL_C);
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
        if (i > 2) {
            int lv = q[quad_layer_off(i - 3, QL_LVL)];
            gfx_fill(s, k->x + 6, k->y + k->h + 2, k->w - 12, 2, lv ? BL_GOLD : HEXC(0x3A4380));
            audit_obj(k->x + 6, k->y + k->h + 2, k->w - 12, 2, "(layer led)");
        }
        if (s_sel == i) ui_focus(s, k->x - 1, k->y - 1, k->w + 2, k->h + 2);
    }
    if (s_page == 0) {
        pk_panel(s, 8, CY, 104, QB - CY - 4, NULL, PK_BLUE);
        ui_text_box(s, F_SMALL, 14, CY + 26, 92, 10, "MODE", BL_DIM, AL_C);
        pk_panel(s, 368, CY, 104, QB - CY - 4, NULL, PK_BLUE);
        static const char *const help[QM_COUNT][3] = { { "Loops while", "you hold", "the note" }, { "Decays like", "electric", "piano keys" },
            { "Rings out", "like a bell", "or music box" }, { "Short and", "snappy", "plucks" } };
        int m = q[QG_MODE] < QM_COUNT ? q[QG_MODE] : 0;
        ui_text_box(s, F_SMALL, 374, CY + 34, 92, 10, quad_mode_name(m), BL_HI, AL_C);
        for (int i = 0; i < 3; i++) ui_text_box(s, F_SMALL, 374, CY + 48 + i * 11, 92, 10, help[m][i], BL_DIM, AL_C);
        ui_text_box(s, F_SMALL, 374, CY + 92, 92, 10, s_pending ? "updating..." : "ready", s_pending ? BL_GOLD : BL_DIM, AL_C);
        /* centre screen */
        int sx = 118, sw = 244, sy = CY, sh = 112;
        pk_screen(s, sx, sy, sw, sh, PK_BLUE);
        gfx_fill(s, sx + sw / 2 - 30, sy + 3, 60, 11, HEXC(0x4E68C8));
        ui_text_box(s, F_SMALL, sx + sw / 2 - 30, sy + 3, 60, 11, "LAYERS", BL_TXT, AL_C);
        ui_text_box(s, F_BODY, sx + 6, sy + 18, 170, 14, ui_fit(F_BODY, quad_preset_name(pr), 168), BL_TXT, AL_C);
        ui_text_box(s, F_SMALL, sx + 6, sy + 33, 170, 11, quad_preset_group(pr), BL_HI, AL_C);
        ui_text_box(s, F_SMALL, sx + 6, sy + 45, 170, 11, "Quadrosphere factory patch", BL_DIM, AL_C);
        orb(s, sx + sw - 34, sy + 36, 20);
        for (int L = 0; L < QUAD_LAYERS; L++) {
            int ly = sy + 58 + L * 13, lv = q[quad_layer_off(L, QL_LVL)];
            char ln[3] = { (char)('A' + L), 0, 0 };
            ui_text_box(s, F_SMALL, sx + 10, ly, 10, 11, ln, lv ? BL_GOLD : BL_DIM, AL_L);
            ui_text_box(s, F_SMALL, sx + 24, ly, 100, 11, quad_src_name(q[quad_layer_off(L, QL_SRC)]), lv ? BL_TXT : BL_DIM, AL_L);
            layer_bar(s, sx + 130, ly + 4, sw - 140, lv);
        }
        ui_text_box(s, F_SMALL, 118, CY + 114, 244, 10, "MASTER TONE", BL_DIM, AL_C);
    } else {
        int L = s_page - 1;
        int sx = 8, sw = 300, sy = CY, sh = 100;
        pk_screen(s, sx, sy, sw, sh, PK_BLUE);
        for (int i = 1; i < 8; i++) gfx_vline(s, sx + i * sw / 8, sy + 1, sh - 2, HEXC(0x18205A));
        gfx_hline(s, sx + 1, sy + sh / 2 + 6, sw - 2, HEXC(0x18205A));
        snprintf(t, sizeof(t), "LAYER %c", 'A' + L);
        ui_text_box(s, F_SMALL, sx + 6, sy + 2, 80, 11, t, BL_GOLD, AL_L);
        snprintf(t, sizeof(t), "FRAME %d/8", q[quad_layer_off(L, QL_POS)] + 1);
        ui_text_box(s, F_SMALL, sx + sw - 86, sy + 2, 80, 11, t, BL_DIM, AL_R);
        static int16_t wv[300], ys[300];
        int m = sw - 8;
        quad_layer_view(ch, L, wv, m);
        int lv = q[quad_layer_off(L, QL_LVL)], mid = sy + sh / 2 + 6, amp = sh / 2 - 12;
        for (int i = 0; i < m; i++) ys[i] = (int16_t)(mid - wv[i] * amp / 32768);
        pk_poly(s, ys, m, sx + 4, mid, lv ? HEXC(0xDDE8FF) : HEXC(0x56619A), lv ? HEXC(0x4D7BFF) : 0, 4);
        pk_panel(s, 314, CY, 158, QB - CY - 4, "", PK_BLUE);
        snprintf(t, sizeof(t), "LAYER %c", 'A' + L);
        ui_text_box(s, F_SMALL, 319, CY + 1, 140, 12, t, BL_TXT, AL_L);
        for (int k = 0; k < QUAD_LAYERS; k++) {
            int cx = 8 + k * 76, cy2 = CY + 124, lv2 = q[quad_layer_off(k, QL_LVL)];
            gfx_fill(s, cx, cy2, 72, 30, k == L ? HEXC(0x5D72C2) : HEXC(0x141A3A));
            gfx_fill(s, cx + 1, cy2 + 1, 70, 28, k == L ? HEXC(0x34468E) : HEXC(0x1E275E));
            char ln[3] = { (char)('A' + k), 0, 0 };
            ui_text_box(s, F_SMALL, cx + 5, cy2 + 2, 10, 11, ln, lv2 ? BL_GOLD : BL_DIM, AL_L);
            ui_text_box(s, F_SMALL, cx + 16, cy2 + 2, 52, 11, ui_fit(F_SMALL, quad_src_name(q[quad_layer_off(k, QL_SRC)]), 52), lv2 ? BL_TXT : BL_DIM, AL_L);
            layer_bar(s, cx + 5, cy2 + 19, 62, lv2);
        }
    }
    for (int i = 7; i < n; i++) {
        const Cell *k = &c[i];
        int foc = i == s_sel;
        if (k->id == Q_BRIGHT || k->id == Q_NOISE) fader(s, k, foc);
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
        if (!s_pending) hist_push(a);
        set(a, k->id, k->v + d);
    } else if (s_pending && ++s_idle == 40) rerender(a);
    if (!(in->down & BT_CRO)) return;
    switch (k->id) {
    case Q_TABM: s_page = 0; break;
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
