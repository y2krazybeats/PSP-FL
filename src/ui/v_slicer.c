#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "pfl.h"
#include "app.h"
#include "audio_ds.h"
#include "chop.h"

#define SW_X WIN_X
#define SW_Y WIN_Y
#define SW_W WIN_W
#define SW_H WIN_H
#define SY0 (SW_Y + TITLE_H + 1)

#define HX (SW_X + 6)
#define HY (SY0 + 3)
#define HW (SW_W - 12)
#define HH 13

#define WX HX
#define WY (HY + HH)
#define WW HW
#define WH 88
#define PX0 (WX + 2)
#define PW (WW - 4)
#define PY0 (WY + 2)
#define PH (WH - 4)
#define PMID (PY0 + PH / 2)

#define PAD_Y (WY + WH + 4)
#define PAD_H 16
#define PAD_W 27
#define PAD_GAP 2
#define PAD_X0 (SW_X + (SW_W - (16 * PAD_W + 15 * PAD_GAP)) / 2)

#define BTN_Y (PAD_Y + PAD_H + 7)
#define BTN_H 16
#define KNB_Y (BTN_Y + BTN_H + 10)
#define KNB_H 41

enum { Z_WAVE = 0, Z_CTRL };
enum {
    B_AUTO = 1, B_4, B_8, B_16, B_32, B_SPLIT, B_DEL, B_CUT, B_DUMP, B_ROLL, B_OFF,
    K_PITCH, K_FINE, K_ATK, K_DEC, K_SUS, K_REL, K_TONE
};

static int s_zone, s_sel, s_zoom, s_ctl;
static int s_hitIdx, s_hitFlash, s_dragHist;
static int8_t s_wave[PW * 2];

int slicer_zone(void) { return s_zone; }

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

static uint32_t min_gap(uint32_t total)
{
    uint32_t g = total / 256;
    if (g < 32) g = 32;
    if (g > 256) g = 256;
    return g;
}

static void slice_bounds(const Channel *c, int idx, uint32_t total, uint32_t *st, uint32_t *en)
{
    if (!c->nSlices || idx < 0) {
        *st = 0;
        *en = total;
        return;
    }
    if (idx >= c->nSlices) idx = c->nSlices - 1;
    *st = c->slice[idx] < total ? c->slice[idx] : 0;
    *en = (idx + 1 < c->nSlices && c->slice[idx + 1] <= total) ? c->slice[idx + 1] : total;
    if (*en <= *st) *en = total;
}

static void view_window(const Channel *c, int sel, int zoom, uint32_t total, uint32_t *vs, uint32_t *ve)
{
    if (total < 2 || zoom <= 0) {
        *vs = 0;
        *ve = total;
        return;
    }
    uint32_t zf = 1u << zoom;
    uint32_t len = total / zf;
    if (len < 64) len = total < 64 ? total : 64;
    uint32_t st, en;
    slice_bounds(c, sel, total, &st, &en);
    uint32_t focus = sel > 0 ? st : st + (en - st) / 2;
    uint32_t a = focus > len / 2 ? focus - len / 2 : 0;
    if (a + len > total) a = total > len ? total - len : 0;
    *vs = a;
    *ve = a + len;
}

static void trigger_slice(App *a, int idx)
{
    audio_trigger(a->sel, idx);
    s_hitIdx = idx;
    s_hitFlash = 8;
}

void slicer_open(App *a)
{
    Channel *c = &a->proj.ch[a->sel];
    if (c->type != CH_SAMPLER && c->type != CH_SLICER) {
        app_status(a, "Slicer works on Sampler channels");
        return;
    }
    if (audio_frames(a->sel) < 64) {
        app_status(a, "Load a WAV sample first");
        return;
    }
    if (c->type != CH_SLICER || c->nSlices < 1) {
        hist_push(a);
        int n = audio_slicer_make(a->sel, 0);
        if (n < 2) n = audio_slicer_make(a->sel, 4);
        char msg[48];
        snprintf(msg, sizeof(msg), "Sliced into %d slices (C4 up)", n);
        app_status(a, msg);
    }
    s_zone = Z_WAVE;
    s_sel = 0;
    s_zoom = 0;
    s_ctl = 0;
    s_hitFlash = 0;
    s_dragHist = 0;
    a->overlay = OV_SLICER;
}

