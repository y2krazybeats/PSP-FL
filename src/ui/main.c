#include <stdio.h>
#include <string.h>
#include <math.h>
#include "pfl.h"
#include "skin.h"
#include "app.h"
#include "audio_ds.h"
#include "storage.h"

static App s_app;
App *G = &s_app;
static uint16_t s_fb[GW * GH] __attribute__((aligned(64)));

#define TB_PAT_X 22
#define TB_PLAY_X 100
#define TB_BPM_X 148
#define TB_POS_X 198
#define TB_PATSEL_X 248
#define TB_PATSEL_W 76
#define TB_VIEW_X 328
#define TB_BAT_X 436
#define TB_CPU_X 451

static const int k_viewIcon[SC_COUNT] = { IC_BROWSER, IC_RACK, IC_ROLL, IC_PLAYLIST, IC_MIXER };

static void tb_button(Surf *s, int x, int w, int on)
{
    audit_border(x, 3, w, 16, 1, "toolbar button");
    gfx_round(s, x, 3, w, 16, C_LINE);
    gfx_grad(s, x + 1, 4, w - 2, 14, on ? HEXC(0x5D686F) : HEXC(0x4F5A61), on ? HEXC(0x4A545A) : HEXC(0x434C52));
}

static void spectrum(App *a, Surf *s)
{
    static const int k_hz[8] = { 60, 120, 250, 500, 1000, 2500, 6000, 12000 };
    static int lvl[8], peak[8], pkHold[8];
    static int16_t buf[256];
    int x0 = TB_CPU_X, y0 = 3, w = 27, h = 16;
    gfx_round(s, x0, y0, w, h, C_LCD);
    audit_border(x0, y0, w, h, 1, "spectrum box");
    if (a->tr.playing) {
        audio_scope(buf, 256);
        for (int b = 0; b < 8; b++) {
            float c = 2.0f * cosf(6.2831853f * k_hz[b] / 44100.0f * (k_hz[b] < 400 ? 1.0f : 1.0f)), s1 = 0, s2 = 0;
            for (int i = 0; i < 256; i++) {
                float s0 = buf[i] / 32768.0f + c * s1 - s2;
                s2 = s1, s1 = s0;
            }
            float mag = s1 * s1 + s2 * s2 - c * s1 * s2;
            int v = mag > 0 ? (int)(sqrtf(mag) * 3.0f) : 0;
            if (v > 12) v = 12;
            lvl[b] = v > lvl[b] ? v : (lvl[b] > 0 ? lvl[b] - 1 : 0);
        }
    } else
        for (int b = 0; b < 8; b++) lvl[b] = lvl[b] > 0 ? lvl[b] - 1 : 0;
    for (int b = 0; b < 8; b++) {
        if (lvl[b] >= peak[b]) peak[b] = lvl[b], pkHold[b] = 20;
        else if (pkHold[b] > 0) pkHold[b]--;
        else if (peak[b] > 0) peak[b]--;
        int bx = x0 + 2 + b * 3, base = y0 + h - 3;
        for (int k = 0; k < 12; k++) gfx_fill(s, bx, base - k, 2, 1, k < lvl[b] ? (k > 9 ? C_REC : k > 6 ? C_ACCENT : C_GREEN) : HEXC(0x262E32));
        if (peak[b] > 0) gfx_fill(s, bx, base - peak[b], 2, 1, C_TEXT);
    }
}

static int s_bat = -2, s_chg, s_batWarned = 100, s_backupAge;
static unsigned s_backupEdits;
static void battery_poll(App *a)
{
    if (s_bat != -2 && a->frame % 120) return;
    s_bat = plat_battery();
    s_chg = plat_charging();
    if (s_backupAge > 0) s_backupAge--;
    if (s_bat < 0 || s_chg || s_bat > 25) { s_batWarned = 100; return; }
    if (s_bat <= 5) {
        if (a->dirty && a->edits != s_backupEdits && s_backupAge == 0) {
            act_backup(a);
            s_backupEdits = a->edits;
            s_backupAge = 15;
        } else if (s_batWarned > 5 && !a->dirty) app_status(a, "Battery 5% - plug in the charger");
        s_batWarned = 5;
    } else if (s_bat <= 10 && s_batWarned > 10) {
        s_batWarned = 10;
        app_status(a, "Battery 10% - save your song");
    } else if (s_bat <= 20 && s_batWarned > 20) {
        s_batWarned = 20;
        app_status(a, "Battery 20%");
    }
}

