#include <stdio.h>
#include <string.h>
#include "pfl.h"
#include "app.h"
#include "audio_ds.h"
#include "quad.h"

#define QW_X 44
#define QW_W 392
#define QW_H 222
#define QW_Y 27
#define QX0 (QW_X + 8)
#define QXW (QW_W - 16)
#define QY (QW_Y + TITLE_H + 1)

enum { Q_MODE = 1, Q_TAB0, Q_TAB1, Q_TAB2, Q_TAB3, Q_SRC, Q_POS, Q_OCT, Q_SEMI, Q_DET, Q_LVL, Q_DEC, Q_MOTION, Q_LOFI, Q_NOISE, Q_BRIGHT,
    Q_PREV, Q_NEXT, Q_PLAY };

static int s_layer, s_sel, s_pending, s_idle;

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

void quad_open(App *a)
{
    (void)a;
    s_layer = 0;
    s_sel = 5;
    s_pending = 0;
    a->overlay = OV_QUAD;
}

static void knob(Cell *k, int id, const char *lab, int v, int mn, int mx, int bip)
{
    memset(k, 0, sizeof(*k));
    k->kind = CK_KNOB, k->id = id, k->label = lab, k->v = v, k->mn = mn, k->mx = mx, k->bip = bip;
}

static void row(Cell *c, int n, int y)
{
    int w = QXW / n;
    for (int i = 0; i < n; i++) {
        c[i].x = (int16_t)(QX0 + (QXW - w * n) / 2 + i * w);
        c[i].y = (int16_t)y;
        c[i].w = (int16_t)w;
        c[i].h = 41;
    }
}

static int build(App *a, Cell *c)
{
    const uint8_t *q = quad_params(&a->proj.ch[a->sel]);
    int n = 0;
    memset(&c[n], 0, sizeof(Cell));
    c[n].kind = CK_WIDE, c[n].id = Q_MODE, c[n].label = "Mode";
    c[n].x = QX0, c[n].y = QY + 6, c[n].w = 124, c[n].h = 16;
    c[n].v = q[QG_MODE], c[n].mx = QM_COUNT - 1;
    snprintf(c[n].val, sizeof(c[n].val), "%s", quad_mode_name(q[QG_MODE]));
    n++;
    static const char *tabs[QUAD_LAYERS] = { "LAYER 1", "LAYER 2", "LAYER 3", "LAYER 4" };
    int tx = QX0 + 132, tw = (QXW - 132 - 3 * 5) / 4;
    for (int i = 0; i < QUAD_LAYERS; i++) {
        memset(&c[n], 0, sizeof(Cell));
        c[n].kind = CK_BTN, c[n].id = Q_TAB0 + i, c[n].label = tabs[i];
        c[n].x = (int16_t)(tx + i * (tw + 5)), c[n].y = QY + 6, c[n].w = (int16_t)tw, c[n].h = 16;
        c[n].on = i == s_layer;
        n++;
    }
    Cell *r1 = &c[n];
    int L = s_layer;
    knob(&c[n++], Q_SRC, "SOURCE", q[quad_layer_off(L, QL_SRC)], 0, quad_src_count() - 1, 0);
    snprintf(c[n - 1].val, 28, "%.10s", quad_src_name(q[quad_layer_off(L, QL_SRC)]));
    knob(&c[n++], Q_POS, "FRAME", q[quad_layer_off(L, QL_POS)], 0, 7, 0);
    snprintf(c[n - 1].val, 28, "%d", q[quad_layer_off(L, QL_POS)] + 1);
    knob(&c[n++], Q_OCT, "OCT", q[quad_layer_off(L, QL_OCT)] - 2, -2, 2, 1);
    snprintf(c[n - 1].val, 28, "%+d", q[quad_layer_off(L, QL_OCT)] - 2);
    knob(&c[n++], Q_SEMI, "SEMI", q[quad_layer_off(L, QL_SEMI)] - 12, -12, 12, 1);
    snprintf(c[n - 1].val, 28, "%+d", q[quad_layer_off(L, QL_SEMI)] - 12);
    knob(&c[n++], Q_DET, "DETUNE", q[quad_layer_off(L, QL_DET)], 0, 100, 0);
    snprintf(c[n - 1].val, 28, "%d%%", q[quad_layer_off(L, QL_DET)]);
    knob(&c[n++], Q_LVL, "LEVEL", q[quad_layer_off(L, QL_LVL)], 0, 100, 0);
    snprintf(c[n - 1].val, 28, q[quad_layer_off(L, QL_LVL)] ? "%d%%" : "off", q[quad_layer_off(L, QL_LVL)]);
    knob(&c[n++], Q_DEC, "DECAY", q[quad_layer_off(L, QL_DEC)], 0, 100, 0);
    snprintf(c[n - 1].val, 28, q[QG_MODE] == QM_PAD ? "hold" : "%d%%", q[quad_layer_off(L, QL_DEC)]);
    row(r1, 7, QY + 72);
    Cell *r2 = &c[n];
    knob(&c[n++], Q_MOTION, "MOTION", q[QG_MOTION], 0, 100, 0);
    snprintf(c[n - 1].val, 28, "%d%%", q[QG_MOTION]);
    knob(&c[n++], Q_LOFI, "LOFI", q[QG_LOFI], 0, 100, 0);
    snprintf(c[n - 1].val, 28, q[QG_LOFI] ? "%d%%" : "off", q[QG_LOFI]);
    knob(&c[n++], Q_NOISE, "NOISE", q[QG_NOISE], 0, 100, 0);
    snprintf(c[n - 1].val, 28, q[QG_NOISE] ? "%d%%" : "off", q[QG_NOISE]);
    knob(&c[n++], Q_BRIGHT, "BRIGHT", q[QG_BRIGHT], 0, 100, 0);
    snprintf(c[n - 1].val, 28, "%d%%", q[QG_BRIGHT]);
    row(r2, 4, QY + 122);
    static const struct {
        int id;
        const char *l;
    } b[3] = { { Q_PREV, "PREV PRESET" }, { Q_NEXT, "NEXT PRESET" }, { Q_PLAY, "PLAY C4" } };
    int bw = (QXW - 2 * 8) / 3, by = QW_Y + QW_H - 24;
    for (int i = 0; i < 3; i++) {
        memset(&c[n], 0, sizeof(Cell));
        c[n].kind = CK_BTN, c[n].id = b[i].id, c[n].label = b[i].l;
        c[n].x = (int16_t)(QX0 + i * (bw + 8)), c[n].y = (int16_t)by, c[n].w = (int16_t)bw, c[n].h = 16;
        n++;
    }
    return n;
}

