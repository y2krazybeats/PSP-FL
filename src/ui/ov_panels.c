#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <dirent.h>
#include "pfl.h"
#include "app.h"
#include "audio_ds.h"
#include "storage.h"
#include "midi_import.h"

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

enum { M_NEW, M_OPEN, M_SAVE, M_SAVEAS, M_SEP1, M_EXPSONG, M_EXPPAT, M_MIDI, M_USB, M_SHARE, M_JAM, M_SEP2, M_BPM, M_SWING, M_METRO, M_GB, M_SEP3, M_SETTINGS, M_THEME, M_HELP, M_QUIT, M_N };
static const char *k_menu[M_N] = { "New song...", "Open song...", "Save", "Save as...", "", "Export song as WAV", "Export pattern as WAV",
    "Import MIDI...", "USB: add sounds...", "Share to phone...", "Jam online...", "", "Tempo", "Swing", "Metronome", "Gross Beef...", "", "Settings...", "Theme...", "How to use PSP-FL", "Quit" };
#define MN_X 2
#define MN_Y (TB_H - 1)
#define MN_W 190
#define MN_RH 12
#define MN_SEP 4

static int item_y(int i)
{
    int y = MN_Y + 4;
    for (int k = 0; k < i; k++) y += k_menu[k][0] ? MN_RH : MN_SEP;
    return y;
}
static int is_sep(int i) { return !k_menu[i][0]; }

void menu_draw(App *a, Surf *s)
{
    int h = item_y(M_N) - MN_Y + 3;
    audit_overlay(MN_X, MN_Y, MN_W + 4, h + 4);
    ui_shadow(s, MN_X, MN_Y, MN_W, h, 8);
    gfx_fill(s, MN_X, MN_Y, MN_W, h, HEXC(0x343D43));
    gfx_rect(s, MN_X, MN_Y, MN_W, h, HEXC(0x1A1F22));
    audit_border(MN_X, MN_Y, MN_W, h, 0, "menu edge");
    for (int i = 0; i < M_N; i++) {
        int y = item_y(i);
        if (is_sep(i)) {
            gfx_hline(s, MN_X + 6, y + 2, MN_W - 12, HEXC(0x4A555C));
            continue;
        }
        int cur = i == a->ovSel;
        if (cur) gfx_fill(s, MN_X + 2, y, MN_W - 4, MN_RH, HEXC(0x55626A));
        ui_text_box(s, F_SMALL, MN_X + 10, y, 112, MN_RH, k_menu[i], cur ? HEXC(0xFFC27A) : C_TEXT, AL_L);
        char v[24] = "";
        if (i == M_BPM) snprintf(v, sizeof(v), cur ? "< %d >" : "%d", a->proj.bpm);
        if (i == M_SWING) snprintf(v, sizeof(v), cur ? "< %d%% >" : "%d%%", a->proj.swing);
        if (i == M_METRO) snprintf(v, sizeof(v), "%s", a->proj.metro ? "on" : "off");
        if (i == M_GB) snprintf(v, sizeof(v), "%s", a->proj.gb.on ? "on" : gb_lane_active(&a->proj.gb) ? "some bars" : "off");
        if (i == M_JAM && jam_on()) snprintf(v, sizeof(v), "on");
        if (i == M_SAVE && a->dirty) snprintf(v, sizeof(v), "unsaved");
        ui_text_box(s, F_SMALL, MN_X + 124, y, MN_W - 132, MN_RH, v, i == M_SAVE ? C_ACCENT : C_TEXT, AL_R);
    }
}