static void battery(Surf *s)
{
    int x = TB_BAT_X, y = 7, w = 10, h = 8;
    Col edge = HEXC(0x9AA6AD);
    gfx_rect(s, x, y, w, h, edge);
    gfx_fill(s, x + w, y + 2, 2, h - 4, edge);
    if (s_bat < 0) {
        gfx_fill(s, x + 2, y + 2, w - 4, h - 4, C_GREEN);
    } else {
        int fill = (s_bat * (w - 4) + 99) / 100;
        if (fill > w - 4) fill = w - 4;
        Col c = s_chg ? C_GREEN : s_bat <= 10 ? C_REC : s_bat <= 25 ? C_ACCENT : HEXC(0xC7D0D5);
        if (fill > 0) gfx_fill(s, x + 2, y + 2, fill, h - 4, c);
    }
    audit_obj(x, y, w + 2, h, "(battery)");
}

static void draw_toolbar(App *a, Surf *s)
{
    Project *p = &a->proj;
    char b[32];
    gfx_grad(s, 0, 0, GW, TB_H, C_TB_TOP, C_TB_BOT);
    gfx_hline(s, 0, TB_H - 1, GW, C_LINE);
    audit_line(0, TB_H - 1, GW, 1, "toolbar line");
    ui_fruit(s, 5, 3);
    audit_inside(5, 3, 13, 15, 0, 0, 22, TB_H - 1, 1, "toolbar fruit");

    for (int i = 0; i < 2; i++) {
        int x = i ? TB_PAT_X + 34 : TB_PAT_X, w = i ? 40 : 32, on = (p->songMode != 0) == i;
        tb_button(s, x, w, on);
        gfx_fill(s, x + 4, 8, 3, 6, on ? C_ACCENT : HEXC(0x2E3539));
        audit_inside(x + 4, 8, 3, 6, x, 3, w, 16, 1, "PAT/SONG led");
        ui_text_box(s, F_SMALL, x + 9, 3, w - 11, 16, i ? "SONG" : "PAT", on ? C_TEXT : HEXC(0x9AA6AD), AL_C);
    }
    tb_button(s, TB_PLAY_X, 22, a->tr.playing);
    gfx_tri(s, TB_PLAY_X + 8, 6, 7, 10, 0, a->tr.playing ? C_PLAY : HEXC(0xC7D0D5));
    audit_inside(TB_PLAY_X + 8, 6, 7, 10, TB_PLAY_X, 3, 22, 16, 1, "play icon");
    tb_button(s, TB_PLAY_X + 24, 22, 0);
    gfx_fill(s, TB_PLAY_X + 31, 7, 8, 8, a->tr.playing ? HEXC(0xC7D0D5) : C_ACCENT);
    audit_inside(TB_PLAY_X + 31, 7, 8, 8, TB_PLAY_X + 24, 3, 22, 16, 3, "stop icon");

    snprintf(b, sizeof(b), "%d.000", p->bpm);
    ui_lcd(s, TB_BPM_X, 3, 46, 16, b, C_LCD_TXT);
    int len = p->pat[p->curPat].lenSteps ? p->pat[p->curPat].lenSteps : 16;
    int bar = 1, beat = 1, st = 0;
    if (a->tr.playing) {
        int step = p->songMode ? a->tr.step : a->tr.step % len;
        bar = p->songMode ? a->tr.bar + 1 : step / 16 + 1;
        beat = (step % 16) / 4 + 1;
        st = step % 4;
    } else if (p->songMode) bar = p->playFrom + 1;
    snprintf(b, sizeof(b), "%d:%d:%d", bar, beat, st + 1);
    ui_lcd(s, TB_POS_X, 3, 46, 16, b, a->tr.playing ? C_ACCENT : C_LCD_TXT);

    gfx_round(s, TB_PATSEL_X, 3, TB_PATSEL_W, 16, C_LCD);
    gfx_fill(s, TB_PATSEL_X + 3, 6, 4, 10, PAT_COL(p->pat[p->curPat].color));
    audit_inside(TB_PATSEL_X + 3, 6, 4, 10, TB_PATSEL_X, 3, TB_PATSEL_W, 16, 1, "pattern swatch");
    snprintf(b, sizeof(b), "%s", p->pat[p->curPat].name);
    ui_text_box(s, F_SMALL, TB_PATSEL_X + 11, 3, TB_PATSEL_W - 26, 16, ui_fit(F_SMALL, b, TB_PATSEL_W - 26), C_TEXT, AL_L);
    gfx_tri(s, TB_PATSEL_X + TB_PATSEL_W - 11, 9, 7, 4, 2, HEXC(0xAEB9C0));
    audit_inside(TB_PATSEL_X + TB_PATSEL_W - 11, 9, 7, 4, TB_PATSEL_X + TB_PATSEL_W - 18, 3, 18, 16, 1, "pattern arrow");

    for (int i = 0; i < SC_COUNT; i++) {
        int x = TB_VIEW_X + i * 21, on = (int)a->scr == i;
        tb_button(s, x, 20, on);
        ui_icon(s, x + 4, 5, k_viewIcon[i], on ? C_ACCENT : HEXC(0x8C979E));
        audit_inside(x + 4, 5, 12, 12, x, 3, 20, 16, 3, "view icon");
    }
    battery(s);
    spectrum(a, s);
}