void quad_draw(App *a, Surf *s)
{
    Cell c[24];
    int n = build(a, c);
    if (s_sel >= n) s_sel = n - 1;
    char t[48];
    snprintf(t, sizeof(t), "Quadrosphere - %s%s", quad_preset_name(quad_params(&a->proj.ch[a->sel])[QG_PRESET]), s_pending ? " *" : "");
    ui_dialog(s, QW_X, QW_Y, QW_W, QW_H, t);
    int dx = QX0, dy = QY + 28, dw = QXW, dh = 36;
    gfx_fill(s, dx, dy, dw, dh, C_LCD);
    gfx_hline(s, dx, dy + dh / 2, dw, HEXC(0x2A3438));
    static int16_t wv[400];
    int m = dw - 4 > 400 ? 400 : dw - 4;
    quad_layer_view(&a->proj.ch[a->sel], s_layer, wv, m);
    int lv = quad_params(&a->proj.ch[a->sel])[quad_layer_off(s_layer, QL_LVL)];
    Col wc = lv ? HEXC(0xE07FC0) : HEXC(0x5A666D);
    for (int i = 1; i < m; i++)
        gfx_line(s, dx + 2 + i - 1, dy + dh / 2 - wv[i - 1] * (dh / 2 - 3) / 32768, dx + 2 + i, dy + dh / 2 - wv[i] * (dh / 2 - 3) / 32768, wc);
    cells_draw(s, c, n, s_sel);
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
    int L = s_layer;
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
        s_layer = (s_layer + 1) % QUAD_LAYERS;
        return;
    }
    In nav = *in;
    if (in->L || in->R) nav.rep = 0;
    s_sel = cells_nav(c, n, s_sel, &nav);
    Cell *k = &c[s_sel];
    int d = ui_knob_delta(in, k->mn, k->mx);
    if (d && (k->kind == CK_KNOB || k->id == Q_MODE)) {
        if (!s_pending) hist_push(a);
        set(a, k->id, k->v + d);
    } else if (s_pending && ++s_idle == 40) rerender(a);
    if (!(in->down & BT_CRO)) return;
    switch (k->id) {
    case Q_TAB0: case Q_TAB1: case Q_TAB2: case Q_TAB3: s_layer = k->id - Q_TAB0; break;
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
