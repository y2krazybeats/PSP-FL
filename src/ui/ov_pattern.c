#include <stdio.h>
#include <string.h>
#include "pfl.h"
#include "app.h"
#include "plat.h"
#include "storage.h"
#include "wifi_http.h"
#include "qrcodegen.h"

enum { PM_NEW, PM_RENAME, PM_CLONE, PM_COLOUR, PM_DELETE, PM_SEP, PM_AUTO, PM_TRENAME, PM_TCOLOUR, PM_N };
static const char *k_pm[PM_N] = { "New empty pattern", "Rename pattern", "Clone pattern", "Pattern colour...", "Delete pattern", "",
    "New automation clip...", "Rename track", "Track colour..." };
#define PM_X 150
#define PM_Y (TB_H + 40)
#define PM_W 180
#define PM_RH 14
#define PM_SEP_H 6
static int s_pm;

static int pm_y(int i)
{
    int y = PM_Y + TITLE_H + 4;
    for (int k = 0; k < i; k++) y += k_pm[k][0] ? PM_RH : PM_SEP_H;
    return y;
}

void patmenu_open(App *a)
{
    a->overlay = OV_PATMENU;
    s_pm = 0;
}

void patmenu_draw(App *a, Surf *s)
{
    Project *p = &a->proj;
    char t[48];
    snprintf(t, sizeof(t), "Pattern - %s", p->pat[p->curPat].name);
    int h = pm_y(PM_N) - PM_Y + 4;
    ui_dialog(s, PM_X, PM_Y, PM_W, h, t);
    for (int i = 0; i < PM_N; i++) {
        int y = pm_y(i);
        if (!k_pm[i][0]) {
            gfx_hline(s, PM_X + 6, y + PM_SEP_H / 2, PM_W - 12, C_LINE);
            continue;
        }
        if (i == s_pm) gfx_fill(s, PM_X + 3, y, PM_W - 6, PM_RH - 1, HEXC(0x4A555C));
        char b[48];
        if (i == PM_TRENAME || i == PM_TCOLOUR) snprintf(b, sizeof(b), "%s  (track %d)", k_pm[i], a->plTrack + 1);
        else snprintf(b, sizeof(b), "%s", k_pm[i]);
        ui_text_box(s, F_SMALL, PM_X + 10, y, PM_W - 20, PM_RH - 1, b, i == s_pm ? HEXC(0xFFC27A) : C_TEXT, AL_L);
    }
}

void patmenu_input(App *a, In *in)
{
    Project *p = &a->proj;
    if (in->rep & BT_UP) do s_pm = (s_pm + PM_N - 1) % PM_N; while (!k_pm[s_pm][0]);
    if (in->rep & BT_DOWN) do s_pm = (s_pm + 1) % PM_N; while (!k_pm[s_pm][0]);
    if (in->down & BT_CIR) { a->overlay = OV_NONE; return; }
    if (!(in->down & BT_CRO)) return;
    a->overlay = OV_NONE;
    int cur = p->curPat;
    switch (s_pm) {
    case PM_NEW:
        for (int i = 0; i < DSFL_PATTERNS; i++)
            if (engine_pattern_empty(p, i)) {
                act_set_pattern(a, i);
                app_status(a, "New empty pattern - fill it in the Channel rack");
                return;
            }
        app_status(a, "All 32 patterns are in use");
        break;
    case PM_RENAME: kb_open(a, KB_PATTERN, p->pat[cur].name); break;
    case PM_CLONE: {
        hist_push(a);
        app_lock();
        int d = engine_pattern_clone(p, cur);
        app_unlock();
        if (d < 0) app_status(a, "No empty pattern to clone into");
        else {
            act_set_pattern(a, d);
            app_status(a, "Cloned - now editing the copy");
        }
        break;
    }
    case PM_COLOUR: colour_open(a, COL_PATTERN, cur); break;
    case PM_DELETE:
        hist_push(a);
        app_lock();
        engine_pattern_delete(p, cur);
        app_unlock();
        app_status(a, "Pattern deleted (Undo: L + Circle)");
        break;
    case PM_AUTO: autotgt_open(a); break;
    case PM_TRENAME: kb_open(a, KB_TRACK, p->trackName[a->plTrack]); break;
    case PM_TCOLOUR: colour_open(a, COL_TRACK, a->plTrack); break;
    }
}