static void draw_hints(App *a, Surf *s)
{
    if (a->statusT > 0) {
        ui_hint_bg(s);
        ui_text_box(s, F_SMALL, HINT_PAD, GH - HINT_H + 1, GW - HINT_PAD * 2, HINT_H - 1, a->status, HEXC(0xFFC27A), AL_C);
        return;
    }
    static const char *const br[] = { "\x0E""load", "\x10""folder as kit", "\x11""play", "\x12\x13""windows", "\x1C""menu" };
    static const char *const rk[] = { "\x0E""step", "\x0F""clear", "\x10""channel", "\x11""play", "\x12\x13""windows" };
    static const char *const ro[] = { "\x0E""note", "\x0F""delete", "\x10""chords", "\x11""play", "\x12\x13""windows" };
    static const char *const pl[] = { "\x0E""place", "\x0F""delete", "\x12+\x1E""pattern", "\x11""play", "\x12\x13""windows" };
    const char *const mx[] = { KNOB_HINT, "\x0E""solo", "\x0F""mute", "\x11""play", "\x12\x13""windows" };
    const char *const ov[] = { "\x05""move", KNOB_HINT, "\x0E""ok", "\x0F""close" };
    if (a->overlay == OV_GB) {
        static const char *const gl[] = { "\x1E""slot", "\x10""time / vol", "\x0E""on", "\x1B""edit", "\x0F""close" };
        static const char *const ge[] = { "\x06""move", "\x0E""add", "\x13+\x0E""delete", "\x10""type", "\x12+\x06""curve", "\x0F""back" };
        const char *const gc[] = { "\x1F""pick", KNOB_HINT, "\x0E""on / off", "\x18""editor", "\x0F""back" };
        int z = gb_zone();
        if (z == 0) ui_hints(s, gl, 5);
        else if (z == 1) ui_hints(s, ge, 6);
        else ui_hints(s, gc, 5);
        return;
    }
    if (a->overlay == OV_CHOP) {
        static const char *const cp[] = { "\x12""auto chop", "\x13""timed", "\x1D""till end", "\x0F""done" };
        ui_hints(s, cp, 4);
        return;
    }
    if (a->overlay == OV_CHAN && chan_focus_slice(a)) {
        static const char *const cs[] = { "\x05""move", "\x0E""slice mode", "\x10""chop by hand", "\x0F""close" };
        ui_hints(s, cs, 4);
        return;
    }
    if (a->overlay == OV_SETTINGS) {
        static const char *const st[] = { "\x1E""pick", "\x1F""change", "\x0E""next value", "\x0F""save & close" };
        ui_hints(s, st, 4);
        return;
    }
    if (a->overlay == OV_AUTO) {
        static const char *const ae[] = { "\x1A\x1B""point", "\x06\x18\x19""move", "\x0E""add point", "\x11""delete", "\x0F""done" };
        ui_hints(s, ae, 5);
        return;
    }
    if (a->overlay == OV_AUTOTGT) {
        static const char *const at[] = { "\x1E""pick", "\x0E""make the clip", "\x0F""cancel" };
        ui_hints(s, at, 3);
        return;
    }
    if (a->overlay == OV_USB) {
        static const char *const ub[] = { "\x0F""done - USB off" };
        ui_hints(s, ub, 1);
        return;
    }
    if (a->overlay == OV_CONFIRM) {
        static const char *const cf[] = { "\x1F""pick", "\x0E""ok", "\x0F""cancel" };
        ui_hints(s, cf, 3);
        return;
    }
    if (a->overlay == OV_SHARE) {
        static const char *const sh[] = { "\x10""other network", "\x0E""retry", "\x0F""close + Wi-Fi off" };
        ui_hints(s, sh, 3);
        return;
    }
    if (a->overlay == OV_JAM) {
        static const char *const j0[] = { "\x1E""pick", "\x0E""ok", "\x0F""close" };
        static const char *const j1[] = { "\x05""pick", "\x0E""ok", "\x0F""back to the beat" };
        ui_hints(s, jam_on() ? j1 : j0, 3);
        return;
    }
    if (a->overlay == OV_QUAD) {
        const char *const qd[] = { "\x05""move", KNOB_HINT, "\x10""layer", "\x0E""hear C4", "\x0F""back" };
        ui_hints(s, qd, 5);
        return;
    }
    if (a->overlay == OV_SAVEAS) {
        static const char *const sa[] = { "\x1E""pick", "\x0E""ok", "\x0F""back" };
        ui_hints(s, sa, 3);
        return;
    }
    if (a->overlay == OV_PATMENU) {
        static const char *const pm[] = { "\x1E""pick", "\x0E""ok", "\x0F""close" };
        ui_hints(s, pm, 3);
        return;
    }
    if (a->overlay == OV_COLOUR) {
        static const char *const cp[] = { "\x05""pick", "\x0E""use it", "\x0F""cancel" };
        ui_hints(s, cp, 3);
        return;
    }
    if (a->overlay == OV_THEME) {
        static const char *const t0[] = { "\x1E""theme", "\x0E""My Theme colours", "\x0F""save & close" };
        static const char *const t1[] = { "\x1E""colour", "\x0E""change it", "\x11""reset", "\x0F""back" };
        static const char *const t2[] = { "\x05""pick", "\x0E""use it", "\x0F""back" };
        int z = theme_zone();
        if (z == 0) ui_hints(s, t0, 3);
        else if (z == 1) ui_hints(s, t1, 4);
        else ui_hints(s, t2, 3);
        return;
    }
    if (a->overlay == OV_HELP) {
        static const char *const hp[] = { "\x1E""topic", "\x0F""close" };
        ui_hints(s, hp, 2);
        return;
    }
    if (a->overlay == OV_SYRUM) {
        const char *const sy[] = { "\x05""move", KNOB_HINT, "\x10""next page", "\x0E""hear C4", "\x0F""back" };
        ui_hints(s, sy, 5);
        return;
    }
    if (a->overlay && a->overlay != OV_KB) {
        ui_hints(s, ov, 4);
        return;
    }
    if (a->overlay == OV_KB) {
        static const char *const kb[] = { "\x0E""type", "\x11""delete", "\x10""space", "\x1D""done", "\x0F""cancel" };
        ui_hints(s, kb, 5);
        return;
    }
    static const char *const ros[] = { "\x13+\x05""move", "\x12+\x11""duplicate", "\x13+\x11""paste", "\x0F""delete", "\x0E""deselect" };
    if ((a->scr == SC_ROLL && roll_sel_count(a)) || (a->scr == SC_PLAYLIST && pl_sel_count(a))) {
        ui_hints(s, ros, 5);
        return;
    }
    const char *const *t[SC_COUNT] = { br, rk, ro, pl, mx };
    ui_hints(s, t[a->scr], 5);
}