void menu_input(App *a, In *in)
{
    if (in->rep & BT_UP) do a->ovSel = (a->ovSel + M_N - 1) % M_N; while (is_sep(a->ovSel));
    if (in->rep & BT_DOWN) do a->ovSel = (a->ovSel + 1) % M_N; while (is_sep(a->ovSel));
    if (in->down & BT_CIR) a->overlay = OV_NONE;
    int d = (in->rep & BT_RIGHT) ? 1 : (in->rep & BT_LEFT) ? -1 : 0;
    if (in->L || in->R) d *= 10;
    if (d && a->ovSel == M_BPM) a->proj.bpm = (uint16_t)engine_clamp_bpm(a->proj.bpm + d);
    if (d && a->ovSel == M_SWING) a->proj.swing = (uint8_t)clampi(a->proj.swing + d, 0, 100);
    if (d && a->ovSel == M_METRO) a->proj.metro = d > 0;
    if (!(in->down & BT_CRO)) return;
    switch (a->ovSel) {
    case M_SAVE:
        if (!a->proj.name[0]) kb_open(a, KB_PROJECT, "");
        else {
            act_save(a, 0);
            a->overlay = OV_NONE;
        }
        break;
    case M_SAVEAS: saveas_open(a); break;
    case M_OPEN: song_guard(a, P_OPEN, NULL); break;
    case M_MIDI: song_guard(a, P_MIDI, NULL); break;
    case M_NEW: song_guard(a, P_NEW, NULL); break;
    case M_EXPSONG: a->overlay = OV_NONE; act_export(a, 1); break;
    case M_EXPPAT: a->overlay = OV_NONE; act_export(a, 0); break;
    case M_METRO: a->proj.metro ^= 1; break;
    case M_GB: gb_open(a); break;
    case M_SETTINGS: settings_open(a); break;
    case M_THEME: theme_open(a); break;
    case M_USB: usb_open(a); break;
    case M_SHARE: share_open(a); break;
    case M_JAM: jam_open(a); break;
    case M_HELP: a->overlay = OV_HELP; a->ovSel = 0; break;
    case M_QUIT:
        if (a->dirty) act_save(a, 0);
        plat_quit();
        break;
    }
}

static const char *k_kb[4] = { "1234567890", "QWERTYUIOP", "ASDFGHJKL-", "ZXCVBNM_ ." };
#define KB_X 118
#define KB_Y 52
#define KB_W 244
#define KB_H 158

void kb_open(App *a, int target, const char *init)
{
    a->kbTarget = target;
    snprintf(a->kbBuf, sizeof(a->kbBuf), "%s", init);
    a->kbLen = (int)strlen(a->kbBuf);
    a->kbRow = 1;
    a->kbCol = 0;
    a->overlay = OV_KB;
}

void kb_draw(App *a, Surf *s)
{
    static const char *t[] = { "Song name", "Channel name", "Pattern name", "Track name", "Template name", "Song folder name", "Room code", "Your name", "Jam server address" };
    ui_dialog(s, KB_X, KB_Y, KB_W, KB_H, t[a->kbTarget]);
    int y = KB_Y + TITLE_H + 6;
    gfx_fill(s, KB_X + 8, y, KB_W - 16, 18, C_LCD);
    char b[32];
    snprintf(b, sizeof(b), "%s%s", a->kbBuf, (a->frame / 20) & 1 ? "_" : "");
    ui_text_box(s, F_BODY, KB_X + 12, y, KB_W - 24, 18, b, C_ACCENT, AL_L);
    for (int r = 0; r < 4; r++)
        for (int c = 0; c < 10; c++) {
            int x = KB_X + 8 + c * 23, yy = y + 26 + r * 25;
            char one[2] = { k_kb[r][c], 0 };
            ui_btn(s, x, yy, 21, 20, one[0] == ' ' ? "sp" : one, 0, r == a->kbRow && c == a->kbCol);
        }
}

static int max_len(int t) { return t == KB_JAMCODE ? 5 : t == KB_JAMNAME ? 12 : t == KB_PROJECT || t == KB_TRACK || t == KB_TEMPLATE || t == KB_COLLECT ? 15 : DSFL_LONG_NAME - 1; }