#define CP_W 196
#define CP_H 132
#define CP_X 170
#define CP_Y (TB_H + 46)
#define CP_SW 40
#define CP_SH 18
#define CP_GAP 6
static int s_target, s_idx, s_sel;

static uint8_t *colour_slot(App *a)
{
    Project *p = &a->proj;
    if (s_target == COL_CHANNEL) return &p->ch[s_idx].color;
    if (s_target == COL_TRACK) return &p->trackColor[s_idx];
    return NULL;
}

void colour_open(App *a, int target, int idx)
{
    s_target = target;
    s_idx = idx;
    uint8_t *slot = colour_slot(a);
    s_sel = slot ? *slot : 1 + a->proj.pat[idx].color;
    a->overlay = OV_COLOUR;
}

void colour_draw(App *a, Surf *s)
{
    Project *p = &a->proj;
    char t[48];
    snprintf(t, sizeof(t), "Colour - %s", s_target == COL_CHANNEL ? p->ch[s_idx].name : s_target == COL_PATTERN ? p->pat[s_idx].name : "track");
    if (s_target == COL_TRACK) snprintf(t, sizeof(t), "Colour - track %d", s_idx + 1);
    ui_dialog(s, CP_X, CP_Y, CP_W, CP_H, t);
    int gx = CP_X + (CP_W - (4 * CP_SW + 3 * CP_GAP)) / 2, gy = CP_Y + TITLE_H + 8;
    for (int i = 0; i < DSFL_COLOURS; i++) {
        int x = gx + (i % 4) * (CP_SW + CP_GAP), y = gy + (i / 4) * (CP_SH + 4);
        gfx_round(s, x, y, CP_SW, CP_SH, C_LINE);
        gfx_grad(s, x + 1, y + 1, CP_SW - 2, CP_SH - 2, gfx_mix(PAT_COL(i), HEXC(0xFFFFFF), 3), PAT_COL(i));
        audit_border(x, y, CP_SW, CP_SH, 1, "colour swatch");
        if (s_sel == i + 1) ui_focus(s, x - 2, y - 2, CP_SW + 4, CP_SH + 4);
    }
    if (s_target != COL_PATTERN) {
        int by = gy + 4 * (CP_SH + 4) + 2;
        ui_btn(s, gx, by, 4 * CP_SW + 3 * CP_GAP, 14, "Automatic", 0, s_sel == 0);
    }
}

void colour_input(App *a, In *in)
{
    int hasAuto = s_target != COL_PATTERN;
    if (in->rep & BT_LEFT) s_sel = s_sel <= 1 ? (s_sel ? DSFL_COLOURS : 0) : s_sel - 1;
    if (in->rep & BT_RIGHT) s_sel = s_sel == 0 ? 0 : s_sel % DSFL_COLOURS + 1;
    if (in->rep & BT_UP) s_sel = s_sel == 0 ? 13 : s_sel > 4 ? s_sel - 4 : (hasAuto ? 0 : s_sel + 12);
    if (in->rep & BT_DOWN) s_sel = s_sel == 0 ? 1 : s_sel + 4 <= DSFL_COLOURS ? s_sel + 4 : (hasAuto ? 0 : s_sel - 12);
    if (!hasAuto && s_sel == 0) s_sel = 1;
    if (in->down & BT_CIR) { a->overlay = OV_NONE; return; }
    if (in->down & BT_CRO) {
        hist_push(a);
        uint8_t *slot = colour_slot(a);
        if (slot) *slot = (uint8_t)s_sel;
        else a->proj.pat[s_idx].color = (uint8_t)(s_sel - 1);
        a->overlay = OV_NONE;
        app_status(a, s_sel ? "Colour set" : "Colour: automatic");
    }
}

#define UB_W 320
#define UB_H 168
#define UB_X ((GW - UB_W) / 2)
#define UB_Y (TB_H + 24)
static int s_usbErr;

void usb_open(App *a)
{
    if (a->tr.playing) act_play_toggle(a);
    settings_save();
    browser_usb_begin();
    storage_block(1);
    s_usbErr = plat_usb_start();
    if (s_usbErr) storage_block(0);
    a->overlay = OV_USB;
}