static void draw_perf(Surf *s)
{
    const UiPerf *p = ui_perf();
    char b[48];
    if (p->valid) snprintf(b, sizeof(b), "%d fps  draw %u.%u ms  audio %d%%", (p->fps10 + 5) / 10, (unsigned)(p->drawUs / 1000),
        (unsigned)(p->drawUs / 100 % 10), p->audioPct);
    else snprintf(b, sizeof(b), "measuring...");
    int w = ui_tw(F_SMALL, b) + 10, x = GW - w - 4, y = GH - HINT_H - 16;
    audit_overlay(x, y, w, 14);
    gfx_blend(s, x, y, w, 14, HEXC(0x000000), 11);
    gfx_rect(s, x, y, w, 14, HEXC(0x4E585F));
    ui_text_box(s, F_SMALL, x + 5, y, w - 10, 14, b, C_GREEN, AL_C);
}

static void draw_all(App *a)
{
    Surf *s = &a->s;
    audit_frame();
    gfx_fill(s, 0, TB_H, GW, GH - TB_H - HINT_H, HEXC(0x2B3236));
    switch (a->scr) {
    case SC_BROWSER: br_draw(a, s); break;
    case SC_RACK: rack_draw(a, s); break;
    case SC_ROLL: roll_draw(a, s); break;
    case SC_PLAYLIST: pl_draw(a, s); break;
    case SC_MIXER: mix_draw(a, s); break;
    default: break;
    }
    switch (a->overlay) {
    case OV_CHAN: chan_draw(a, s); break;
    case OV_SYRUM: syr_draw(a, s); break;
    case OV_FILES: files_draw(a, s); break;
    case OV_HELP: help_draw(a, s); break;
    case OV_CHORD: chord_draw(a, s); break;
    case OV_KB: kb_draw(a, s); break;
    case OV_GB: gb_draw(a, s); break;
    case OV_SETTINGS: settings_draw(a, s); break;
    case OV_THEME: theme_draw(a, s); break;
    case OV_PATMENU: patmenu_draw(a, s); break;
    case OV_COLOUR: colour_draw(a, s); break;
    case OV_USB: usb_draw(a, s); break;
    case OV_AUTOTGT: autotgt_draw(a, s); break;
    case OV_AUTO: auto_draw(a, s); break;
    case OV_CONFIRM: confirm_draw(a, s); break;
    case OV_SAVEAS: saveas_draw(a, s); break;
    case OV_QUAD: quad_draw(a, s); break;
    case OV_CHOP: chop_draw(a, s); break;
    case OV_SHARE: share_draw(a, s); break;
    case OV_JAM: jam_draw(a, s); break;
    default: break;
    }
    draw_toolbar(a, s);
    if (a->overlay == OV_MENU) menu_draw(a, s);
    draw_hints(a, s);
    if (g_set.perf) draw_perf(s);
}