void kb_input(App *a, In *in)
{
    if (in->rep & BT_LEFT) a->kbCol = (a->kbCol + 9) % 10;
    if (in->rep & BT_RIGHT) a->kbCol = (a->kbCol + 1) % 10;
    if (in->rep & BT_UP) a->kbRow = (a->kbRow + 3) % 4;
    if (in->rep & BT_DOWN) a->kbRow = (a->kbRow + 1) % 4;
    int ml = max_len(a->kbTarget);
    if ((in->rep & BT_CRO) && a->kbLen < ml) {
        char ch = k_kb[a->kbRow][a->kbCol];
        if (ch >= 'A' && ch <= 'Z' && a->kbTarget != KB_JAMCODE && a->kbLen > 0 && a->kbBuf[a->kbLen - 1] != ' ') ch = (char)(ch + 32);
        a->kbBuf[a->kbLen++] = ch;
        a->kbBuf[a->kbLen] = 0;
    }
    if ((in->rep & BT_TRI) && a->kbLen < ml) {
        a->kbBuf[a->kbLen++] = ' ';
        a->kbBuf[a->kbLen] = 0;
    }
    if ((in->rep & BT_SQU) && a->kbLen > 0) a->kbBuf[--a->kbLen] = 0;
    if (in->down & BT_CIR) a->overlay = a->kbTarget >= KB_JAMCODE ? OV_JAM : OV_NONE;
    if ((in->down & BT_START) && a->kbTarget >= KB_JAMCODE) {
        jam_typed(a, a->kbTarget, a->kbBuf);
        return;
    }
    if ((in->down & BT_START) && (a->kbTarget == KB_TEMPLATE || a->kbTarget == KB_COLLECT)) {
        a->overlay = OV_NONE;
        if (!a->kbLen) {
            app_status(a, "Type a name first");
            return;
        }
        if (a->kbTarget == KB_TEMPLATE) act_save_template(a, a->kbBuf);
        else act_collect(a, a->kbBuf);
        return;
    }
    if (in->down & BT_START) {
        hist_push(a);
        Project *p = &a->proj;
        if (a->kbTarget == KB_PROJECT) snprintf(p->name, sizeof(p->name), "%s", a->kbBuf);
        if (a->kbTarget == KB_CHANNEL) {
            memset(p->ch[a->sel].name, 0, sizeof(p->ch[0].name));
            snprintf(p->ch[a->sel].name, sizeof(p->ch[0].name), "%s", a->kbBuf);
        }
        if (a->kbTarget == KB_PATTERN) {
            memset(p->pat[p->curPat].name, 0, sizeof(p->pat[0].name));
            snprintf(p->pat[p->curPat].name, sizeof(p->pat[0].name), "%s", a->kbBuf);
        }
        if (a->kbTarget == KB_TRACK && a->plTrack >= 0 && a->plTrack < DSFL_PL_TRACKS)
            snprintf(p->trackName[a->plTrack], sizeof(p->trackName[0]), "%s", a->kbBuf);
        a->overlay = OV_NONE;
        if (a->kbTarget == KB_PROJECT) act_save(a, 0);
    }
}

#define MAXF 96
static char s_files[MAXF][48];
static int s_nf, s_nBuilt;
#define FD_X 100
#define FD_Y 32
#define FD_W 280
#define FD_H 214
#define FD_ROWS 12

static int want(int mode, const char *n)
{
    const char *dot = strrchr(n, '.');
    if (n[0] == '.' || !dot) return 0;
    if (mode == 1) return !strcasecmp(dot, ".mid") || !strcasecmp(dot, ".midi");
    return !strcasecmp(dot, ".dsfl");
}

static int file_cmp(const char *x, const char *y)
{
    int ux = x[0] == '_', uy = y[0] == '_';
    if (ux != uy) return ux - uy;
    return strcasecmp(x, y);
}

static int listed(const char *n)
{
    for (int i = s_nBuilt; i < s_nf; i++)
        if (!strcmp(s_files[i], n)) return 1;
    return 0;
}

