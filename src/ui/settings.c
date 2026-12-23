#include <stdio.h>
#include <string.h>
#include "pfl.h"
#include "app.h"
#include "audio_ds.h"
#include "storage.h"
#include "skin.h"

Settings g_set = { .buf = 1, .light = 0, .voices = 3, .cpu = 2, .fps30 = 0, .saver = 1, .perf = 0, .dead = 2, .knobDpad = 0, .noteCopyHold = 0, .autosave = 1, .touch = 1 };

static const int k_buf[] = { 256, 512, 768, 1024, 2048 };
static const int k_voices[] = { 8, 12, 16, 24 };
static const int k_cpu[] = { 222, 266, 333 };
static const int k_dead[] = { 20, 30, 40, 55, 70 };

enum { S_BUF, S_RATE, S_VOICES, S_CPU, S_FPS, S_SAVER, S_KNOB, S_DEAD, S_COPY, S_AUTO, S_PERF, S_TOUCH, S_N };
static const char *k_label[S_N] = { "Audio buffer", "Sample rate", "Max voices", "CPU speed", "Screen while playing",
    "Power saving when idle", "Turn knobs with", "Stick dead zone", "Copy a note with", "Autosave every 2 min", "Performance meter", "Touch" };
static const char *k_help[S_N] = {
    "Bigger = fewer crackles, smaller = faster response",
    "22 kHz halves the audio work (a bit less top end)",
    "Fewer voices = lighter on busy songs",
    "Lower speeds save battery",
    "30 fps leaves more time for the audio",
    "Redraws less often when you're not doing anything",
    "Stick: push further = faster.  D-pad: L/R + up/down",
    "Raise it if the stick drifts on its own",
    "Piano roll: \x0E on a note copies it for the next one",
    "Writes projects/_autosave while you work",
    "Shows fps, draw time and audio load at the bottom",
    "Back pad = L / R. Turn it off if you hold the Vita there",
};
static const int k_count[S_N] = { 5, 2, 4, 3, 2, 2, 2, 5, 2, 2, 2, 4 };

int set_buffer_frames(void) { return k_buf[g_set.buf]; }

static int *field(int i)
{
    int *f[S_N] = { &g_set.buf, &g_set.light, &g_set.voices, &g_set.cpu, &g_set.fps30, &g_set.saver, &g_set.knobDpad, &g_set.dead, &g_set.noteCopyHold, &g_set.autosave, &g_set.perf, &g_set.touch };
    return f[i];
}

static void value_text(int i, char *b, int n)
{
    int v = *field(i);
    switch (i) {
    case S_BUF: {
        int ms10 = k_buf[v] * 10000 / (g_set.light ? 22050 : 44100);
        snprintf(b, n, "%d  (%d.%d ms)", k_buf[v], ms10 / 10, ms10 % 10);
        break;
    }
    case S_RATE: snprintf(b, n, "%s", v ? "22 kHz (light)" : "44.1 kHz"); break;
    case S_VOICES: snprintf(b, n, "%d", k_voices[v]); break;
    case S_CPU: snprintf(b, n, "%d MHz", k_cpu[v]); break;
    case S_DEAD: snprintf(b, n, "%s", (const char *[]){ "small", "less", "normal", "more", "most" }[v]); break;
    case S_KNOB: snprintf(b, n, "%s", v ? "d-pad" : "stick"); break;
    case S_FPS: snprintf(b, n, "%s", v ? "30 fps" : "60 fps"); break;
    case S_COPY: snprintf(b, n, "%s", v ? "hold" : "tap"); break;
    case S_TOUCH: snprintf(b, n, "%s", (const char *[]){ "front + back", "front only", "back only", "off" }[v]); break;
    default: snprintf(b, n, "%s", v ? "on" : "off"); break;
    }
}

