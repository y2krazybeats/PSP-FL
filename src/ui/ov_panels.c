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

enum { M_NEW, M_OPEN, M_SAVE, M_SAVEAS, M_SEP1, M_EXPORT, M_MIDI, M_USB, M_WIFI, M_SEP2, M_BPM, M_SWING, M_METRO, M_GB, M_SEP3, M_SETTINGS, M_THEME, M_HELP, M_QUIT, M_N };
static const char *k_menu[M_N] = { "New song", "Open song...", "Save", "Save as...", "", "Export audio...",
    "Import MIDI...", "USB: add sounds...", "Wi-Fi: share beats...", "", "Tempo", "Swing", "Metronome", "Gross Beat...", "", "Settings...", "Theme...", "How to use PSP-FL", "Quit" };
#define MN_X 2
#define MN_Y (TB_H - 1)
#define MN_W 190
#define MN_RH 13
#define MN_SEP 6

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
        if (i == M_BPM) snprintf(v, sizeof(v), "\x1A %d \x1B", a->proj.bpm);
        if (i == M_SWING) snprintf(v, sizeof(v), "\x1A %d%% \x1B", a->proj.swing);
        if (i == M_METRO) snprintf(v, sizeof(v), "%s", a->proj.metro ? "on" : "off");
        if (i == M_GB) snprintf(v, sizeof(v), "%s", a->proj.gb.on ? "on" : gb_lane_active(&a->proj.gb) ? "some bars" : "off");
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
    case M_SAVEAS: kb_open(a, KB_PROJECT, a->proj.name); a->projFile[0] = 0; break;
    case M_OPEN: a->overlay = OV_FILES; a->fileMode = 0; a->ovSel = 0; a->ovScroll = 0; a->ovArg = 0; break;
    case M_MIDI: a->overlay = OV_FILES; a->fileMode = 1; a->ovSel = 0; a->ovScroll = 0; a->ovArg = 0; break;
    case M_NEW: act_new_project(a); a->overlay = OV_NONE; break;
    case M_EXPORT: export_open(a); break;
    case M_METRO: a->proj.metro ^= 1; break;
    case M_GB: gb_open(a); break;
    case M_SETTINGS: settings_open(a); break;
    case M_THEME: theme_open(a); break;
    case M_USB: usb_open(a); break;
    case M_WIFI: wifi_open(a); break;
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
    static const char *t[] = { "Song name", "Channel name", "Pattern name", "Track name" };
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

static int max_len(int t) { return t == KB_PROJECT || t == KB_TRACK ? 15 : DSFL_LONG_NAME - 1; }