static void scan(App *a)
{
    s_nf = s_nBuilt = 0;
    if (a->fileMode == 2) {
        snprintf(s_files[s_nf++], 48, "Empty song (no beat)");
        snprintf(s_files[s_nf++], 48, "Starter beat");
        s_nBuilt = 2;
    }
    char dir[DSFL_PATH_MAX];
    const char *sub = a->fileMode == 1 ? "midi" : a->fileMode == 2 ? "templates" : "projects";
    for (int root2 = 0; root2 < 2; root2++) {
    if (!root2) storage_path(dir, sizeof(dir), sub);
    else if (!storage_alt_path(dir, sizeof(dir), sub)) break;
    DIR *d = opendir(dir);
    if (!d) continue;
    struct dirent *e;
    while ((e = readdir(d)) && s_nf < MAXF) {
        const char *n = e->d_name;
        if (n[0] == '.') continue;
        if (want(a->fileMode, n)) {
            if (!listed(n)) snprintf(s_files[s_nf++], sizeof(s_files[0]), "%s", n);
            continue;
        }
        if (a->fileMode != 0 || strchr(n, '.')) continue;
        char sub[DSFL_PATH_MAX + 64];
        snprintf(sub, sizeof(sub), "%s/%s", dir, n);
        DIR *d2 = opendir(sub);
        if (!d2) continue;
        struct dirent *e2;
        while ((e2 = readdir(d2)) && s_nf < MAXF)
            if (want(0, e2->d_name) && strlen(n) + strlen(e2->d_name) < 46) {
                char both[48];
                snprintf(both, sizeof(both), "%s/%s", n, e2->d_name);
                if (!listed(both)) snprintf(s_files[s_nf++], sizeof(s_files[0]), "%s", both);
            }
        closedir(d2);
    }
    closedir(d);
    }
    for (int i = s_nBuilt + 1; i < s_nf; i++)
        for (int j = i; j > s_nBuilt && file_cmp(s_files[j - 1], s_files[j]) > 0; j--) {
            char t[48];
            memcpy(t, s_files[j], 48), memcpy(s_files[j], s_files[j - 1], 48), memcpy(s_files[j - 1], t, 48);
        }
}

void files_draw(App *a, Surf *s)
{
    if (a->ovArg != 1000 + a->fileMode) {
        scan(a);
        a->ovArg = 1000 + a->fileMode;
    }
    static const char *k_t[3] = { "Open song  (PSPFL/projects)", "Import MIDI  (PSPFL/midi)", "New song - start from" };
    ui_dialog(s, FD_X, FD_Y, FD_W, FD_H, k_t[a->fileMode]);
    int y0 = FD_Y + TITLE_H + 4;
    if (!s_nf) {
        ui_text_c(s, F_SMALL, FD_X, FD_W, y0 + 60, a->fileMode ? "No .mid files in PSPFL/midi yet" : "No saved songs yet", C_TEXT);
        ui_text_c(s, F_SMALL, FD_X, FD_W, y0 + 76, a->fileMode ? "Add .mid files with USB: add sounds" : "DS-FL .dsfl songs open here too", HEXC(0xAEB9C0));
        return;
    }
    a->ovScroll = ui_keep_visible(a->ovSel, a->ovScroll, FD_ROWS, s_nf);
    for (int r = 0; r < FD_ROWS && a->ovScroll + r < s_nf; r++) {
        int i = a->ovScroll + r, y = y0 + r * 15, cur = i == a->ovSel;
        gfx_fill(s, FD_X + 6, y, FD_W - 18, 15, cur ? HEXC(0x55626A) : (r & 1) ? C_WINBG : C_WINBG2);
        ui_icon(s, FD_X + 10, y + 1, i < s_nBuilt ? IC_STAR : strchr(s_files[i], '/') ? IC_FOLDER : IC_SONG, i < s_nBuilt ? C_ACCENT : C_TEXT);
        char shown[48];
        snprintf(shown, sizeof(shown), "%s", s_files[i]);
        if (a->fileMode == 2 && i >= s_nBuilt) {
            char *dot = strrchr(shown, '.');
            if (dot) *dot = 0;
        }
        ui_text_box(s, F_SMALL, FD_X + 28, y, FD_W - 44, 15, ui_fit(F_SMALL, shown, FD_W - 44), cur ? HEXC(0xFFC27A) : C_TEXT, AL_L);
    }
    ui_scroll(s, FD_X + FD_W - 10, y0, FD_ROWS * 15, a->ovScroll, FD_ROWS, s_nf);
}

void files_input(App *a, In *in)
{
    if (in->rep & BT_UP && s_nf) a->ovSel = (a->ovSel + s_nf - 1) % s_nf;
    if (in->rep & BT_DOWN && s_nf) a->ovSel = (a->ovSel + 1) % s_nf;
    if (in->down & BT_CIR) {
        a->overlay = OV_MENU;
        a->ovSel = a->fileMode == 1 ? M_MIDI : a->fileMode == 2 ? M_NEW : M_OPEN;
        return;
    }
    if ((in->down & BT_CRO) && s_nf) {
        const char *f = s_files[a->ovSel];
        a->overlay = OV_NONE;
        if (a->fileMode == 2) {
            if (a->ovSel < s_nBuilt) act_new_from(a, a->ovSel, NULL);
            else act_new_from(a, 0, f);
            return;
        }
        if (!a->fileMode) {
            act_open(a, f);
            return;
        }
        static Project p;
        char path[DSFL_PATH_MAX + 64], err[80];
        char rel[DSFL_PATH_MAX];
        snprintf(rel, sizeof(rel), "midi/%s", f);
        storage_find(path, sizeof(path), rel);
        if (midi_import(&p, path, NULL, err, sizeof(err))) {
            audio_stop();
            audio_replace_project(&p);
            a->projFile[0] = 0;
            act_project_changed(a, "MIDI imported - Save keeps it");
        } else app_status(a, err);
    }
}