static void add_knob(Cell *k, int id, const char *lab, int v, int mn, int mx, int bip)
{
    memset(k, 0, sizeof(*k));
    k->kind = CK_KNOB;
    k->id = id;
    k->label = lab;
    k->v = v;
    k->mn = mn;
    k->mx = mx;
    k->bip = bip;
}

static int build_cells(App *a, Cell *c)
{
    Channel *ch = &a->proj.ch[a->sel];
    static const struct {
        int id;
        const char *l;
        int w;
    } btns[] = {
        { B_AUTO, "AUTO", 42 }, { B_4, "4", 26 }, { B_8, "8", 26 }, { B_16, "16", 30 }, { B_32, "32", 30 },
        { B_SPLIT, "SPLIT", 46 }, { B_DEL, "DEL", 36 }, { B_CUT, "CUT", 38 }, { B_DUMP, "DUMP", 46 },
        { B_ROLL, "ROLL", 44 }, { B_OFF, "OFF", 36 }
    };
    int nb = (int)(sizeof(btns) / sizeof(btns[0]));
    int gap = 6, totW = gap * (nb - 1);
    for (int i = 0; i < nb; i++) totW += btns[i].w;
    int bx = SW_X + (SW_W - totW) / 2, n = 0;
    for (int i = 0; i < nb; i++) {
        memset(&c[n], 0, sizeof(Cell));
        c[n].kind = CK_BTN;
        c[n].id = btns[i].id;
        c[n].label = btns[i].l;
        c[n].x = (int16_t)bx;
        c[n].y = BTN_Y;
        c[n].w = (int16_t)btns[i].w;
        c[n].h = BTN_H;
        if (btns[i].id == B_CUT) c[n].on = (ch->flags & CH_FLAG_MONO) != 0;
        bx += btns[i].w + gap;
        n++;
    }

    Cell *r2 = &c[n];
    add_knob(&c[n++], K_PITCH, "PITCH", ch->pitch, -24, 24, 1);
    snprintf(c[n - 1].val, sizeof(c[n - 1].val), "%+d", ch->pitch);
    add_knob(&c[n++], K_FINE, "FINE", ch->fine, -50, 50, 1);
    snprintf(c[n - 1].val, sizeof(c[n - 1].val), "%+dc", ch->fine);
    add_knob(&c[n++], K_ATK, "ATK", ch->prm[SP_ATK], 0, 127, 0);
    snprintf(c[n - 1].val, sizeof(c[n - 1].val), "%d", ch->prm[SP_ATK] * 100 / 127);
    add_knob(&c[n++], K_DEC, "DEC", ch->prm[SP_DEC], 0, 127, 0);
    snprintf(c[n - 1].val, sizeof(c[n - 1].val), "%d", ch->prm[SP_DEC] * 100 / 127);
    add_knob(&c[n++], K_SUS, "SUS", ch->prm[SP_SUS], 0, 127, 0);
    snprintf(c[n - 1].val, sizeof(c[n - 1].val), "%d", ch->prm[SP_SUS] * 100 / 127);
    add_knob(&c[n++], K_REL, "REL", ch->prm[SP_REL], 0, 127, 0);
    snprintf(c[n - 1].val, sizeof(c[n - 1].val), "%d", ch->prm[SP_REL] * 100 / 127);
    add_knob(&c[n++], K_TONE, "TONE", ch->prm[SP_CUT], 0, 127, 0);
    snprintf(c[n - 1].val, sizeof(c[n - 1].val), "%d", ch->prm[SP_CUT] * 100 / 127);
    int nk = 7, kw = HW / nk, kx0 = HX + (HW - kw * nk) / 2;
    for (int i = 0; i < nk; i++) {
        r2[i].x = (int16_t)(kx0 + i * kw);
        r2[i].y = KNB_Y;
        r2[i].w = (int16_t)kw;
        r2[i].h = KNB_H;
    }
    return n;
}