void kb_input(App *a, In *in)
{
    if (in->rep & BT_LEFT) a->kbCol = (a->kbCol + 9) % 10;
    if (in->rep & BT_RIGHT) a->kbCol = (a->kbCol + 1) % 10;
    if (in->rep & BT_UP) a->kbRow = (a->kbRow + 3) % 4;
    if (in->rep & BT_DOWN) a->kbRow = (a->kbRow + 1) % 4;
    int ml = max_len(a->kbTarget);
    if ((in->rep & BT_CRO) && a->kbLen < ml) {
        char ch = k_kb[a->kbRow][a->kbCol];
        if (ch >= 'A' && ch <= 'Z' && a->kbLen > 0 && a->kbBuf[a->kbLen - 1] != ' ') ch = (char)(ch + 32);
        a->kbBuf[a->kbLen++] = ch;
        a->kbBuf[a->kbLen] = 0;
    }
    if ((in->rep & BT_TRI) && a->kbLen < ml) {
        a->kbBuf[a->kbLen++] = ' ';
        a->kbBuf[a->kbLen] = 0;
    }
    if ((in->rep & BT_SQU) && a->kbLen > 0) a->kbBuf[--a->kbLen] = 0;
    if (in->down & BT_CIR) a->overlay = OV_NONE;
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
static int s_nf;
#define FD_X 100
#define FD_Y 32
#define FD_W 280
#define FD_H 214
#define FD_ROWS 12

static void scan(App *a)
{
    s_nf = 0;
    char dir[DSFL_PATH_MAX];
    storage_path(dir, sizeof(dir), a->fileMode ? "midi" : "projects");
    DIR *d = opendir(dir);
    if (!d) return;
    struct dirent *e;
    while ((e = readdir(d)) && s_nf < MAXF) {
        const char *n = e->d_name, *dot = strrchr(n, '.');
        if (n[0] == '.' || !dot) continue;
        if (a->fileMode ? (strcasecmp(dot, ".mid") && strcasecmp(dot, ".midi")) : strcasecmp(dot, ".dsfl")) continue;
        snprintf(s_files[s_nf++], sizeof(s_files[0]), "%s", n);
    }
    closedir(d);
    for (int i = 1; i < s_nf; i++)
        for (int j = i; j > 0 && strcasecmp(s_files[j - 1], s_files[j]) > 0; j--) {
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
    ui_dialog(s, FD_X, FD_Y, FD_W, FD_H, a->fileMode ? "Import MIDI  (PSPFL/midi)" : "Open song  (PSPFL/projects)");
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
        ui_icon(s, FD_X + 10, y + 1, IC_SONG, C_TEXT);
        ui_text_box(s, F_SMALL, FD_X + 28, y, FD_W - 44, 15, s_files[i], cur ? HEXC(0xFFC27A) : C_TEXT, AL_L);
    }
    ui_scroll(s, FD_X + FD_W - 10, y0, FD_ROWS * 15, a->ovScroll, FD_ROWS, s_nf);
}

void files_input(App *a, In *in)
{
    if (in->rep & BT_UP && s_nf) a->ovSel = (a->ovSel + s_nf - 1) % s_nf;
    if (in->rep & BT_DOWN && s_nf) a->ovSel = (a->ovSel + 1) % s_nf;
    if (in->down & BT_CIR) {
        a->overlay = OV_MENU;
        a->ovSel = a->fileMode ? M_MIDI : M_OPEN;
        return;
    }
    if ((in->down & BT_CRO) && s_nf) {
        const char *f = s_files[a->ovSel];
        a->overlay = OV_NONE;
        if (!a->fileMode) {
            act_open(a, f);
            return;
        }
        static Project p;
        char path[DSFL_PATH_MAX + 64], err[80];
        snprintf(path, sizeof(path), "%s/midi/%s", storage_root(), f);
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
          { "\x10", "Options for what's under the cursor" }, { "\x06", "Turns the knob under the cursor (see Knobs)" } } },
    { "Browser", "Find sounds and load them.",
        { { "\x18\x19", "Move through the list" }, { "\x1B  \x1A", "Open / close a folder" },
          { "\x0E", "Load the sound in a new channel" }, { "\x10", "On a folder: load it as a drum kit" },
          { "\x12+\x18\x19", "Jump a page" }, { "", "WAVs play when you stop on them" },
          { "", "Swap a channel's sound: Rack, \x10 on it, Sound" }, { "\x1C", "USB: add sounds: copy WAVs from a PC" } } },
    { "Channel rack", "Steps for every channel in the pattern.",
        { { "\x05", "Move" }, { "\x0E  \x0F", "Step on / off,  clear the step" }, { "\x06", "On a step: velocity \x1E, pitch \x1F" },
          { "\x13+\x0E", "On a step: hi-hat roll x2 / x3 / x4" }, { "\x13+\x18\x19", "Next / previous pattern" },
          { "\x12+\x18\x19", "Tempo" }, { "\x12+\x1A\x1B", "Pattern length" },
          { "\x0E  \x0F  \x06", "On a name: hear it, mute, volume / pan" }, { "\x10", "Channel settings: colour, rename  (+ adds one)" } } },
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
          { "\x06", "On a clip: longer / shorter \x1F" }, { "\x0E", "On an automation clip: edit its curve" },
          { "\x13+\x05", "Move a clip" }, { "\x12+\x0E  \x12+\x0F", "Play from here,  mute the track" },
          { "\x12+\x10", "Gross Beat in this bar (orange line)" } } },
    { "Mixer", "Levels, pan and effects for every insert.",
        { { "\x1A\x1B", "Pick an insert" }, { "\x18\x19", "Fader, pan, then the effects" }, { "\x06", "Turn it (see Knobs)" },
          { "\x0E  \x0F", "Solo,  mute" }, { "", "Inserts: EQ, delay + reverb sends, duck" },
          { "", "Master: soft clipper, delay, reverb" }, { "\x10", "Insert: its channel.  Master: Gross Beat" } } },
    { "Knobs + faders", "One way to turn everything.",
        { { "\x06 \x1E", "Turn.  Push further = turns faster" }, { "\x12/\x13 + \x06", "Same, ten times finer" },
          { "\x12/\x13 + \x18\x19", "Nudge one step (hold: keeps turning)" }, { "\x12/\x13 + \x1A\x1B", "Jump a tenth of the range" },
          { "\x1C", "Settings > Turn knobs with: stick or d-pad" },
          { "", "L / R tapped on their own still switch windows" } } },
    { "Gross Beat", "Time and volume effects on the master.",
        { { "\x1C", "Menu > Gross Beat  (or \x10 on Master)" }, { "\x10", "TIME / VOLUME slots" },
          { "\x0E", "On / off with the slot you're on" }, { "\x1B", "Edit the curve" }, { "\x06  \x0E", "Move a point,  add one" },
          { "\x13+\x0E", "Delete a point" }, { "\x12+\x06", "Bend the curve" }, { "\x12+\x10", "Playlist: just this bar" } } },
    { "Settings + files", "Saving, exporting and the app itself.",
        { { "\x1C", "Save, Save as, Open, New, export WAV / MP3" }, { "\x1C", "USB: add sounds  /  Wi-Fi: share beats" },
          { "\x1C", "Settings: buffer, CPU, knobs, stick" }, { "\x1C", "Theme: Classic, Dark, Candy, Game Boy, yours" },
          { "", "Hold L + R at start: default settings" },
          { "", "Songs: PSP/GAME/PSPFL/projects" }, { "", "Exports: PSP/GAME/PSPFL/exports" },
          { "", "Battery 5%: a _backup copy is saved in projects" },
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

void help_draw(App *a, Surf *s)
{
    ui_dialog(s, HP_X, HP_Y, HP_W, HP_H, "How to use PSP-FL");
    int top = HP_Y + TITLE_H + 4, bottom = HP_Y + HP_H - 5;

    gfx_fill(s, HP_X + 5, top, HP_TW, bottom - top, HEXC(0x2B3337));
    for (int i = 0; i < NHELP; i++) {
        int y = top + 3 + i * 18, cur = i == a->ovSel;
        if (cur) {
            gfx_round_aa(s, HP_X + 7, y, HP_TW - 4, 16, 3, HEXC(0x4F5B62));
            gfx_fill(s, HP_X + 7, y + 3, 2, 10, C_ACCENT);
        }
        ui_text_box(s, F_SMALL, HP_X + 14, y, HP_TW - 14, 16, k_help[i].title, cur ? HEXC(0xFFC27A) : HEXC(0xC5CED3), AL_L);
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

#define EX_W 276
#define EX_H 142
#define EX_X ((GW - EX_W) / 2)
#define EX_Y (TB_H + 42)
#define EX_RH 18
#define EX_VX (EX_X + 94)
#define EX_VW (EX_W - 104)

enum { EX_WHAT = 0, EX_FMT, EX_BITR, EX_GO, EX_N };
static const int k_bitr44[] = { 128, 192, 256, 320 };
static const int k_bitr22[] = { 64, 96, 128, 160 };
static int s_expRow, s_expSong, s_expFmt, s_expBitr = 1;

static const int *exp_rates(void) { return audio_rate() < 32000 ? k_bitr22 : k_bitr44; }

void export_open(App *a)
{
    s_expSong = engine_song_bars(&a->proj) > 0 ? 1 : 0;
    s_expRow = 0;
    a->overlay = OV_EXPORT;
}

void export_draw(App *a, Surf *s)
{
    ui_dialog(s, EX_X, EX_Y, EX_W, EX_H, "Export audio");
    static const char *const k_lbl[3] = { "Source", "Format", "Bitrate" };
    int y = EX_Y + TITLE_H + 7;
    const int *br = exp_rates();
    for (int i = 0; i < 3; i++, y += EX_RH) {
        int cur = i == s_expRow;
        int dim = (i == EX_BITR && !s_expFmt);
        if (cur) gfx_fill(s, EX_X + 4, y, EX_W - 8, 16, HEXC(0x4A555C));
        ui_text_box(s, F_SMALL, EX_X + 10, y, 80, 16, k_lbl[i], dim ? HEXC(0x7E8A91) : cur ? HEXC(0xFFC27A) : C_TEXT, AL_L);
        char v[28], b[36];
        if (i == EX_WHAT) snprintf(v, sizeof(v), "%s", s_expSong ? "Song" : "Pattern");
        else if (i == EX_FMT) snprintf(v, sizeof(v), "%s", s_expFmt ? "MP3" : "WAV (16-bit)");
        else if (s_expFmt) snprintf(v, sizeof(v), "%d kbps", br[s_expBitr]);
        else snprintf(v, sizeof(v), "Lossless PCM");
        snprintf(b, sizeof(b), cur ? "\x1A %s \x1B" : "%s", v);
        ui_lcd(s, EX_VX, y + 1, EX_VW, 14, b, dim ? HEXC(0x7E8A91) : cur ? C_ACCENT : C_LCD_TXT);
    }
    gfx_hline(s, EX_X + 8, y + 2, EX_W - 16, C_LINE);
    char info[64];
    const char *nm = s_expSong ? (a->proj.name[0] ? a->proj.name : "song") : a->proj.pat[a->proj.curPat].name;
    snprintf(info, sizeof(info), "exports/%.14s.%s  (%s)", nm, s_expFmt ? "mp3" : "wav", audio_rate() < 32000 ? "22 kHz" : "44.1 kHz");
    ui_text_box(s, F_SMALL, EX_X + 10, y + 7, EX_W - 20, 14, info, HEXC(0xAEB9C0), AL_C);
    ui_btn(s, EX_X + 58, y + 28, EX_W - 116, 20, s_expFmt ? "Export MP3" : "Export WAV", 1, s_expRow == EX_GO);
}

void export_input(App *a, In *in)
{
    if (in->down & BT_CIR) {
        a->overlay = OV_MENU;
        a->ovSel = M_EXPORT;
        return;
    }
    if (in->rep & BT_UP) {
        s_expRow = (s_expRow + EX_N - 1) % EX_N;
        if (s_expRow == EX_BITR && !s_expFmt) s_expRow = EX_FMT;
    }
    if (in->rep & BT_DOWN) {
        s_expRow = (s_expRow + 1) % EX_N;
        if (s_expRow == EX_BITR && !s_expFmt) s_expRow = EX_GO;
    }
    int d = (in->rep & BT_RIGHT) ? 1 : (in->rep & BT_LEFT) ? -1 : 0;
    if (d && s_expRow == EX_WHAT) s_expSong ^= 1;
    if (d && s_expRow == EX_FMT) s_expFmt ^= 1;
    if (d && s_expRow == EX_BITR && s_expFmt) s_expBitr = clampi(s_expBitr + d, 0, 3);
    int go = (in->down & BT_START) != 0;
    if (in->down & BT_CRO) {
        if (s_expRow == EX_WHAT) s_expSong ^= 1;
        else if (s_expRow == EX_FMT) s_expFmt ^= 1;
        else if (s_expRow == EX_BITR && s_expFmt) s_expBitr = (s_expBitr + 1) % 4;
        else go = 1;
    }
    if (go) {
        int song = s_expSong, fmt = s_expFmt, br = exp_rates()[s_expBitr];
        a->overlay = OV_NONE;
        if (fmt) act_export_mp3(a, song, br);
        else act_export(a, song);
    }
}