static const struct {
    const char *name;
    int n;
    int8_t iv[5];
} k_chords[] = { { "Single note", 1, { 0 } }, { "Major", 3, { 0, 4, 7 } }, { "Minor", 3, { 0, 3, 7 } }, { "Minor 7", 4, { 0, 3, 7, 10 } },
    { "Major 7", 4, { 0, 4, 7, 11 } }, { "Dominant 7", 4, { 0, 4, 7, 10 } }, { "Minor 9", 5, { 0, 3, 7, 10, 14 } },
    { "Sus 2", 3, { 0, 2, 7 } }, { "Sus 4", 3, { 0, 5, 7 } }, { "Diminished", 3, { 0, 3, 6 } }, { "Power", 2, { 0, 7 } },
    { "Octave", 2, { 0, 12 } } };
#define NCHORDS (int)(sizeof(k_chords) / sizeof(k_chords[0]))
int chord_count(void) { return NCHORDS; }
int chord_notes(int i, int8_t *iv)
{
    memcpy(iv, k_chords[i].iv, 5);
    return k_chords[i].n;
}
const char *chord_name(int i) { return k_chords[i].name; }

#define CD_X 318
#define CD_Y 40
#define CD_W 150

void chord_draw(App *a, Surf *s)
{
    int h = TITLE_H + 6 + NCHORDS * 14 + 4;
    ui_dialog(s, CD_X, CD_Y, CD_W, h, "Chord stamp");
    for (int i = 0; i < NCHORDS; i++) {
        int y = CD_Y + TITLE_H + 4 + i * 14, cur = i == a->chord;
        if (cur) gfx_fill(s, CD_X + 3, y, CD_W - 6, 14, HEXC(0x55626A));
        ui_text_box(s, F_SMALL, CD_X + 10, y, CD_W - 20, 14, k_chords[i].name, cur ? HEXC(0xFFC27A) : C_TEXT, AL_L);
    }
}

void chord_input(App *a, In *in)
{
    if (in->rep & BT_UP) a->chord = (a->chord + NCHORDS - 1) % NCHORDS;
    if (in->rep & BT_DOWN) a->chord = (a->chord + 1) % NCHORDS;
    if (in->down & (BT_CRO | BT_CIR | BT_TRI)) {
        a->overlay = OV_NONE;
        if (in->down & BT_CRO) app_status(a, k_chords[a->chord].name);
    }
}

