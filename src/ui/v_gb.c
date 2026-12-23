#include <math.h>
#include <stdio.h>
#include <string.h>
#include "pfl.h"
#include "app.h"
#include "audio_ds.h"

#define GW_X 2
#define GW_Y 24
#define GW_W (GW - 4)
#define GW_H (GH - HINT_H - GW_Y) /* frame meets the hint bar: one edge, not two */
#define GY0 (GW_Y + TITLE_H + 1)
#define LS_X (GW_X + 5)
#define LS_W 128
#define LS_RH 12
#define LS_Y (GY0 + 22)
#define LS_ROWS ((GW_Y + GW_H - 5 - LS_Y) / LS_RH)
#define ED_X (LS_X + LS_W + 6)
#define ED_Y (GY0 + 4)
#define ED_W (GW_X + GW_W - 5 - ED_X)
#define ED_H 150
#define CT_Y (ED_Y + ED_H + 6)

#define C_GB_BG HEXC(0x1D2124)
#define C_GB_ED HEXC(0x111417)
#define C_GB_GRID HEXC(0x23292D)
#define C_GB_BEAT HEXC(0x39424A)
#define C_GB_TIME HEXC(0xF7A445)
#define C_GB_VOL HEXC(0x52D3C0)

enum { Z_LIST = 0, Z_EDIT, Z_CTRL };
static int s_kind, s_zone, s_pt, s_ctl, s_listSel[2] = { -1, -1 }, s_scroll[2];
static const char *k_modeName(int m)
{
    switch (m) {
    case GBM_HOLD: return "hold";
    case GBM_STAIRS: return "stairs";
    case GBM_PULSE: return "pulse";
    case GBM_WAVE: return "wave";
    case GBM_SMOOTH: return "smooth";
    case GBM_CURVE2: return "curve 2";
    default: return "curve";
    }
}
static const int k_modes[] = { GBM_CURVE, GBM_HOLD, GBM_STAIRS, GBM_PULSE, GBM_WAVE, GBM_SMOOTH };

int gb_zone(void) { return s_zone; }

static int s_trk;

/* settings for the insert being edited: the master's live in GrossBeat (same first bytes) */
static GBSet *gset(App *a) { return s_trk ? &a->proj.insGb[s_trk] : (GBSet *)(void *)&a->proj.gb; }

static int gb_turn_on(App *a)
{
    GBSet *S = gset(a);
    if (S->on) return 1;
    if (!s_trk) {
        S->on = 1;
        audio_gb_prepare();
        return 1;
    }
    int used = 0;
    for (int k = 1; k <= DSFL_MIX_INSERTS; k++) used += a->proj.insGb[k].on && k != s_trk;
    if (used >= MIX_GB_INS || !audio_gb_prepare_insert(&a->proj, s_trk)) {
        app_status(a, "Gross Beef runs on up to 4 inserts at once");
        return 0;
    }
    S->on = 1;
    return 1;
}

void gb_open_track(App *a, int trk)
{
    s_trk = trk < 0 || trk > DSFL_MIX_INSERTS ? 0 : trk;
    s_zone = Z_LIST;
    s_pt = 0;
    s_listSel[0] = gset(a)->timeSlot;
    s_listSel[1] = gset(a)->volSlot;
    a->overlay = OV_GB;
    if (!s_trk) audio_gb_prepare();
    else if (gset(a)->on) audio_gb_prepare_insert(&a->proj, s_trk);
}

void gb_open(App *a) { gb_open_track(a, 0); }

static int cur_slot(App *a) { return s_kind ? gset(a)->volSlot : gset(a)->timeSlot; }

static int ex(float beat) { return ED_X + 1 + (int)(beat * (ED_W - 3) / 4.0f + 0.5f); }
#define PL_T (ED_Y + 16)
#define PL_B (ED_Y + ED_H - 6)
static int ey(float y) { return PL_T + (int)((1.0f - y) * (PL_B - PL_T) + 0.5f); }