static Col s_themed[GW * GH] __attribute__((aligned(64)));
void ui_present(const Col *px)
{
    if (skin_get() != SKIN_CLASSIC && skin_apply(px, s_themed, GW * GH)) plat_present(s_themed);
    else plat_present(px);
}

void ui_frame_present(App *a)
{
    draw_all(a);
    ui_present(a->s.px);
}

static void poll_audio(App *a)
{
    if ((a->frame & 3) == 0) {
        uint16_t pk[MIX_TRACKS][2];
        int cl;
        audio_peaks(pk, &cl);
        for (int k = 0; k < MIX_TRACKS; k++)
            for (int c = 0; c < 2; c++) {
                int d = a->peaks[k][c] * 3 / 4;
                a->peaks[k][c] = (uint16_t)(pk[k][c] > d ? pk[k][c] : d);
            }
        a->clipped = cl ? 8 : (a->clipped > 0 ? a->clipped - 1 : 0);
    }
    if ((a->frame & 31) == 0) a->cpu = audio_cpu_percent();
}

static void read_input(In *in)
{
    static uint32_t prev, lUsed, rUsed;
    static int repT[32];
    PadRaw p;
    memset(&p, 0, sizeof(p));
    plat_pad(&p);
    /* Settings > Touch: 0 front + back, 1 front only, 2 back only, 3 off */
    if (g_set.touch == 2 || g_set.touch == 3) p.touch = 0;
    if (g_set.touch == 1 || g_set.touch == 3) p.rear = 0;
    memset(in, 0, sizeof(*in));
    {
        static int was, sx, sy, moved;
        static uint32_t lastUpFrame, fr;
        static int lastX, lastY;
        fr++;
        if (p.touch) {
            if (!was) {
                in->tDown = 1;
                sx = p.tx, sy = p.ty, moved = 0;
                int dx = p.tx - lastX, dy = p.ty - lastY;
                in->tDouble = fr - lastUpFrame < 20 && dx * dx + dy * dy < 100;
            }
            in->tHeld = 1;
            if ((p.tx - sx) * (p.tx - sx) + (p.ty - sy) * (p.ty - sy) > 36) moved = 1;
        } else if (was) {
            in->tUp = 1;
            lastUpFrame = fr;
            lastX = sx, lastY = sy;
        }
        in->tx = p.touch ? p.tx : lastX, in->ty = p.touch ? p.ty : lastY;
        in->tsx = sx, in->tsy = sy, in->tMoved = moved;
        was = p.touch;
    }
    in->held = p.held;
    in->down = p.held & ~prev;
    in->up = prev & ~p.held;
    in->ax = p.ax;
    in->ay = p.ay;
    for (int b = 0; b < 16; b++) {
        uint32_t m = 1u << b;
        if (in->down & m) {
            in->rep |= m;
            repT[b] = 0;
        } else if (p.held & m) {
            if (++repT[b] >= 14 && ((repT[b] - 14) % 3) == 0) in->rep |= m;
        }
    }
    in->L = (p.held & BT_L) != 0 || (p.rear & 1);
    in->R = (p.held & BT_R) != 0 || (p.rear & 2);
    if (in->down & BT_L) lUsed = 0;
    if (in->down & BT_R) rUsed = 0;
    if ((p.held & BT_L) && (in->down & ~BT_L)) lUsed = 1;
    if ((p.held & BT_R) && (in->down & ~BT_R)) rUsed = 1;
    if ((p.held & BT_L) && (p.ax || p.ay)) lUsed = 1;
    if ((p.held & BT_R) && (p.ax || p.ay)) rUsed = 1;
    if (p.rear & 1) lUsed = 1;
    if (p.rear & 2) rUsed = 1;
    if ((in->up & BT_L) && !lUsed && !(p.held & BT_R)) in->lTap = 1;
    if ((in->up & BT_R) && !rUsed && !(p.held & BT_L)) in->rTap = 1;
    if ((p.held & BT_L) && (p.held & BT_R)) lUsed = rUsed = 1;
    static int accY, accX;
    if (p.ay) {
        accY += p.ay * p.ay * (p.ay > 0 ? 1 : -1) / 64;
        while (accY >= 700) in->stickY++, accY -= 700;
        while (accY <= -700) in->stickY--, accY += 700;
    } else accY = 0;
    if (p.ax) {
        accX += p.ax * p.ax * (p.ax > 0 ? 1 : -1) / 64;
        while (accX >= 700) in->stickX++, accX -= 700;
        while (accX <= -700) in->stickX--, accX += 700;
    } else accX = 0;
    prev = p.held;
}