static void draw_waveform(App *a, Surf *s, const Channel *ch, uint32_t total, uint32_t vs, uint32_t ve)
{
    gfx_fill(s, WX, WY, WW, WH, C_LCD);
    gfx_hline(s, PX0, PMID, PW, HEXC(0x2A3438));
    if (total < 2 || ve <= vs) {
        gfx_rect(s, WX, WY, WW, WH, s_zone == Z_WAVE ? C_FOCUS : C_LINE);
        audit_border(WX, WY, WW, WH, 0, "slicer wave");
        return;
    }
    uint32_t span = ve - vs;
    uint32_t sst = 0, sen = total;
    slice_bounds(ch, s_sel, total, &sst, &sen);
    int sx0 = -1, sx1 = -1;
    if (sen > vs && sst < ve) {
        uint32_t a0 = sst > vs ? sst : vs;
        uint32_t e0 = sen < ve ? sen : ve;
        sx0 = PX0 + (int)((uint64_t)(a0 - vs) * (uint32_t)(PW - 1) / span);
        sx1 = PX0 + (int)((uint64_t)(e0 - vs) * (uint32_t)(PW - 1) / span);
        if (sx1 >= sx0) gfx_fill(s, sx0, PY0, sx1 - sx0 + 1, PH, gfx_mix(C_LCD, C_ACCENT, 3));
    }

    if (audio_slicer_wave(a->sel, s_wave, PW, vs, ve)) {
        int half = PH / 2 - 2;
        for (int i = 0; i < PW; i++) {
            int x = PX0 + i;
            int yHi = PMID - (int)s_wave[i * 2 + 1] * half / 127;
            int yLo = PMID - (int)s_wave[i * 2] * half / 127;
            if (yHi < PY0) yHi = PY0;
            if (yLo > PY0 + PH - 1) yLo = PY0 + PH - 1;
            int inSel = sx0 >= 0 && x >= sx0 && x <= sx1;
            Col wc = inSel ? HEXC(0xFFBC6A) : C_GREEN;
            gfx_vline(s, x, yHi, yLo - yHi + 1, wc);
        }
    }

    for (int i = 0; i < ch->nSlices; i++) {
        uint32_t pos = ch->slice[i];
        if (pos < vs || pos >= ve) continue;
        int mx = PX0 + (int)((uint64_t)(pos - vs) * (uint32_t)(PW - 1) / span);
        if (i == s_sel) {
            gfx_vline(s, mx, PY0, PH, C_ACCENT);
            int fx = mx - 3;
            if (fx < PX0) fx = PX0;
            if (fx > PX0 + PW - 7) fx = PX0 + PW - 7;
            gfx_tri(s, fx, PY0, 7, 4, 2, C_ACCENT);
        } else if (i > 0) {
            gfx_vline(s, mx, PY0, PH, HEXC(0x7E8A92));
        }
    }

    uint32_t playPos = 0;
    if (audio_slicer_play_pos(a->sel, &playPos) && playPos >= vs && playPos <= ve) {
        int px = PX0 + (int)((uint64_t)(playPos - vs) * (uint32_t)(PW - 1) / span);
        gfx_vline(s, px, PY0, PH, HEXC(0x9BE070));
    }

    gfx_rect(s, WX, WY, WW, WH, s_zone == Z_WAVE ? C_FOCUS : C_LINE);
    audit_border(WX, WY, WW, WH, 0, "slicer wave");
}

static void draw_pads(Surf *s, const Channel *ch)
{
    int n = ch->nSlices;
    int bank = (s_sel / 16) * 16;
    for (int i = 0; i < 16; i++) {
        int idx = bank + i;
        int x = PAD_X0 + i * (PAD_W + PAD_GAP);
        if (idx < n) {
            int on = idx == s_sel;
            Col top = on ? HEXC(0xF7A647) : C_BTN_HI;
            Col bot = on ? HEXC(0xD9821A) : C_BTN;
            gfx_round(s, x, PAD_Y, PAD_W, PAD_H, C_LINE);
            gfx_grad(s, x + 1, PAD_Y + 1, PAD_W - 2, PAD_H - 2, top, bot);
            if (s_hitFlash > 0 && idx == s_hitIdx)
                gfx_blend(s, x + 1, PAD_Y + 1, PAD_W - 2, PAD_H - 2, HEXC(0xFFFFFF), s_hitFlash);
            char b[4];
            snprintf(b, sizeof(b), "%d", idx + 1);
            ui_text_box(s, F_SMALL, x + 1, PAD_Y, PAD_W - 2, PAD_H, b, on ? HEXC(0x1E2427) : C_TEXT, AL_C);
        } else {
            gfx_round(s, x, PAD_Y, PAD_W, PAD_H, HEXC(0x283034));
            gfx_fill(s, x + 1, PAD_Y + 1, PAD_W - 2, PAD_H - 2, HEXC(0x2E363B));
        }
    }
    if (s_hitFlash > 0) s_hitFlash--;
}