typedef struct { const char *keys, *what; } HelpRow;
typedef struct { const char *title, *intro; HelpRow rows[9]; } HelpPage;
static const HelpPage k_help[] = {
    { "Basics", "These work in every window.",
        { { "\x12  \x13", "Tap: next / previous window" }, { "\x11", "Play / stop" }, { "\x1D", "Pattern or song mode" },
          { "\x1C", "Menu: new, open, save, export, MIDI, settings" }, { "\x12+\x0F", "Undo" }, { "\x13+\x0F", "Redo" },
          { "\x10", "Options for what's under the cursor" }, { "\x06", "Turns the knob under the cursor (see Knobs)" },
          { "Vita", "Tap / drag on screen, back pad = L / R (Settings > Touch)" } } },
    { "Browser", "Find sounds and load them.",
        { { "\x18\x19", "Move through the list" }, { "\x1B  \x1A", "Open / close a folder" },
          { "\x0E", "Load the sound in a new channel" }, { "\x10", "On a folder: load it as a drum kit" },
          { "\x12+\x18\x19", "Jump a page" }, { "", "WAVs play when you stop on them" },
          { "\x10", "On a WAV: drop it in the playlist as audio" },
          { "", "Swap a channel's sound: Rack, \x10 on it, Sound" }, { "\x1C", "USB: add sounds: copy WAVs from a PC" } } },
    { "Channel rack", "Steps for every channel in the pattern.",
        { { "\x05", "Move" }, { "\x0E  \x0F", "Step on / off,  clear the step" }, { "\x06", "On a step: velocity \x1E, pitch \x1F" },
          { "\x13+\x0E", "On a step: hi-hat roll x2 / x3 / x4" }, { "\x13+\x18\x19", "Next / previous pattern" },
          { "\x12+\x18\x19", "Tempo" }, { "\x12+\x1A\x1B", "Pattern length" },
          { "\x0E  \x0F  \x06", "On a name: hear it, mute, volume / pan" }, { "\x10", "Channel settings: colour, rename  (+ adds one)" } } },
    { "Rack combos", "Extra moves in the channel rack.",
        { { "\x12+\x11", "Fill steps: every 4, again: 2, again: 8" }, { "\x13+\x11", "Clear this channel's steps" },
          { "\x12+\x13+\x11", "Clone the pattern" }, { "\x12+\x13+\x10", "Duplicate the channel" },
          { "\x12+\x13+\x0F", "Mute the channel" }, { "\x12+\x13+\x0E", "Solo the channel" },
          { "\x12+\x13+\x1A\x1B", "Shift the steps left / right" }, { "\x12+\x13+\x18\x19", "All step velocities up / down" } } },
    { "Piano roll", "Notes for the selected channel.",
        { { "\x18\x19  \x1A\x1B", "Key,  time" }, { "\x0E  \x0F", "Add a note (or chord),  delete it" },
          { "\x06", "Length \x1F, velocity \x1E" }, { "\x13+\x05", "Move the note under the cursor" },
          { "\x13+\x0E", "On a note: slide into it" }, { "\x12+\x18\x19", "Octave" }, { "\x12+\x1A\x1B", "Snap" },
          { "\x12+\x0E", "Snap on / off (move notes off the grid)" },
          { "\x10", "Chord stamp: major, minor, 7ths, 9ths..." } } },
    { "Playlist", "Arrange patterns into the song.",
        { { "\x18\x19  \x1A\x1B", "Track,  bar" }, { "\x0E  \x0F", "Place the pattern,  delete the clip" },
          { "\x12+\x18\x19", "Pick the pattern (list on the left)" },
          { "\x10", "Pattern menu: new, clone, colour, automation" },
          { "\x06  \x12+\x1A\x1B", "On a clip: longer / shorter" }, { "\x0E", "On an automation clip: edit its curve" },
          { "\x13+\x05", "Move a clip" }, { "\x12+\x0E  \x12+\x0F", "Play from here,  mute the track" },
          { "\x12+\x10", "Gross Beef in this bar (orange line)" } } },
    { "Select + copy", "Piano roll and playlist, like Ctrl in FL.",
        { { "\x13+\x06", "Box-select notes or clips (copies them)" }, { "\x12+\x13+\x06", "Box over every key / track" },
          { "\x12+\x13+\x11", "Select everything" }, { "\x13+\x05", "Move what's selected" },
          { "\x12+\x11  \x13+\x11", "Duplicate after itself,  paste here" }, { "\x12+\x10", "Roll: legato (stretch to the next note)" },
          { "\x13+\x10  \x13+\x0E", "Cut here: roll note,  playlist clip" }, { "\x0F  \x0E", "Delete selection,  \x0E on empty: deselect" },
          { "\x12+\x06", "Zoom in / out" } } },
    { "Sampler + Slyce-X", "\x10 on a channel, then Slyce-X or Reverse.",
        { { "Slyce-X", "Off, auto (by hits), 4, 8, 16, 32 slices" }, { "", "Slice 1 plays on C4, slice 2 on C#4..." },
          { "\x10", "On Slyce-X: chop by hand (cut, zoom, hear)" }, { "Reverse", "Plays the WAV backwards" },
          { "\x10", "Browser, on a WAV: drop it in the playlist" }, { "", "WAV, MP3, OGG and FL Studio's WAVs load" },
          { "", "Wavetables (Serum) folder: \x0E osc A, \x10 osc B" },
          { "", "Quadrosphere: 4-layer pads, keys, bells, lofi" } } },
    { "Mixer", "Levels, pan and effects for every insert.",
        { { "\x1A\x1B", "Pick an insert (16, scrolls)" }, { "\x18\x19", "Fader, pan, then the effects" }, { "\x06", "Turn it (see Knobs)" },
          { "\x0E  \x0F", "Solo,  mute" }, { "", "Inserts: EQ, delay + reverb sends, duck" },
          { "", "Master: soft clipper, delay, reverb" }, { "\x10", "Insert: its channel.  Master: Gross Beef" },
          { "\x12+\x10", "Gross Beef on this insert (up to 4)" } } },
    { "Knobs + faders", "One way to turn everything.",
        { { "\x06 \x1E", "Turn.  Push further = turns faster" }, { "\x12/\x13 + \x06", "Same, ten times finer" },
          { "\x12/\x13 + \x18\x19", "Nudge one step (hold: keeps turning)" }, { "\x12/\x13 + \x1A\x1B", "Jump a tenth of the range" },
          { "\x1C", "Settings > Turn knobs with: stick or d-pad" },
          { "", "L / R tapped on their own still switch windows" } } },
    { "Gross Beef", "Time and volume effects, master or insert.",
        { { "\x1C", "Menu > Gross Beef  (or \x10 on Master)" }, { "\x10", "TIME / VOLUME slots" },
          { "\x0E", "On / off with the slot you're on" }, { "\x1B", "Edit the curve" }, { "\x06  \x0E", "Move a point,  add one" },
          { "\x13+\x0E", "Delete a point" }, { "\x12+\x06", "Bend the curve" }, { "\x12+\x10", "Playlist: just this bar" } } },
    { "Settings + files", "Saving, exporting and the app itself.",
        { { "\x1C", "Save, Save as, Open, New, export WAV" }, { "\x1C", "USB: add sounds from a PC (no quitting)" },
          { "\x1C", "Settings: buffer, CPU, knobs, stick" }, { "\x1C", "Theme: Classic, Dark, Candy, Game Boy, yours" },
          { "", "Hold L + R at start: default settings" },
          { "\x1C", "Save as: new name, template, or a folder" }, { "\x1C", "Share to phone,  Jam online with friends" },
          { "", "Lost work? Open _autosave or _lastsong" },
          { "", "Crash? Send PSP/GAME/PSPFL/boot_log.txt" } } },
};
#define NHELP (int)(sizeof(k_help) / sizeof(k_help[0]))
#define HP_X 8
#define HP_Y (TB_H + 4)
#define HP_W (GW - 16)
#define HP_H (GH - HINT_H - TB_H - 8)
#define HP_TW 96
#define HP_KW 74
#define HP_RH 17
#define HP_LH (18 * NHELP <= HP_H - TITLE_H - 15 ? 18 : (HP_H - TITLE_H - 15) / NHELP)