static void handle(App *a, In *in)
{
    if ((in->tDown || in->tHeld || in->tUp) && touch_handle(a, in)) return;
    if (in->L && !in->R && (in->down & BT_CIR)) {
        hist_undo(a, 0);
        return;
    }
    if (in->R && !in->L && (in->down & BT_CIR)) {
        hist_undo(a, 1);
        return;
    }
    if (a->overlay == OV_KB) {
        kb_input(a, in);
        return;
    }
    if ((in->down & BT_SQU) && !((in->L || in->R) && !a->overlay && (a->scr == SC_ROLL || a->scr == SC_PLAYLIST || a->scr == SC_RACK))) act_play_toggle(a);
    if (in->down & BT_SELECT) {
        if (a->overlay == OV_MENU) a->overlay = OV_NONE;
        else {
            a->overlay = OV_MENU;
            a->ovSel = 0;
        }
        return;
    }
    if ((in->down & BT_START) && !a->overlay) {
        a->proj.songMode ^= 1;
        audio_stop();
        app_status(a, a->proj.songMode ? "SONG: plays the playlist" : "PAT: loops the pattern you're on");
        return;
    }
    switch (a->overlay) {
    case OV_CHAN: chan_input(a, in); return;
    case OV_MENU: menu_input(a, in); return;
    case OV_FILES: files_input(a, in); return;
    case OV_SYRUM: syr_input(a, in); return;
    case OV_HELP: help_input(a, in); return;
    case OV_CHORD: chord_input(a, in); return;
    case OV_GB: gb_input(a, in); return;
    case OV_SETTINGS: settings_input(a, in); return;
    case OV_THEME: theme_input(a, in); return;
    case OV_PATMENU: patmenu_input(a, in); return;
    case OV_COLOUR: colour_input(a, in); return;
    case OV_USB: usb_input(a, in); return;
    case OV_AUTOTGT: autotgt_input(a, in); return;
    case OV_AUTO: auto_input(a, in); return;
    case OV_CONFIRM: confirm_input(a, in); return;
    case OV_SAVEAS: saveas_input(a, in); return;
    case OV_QUAD: quad_input(a, in); return;
    case OV_CHOP: chop_input(a, in); return;
    case OV_SHARE: share_input(a, in); return;
    case OV_JAM: jam_input(a, in); return;
    default: break;
    }
    if (in->lTap || in->rTap) {
        a->sndTarget = -1;
        act_set_screen(a, (Screen)((a->scr + (in->lTap ? SC_COUNT - 1 : 1)) % SC_COUNT));
        return;
    }
    switch (a->scr) {
    case SC_BROWSER: br_input(a, in); break;
    case SC_RACK: rack_input(a, in); break;
    case SC_ROLL: roll_input(a, in); break;
    case SC_PLAYLIST: pl_input(a, in); break;
    case SC_MIXER: mix_input(a, in); break;
    default: break;
    }
}