void slicer_draw(App *a, Surf *s)
{
    Channel *ch = &a->proj.ch[a->sel];
    if (ch->nSlices > 0 && s_sel >= ch->nSlices) s_sel = ch->nSlices - 1;
    if (s_sel < 0) s_sel = 0;
    uint32_t total = audio_slice_frames(a->sel);
    uint32_t rate = audio_sample_rate(a->sel);
    uint32_t vs = 0, ve = total;
    view_window(ch, s_sel, s_zoom, total, &vs, &ve);

    char title[48], left[64], right[48], kn[8];
    snprintf(title, sizeof(title), "Slicer - %s", ch->name);
    ui_dialog(s, SW_X, SW_Y, SW_W, SW_H, title);

    gfx_fill(s, HX, HY, HW, HH, HEXC(0x252D31));
    int bank = (s_sel / 16) * 16;
    if (ch->nSlices > 16)
        snprintf(right, sizeof(right), "Pads %d-%d  Zoom %dx  %s", bank + 1, bank + 16 < ch->nSlices ? bank + 16 : ch->nSlices,
            1 << s_zoom, (ch->flags & CH_FLAG_MONO) ? "Cut" : "Poly");
    else
        snprintf(right, sizeof(right), "Zoom %dx  %s", 1 << s_zoom, (ch->flags & CH_FLAG_MONO) ? "Cut self" : "Poly");
    int rw = ui_tw(F_SMALL, right) + 8;

    uint32_t sst = 0, sen = total;
    slice_bounds(ch, s_sel, total, &sst, &sen);
    int key = DSFL_ROOT_KEY + s_sel;
    if (key > 127) key = 127;
    key_name(key, kn);
    if (rate > 0 && total > 0) {
        uint32_t ms0 = (uint32_t)((uint64_t)sst * 1000 / rate);
        uint32_t ms1 = (uint32_t)((uint64_t)sen * 1000 / rate);
        snprintf(left, sizeof(left), "Slice %d/%d   %s   %u.%02us - %u.%02us", s_sel + 1, ch->nSlices, kn,
            (unsigned)(ms0 / 1000), (unsigned)((ms0 % 1000) / 10), (unsigned)(ms1 / 1000), (unsigned)((ms1 % 1000) / 10));
    } else {
        snprintf(left, sizeof(left), "Slice %d/%d   %s", s_sel + 1, ch->nSlices, kn);
    }
    ui_text_box(s, F_SMALL, HX + 5, HY, HW - rw - 10, HH, ui_fit(F_SMALL, left, HW - rw - 10), C_TEXT, AL_L);
    ui_text_box(s, F_SMALL, HX + HW - rw, HY, rw - 5, HH, right, HEXC(0xAEB9C0), AL_R);

    draw_waveform(a, s, ch, total, vs, ve);
    draw_pads(s, ch);

    Cell cells[24];
    int n = build_cells(a, cells);
    if (s_ctl >= n) s_ctl = n - 1;
    cells_draw(s, cells, n, s_zone == Z_CTRL ? s_ctl : -1);
}

static void do_split(App *a)
{
    Channel *ch = &a->proj.ch[a->sel];
    uint32_t total = audio_slice_frames(a->sel);
    int n = ch->nSlices;
    if (n >= DSFL_SLICES) {
        app_status(a, "Max 64 slices reached");
        return;
    }
    hist_push(a);
    int idx = chop_split(ch->slice, &n, DSFL_SLICES, s_sel, total, min_gap(total));
    if (idx < 0) {
        app_status(a, "Slice too short to split");
        return;
    }
    ch->nSlices = (uint8_t)n;
    uint32_t lo = ch->slice[idx - 1] + min_gap(total);
    uint32_t hi = (idx + 1 < n ? ch->slice[idx + 1] : total) - min_gap(total);
    uint32_t snapped = audio_slicer_snap(a->sel, ch->slice[idx]);
    if (snapped >= lo && snapped <= hi) ch->slice[idx] = snapped;
    audio_slicer_refresh(a->sel);
    s_sel = idx;
    trigger_slice(a, s_sel);
    char msg[40];
    snprintf(msg, sizeof(msg), "Split -> slice %d/%d", s_sel + 1, n);
    app_status(a, msg);
}