void help_draw(App *a, Surf *s)
{
    ui_dialog(s, HP_X, HP_Y, HP_W, HP_H, "How to use PSP-FL");
    int top = HP_Y + TITLE_H + 4, bottom = HP_Y + HP_H - 5;

    gfx_fill(s, HP_X + 5, top, HP_TW, bottom - top, HEXC(0x2B3337));
    for (int i = 0; i < NHELP; i++) {
        int y = top + 3 + i * HP_LH, cur = i == a->ovSel;
        if (cur) {
            gfx_round_aa(s, HP_X + 7, y, HP_TW - 4, HP_LH - 2, 3, HEXC(0x4F5B62));
            gfx_fill(s, HP_X + 7, y + 3, 2, HP_LH - 8, C_ACCENT);
        }
        ui_text_box(s, F_SMALL, HP_X + 14, y, HP_TW - 14, HP_LH - 2, k_help[i].title, cur ? HEXC(0xFFC27A) : HEXC(0xC5CED3), AL_L);
    }

    const HelpPage *pg = &k_help[a->ovSel];
    int cx = HP_X + 5 + HP_TW + 8, cw = HP_X + HP_W - 6 - cx, y = top + 1;
    ui_text_box(s, F_BODY, cx, y, cw, 16, pg->title, C_ACCENT, AL_L);
    y += 16;
    ui_text_box(s, F_SMALL, cx, y, cw, 13, pg->intro, HEXC(0xAEB9C0), AL_L);
    y += 16;
    gfx_hline(s, cx, y, cw, C_LINE);
    y += 3;
    for (int r = 0; r < 9 && pg->rows[r].what; r++, y += HP_RH) {
        if (r & 1) gfx_fill(s, cx, y, cw, HP_RH, HEXC(0x353E44));
        if (pg->rows[r].keys[0]) ui_text_box(s, F_SMALL, cx + 4, y, HP_KW - 6, HP_RH, pg->rows[r].keys, C_TEXT, AL_L);
        else gfx_fill(s, cx + 6, y + HP_RH / 2, 3, 1, HEXC(0x6E7A82));
        ui_text_box(s, F_SMALL, cx + HP_KW, y, cw - HP_KW - 4, HP_RH, pg->rows[r].what, pg->rows[r].keys[0] ? C_TEXT : HEXC(0xC5CED3), AL_L);
    }
}