extern const uint16_t g_splash[480 * 272];
static void splash(App *a, const char *step)
{
    plat_log(step);
    Surf *s = &a->s;
    memcpy(s->px, g_splash, sizeof(g_splash));
    plat_present(s->px);
}

static uint32_t s_pAcc[4], s_pN, s_lastShown;
static int s_idle;

static int frame_wanted(App *a, const In *in)
{
    if (plat_shot_pending()) return 1;
    if (in->held || in->down || in->up || in->ax || in->ay) s_idle = 0;
    else if (s_idle < 1000) s_idle++;
    if (a->tr.playing || audio_voices() > 0) {
        if (g_set.fps30 && s_idle > 0) return !(a->frame & 1);
        return 1;
    }
    if (g_set.saver && s_idle > 120 && a->statusT <= 0) return !(a->frame & 3);
    return 1;
}
static UiPerf s_perf;
const UiPerf *ui_perf(void) { return &s_perf; }
static void perf_add(uint32_t handle, uint32_t draw, uint32_t present, uint32_t frame)
{
    s_pAcc[0] += handle, s_pAcc[1] += draw, s_pAcc[2] += present, s_pAcc[3] += frame;
    if (++s_pN < 120) return;
    s_perf.handleUs = s_pAcc[0] / s_pN;
    s_perf.drawUs = s_pAcc[1] / s_pN;
    s_perf.presentUs = s_pAcc[2] / s_pN;
    s_perf.fps10 = s_pAcc[3] ? (int)(10000000ull * s_pN / s_pAcc[3]) : 0;
    s_perf.audioPct = G->cpu;
    s_perf.valid = 1;
    memset(s_pAcc, 0, sizeof(s_pAcc));
    s_pN = 0;
#ifdef PFL_AUTOTEST
    char msg[96];
    snprintf(msg, sizeof(msg), "perf: input %u us, draw %u us, present %u us, %d.%d fps, audio %d%%",
        (unsigned)s_perf.handleUs, (unsigned)s_perf.drawUs, (unsigned)s_perf.presentUs, s_perf.fps10 / 10,
        s_perf.fps10 % 10, s_perf.audioPct);
    plat_log(msg);
#endif
}