void settings_apply(int what)
{
    if (what < 0 || what == S_RATE) audio_set_fast(g_set.light);
    if (what < 0 || what == S_BUF || what == S_RATE) audio_set_buffer(k_buf[g_set.buf]);
    if (what < 0 || what == S_VOICES) audio_set_voices(k_voices[g_set.voices]);
    if (what < 0 || what == S_CPU) plat_set_cpu(k_cpu[g_set.cpu]);
    if (what < 0) skin_set(g_set.theme);
    if (what < 0 || what == S_DEAD) plat_set_deadzone(k_dead[g_set.dead]);
}

void settings_save(void)
{
    if (!storage_ok()) return;
    char path[DSFL_PATH_MAX];
    storage_path(path, sizeof(path), "settings.txt");
    FILE *f = fopen(path, "w");
    if (!f) return;
    for (int r = 0; r < ROLE_COUNT; r++) fprintf(f, "%s%06X%s", r ? "" : "mytheme=", (unsigned)skin_mine(r), r < ROLE_COUNT - 1 ? "," : "\r\n");
    fprintf(f, "theme=%d\r\n", g_set.theme);
    fprintf(f, "buffer=%d\r\nrate=%d\r\nvoices=%d\r\ncpu=%d\r\nfps=%d\r\nsaver=%d\r\nknobs=%s\r\ndeadzone=%d\r\nperf=%d\r\nnotecopy=%s\r\nautosave=%d\r\n", k_buf[g_set.buf],
        g_set.light ? 22050 : 44100, k_voices[g_set.voices], k_cpu[g_set.cpu], g_set.fps30 ? 30 : 60, g_set.saver, g_set.knobDpad ? "dpad" : "stick", k_dead[g_set.dead], g_set.perf,
        g_set.noteCopyHold ? "hold" : "tap", g_set.autosave);
    fprintf(f, "touch=%s\r\n", (const char *[]){ "both", "front", "back", "off" }[g_set.touch & 3]);
    fclose(f);
}

static int index_of(const int *t, int n, int v, int def)
{
    for (int i = 0; i < n; i++)
        if (t[i] == v) return i;
    return def;
}

void settings_load(void)
{
    char path[DSFL_PATH_MAX], line[64];
    storage_path(path, sizeof(path), "settings.txt");
    FILE *f = fopen(path, "r");
    if (!f) return;
    while (fgets(line, sizeof(line), f)) {
        int v;
        if (sscanf(line, "buffer=%d", &v) == 1) g_set.buf = index_of(k_buf, 5, v, 1);
        else if (sscanf(line, "rate=%d", &v) == 1) g_set.light = v < 30000;
        else if (sscanf(line, "voices=%d", &v) == 1) g_set.voices = index_of(k_voices, 4, v, 3);
        else if (sscanf(line, "cpu=%d", &v) == 1) g_set.cpu = index_of(k_cpu, 3, v, 2);
        else if (sscanf(line, "fps=%d", &v) == 1) g_set.fps30 = v == 30;
        else if (sscanf(line, "saver=%d", &v) == 1) g_set.saver = v != 0;
        else if (sscanf(line, "theme=%d", &v) == 1) g_set.theme = v >= 0 && v < SKIN_COUNT ? v : 0;
        else if (!strncmp(line, "mytheme=", 8)) {
            unsigned c[ROLE_COUNT];
            if (sscanf(line + 8, "%x,%x,%x,%x,%x,%x", &c[0], &c[1], &c[2], &c[3], &c[4], &c[5]) == ROLE_COUNT)
                for (int r = 0; r < ROLE_COUNT; r++) skin_set_mine(r, c[r] & 0xFFFFFF);
        }
        else if (!strncmp(line, "knobs=", 6)) g_set.knobDpad = !strncmp(line + 6, "dpad", 4);
        else if (sscanf(line, "deadzone=%d", &v) == 1) g_set.dead = index_of(k_dead, 5, v, 2);
        else if (sscanf(line, "perf=%d", &v) == 1) g_set.perf = v != 0;
        else if (!strncmp(line, "notecopy=", 9)) g_set.noteCopyHold = !strncmp(line + 9, "hold", 4);
        else if (sscanf(line, "autosave=%d", &v) == 1) g_set.autosave = v != 0;
        else if (!strncmp(line, "touch=", 6))
            g_set.touch = !strncmp(line + 6, "both", 4) ? 0 : !strncmp(line + 6, "back", 4) ? 2 : !strncmp(line + 6, "off", 3) ? 3 : 1;
    }
    fclose(f);
}