void help_input(App *a, In *in)
{
    if (in->rep & (BT_UP | BT_LEFT)) a->ovSel = (a->ovSel + NHELP - 1) % NHELP;
    if (in->rep & (BT_DOWN | BT_RIGHT)) a->ovSel = (a->ovSel + 1) % NHELP;
    if (in->down & (BT_CIR | BT_CRO)) a->overlay = OV_NONE;
}

static int fake(App *a, uint32_t btn, void (*fn)(App *, In *))
{
    In f;
    memset(&f, 0, sizeof(f));
    f.down = f.rep = btn;
    fn(a, &f);
    return 1;
}

int menu_touch(App *a, In *in)
{
    if (!in->tDown) return 1;
    int h = item_y(M_N) - MN_Y + 3;
    if (in->tx < MN_X || in->tx >= MN_X + MN_W || in->ty < MN_Y || in->ty >= MN_Y + h) {
        a->overlay = OV_NONE;
        return 1;
    }
    for (int i = 0; i < M_N; i++) {
        int y = item_y(i);
        if (is_sep(i) || in->ty < y || in->ty >= y + MN_RH) continue;
        if (i == M_BPM || i == M_SWING) {
            a->ovSel = i;
            return fake(a, in->tx > MN_X + MN_W / 2 ? BT_RIGHT : BT_LEFT, menu_input);
        }
        a->ovSel = i;
        return fake(a, BT_CRO, menu_input);
    }
    return 1;
}

int files_touch(App *a, In *in)
{
    if (!in->tDown) return 1;
    if (in->tx < FD_X || in->tx >= FD_X + FD_W || in->ty < FD_Y || in->ty >= FD_Y + FD_H) return fake(a, BT_CIR, files_input);
    int y0 = FD_Y + TITLE_H + 4, r = (in->ty - y0) / 15;
    if (in->ty < y0 || r >= FD_ROWS) return 1;
    int i = a->ovScroll + r;
    if (i >= s_nf) return 1;
    if (i == a->ovSel) return fake(a, BT_CRO, files_input);
    a->ovSel = i;
    return 1;
}

int kb_touch(App *a, In *in)
{
    if (!in->tDown) return 1;
    int y = KB_Y + TITLE_H + 6;
    for (int r = 0; r < 4; r++)
        for (int c = 0; c < 10; c++) {
            int x = KB_X + 8 + c * 23, yy = y + 26 + r * 25;
            if (in->tx >= x && in->tx < x + 21 && in->ty >= yy && in->ty < yy + 20) {
                a->kbRow = r, a->kbCol = c;
                return fake(a, BT_CRO, kb_input);
            }
        }
    if (in->tx >= KB_X + 8 && in->tx < KB_X + KB_W - 8 && in->ty >= y && in->ty < y + 18) return fake(a, BT_START, kb_input);
    return 1;
}

int help_touch(App *a, In *in)
{
    if (!in->tDown) return 1;
    int top = HP_Y + TITLE_H + 4;
    if (in->tx >= HP_X + 5 && in->tx < HP_X + 5 + HP_TW && in->ty >= top) {
        int i = (in->ty - top - 3) / HP_LH;
        if (i >= 0 && i < NHELP) a->ovSel = i;
        return 1;
    }
    if (in->tx < HP_X || in->tx >= HP_X + HP_W || in->ty < HP_Y || in->ty >= HP_Y + HP_H) a->overlay = OV_NONE;
    return 1;
}
