#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <dirent.h>
#include <sys/stat.h>
#include "pfl.h"
#include "app.h"
#include "audio_ds.h"
#include "project.h"
#include "storage.h"

static int s_pend;
static char s_pendFile[64];
static int s_sel;

static void safe_name(const char *src, char *out, int n)
{
    int j = 0;
    for (int i = 0; src[i] && j < n - 1; i++) {
        char c = src[i];
        out[j++] = (char)(((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-') ? c : '_');
    }
    out[j] = 0;
    if (!j) snprintf(out, n, "beat");
}

int save_copy(App *a, const char *name)
{
    if (!storage_ok()) return 0;
    char path[DSFL_PATH_MAX + 32];
    snprintf(path, sizeof(path), "%s/projects/%s", storage_root(), name);
    if (project_save(&a->proj, path) != PRJ_OK) return 0;
    storage_changed();
    return 1;
}

static void run_pending(App *a)
{
    a->overlay = OV_NONE;
    switch (s_pend) {
    case P_NEW: a->overlay = OV_FILES; a->fileMode = 2; a->ovSel = 0; a->ovScroll = 0; a->ovArg = 0; break;
    case P_OPEN: a->overlay = OV_FILES; a->fileMode = 0; a->ovSel = 0; a->ovScroll = 0; a->ovArg = 0; break;
    case P_MIDI: a->overlay = OV_FILES; a->fileMode = 1; a->ovSel = 0; a->ovScroll = 0; a->ovArg = 0; break;
    case P_OPENFILE: act_open(a, s_pendFile); break;
    }
}

void song_guard(App *a, int what, const char *file)
{
    if (jam_blocks(a, "Can't switch songs")) return;
    s_pend = what;
    snprintf(s_pendFile, sizeof(s_pendFile), "%s", file ? file : "");
    if (!a->dirty) {
        run_pending(a);
        return;
    }
    s_sel = 0;
    a->overlay = OV_CONFIRM;
}

#define CF_W 300
#define CF_H 104
#define CF_X ((GW - CF_W) / 2)
#define CF_Y (TB_H + 60)

void confirm_draw(App *a, Surf *s)
{
    ui_dialog(s, CF_X, CF_Y, CF_W, CF_H, "Unsaved changes");
    char b[64];
    if (a->proj.name[0]) snprintf(b, sizeof(b), "Save \"%s\" first?", a->proj.name);
    else snprintf(b, sizeof(b), "Save this song first?");
    ui_text_box(s, F_BODY, CF_X + 10, CF_Y + TITLE_H + 6, CF_W - 20, 16, ui_fit(F_BODY, b, CF_W - 20), C_TEXT, AL_C);
    ui_text_box(s, F_SMALL, CF_X + 10, CF_Y + TITLE_H + 24, CF_W - 20, 13, "Not saving still keeps a copy: projects/_lastsong",
        HEXC(0xAEB9C0), AL_C);
    static const char *k_b[3] = { "Save", "Don't save", "Cancel" };
    int bw = 84, gap = 10, bx = CF_X + (CF_W - 3 * bw - 2 * gap) / 2, by = CF_Y + CF_H - 26;
    for (int i = 0; i < 3; i++) ui_btn(s, bx + i * (bw + gap), by, bw, 16, k_b[i], 0, i == s_sel);
}

void confirm_input(App *a, In *in)
{
    if (in->rep & BT_LEFT) s_sel = (s_sel + 2) % 3;
    if (in->rep & BT_RIGHT) s_sel = (s_sel + 1) % 3;
    if (in->down & BT_CIR) {
        a->overlay = OV_NONE;
        return;
    }
    if (!(in->down & BT_CRO)) return;
    if (s_sel == 2) {
        a->overlay = OV_NONE;
        return;
    }
    if (s_sel == 0) {
        act_save(a, 0);
        if (a->dirty) {
            a->overlay = OV_NONE;
            return;
        }
    } else if (save_copy(a, "_lastsong.dsfl")) app_status(a, "Copy kept in projects/_lastsong");
    run_pending(a);
}

void act_new_from(App *a, int which, const char *tmpl)
{
    static Project p;
    if (tmpl) {
        char path[DSFL_PATH_MAX + 64];
        char rel[DSFL_PATH_MAX];
        snprintf(rel, sizeof(rel), "templates/%s", tmpl);
        storage_find(path, sizeof(path), rel);
        ProjectResult r = project_load(&p, path);
        if (r != PRJ_OK && r != PRJ_LOADED_BACKUP) {
            char m[72];
            snprintf(m, sizeof(m), "Can't open template: %s", project_error_str(r));
            app_status(a, m);
            return;
        }
        p.name[0] = 0;
    } else {
        engine_default_project(&p);
        if (which == 0) {
            for (int i = 0; i < DSFL_PATTERNS; i++)
                for (int c = 0; c < DSFL_CHANNELS; c++) engine_clear_channel(&p, i, c);
            for (int i = 0; i < DSFL_MAX_CLIPS; i++) p.clips[i].used = 0;
            for (int i = 0; i < DSFL_AUTOS; i++) p.autos[i].used = 0;
            p.noteCount = 0;
            p.songMode = 0;
            engine_rebuild_cache(&p);
        }
    }
    audio_stop();
    audio_replace_project(&p);
    a->projFile[0] = 0;
    act_project_changed(a, tmpl ? "New song from your template" : which == 0 ? "New empty song" : "New song with the starter beat");
}

void act_save_template(App *a, const char *name)
{
    char base[24], path[DSFL_PATH_MAX + 48];
    safe_name(name, base, sizeof(base));
    storage_path(path, sizeof(path), "templates");
    mkdir(path, 0777);
    snprintf(path, sizeof(path), "%s/templates/%s.dsfl", storage_root(), base);
    char m[72];
    if (project_save(&a->proj, path) == PRJ_OK) {
        storage_changed();
        snprintf(m, sizeof(m), "Template saved - it's under New song now");
    } else snprintf(m, sizeof(m), "Couldn't save the template");
    app_status(a, m);
}

static int copy_file(const char *from, const char *to)
{
    FILE *i = fopen(from, "rb");
    if (!i) return 0;
    FILE *o = fopen(to, "wb");
    if (!o) {
        fclose(i);
        return 0;
    }
    static uint8_t buf[32768];
    size_t n;
    int ok = 1;
    while ((n = fread(buf, 1, sizeof(buf), i)) > 0)
        if (fwrite(buf, 1, n, o) != n) {
            ok = 0;
            break;
        }
    fclose(i);
    if (fclose(o) != 0) ok = 0;
    if (!ok) remove(to);
    return ok;
}

void act_collect(App *a, const char *name)
{
    if (!storage_ok()) {
        app_status(a, "No Memory Stick - can't save");
        return;
    }
    Project *p = &a->proj;
    char base[24], dir[DSFL_PATH_MAX + 32], sdir[DSFL_PATH_MAX + 48];
    safe_name(name, base, sizeof(base));
    snprintf(p->name, sizeof(p->name), "%.15s", name);
    snprintf(dir, sizeof(dir), "%s/projects/%s", storage_root(), base);
    mkdir(dir, 0777);
    snprintf(sdir, sizeof(sdir), "%s/samples", dir);
    mkdir(sdir, 0777);
    int copied = 0, failed = 0;
    char prefix[DSFL_PATH_MAX];
    snprintf(prefix, sizeof(prefix), "projects/%s/samples/", base);
    static char orig[DSFL_CHANNELS][DSFL_PATH_MAX];
    for (int c = 0; c < DSFL_CHANNELS; c++) snprintf(orig[c], DSFL_PATH_MAX, "%s", p->ch[c].samplePath);
    for (int c = 0; c < p->numChannels; c++) {
        Channel *ch = &p->ch[c];
        if ((ch->type != CH_SAMPLER && ch->type != CH_SLICER) || !ch->samplePath[0]) continue;
        if (!strncmp(ch->samplePath, prefix, strlen(prefix))) continue;
        const char *bn = strrchr(orig[c], '/');
        bn = bn ? bn + 1 : orig[c];
        char rel[DSFL_PATH_MAX], from[DSFL_PATH_MAX + 32], to[DSFL_PATH_MAX + 32];
        int reuse = 0;
        for (int k = 0; k < 50; k++) {
            if (k) snprintf(rel, sizeof(rel), "%s%d_%.80s", prefix, k, bn);
            else snprintf(rel, sizeof(rel), "%s%.90s", prefix, bn);
            int d = 0;
            for (; d < c; d++)
                if (!strcmp(p->ch[d].samplePath, rel)) break;
            if (d == c) break;
            if (!strcmp(orig[d], orig[c])) {
                reuse = 1;
                break;
            }
        }
        if (!reuse) {
            storage_find(from, sizeof(from), orig[c]);
            snprintf(to, sizeof(to), "%s/%s", storage_root(), rel);
            if (!copy_file(from, to)) {
                failed++;
                continue;
            }
            copied++;
        }
        snprintf(ch->samplePath, DSFL_PATH_MAX, "%s", rel);
    }
    snprintf(a->projFile, sizeof(a->projFile), "%s/%s.dsfl", base, base);
    act_save(a, 0);
    char m[72];
    if (failed) snprintf(m, sizeof(m), "Saved to projects/%s - %d sample%s missing", base, failed, failed == 1 ? "" : "s");
    else snprintf(m, sizeof(m), "Saved + %d sample%s collected in projects/%s", copied, copied == 1 ? "" : "s", base);
    app_status(a, m);
}

static unsigned s_autoEdits;
static uint32_t s_autoFrame;

void autosave_tick(App *a)
{
    if (!g_set.autosave || !a->dirty || a->edits == s_autoEdits || a->tr.playing || a->overlay) return;
    if (a->frame - s_autoFrame < 60u * 120u) return;
    s_autoFrame = a->frame;
    s_autoEdits = a->edits;
    if (save_copy(a, "_autosave.dsfl")) app_status(a, "Autosaved (projects/_autosave)");
}

enum { SA_NAME, SA_TEMPLATE, SA_COLLECT, SA_N };
static const char *k_sa[SA_N] = { "Save with a new name", "Save as a template", "Save + collect samples (folder)" };
static const char *k_saHelp[SA_N] = { "A copy under a new name in projects", "Starts new songs from this one (New song...)",
    "One folder with the song + its WAVs, for other PSPs" };
#define SA_W 260
#define SA_X ((GW - SA_W) / 2)
#define SA_Y (TB_H + 50)
#define SA_RH 15
#define SA_H (TITLE_H + 8 + SA_N * SA_RH + 22)

void saveas_open(App *a)
{
    s_sel = 0;
    a->overlay = OV_SAVEAS;
}

void saveas_draw(App *a, Surf *s)
{
    (void)a;
    ui_dialog(s, SA_X, SA_Y, SA_W, SA_H, "Save as");
    int y = SA_Y + TITLE_H + 4;
    for (int i = 0; i < SA_N; i++, y += SA_RH) {
        if (i == s_sel) gfx_fill(s, SA_X + 3, y, SA_W - 6, SA_RH - 1, HEXC(0x4A555C));
        ui_text_box(s, F_SMALL, SA_X + 10, y, SA_W - 20, SA_RH - 1, k_sa[i], i == s_sel ? HEXC(0xFFC27A) : C_TEXT, AL_L);
    }
    gfx_hline(s, SA_X + 6, y + 2, SA_W - 12, C_LINE);
    ui_text_box(s, F_SMALL, SA_X + 10, y + 5, SA_W - 20, 13, k_saHelp[s_sel], HEXC(0xAEB9C0), AL_L);
}

void saveas_input(App *a, In *in)
{
    if (in->rep & BT_UP) s_sel = (s_sel + SA_N - 1) % SA_N;
    if (in->rep & BT_DOWN) s_sel = (s_sel + 1) % SA_N;
    if (in->down & BT_CIR) {
        a->overlay = OV_MENU;
        return;
    }
    if (!(in->down & BT_CRO)) return;
    if (s_sel == SA_NAME) {
        kb_open(a, KB_PROJECT, a->proj.name);
        a->projFile[0] = 0;
    } else kb_open(a, s_sel == SA_TEMPLATE ? KB_TEMPLATE : KB_COLLECT, a->proj.name);
}

#include "share.h"
#include "qrcodegen.h"

enum { SH_PICK = 0, SH_CONNECT, SH_READY, SH_ERROR };
static int s_shState, s_shProf, s_shNProf, s_shStage;
static char s_shNames[8][32], s_shIp[32], s_shErr[64];
static uint8_t s_qr[qrcodegen_BUFFER_LEN_FOR_VERSION(6)];
static int s_qrOk;

static const char *prof_name(int i)
{
    const char *bar = strchr(s_shNames[i], '|');
    return bar ? bar + 1 : s_shNames[i];
}

static void share_connect(App *a)
{
    (void)a;
    share_stop();
    plat_net_stop();
    s_shIp[0] = 0;
    s_qrOk = 0;
    s_shStage = 0;
    int id = atoi(s_shNames[s_shProf]);
    if (id <= 0) id = 1;
    if (plat_net_start(id) != 0) {
        s_shState = SH_ERROR;
        snprintf(s_shErr, sizeof(s_shErr), "Couldn't start Wi-Fi - is the switch on?");
        return;
    }
    s_shState = SH_CONNECT;
}

void share_open(App *a)
{
    if (jam_blocks(a, "Wi-Fi is busy")) return;
    if (a->tr.playing) act_play_toggle(a);
    a->overlay = OV_SHARE;
    s_shNProf = plat_net_profiles(s_shNames, 8);
    s_shProf = 0;
    if (!s_shNProf) {
        s_shState = SH_ERROR;
        snprintf(s_shErr, sizeof(s_shErr), "No Wi-Fi saved: PSP Settings > Network Settings");
        return;
    }
    share_connect(a);
}

void share_tick(App *a)
{
    (void)a;
    if (s_shState == SH_CONNECT) {
        int st = plat_net_state(s_shIp, sizeof(s_shIp));
        if (st < 0) {
            s_shState = SH_ERROR;
            snprintf(s_shErr, sizeof(s_shErr), "Wi-Fi didn't connect - try \x10 for another network");
            plat_net_stop();
        } else if (st < 4) s_shStage = st;
        else {
            if (share_start(plat_net_port()) != 0) {
                s_shState = SH_ERROR;
                snprintf(s_shErr, sizeof(s_shErr), "Couldn't open the share page");
                return;
            }
            char url[64];
            if (plat_net_port() == 80) snprintf(url, sizeof(url), "http://%s/%s", s_shIp, share_code());
            else snprintf(url, sizeof(url), "http://%s:%d/%s", s_shIp, plat_net_port(), share_code());
            uint8_t tmp[qrcodegen_BUFFER_LEN_FOR_VERSION(6)];
            s_qrOk = qrcodegen_encodeText(url, tmp, s_qr, qrcodegen_Ecc_MEDIUM, 1, 6, qrcodegen_Mask_AUTO, true);
            s_shState = SH_READY;
        }
    } else if (s_shState == SH_READY) share_poll();
}

#define SW_W 380
#define SW_H 186
#define SW_X ((GW - SW_W) / 2)
#define SW_Y (TB_H + 26)

void share_draw(App *a, Surf *s)
{
    (void)a;
    ui_dialog(s, SW_X, SW_Y, SW_W, SW_H, "Share to phone (Wi-Fi)");
    int qx = SW_X + 10, qy = SW_Y + TITLE_H + 8, qs = 121;
    gfx_fill(s, qx, qy, qs, qs, s_shState == SH_READY ? HEXC(0xFFFFFF) : C_LCD);
    audit_obj(qx, qy, qs, qs, "(qr code)");
    if (s_shState == SH_READY && s_qrOk) {
        int n = qrcodegen_getSize(s_qr), sc = (qs - 8) / n, off = (qs - n * sc) / 2;
        for (int y = 0; y < n; y++)
            for (int x = 0; x < n; x++)
                if (qrcodegen_getModule(s_qr, x, y)) gfx_fill(s, qx + off + x * sc, qy + off + y * sc, sc, sc, HEXC(0x111111));
    } else ui_icon(s, qx + qs / 2 - 6, qy + qs / 2 - 6, IC_SONG, HEXC(0x6E7A82));
    int tx = qx + qs + 12, tw = SW_X + SW_W - 10 - tx, y = qy;
    char b[96];
    if (s_shState == SH_READY) {
        snprintf(b, sizeof(b), "Connected to %s", s_shNProf ? prof_name(s_shProf) : "Wi-Fi");
        ui_text_box(s, F_SMALL, tx, y, tw, 14, ui_fit(F_SMALL, b, tw), C_GREEN, AL_L);
        y += 18;
        ui_text_box(s, F_SMALL, tx, y, tw, 14, "Scan the code on the same Wi-Fi, or type:", C_TEXT, AL_L);
        y += 16;
        if (plat_net_port() == 80) snprintf(b, sizeof(b), "http://%s", s_shIp);
        else snprintf(b, sizeof(b), "http://%s:%d", s_shIp, plat_net_port());
        gfx_fill(s, tx, y, tw, 20, C_LCD);
        ui_text_box(s, F_BODY, tx + 6, y, tw - 12, 20, ui_fit(F_BODY, b, tw - 12), C_ACCENT, AL_L);
        y += 24;
        gfx_fill(s, tx, y, 52, 20, C_LCD);
        ui_text_box(s, F_BODY, tx, y, 52, 20, share_code(), C_ACCENT, AL_C);
        ui_text_box(s, F_SMALL, tx + 60, y, tw - 60, 20, "is the code it asks for", HEXC(0xAEB9C0), AL_L);
        y += 28;
        ui_text_box(s, F_SMALL, tx, y, tw, 14, "Tap a WAV or song to save it.", HEXC(0xAEB9C0), AL_L);
        y += 18;
        if (share_files_sent()) snprintf(b, sizeof(b), "Sent %u - last: %s%s", share_files_sent(), share_last(), share_busy() ? " ..." : "");
        else snprintf(b, sizeof(b), "Waiting for your phone...");
        ui_text_box(s, F_SMALL, tx, y, tw, 14, ui_fit(F_SMALL, b, tw), HEXC(0xFFC27A), AL_L);
    } else if (s_shState == SH_CONNECT) {
        snprintf(b, sizeof(b), "Connecting to %s...", s_shNProf ? prof_name(s_shProf) : "Wi-Fi");
        ui_text_box(s, F_SMALL, tx, y, tw, 14, ui_fit(F_SMALL, b, tw), C_TEXT, AL_L);
        y += 20;
        gfx_fill(s, tx, y, tw, 8, C_LCD);
        gfx_fill(s, tx, y, tw * (s_shStage + 1) / 5, 8, C_ACCENT);
        y += 16;
        ui_text_box(s, F_SMALL, tx, y, tw, 14, "Turn the WLAN switch on if it's off", HEXC(0xAEB9C0), AL_L);
    } else {
        ui_text_box(s, F_SMALL, tx, y, tw, 14, ui_fit(F_SMALL, s_shErr, tw), C_REC, AL_L);
        y += 20;
        ui_text_box(s, F_SMALL, tx, y, tw, 14, "Exports also copy over USB (Menu)", HEXC(0xAEB9C0), AL_L);
    }
    gfx_hline(s, SW_X + 8, SW_Y + SW_H - 26, SW_W - 16, C_LINE);
    if (s_shNProf > 1) snprintf(b, sizeof(b), "Network: %s   (\x10 next)", prof_name(s_shProf));
    else snprintf(b, sizeof(b), "Files: PSP/GAME/PSPFL/exports + projects");
    ui_text_box(s, F_SMALL, SW_X + 10, SW_Y + SW_H - 22, SW_W - 20, 16, ui_fit(F_SMALL, b, SW_W - 20), HEXC(0x9AA6AD), AL_L);
}

void share_input(App *a, In *in)
{
    if (in->down & BT_CIR) {
        share_stop();
        plat_net_stop();
        s_shState = SH_PICK;
        a->overlay = OV_NONE;
        app_status(a, "Wi-Fi off - share page closed");
        return;
    }
    if ((in->down & BT_TRI) && s_shNProf > 1) {
        s_shProf = (s_shProf + 1) % s_shNProf;
        share_connect(a);
    }
    if ((in->down & BT_CRO) && s_shState == SH_ERROR && s_shNProf) share_connect(a);
}

int confirm_touch(App *a, In *in)
{
    if (!in->tDown) return 1;
    int bw = 84, gap = 10, bx = CF_X + (CF_W - 3 * bw - 2 * gap) / 2, by = CF_Y + CF_H - 26;
    for (int i = 0; i < 3; i++)
        if (in->tx >= bx + i * (bw + gap) && in->tx < bx + i * (bw + gap) + bw && in->ty >= by && in->ty < by + 16) {
            s_sel = i;
            In f;
            memset(&f, 0, sizeof(f));
            f.down = BT_CRO;
            confirm_input(a, &f);
        }
    return 1;
}

int saveas_touch(App *a, In *in)
{
    if (!in->tDown) return 1;
    int y = SA_Y + TITLE_H + 4;
    if (in->tx < SA_X || in->tx >= SA_X + SA_W || in->ty < SA_Y || in->ty >= SA_Y + SA_H) {
        a->overlay = OV_NONE;
        return 1;
    }
    int i = (in->ty - y) / SA_RH;
    if (in->ty >= y && i >= 0 && i < SA_N) {
        s_sel = i;
        In f;
        memset(&f, 0, sizeof(f));
        f.down = BT_CRO;
        saveas_input(a, &f);
    }
    return 1;
}