#define SD_W 300
#define SD_H (plat_has_touch() ? 222 : 224)
#define SD_X ((GW - SD_W) / 2)
#define SD_Y (TB_H + 8)
#define SD_RH 15
static int rows(void) { return plat_has_touch() ? S_N : S_N - 1; }
#define SD_VX (SD_X + 154)
#define SD_VW (SD_W - 164)

void settings_open(App *a)
{
    a->overlay = OV_SETTINGS;
    a->ovSel = 0;
}

void settings_draw(App *a, Surf *s)
{
    ui_dialog(s, SD_X, SD_Y, SD_W, SD_H, "Settings - Audio & performance");
    int y = SD_Y + TITLE_H + 5;
    for (int i = 0; i < rows(); i++, y += SD_RH) {
        int cur = i == a->ovSel;
        if (cur) gfx_fill(s, SD_X + 4, y, SD_W - 8, SD_RH - 1, HEXC(0x4A555C));
        ui_text_box(s, F_SMALL, SD_X + 10, y, SD_VX - SD_X - 14, SD_RH - 1, k_label[i], cur ? HEXC(0xFFC27A) : C_TEXT, AL_L);
        char v[32], b[40];
        value_text(i, v, sizeof(v));
        snprintf(b, sizeof(b), cur ? "\x1A %s \x1B" : "%s", v);
        ui_lcd(s, SD_VX, y, SD_VW, SD_RH - 1, b, cur ? C_ACCENT : C_LCD_TXT);
    }
    y += 2;
    gfx_hline(s, SD_X + 6, y, SD_W - 12, C_LINE);
    ui_text_box(s, F_SMALL, SD_X + 10, y + 3, SD_W - 20, 13, k_help[a->ovSel], HEXC(0xAEB9C0), AL_L);
    y += 19;
    if (plat_has_touch()) return; /* the Touch row takes this space; Performance meter shows the same */
    const UiPerf *p = ui_perf();
    char b[96];
    if (p->valid)
        snprintf(b, sizeof(b), "Now:  audio %d%%,  %d.%d fps,  draw %u.%u ms,  %d voices", p->audioPct, p->fps10 / 10,
            p->fps10 % 10, (unsigned)(p->drawUs / 1000), (unsigned)(p->drawUs / 100 % 10), audio_voices());
    else snprintf(b, sizeof(b), "Measuring...");
    ui_lcd(s, SD_X + 8, y, SD_W - 16, 16, "", C_LCD_TXT);
    ui_text_box(s, F_SMALL, SD_X + 14, y, SD_W - 28, 15, b, C_LCD_TXT, AL_L);
}

void settings_input(App *a, In *in)
{
    if (in->rep & BT_UP) a->ovSel = (a->ovSel + rows() - 1) % rows();
    if (in->rep & BT_DOWN) a->ovSel = (a->ovSel + 1) % rows();
    if (in->down & BT_CIR) {
        settings_save();
        a->overlay = OV_NONE;
        return;
    }
    int d = (in->rep & BT_RIGHT) ? 1 : (in->rep & BT_LEFT) ? -1 : (in->down & BT_CRO) ? 1 : 0;
    if (!d) return;
    int i = a->ovSel, n = k_count[i], *f = field(i);
    int v = *f + d;
    if (in->down & BT_CRO) v = (*f + 1) % n;
    if (v < 0 || v >= n) return;
    *f = v;
    if (i == S_RATE || i == S_BUF) {
        app_status(a, "Restarting audio...");
        ui_frame_present(a);
    }
    int wasPlaying = a->tr.playing;
    settings_apply(i);
    if (wasPlaying && !a->tr.playing) act_play_toggle(a);
    char vb[32], msg[64];
    value_text(i, vb, sizeof(vb));
    snprintf(msg, sizeof(msg), "%s: %s", k_label[i], vb);
    app_status(a, msg);
}