static void usb_icon(Surf *s, int x, int y, Col c)
{
    gfx_fill(s, x + 10, y + 4, 2, 22, c);
    gfx_tri(s, x + 7, y, 8, 5, 1, c);
    gfx_fill(s, x + 3, y + 12, 2, 6, c);
    gfx_fill(s, x + 3, y + 17, 8, 2, c);
    gfx_disc(s, x + 4, y + 11, 2, c);
    gfx_fill(s, x + 17, y + 9, 2, 6, c);
    gfx_fill(s, x + 11, y + 14, 8, 2, c);
    gfx_fill(s, x + 16, y + 6, 4, 4, c);
    gfx_disc(s, x + 11, y + 27, 3, c);
    audit_obj(x, y, 22, 31, "(usb icon)");
}

void usb_draw(App *a, Surf *s)
{
    (void)a;
    ui_dialog(s, UB_X, UB_Y, UB_W, UB_H, "USB - add sounds from your PC");
    int st = s_usbErr ? -1 : plat_usb_state();
    static const char *const k_state[] = { "Starting USB...", "Plug the USB cable into your PC", "Cable in - waiting for the PC",
        "Connected - your PC can see the Memory Stick" };
    const char *msg = st < 0 ? "USB didn't start (needs PRO or ARK custom firmware)" : k_state[st];
    Col mc = st < 0 ? C_REC : st == 3 ? C_GREEN : HEXC(0xFFC27A);
    int y = UB_Y + TITLE_H + 10;
    usb_icon(s, UB_X + 14, y, st == 3 ? C_GREEN : HEXC(0xAEB9C0));
    ui_text_box(s, F_SMALL, UB_X + 46, y + 8, UB_W - 56, 14, msg, mc, AL_L);
    static const char *const k_steps[] = { "1.  Plug the PSP into your PC with a USB cable",
        "2.  WAVs go in  PSP\\GAME\\PSPFL\\samples", "     drum kit folders go in  PSP\\GAME\\PSPFL\\kits",
        "3.  Eject the PSP on the PC, then press  \x0F  here" };
    y += 40;
    gfx_hline(s, UB_X + 8, y - 6, UB_W - 16, C_LINE);
    for (int i = 0; i < 4; i++)
        ui_text_box(s, F_SMALL, UB_X + 14, y + i * 17, UB_W - 28, 15, k_steps[i], st < 0 ? HEXC(0x7E8A91) : C_TEXT, AL_L);
    ui_text_box(s, F_SMALL, UB_X + 14, y + 4 * 17 + 2, UB_W - 28, 14, "New sounds show first under Recently added",
        HEXC(0x9AA6AD), AL_L);
}

void usb_input(App *a, In *in)
{
    if (!(in->down & BT_CIR)) return;
    if (!s_usbErr) plat_usb_stop();
    storage_block(0);
    a->overlay = OV_NONE;
    if (s_usbErr) {
        app_status(a, "USB didn't start - use the PSP's own USB Connection");
        return;
    }
    int n = browser_usb_end();
    char m[64];
    if (n) snprintf(m, sizeof(m), "%d new sound%s - they're at the top of Recently added", n, n == 1 ? "" : "s");
    else snprintf(m, sizeof(m), "USB off - no new sounds found");
    act_set_screen(a, SC_BROWSER);
    app_status(a, m);
}

#define WF_W 376
#define WF_H 186
#define WF_X ((GW - WF_W) / 2)
#define WF_Y (TB_H + 22)
#define WF_PROFS 10

static char s_wfProfs[WF_PROFS][32];
static int s_wfProfN, s_wfProfSel, s_wfHttpOn, s_wfExports;
static uint8_t s_qrBuf[qrcodegen_BUFFER_LEN_FOR_VERSION(6)];
static uint8_t s_qrTmp[qrcodegen_BUFFER_LEN_FOR_VERSION(6)];
static int s_qrSize;
static char s_qrUrl[48];

static void wifi_build_qr(const char *url)
{
    if (!strcmp(s_qrUrl, url) && s_qrSize > 0) return;
    snprintf(s_qrUrl, sizeof(s_qrUrl), "%s", url);
    s_qrSize = 0;
    if (qrcodegen_encodeText(url, s_qrTmp, s_qrBuf, qrcodegen_Ecc_LOW, 1, 6, qrcodegen_Mask_AUTO, true))
        s_qrSize = qrcodegen_getSize(s_qrBuf);
}