static void do_delete(App *a)
{
    Channel *ch = &a->proj.ch[a->sel];
    if (s_sel <= 0) {
        app_status(a, "Slice 1 starts at 0 and can't be deleted");
        return;
    }
    int n = ch->nSlices;
    hist_push(a);
    if (!chop_delete(ch->slice, &n, s_sel)) return;
    ch->nSlices = (uint8_t)n;
    if (s_sel >= n) s_sel = n - 1;
    audio_slicer_refresh(a->sel);
    app_status(a, "Slice marker removed");
}

static void do_rechop(App *a, int mode)
{
    hist_push(a);
    int n = audio_slicer_make(a->sel, mode);
    if (n < 1) {
        app_status(a, "Couldn't chop this sample");
        return;
    }
    s_sel = 0;
    s_zoom = 0;
    char msg[48];
    if (mode <= 0) snprintf(msg, sizeof(msg), "Auto chop: %d slice%s", n, n == 1 ? "" : "s");
    else snprintf(msg, sizeof(msg), "Chopped into %d even slices", n);
    app_status(a, msg);
    if (!a->tr.playing) trigger_slice(a, 0);
}

static void set_knob(App *a, int id, int v)
{
    Channel *c = &a->proj.ch[a->sel];
    app_lock();
    switch (id) {
    case K_PITCH: c->pitch = (int8_t)clampi(v, -24, 24); break;
    case K_FINE: c->fine = (int8_t)clampi(v, -50, 50); break;
    case K_ATK: c->prm[SP_ATK] = (uint8_t)clampi(v, 0, 127); break;
    case K_DEC: c->prm[SP_DEC] = (uint8_t)clampi(v, 0, 127); break;
    case K_SUS: c->prm[SP_SUS] = (uint8_t)clampi(v, 0, 127); break;
    case K_REL: c->prm[SP_REL] = (uint8_t)clampi(v, 0, 127); break;
    case K_TONE: c->prm[SP_CUT] = (uint8_t)clampi(v, 0, 127); break;
    }
    app_unlock();
}