static void draw_env(Surf *s, const GBSlot *sl, Col c, int bright)
{
    int px = -1, py = 0;
    for (int x = ED_X + 2; x < ED_X + ED_W - 2; x++) {
        float beat = (float)(x - ED_X - 1) * 4.0f / (float)(ED_W - 3);
        int y = ey(gb_eval(sl, beat));
        if (px >= 0) gfx_line(s, px, py, x, y, bright ? c : gfx_mix(c, C_GB_ED, 9));
        if (bright && px >= 0) gfx_line(s, px, py + 1, x, y + 1, gfx_mix(c, C_GB_ED, 8));
        px = x, py = y;
    }
}

void gb_draw(App *a, Surf *s)
{
    GrossBeat *g = &a->proj.gb;
    GBSet *S = gset(a);
    char title[48];
    if (s_trk) {
        char nm[12];
        const char *n = a->proj.mix[s_trk].name;
        if (!strncmp(n, "Insert", 6)) snprintf(nm, sizeof(nm), "%d", s_trk);
        else snprintf(nm, sizeof(nm), "%d %.8s", s_trk, n);
        snprintf(title, sizeof(title), "Gross Beef - Insert %s", nm);
    } else
        snprintf(title, sizeof(title), "Gross Beef - Master");
    ui_dialog(s, GW_X, GW_Y, GW_W, GW_H, title);
    gfx_fill(s, GW_X + 1, GY0, GW_W - 2, GW_Y + GW_H - 1 - GY0, C_GB_BG);

    ui_btn(s, LS_X, GY0 + 4, 62, 15, "TIME", s_kind == 0, s_zone == Z_LIST && 0);
    ui_btn(s, LS_X + 66, GY0 + 4, 62, 15, "VOLUME", s_kind == 1, 0);

    int sel = cur_slot(a);
    s_scroll[s_kind] = ui_keep_visible(sel, s_scroll[s_kind], LS_ROWS, GB_SLOTS);
    gfx_fill(s, LS_X, LS_Y, LS_W, LS_ROWS * LS_RH, HEXC(0x16191B));
    audit_border(LS_X - 1, LS_Y - 1, LS_W + 2, LS_ROWS * LS_RH + 2, 0, "gb list");
    gfx_rect(s, LS_X - 1, LS_Y - 1, LS_W + 2, LS_ROWS * LS_RH + 2, C_LINE);
    for (int r = 0; r < LS_ROWS; r++) {
        int i = s_scroll[s_kind] + r, y = LS_Y + r * LS_RH;
        if (i >= GB_SLOTS) break;
        int cur = i == sel;
        if (cur) gfx_fill(s, LS_X, y, LS_W - 6, LS_RH, s_zone == Z_LIST ? HEXC(0x5A4426) : HEXC(0x3A3F44));
        char b[32];
        snprintf(b, sizeof(b), "%d", i + 1);
        ui_text_box(s, F_SMALL, LS_X + 2, y, 16, LS_RH, b, HEXC(0x7E8A92), AL_R);
        int edited = gb_edit_for(g, s_kind, i, 0) != NULL;
        ui_text_box(s, F_SMALL, LS_X + 22, y, LS_W - 34, LS_RH, gb_slot_name(g, s_kind, i),
            cur ? (s_kind ? C_GB_VOL : C_GB_TIME) : C_TEXT, AL_L);
        if (edited) {
            gfx_fill(s, LS_X + LS_W - 11, y + 5, 3, 3, C_ACCENT);
            audit_inside(LS_X + LS_W - 11, y + 5, 3, 3, LS_X + LS_W - 13, y, 7, LS_RH, 1, "edit dot");
        }
    }
    ui_scroll(s, LS_X + LS_W - 5, LS_Y, LS_ROWS * LS_RH, s_scroll[s_kind], LS_ROWS, GB_SLOTS);

    gfx_fill(s, ED_X, ED_Y, ED_W, ED_H, C_GB_ED);
    gfx_rect(s, ED_X, ED_Y, ED_W, ED_H, s_zone == Z_EDIT ? C_FOCUS : C_LINE);
    gfx_fill(s, ED_X + 1, ED_Y + 1, ED_W - 2, 11, HEXC(0x1A1F22));
    gfx_hline(s, ED_X + 1, ED_Y + 12, ED_W - 2, C_LINE);
    for (int k = 1; k < 16; k++) gfx_vline(s, ex(k * 0.25f), ED_Y + 13, ED_H - 14, k % 4 ? C_GB_GRID : C_GB_BEAT);
    for (int k = 0; k <= 4; k++) gfx_hline(s, ED_X + 1, ey(k * 0.25f), ED_W - 2, k % 4 ? C_GB_GRID : C_GB_BEAT);
    for (int k = 0; k < 4; k++) {
        char b[4];
        snprintf(b, sizeof(b), "%d", k + 1);
        gfx_vline(s, ex((float)k), ED_Y + 8, 4, HEXC(0x6E7A82));
        ui_text_box(s, F_SMALL, ex((float)k) + 3, ED_Y + 1, 12, 11, b, HEXC(0x8C979E), AL_L);
    }
    GBSlot other, sl;
    gb_slot_get(g, !s_kind, s_kind ? S->timeSlot : S->volSlot, &other);
    draw_env(s, &other, s_kind ? C_GB_TIME : C_GB_VOL, 0);
    gb_slot_get(g, s_kind, sel, &sl);
    draw_env(s, &sl, s_kind ? C_GB_VOL : C_GB_TIME, 1);
    if (sl.n <= GB_EDIT_PTS)
        for (int i = 0; i < sl.n; i++) {
            int x = ex(sl.pts[i].x), y = ey(sl.pts[i].y), cur = s_zone == Z_EDIT && i == s_pt;
            if (x < ED_X + 3) x = ED_X + 3;
            if (x > ED_X + ED_W - 4) x = ED_X + ED_W - 4;
            if (y < PL_T) y = PL_T;
            if (y > PL_B) y = PL_B;
            gfx_fill(s, x - 2, y - 2, 5, 5, cur ? HEXC(0xFFFFFF) : (s_kind ? C_GB_VOL : C_GB_TIME));
            if (cur) gfx_rect(s, x - 4, y - 4, 9, 9, HEXC(0xFFFFFF));
        }
    int act = 0;
    float pos = s_trk ? audio_gb_ins_pos(s_trk) : audio_gb_pos(&act);
    if (a->tr.playing && pos >= 0 && (act || S->on)) gfx_vline(s, ex(pos), ED_Y + 13, ED_H - 14, HEXC(0x9BE070));
    if (!S->on && (s_trk || !gb_lane_active(g))) gfx_blend(s, ED_X + 1, ED_Y + 13, ED_W - 2, ED_H - 14, C_GB_BG, 6);

    ui_btn(s, ED_X, CT_Y + 18, 44, 16, S->on ? "ON" : "OFF", S->on, s_zone == Z_CTRL && s_ctl == 0);
    Cell c[2];
    memset(c, 0, sizeof(c));
    c[0].kind = c[1].kind = CK_KNOB;
    c[0].label = "MIX", c[0].v = S->mix, c[0].mx = 100, c[0].x = (int16_t)(ED_X + 50), c[0].y = (int16_t)(CT_Y + 2), c[0].w = 48;
    snprintf(c[0].val, sizeof(c[0].val), "%d%%", S->mix);
    c[1].label = "SMOOTH", c[1].v = S->smooth, c[1].mx = 100, c[1].x = (int16_t)(ED_X + 100), c[1].y = (int16_t)(CT_Y + 2), c[1].w = 52;
    snprintf(c[1].val, sizeof(c[1].val), "%dms", 1 + S->smooth * 4 / 10);
    cells_draw(s, c, 2, s_zone == Z_CTRL ? s_ctl - 1 : -1);
    int rx = ED_X + 158, rw = ED_X + ED_W - rx;
    gfx_fill(s, rx, CT_Y + 2, rw, 44, HEXC(0x16191B));
    audit_border(rx - 1, CT_Y + 1, rw + 2, 46, 0, "gb readout");
    gfx_rect(s, rx - 1, CT_Y + 1, rw + 2, 46, C_LINE);
    char l1[48], l2[48];
    if (sl.n > GB_EDIT_PTS) {
        snprintf(l1, sizeof(l1), "%s", sl.name);
        snprintf(l2, sizeof(l2), "%d points - too detailed to edit", sl.n);
    } else {
        const GBPoint *pt = &sl.pts[s_pt < sl.n ? s_pt : 0];
        snprintf(l1, sizeof(l1), "point %d/%d  beat %.2f", s_pt + 1, sl.n, pt->x + 1.0f);
        if (s_kind) snprintf(l2, sizeof(l2), "vol %d%%  %s %+.2f", (int)(pt->y * 100 + 0.5f), k_modeName(pt->mode), fabsf(pt->t) < 0.005f ? 0.0f : pt->t);
        else snprintf(l2, sizeof(l2), "delay %.2f beat  %s %+.2f", (1 - pt->y) * 8.0f, k_modeName(pt->mode), fabsf(pt->t) < 0.005f ? 0.0f : pt->t);
    }
    ui_text_box(s, F_SMALL, rx + 6, CT_Y + 4, rw - 12, 13, l1, C_TEXT, AL_L);
    ui_text_box(s, F_SMALL, rx + 6, CT_Y + 18, rw - 12, 13, l2, s_kind ? C_GB_VOL : C_GB_TIME, AL_L);
    const char *lane = s_trk ? "this insert only" : gb_lane_active(g) ? "song uses it in some bars" : "playlist: \x12+\x10 a bar";
    ui_text_box(s, F_SMALL, rx + 6, CT_Y + 32, rw - 12, 13, lane, HEXC(0x8C979E), AL_L);
}