static void wifi_connect(App *a)
{
    (void)a;
    wifi_http_stop();
    s_wfHttpOn = 0;
    s_qrSize = 0;
    s_qrUrl[0] = 0;
    if (s_wfProfN > 0) plat_wifi_start(s_wfProfSel);
    else plat_wifi_start(-1);
}

void wifi_open(App *a)
{
    if (a->tr.playing) act_play_toggle(a);
    s_wfProfN = plat_wifi_profiles(s_wfProfs, WF_PROFS);
    if (s_wfProfSel >= s_wfProfN) s_wfProfSel = 0;
    char expDir[DSFL_PATH_MAX + 16];
    storage_path(expDir, sizeof(expDir), "exports");
    s_wfExports = wifi_http_count_exports(expDir);
    wifi_connect(a);
    a->overlay = OV_WIFI;
}

void wifi_tick(App *a)
{
    if (a->overlay != OV_WIFI) return;
    int st = plat_wifi_state();
    if (st == WIFI_READY) {
        if (!s_wfHttpOn) {
            char expDir[DSFL_PATH_MAX + 16];
            storage_path(expDir, sizeof(expDir), "exports");
            wifi_http_start(expDir, a->lastExport, WIFI_HTTP_PORT);
            s_wfHttpOn = 1;
        }
        wifi_http_poll();
    } else if (s_wfHttpOn) {
        wifi_http_stop();
        s_wfHttpOn = 0;
    }
}