void slicer_input(App *a, In *in)
{
    Channel *ch = &a->proj.ch[a->sel];
    if (ch->type != CH_SLICER || ch->nSlices < 1) {
        a->overlay = OV_CHAN;
        return;
    }
    if (s_sel >= ch->nSlices) s_sel = ch->nSlices - 1;
    uint32_t total = audio_slice_frames(a->sel);

    if (s_zone == Z_WAVE) {
        if (in->down & BT_CIR) {
            a->overlay = OV_CHAN;
            return;
        }
        if (in->L) {
            if ((in->rep & BT_RIGHT) && s_zoom < 3) {
                s_zoom++;
                char msg[24];
                snprintf(msg, sizeof(msg), "Zoom %dx", 1 << s_zoom);
                app_status(a, msg);
            }
            if ((in->rep & BT_LEFT) && s_zoom > 0) {
                s_zoom--;
                char msg[24];
                snprintf(msg, sizeof(msg), "Zoom %dx", 1 << s_zoom);
                app_status(a, msg);
            }
            if (in->down & BT_TRI) do_delete(a);
            return;
        }

        int fineMove = in->R ? ((in->rep & BT_RIGHT) ? 1 : (in->rep & BT_LEFT) ? -1 : 0) : 0;
        int moveSteps = in->stickX + fineMove;
        if (moveSteps) {
            if (s_sel <= 0) {
                if (in->down & (BT_LEFT | BT_RIGHT)) app_status(a, "Slice 1 is anchored at start");
            } else {
                if (!s_dragHist) {
                    hist_push(a);
                    s_dragHist = 1;
                }
                uint32_t vs = 0, ve = total;
                view_window(ch, s_sel, s_zoom, total, &vs, &ve);
                uint32_t span = ve > vs ? ve - vs : total;
                int64_t step = (int64_t)(span / (fineMove ? 240 : 80));
                if (step < 1) step = 1;
                uint32_t mg = min_gap(total);
                if (chop_move(ch->slice, ch->nSlices, s_sel, step * moveSteps, total, mg)) {
                    uint32_t lo = ch->slice[s_sel - 1] + mg;
                    uint32_t hi = (s_sel + 1 < ch->nSlices ? ch->slice[s_sel + 1] : total) - mg;
                    uint32_t snapped = audio_slicer_snap(a->sel, ch->slice[s_sel]);
                    if (snapped >= lo && snapped <= hi) ch->slice[s_sel] = snapped;
                    audio_slicer_refresh(a->sel);
                }
            }
        } else {
            s_dragHist = 0;
        }

        if (!in->R) {
            if (in->rep & BT_LEFT) {
                s_sel = (s_sel + ch->nSlices - 1) % ch->nSlices;
                if (!a->tr.playing) trigger_slice(a, s_sel);
            }
            if (in->rep & BT_RIGHT) {
                s_sel = (s_sel + 1) % ch->nSlices;
                if (!a->tr.playing) trigger_slice(a, s_sel);
            }
            if (in->rep & BT_DOWN) {
                s_zone = Z_CTRL;
                return;
            }
            if (in->down & BT_CRO) trigger_slice(a, s_sel);
            if (in->down & BT_TRI) do_split(a);
        }
        return;
    }

    if (in->down & BT_CIR) {
        s_zone = Z_WAVE;
        return;
    }
    Cell cells[24];
    int n = build_cells(a, cells);
    if (s_ctl >= n) s_ctl = n - 1;
    if ((in->rep & BT_UP) && !in->L && !in->R && cells[s_ctl].y == BTN_Y) {
        s_zone = Z_WAVE;
        return;
    }
    In nav = *in;
    if (in->L || in->R) nav.rep = 0;
    s_ctl = cells_nav(cells, n, s_ctl, &nav);
    Cell *k = &cells[s_ctl];
    int d = ui_knob_delta(in, k->mn, k->mx);
    if (d && k->kind == CK_KNOB) {
        if (in->rep & (BT_UP | BT_DOWN | BT_LEFT | BT_RIGHT)) hist_push(a);
        set_knob(a, k->id, k->v + d);
        if ((k->id == K_PITCH || k->id == K_FINE) && !a->tr.playing && (in->rep & (BT_UP | BT_DOWN | BT_LEFT | BT_RIGHT)))
            trigger_slice(a, s_sel);
    }
    if (!(in->down & BT_CRO)) return;
    switch (k->id) {
    case B_AUTO: do_rechop(a, 0); break;
    case B_4: do_rechop(a, 4); break;
    case B_8: do_rechop(a, 8); break;
    case B_16: do_rechop(a, 16); break;
    case B_32: do_rechop(a, 32); break;
    case B_SPLIT: do_split(a); break;
    case B_DEL: do_delete(a); break;
    case B_CUT:
        hist_push(a);
        ch->flags ^= CH_FLAG_MONO;
        app_status(a, (ch->flags & CH_FLAG_MONO) ? "Cut self ON (mono)" : "Cut self OFF (poly)");
        break;
    case B_DUMP: {
        hist_push(a);
        app_lock();
        int placed = engine_slicer_dump(&a->proj, a->proj.curPat, a->sel, total);
        app_unlock();
        char msg[48];
        snprintf(msg, sizeof(msg), "Dumped %d slice%s to %s", placed, placed == 1 ? "" : "s", a->proj.pat[a->proj.curPat].name);
        app_status(a, msg);
        break;
    }
    case B_ROLL: {
        int key = DSFL_ROOT_KEY + s_sel;
        if (key > 127) key = 127;
        a->prKey = key;
        act_set_screen(a, SC_ROLL);
        break;
    }
    case B_OFF:
        hist_push(a);
        audio_slicer_off(a->sel);
        a->overlay = OV_CHAN;
        app_status(a, "Slicer off");
        break;
    default:
        trigger_slice(a, s_sel);
        break;
    }
}