int main(int argc, char **argv)
{
    if (argc > 0) plat_set_exe_path(argv[0]);
    plat_init();
    plat_set_shot_hook(audit_shot);
    App *a = G;
    a->s.px = s_fb;
    engine_default_project(&a->proj);
    a->scr = SC_RACK;
    a->prLowKey = 50;
    a->prKey = 60;
    a->prSnap = DSFL_TICKS_PER_STEP;
    a->prLen = 2 * DSFL_TICKS_PER_STEP;
    a->prVel = 100;
    a->prZoom = 2;
    a->plZoom = 1;
    a->sndTarget = -1;
    a->mxRow = -2;
    splash(a, "Starting...");
    plat_migrate_old_root();
    storage_init();
    splash(a, "Starting audio...");
    audio_init(&a->proj, &a->tr);
    splash(a, "Loading sounds...");
    char msg[64];
    audio_load_kit_and_channels(msg, sizeof(msg));
    br_prepare();
    audio_scope_enable(1);
    {
        PadRaw pr;
        plat_pad(&pr);
        if ((pr.held & (BT_L | BT_R)) == (BT_L | BT_R)) {
            settings_save();
            plat_log("L+R held: settings reset to defaults");
        } else settings_load();
    }
    settings_apply(-1);
    plat_log("settings applied");
    plat_log("sounds loaded, starting the main loop");
    app_status(a, msg[0] ? msg : "Welcome to PSP-FL");
    while (plat_running()) {
        In in;
        read_input(&in);

        uint32_t t0 = plat_us();
        app_lock();
        handle(a, &in);
        poll_audio(a);
        app_unlock();
        plat_check_unlocked();
        battery_poll(a);
        autosave_tick(a);
        if (a->overlay == OV_SHARE) share_tick(a);
        jam_ui_tick(a);
        if (a->statusT > 0) a->statusT--;
        uint32_t t1 = plat_us();
        if (frame_wanted(a, &in)) {
            draw_all(a);
            uint32_t t2 = plat_us();
            ui_present(a->s.px);
            uint32_t t3 = plat_us();
            perf_add(t1 - t0, t2 - t1, t3 - t2, t3 - s_lastShown);
            s_lastShown = t3;
        } else plat_wait_vblank();
        a->frame++;
        if (a->frame == 2 || a->frame == 300) plat_log(a->frame == 2 ? "first frame drawn" : "running fine after 5 s");
    }
    audio_stop();
    plat_quit();
    return 0;
}