void wifi_draw(App *a, Surf *s)
{
    ui_dialog(s, WF_X, WF_Y, WF_W, WF_H, "Wi-Fi - share exported beats");
    int st = plat_wifi_state();
    const char *msg;
    Col mc, ledCol;
    if (st == WIFI_READY) {
        msg = "Ready - scan QR or open URL";
        mc = C_GREEN;
        ledCol = C_GREEN;
    } else if (st == WIFI_CONNECTING) {
        msg = "Connecting to Wi-Fi...";
        mc = HEXC(0xFFC27A);
        ledCol = C_ACCENT;
    } else if (st == WIFI_ERR_SWITCH) {
        msg = "Turn on the PSP Wi-Fi switch";
        mc = C_REC;
        ledCol = C_REC;
    } else if (st == WIFI_ERR_NOPROFILE) {
        msg = "No Wi-Fi saved in PSP Settings";
        mc = C_REC;
        ledCol = C_REC;
    } else {
        msg = "Connection failed - check network";
        mc = C_REC;
        ledCol = C_REC;
    }

    int y = WF_Y + TITLE_H + 6;
    ui_led(s, WF_X + 14, y + 8, st != WIFI_OFF, ledCol);
    ui_text_box(s, F_SMALL, WF_X + 24, y, 206, 16, ui_fit(F_SMALL, msg, 206), mc, AL_L);
    if (s_wfProfN > 0) {
        char pb[44];
        if (s_wfProfN > 1) snprintf(pb, sizeof(pb), "\x1A %.14s \x1B", s_wfProfs[s_wfProfSel]);
        else snprintf(pb, sizeof(pb), "%.18s", s_wfProfs[s_wfProfSel]);
        ui_lcd(s, WF_X + 236, y + 1, 130, 14, pb, C_LCD_TXT);
    }

    int divY = y + 20;
    gfx_hline(s, WF_X + 8, divY, WF_W - 16, C_LINE);

    int qx = WF_X + 12, qy = divY + 8, qw = 112, qh = 112;
    gfx_rect(s, qx, qy, qw, qh, C_LINE);
    audit_border(qx, qy, qw, qh, 0, "qr frame");

    char url[48] = "Waiting for IP address...";
    if (st == WIFI_READY) {
        const char *ip = plat_wifi_ip();
        if (ip && ip[0]) {
            snprintf(url, sizeof(url), "http://%s:%d", ip, WIFI_HTTP_PORT);
            char qrUrl[52];
            snprintf(qrUrl, sizeof(qrUrl), "http://%s:%d/", ip, WIFI_HTTP_PORT);
            wifi_build_qr(qrUrl);
        }
    }

    if (st == WIFI_READY && s_qrSize > 0) {
        gfx_fill(s, qx + 1, qy + 1, qw - 2, qh - 2, HEXC(0xFFFFFF));
        int sc = (qw - 16) / s_qrSize;
        if (sc < 1) sc = 1;
        int szPx = s_qrSize * sc;
        int ox = qx + (qw - szPx) / 2;
        int oy = qy + (qh - szPx) / 2;
        for (int my = 0; my < s_qrSize; my++)
            for (int mx = 0; mx < s_qrSize; mx++)
                if (qrcodegen_getModule(s_qrBuf, mx, my))
                    gfx_fill(s, ox + mx * sc, oy + my * sc, sc, sc, HEXC(0x000000));
        audit_obj(qx + 1, qy + 1, qw - 2, qh - 2, "(qr code)");
    } else {
        gfx_fill(s, qx + 1, qy + 1, qw - 2, qh - 2, C_LCD);
        ui_text_box(s, F_SMALL, qx + 4, qy + 38, qw - 8, 14, st < 0 ? "Wi-Fi offline" : "Connecting...", HEXC(0x8E989F), AL_C);
        ui_text_box(s, F_SMALL, qx + 4, qy + 56, qw - 8, 14, st < 0 ? "Check settings" : "Please wait", HEXC(0x6E7A82), AL_C);
    }
    ui_text_box(s, F_SMALL, qx, qy + qh + 4, qw, 13, st == WIFI_READY ? "Scan with phone" : "Port 8080", HEXC(0x9AA6AD), AL_C);

    int rx = WF_X + 136, rw = WF_W - 148;
    ui_text_box(s, F_SMALL, rx, qy + 1, rw, 14, "Open in phone or PC browser:", HEXC(0xAEB9C0), AL_L);
    ui_lcd(s, rx, qy + 18, rw, 18, url, st == WIFI_READY ? C_ACCENT : HEXC(0x7E8A91));

    WifiHttpStatus hs;
    wifi_http_status(&hs);
    int nFiles = hs.active ? hs.fileCount : s_wfExports;
    char line1[64], line2[64], line3[64];
    if (nFiles > 0) snprintf(line1, sizeof(line1), "%d exported beat%s ready", nFiles, nFiles == 1 ? "" : "s");
    else snprintf(line1, sizeof(line1), "No exports yet (Export audio first)");
    ui_text_box(s, F_SMALL, rx, qy + 44, rw, 14, ui_fit(F_SMALL, line1, rw), C_TEXT, AL_L);

    if (hs.busy) snprintf(line2, sizeof(line2), "Sending %s (%d%%)", hs.currentFile, hs.progressPct);
    else if (a->lastExport[0]) snprintf(line2, sizeof(line2), "Latest: %s", a->lastExport);
    else snprintf(line2, sizeof(line2), "Serves MP3 & WAV from exports/");
    ui_text_box(s, F_SMALL, rx, qy + 62, rw, 14, ui_fit(F_SMALL, line2, rw), hs.busy ? C_GREEN : HEXC(0xAEB9C0), AL_L);

    snprintf(line3, sizeof(line3), "Downloads this session: %d", hs.downloads);
    ui_text_box(s, F_SMALL, rx, qy + 80, rw, 14, line3, HEXC(0xAEB9C0), AL_L);

    gfx_hline(s, rx, qy + 100, rw, C_LINE);
    ui_text_box(s, F_SMALL, rx, qy + 106, rw, 14, "Same Wi-Fi network required", HEXC(0x8E989F), AL_L);
}

void wifi_input(App *a, In *in)
{
    if (in->down & BT_CIR) {
        wifi_http_stop();
        s_wfHttpOn = 0;
        plat_wifi_stop();
        a->overlay = OV_NONE;
        app_status(a, "Wi-Fi share stopped");
        return;
    }
    if (s_wfProfN > 1 && (in->rep & (BT_LEFT | BT_RIGHT))) {
        int d = (in->rep & BT_RIGHT) ? 1 : -1;
        s_wfProfSel = (s_wfProfSel + s_wfProfN + d) % s_wfProfN;
        wifi_connect(a);
        return;
    }
    if (in->down & BT_CRO) {
        s_wfProfN = plat_wifi_profiles(s_wfProfs, WF_PROFS);
        if (s_wfProfSel >= s_wfProfN) s_wfProfSel = 0;
        wifi_connect(a);
    }
}