static GBEdit *editable(App *a)
{
    GBEdit *e = gb_edit_for(&a->proj.gb, s_kind, cur_slot(a), 1);
    if (!e) app_status(a, "This slot is too detailed to edit (or 8 slots are already edited)");
    return e;
}

static void sort_keep(GBEdit *e)
{
    if (e->n < 2) return;
    e->pts[0].x = 0;
    e->pts[e->n - 1].x = 4;
}

void gb_input(App *a, In *in)
{
    GrossBeat *g = &a->proj.gb;
    if (in->down & BT_CIR) {
        if (s_zone == Z_LIST) a->overlay = OV_NONE;
        else s_zone = Z_LIST;
        return;
    }
    GBSlot sl;
    gb_slot_get(g, s_kind, cur_slot(a), &sl);
    if (s_zone == Z_LIST) {
        int slot = cur_slot(a);
        if (in->rep & BT_UP) slot = (slot + GB_SLOTS - 1) % GB_SLOTS;
        if (in->rep & BT_DOWN) slot = (slot + 1) % GB_SLOTS;
        if (in->stickY) slot = (slot + in->stickY + GB_SLOTS * 4) % GB_SLOTS;
        if (s_kind) gset(a)->volSlot = (uint8_t)slot;
        else gset(a)->timeSlot = (uint8_t)slot;
        if (in->down & BT_TRI) s_kind ^= 1, s_pt = 0;
        if ((in->down & BT_CRO) && in->L) {
            GBEdit *e = gb_edit_for(g, s_kind, slot, 0);
            if (e) {
                hist_push(a);
                e->used = 0;
                app_status(a, "Slot back to the factory curve");
            }
        } else if (in->down & BT_CRO) {
            if (gb_turn_on(a)) app_status(a, gb_slot_name(g, s_kind, slot));
        }
        if (in->rep & BT_RIGHT) s_zone = Z_EDIT, s_pt = 0;
        return;
    }
    if (s_zone == Z_CTRL) {
        if (in->rep & BT_UP) s_zone = Z_EDIT;
        if (in->rep & BT_LEFT) s_ctl = (s_ctl + 2) % 3;
        if (in->rep & BT_RIGHT) s_ctl = (s_ctl + 1) % 3;
        if ((in->down & BT_CRO) && s_ctl == 0) {
            hist_push(a);
            if (gset(a)->on) gset(a)->on = 0;
            else gb_turn_on(a);
        }
        int d = ui_knob_delta(in, 0, 100);
        GBSet *S = gset(a);
        if (s_ctl == 1 && d) S->mix = (uint8_t)(S->mix + d < 0 ? 0 : S->mix + d > 100 ? 100 : S->mix + d);
        if (s_ctl == 2 && d) S->smooth = (uint8_t)(S->smooth + d < 0 ? 0 : S->smooth + d > 100 ? 100 : S->smooth + d);
        return;
    }

    if (in->rep & BT_DOWN) {
        s_zone = Z_CTRL;
        s_ctl = 0;
        return;
    }
    if (sl.n > GB_EDIT_PTS) {
        if (in->rep & BT_LEFT) s_zone = Z_LIST;
        return;
    }
    if (!in->R && (in->rep & BT_LEFT)) {
        if (s_pt == 0) s_zone = Z_LIST;
        else s_pt--;
    }
    if (!in->R && (in->rep & BT_RIGHT) && s_pt < sl.n - 1) s_pt++;
    if (s_pt >= sl.n) s_pt = sl.n - 1;
    int changes = in->stickX || in->stickY || (in->down & (BT_CRO | BT_TRI));
    if (!changes) return;
    GBEdit *e = editable(a);
    if (!e) return;
    if (in->down & (BT_CRO | BT_TRI)) hist_push(a);
    GBPoint *p = &e->pts[s_pt];
    if (in->R && (in->down & BT_CRO)) {
        if (s_pt > 0 && s_pt < e->n - 1 && e->n > 2) {
            memmove(&e->pts[s_pt], &e->pts[s_pt + 1], sizeof(GBPoint) * (size_t)(e->n - s_pt - 1));
            e->n--;
            s_pt--;
            app_status(a, "Point deleted");
        }
        return;
    }
    if (in->down & BT_CRO) {
        if (e->n >= GB_EDIT_PTS) {
            app_status(a, "No room for more points");
            return;
        }
        int at = s_pt < e->n - 1 ? s_pt + 1 : s_pt;
        GBPoint np = e->pts[at];
        const GBPoint *pa = &e->pts[at - 1 < 0 ? 0 : at - 1];
        np.x = (pa->x + e->pts[at].x) / 2;
        GBSlot cur = { e->name, e->n, e->pts };
        np.y = gb_eval(&cur, np.x);
        np.t = 0, np.mode = GBM_CURVE;
        memmove(&e->pts[at + 1], &e->pts[at], sizeof(GBPoint) * (size_t)(e->n - at));
        e->pts[at] = np;
        e->n++;
        s_pt = at;
        return;
    }
    if (in->down & BT_TRI) {
        int k = 0;
        for (int i = 0; i < 6; i++)
            if (k_modes[i] == p->mode) k = i;
        p->mode = (uint8_t)k_modes[(k + 1) % 6];
        if ((p->mode == GBM_STAIRS || p->mode == GBM_PULSE) && fabsf(p->t) < 0.3f) p->t = 0.45f;
        app_status(a, k_modeName(p->mode));
        return;
    }
    if (in->L || in->R) {
        p->t -= in->stickY * 0.01f;
        p->t = p->t < -1 ? -1 : p->t > 1 ? 1 : p->t;
        return;
    }
    if (s_pt > 0 && s_pt < e->n - 1) {
        p->x += in->stickX * (1.0f / 64.0f);
        float lo = e->pts[s_pt - 1].x, hi = e->pts[s_pt + 1].x;
        p->x = p->x < lo ? lo : p->x > hi ? hi : p->x;
    }
    p->y -= in->stickY * (1.0f / 128.0f);
    p->y = p->y < 0 ? 0 : p->y > 1 ? 1 : p->y;
    sort_keep(e);
}
