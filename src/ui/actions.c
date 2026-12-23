#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dirent.h>
#include <strings.h>
#include "pfl.h"
#include "app.h"
#include "audio_ds.h"
#include "instr.h"
#include "project.h"
#include "storage.h"
#include "syrum_host.h"
#include "quad.h"
#include "wav.h"
#include "mixer.h"
#include "../syrum/synth.h"
#include "jam.h"

void app_status(App *a, const char *msg)
{
    snprintf(a->status, sizeof(a->status), "%.70s", msg);
    a->statusT = 150;
}

#define HIST 12
static Project *s_hist[HIST];
static int s_hHead, s_hCount, s_hRedo, s_hMute;

void hist_push(App *a)
{
    if (s_hMute) return;
    if (!s_hist[0])
        for (int i = 0; i < HIST; i++) s_hist[i] = (Project *)malloc(sizeof(Project));
    if (!s_hist[HIST - 1]) return;
    s_hHead = (s_hHead + 1) % HIST;
    *s_hist[s_hHead] = a->proj;
    if (s_hCount < HIST) s_hCount++;
    s_hRedo = 0;
    a->dirty = 1;
    a->edits++;
}

/* A friend's change goes into every undo step too, so undo only ever takes back your own work. */
void hist_remote(int key, const uint8_t *d, uint32_t n, const char *local)
{
    if (key < 0) {
        s_hCount = s_hRedo = 0;
        return;
    }
    if (!s_hist[0] || !s_hist[HIST - 1] || !(s_hCount + s_hRedo)) return;
    for (int i = 0; i < HIST; i++) {
        Project *p = s_hist[i];
        if (!d) {
            if (local) snprintf(p->ch[key - JK_CHAN].samplePath, DSFL_PATH_MAX, "%s", local);
            continue;
        }
        if (key >= JK_CHAN && key < JK_PATM && p->numChannels <= key - JK_CHAN) p->numChannels = (uint8_t)(key - JK_CHAN + 1);
        jam_key_set(p, key, d, n, local);
    }
}

void hist_moved(int from, int to)
{
    if (!s_hist[0] || !s_hist[HIST - 1] || !(s_hCount + s_hRedo)) return;
    for (int i = 0; i < HIST; i++)
        if (s_hist[i]->numChannels > from) jam_channel_move(s_hist[i], from, to);
}

void hist_undo(App *a, int redo)
{
    static Project tmp;
    if (!s_hist[0]) return;
    if (redo) {
        if (!s_hRedo) {
            app_status(a, "Nothing to redo");
            return;
        }
        s_hHead = (s_hHead + 1) % HIST;
        tmp = *s_hist[s_hHead];
        *s_hist[s_hHead] = a->proj;
        s_hRedo--;
        s_hCount++;
    } else {
        if (!s_hCount) {
            app_status(a, "Nothing to undo");
            return;
        }
        tmp = *s_hist[s_hHead];
        *s_hist[s_hHead] = a->proj;
        s_hHead = (s_hHead + HIST - 1) % HIST;
        s_hCount--;
        s_hRedo++;
    }
    if (jam_on())
        for (int c = tmp.numChannels; c < a->proj.numChannels; c++) tmp.ch[c] = a->proj.ch[c], tmp.numChannels = (uint8_t)(c + 1);
    int typesChanged = 0;
    for (int c = 0; c < DSFL_CHANNELS; c++)
        if (tmp.ch[c].type != a->proj.ch[c].type || strcmp(tmp.ch[c].samplePath, a->proj.ch[c].samplePath) ||
            tmp.ch[c].preset != a->proj.ch[c].preset || ((tmp.ch[c].flags ^ a->proj.ch[c].flags) & CH_FLAG_REV) ||
            (tmp.ch[c].type == CH_QUAD && memcmp(tmp.ch[c].slice, a->proj.ch[c].slice, 64)))
            typesChanged = 1;
    typesChanged |= tmp.numChannels != a->proj.numChannels;
    app_lock();
    a->proj = tmp;
    engine_rebuild_cache(&a->proj);
    app_unlock();
    if (typesChanged) {
        char msg[64];
        audio_load_kit_and_channels(msg, sizeof(msg));
    }
    if (a->sel >= a->proj.numChannels) a->sel = a->proj.numChannels - 1;
    syrum_host_sync(&a->proj);
    app_status(a, redo ? "Redo" : "Undo");
}

void act_play_toggle(App *a)
{
    plat_log(a->tr.playing ? "stop" : "play");
    if (a->tr.playing) audio_stop();
    else audio_play_ex(0, a->proj.songMode ? a->proj.playFrom : 0);
}

void act_set_screen(App *a, Screen s)
{
    { static const char *nm[] = { "browser", "rack", "piano roll", "playlist", "mixer" };
      char b[40]; snprintf(b, sizeof(b), "window: %s", (unsigned)s < 5 ? nm[s] : "?"); plat_log(b); }
    a->scr = s;
    a->overlay = OV_NONE;
    audio_preview_stop();
    if (s == SC_BROWSER) br_enter(a);
    if (s == SC_ROLL) roll_enter(a);
    audio_set_meters(s == SC_MIXER);
}

void act_set_pattern(App *a, int pat)
{
    if (pat < 0 || pat >= DSFL_PATTERNS) return;
    a->proj.curPat = (uint8_t)pat;
    a->plBrush = pat;
    a->rkPage = 0;
    app_status(a, a->proj.pat[pat].name);
}

void act_select_channel(App *a, int ch)
{
    if (ch < 0 || ch >= a->proj.numChannels) return;
    a->sel = ch;
    a->rkRow = ch;
}

int act_add_channel(App *a, int type, int which)
{
    Project *p = &a->proj;
    if (p->numChannels >= DSFL_CHANNELS) {
        app_status(a, "Channel rack is full (16)");
        return -1;
    }
    if (type == CH_SYRUM) {
        int have = mixer_ext_channel(p);
        if (have >= 0) {
            app_status(a, "One live Syrum per project");
            act_select_channel(a, have);
            return -1;
        }
        if (!syrum_host_start(audio_rate())) {
            app_status(a, "Not enough memory for Syrum");
            return -1;
        }
    }
    hist_push(a);
    int ch = p->numChannels;
    char err[48];
    app_lock();
    engine_init_channel(&p->ch[ch], ch);
    Channel *c = &p->ch[ch];
    if (type == CH_SYNTH) {
        instr_apply_synth(c, instr_synth_at(which));
        c->mixTrack = 3;
    } else if (type == CH_ROMPLER) {
        instr_apply_rom(c, which);
        c->mixTrack = 4;
    } else if (type == CH_DRAW) {
        instr_apply_draw(c);
        c->mixTrack = 3;
    } else if (type == CH_QUAD) {
        c->type = CH_QUAD;
        c->kit = KIT_NONE;
        quad_apply_preset(c, which);
        c->mixTrack = 3;
    } else if (type == CH_SYRUM) {
        c->type = CH_SYRUM;
        c->kit = KIT_NONE;
        snprintf(c->name, sizeof(c->name), "Syrum");
        c->mixTrack = 3;
        syrum_host_default_patch(p);
    } else if (which < KIT_COUNT) {
        engine_set_kit_defaults(c, which);
        c->mixTrack = which == KIT_808 ? 1 : 0;
    } else {
        c->type = CH_SAMPLER;
        c->kit = KIT_NONE;
        snprintf(c->name, sizeof(c->name), "Sample");
        c->mixTrack = 5;
    }
    for (int pt = 0; pt < DSFL_PATTERNS; pt++) engine_clear_channel(p, pt, ch);
    p->numChannels++;
    app_unlock();
    if (!audio_setup_channel(ch, err, sizeof(err)) && err[0]) app_status(a, err);
    if (type == CH_SYRUM) syrum_host_sync(p);
    act_select_channel(a, ch);
    return ch;
}

static void name_from_path(char *dst, const char *path)
{
    const char *bn = strrchr(path, '/');
    bn = bn ? bn + 1 : path;
    char t[64];
    snprintf(t, sizeof(t), "%s", bn);
    char *dot = strrchr(t, '.');
    if (dot) *dot = 0;
    char *q = t;
    if (q[0] >= '0' && q[0] <= '9' && q[1] >= '0' && q[1] <= '9' && (q[2] == ' ' || q[2] == '_' || q[2] == '-' || q[2] == '.')) q += 3;
    else if (q[0] >= '0' && q[0] <= '9' && q[1] >= '0' && q[1] <= '9' && q[2] >= '0' && q[2] <= '9' && q[3] == ' ' && q[4]) q += 4;
    if (!strncmp(q, "- ", 2)) q += 2;
    char *dash = strstr(q, " - ");
    if (dash) *dash = 0;
    while (*q == ' ') q++;
    memset(dst, 0, DSFL_LONG_NAME);
    if ((int)strlen(q) < DSFL_LONG_NAME) {
        snprintf(dst, DSFL_LONG_NAME, "%s", q);
        return;
    }
    int j = 0, up = 0;
    for (; *q && j < DSFL_LONG_NAME - 1; q++) {
        if (*q == ' ' || *q == '_' || *q == '-') {
            up = 1;
            continue;
        }
        dst[j++] = (char)((up && *q >= 'a' && *q <= 'z') ? *q - 32 : *q);
        up = 0;
    }
}

int act_load_sample(App *a, int ch, const char *path)
{
    char err[48];
    hist_push(a);
    Channel *c = &a->proj.ch[ch];
    if (c->type != CH_SAMPLER && c->type != CH_SLICER) {
        app_lock();
        c->type = CH_SAMPLER;
        c->kit = KIT_NONE;
        c->flags = 0;
        app_unlock();
        audio_setup_channel(ch, err, sizeof(err));
    }
    if (audio_load_wav(ch, path, err, sizeof(err))) {
        snprintf(c->samplePath, DSFL_PATH_MAX, "%s", path);
        name_from_path(c->name, path);
        if (audio_last_half_rate()) {
            char m[72];
            snprintf(m, sizeof(m), "%.24s - long, loaded at half rate to fit", c->name);
            app_status(a, m);
        } else app_status(a, c->name);
        if (!a->tr.playing) audio_trigger(ch, 0);
        return 1;
    }
    char msg[72];
    snprintf(msg, sizeof(msg), "Can't load: %s", err);
    app_status(a, msg);
    return 0;
}

static int has_word(const char *n, const char *w)
{
    size_t lw = strlen(w);
    for (const char *p = n; *p; p++) {
        size_t i = 0;
        while (i < lw && p[i] && (p[i] | 32) == w[i]) i++;
        if (i == lw) return 1;
    }
    return 0;
}

static int kit_role(const char *n)
{
    if (has_word(n, "808") || has_word(n, "bass")) return KIT_808;
    if (has_word(n, "kick") || has_word(n, "kik")) return KIT_KICK;
    if (has_word(n, "clap")) return KIT_CLAP;
    if (has_word(n, "open") || has_word(n, "oh")) return 100;
    if (has_word(n, "hat") || has_word(n, "hh") || has_word(n, "hihat")) return KIT_HAT;
    if (has_word(n, "snare") || has_word(n, "snr") || has_word(n, "rim")) return KIT_SNARE;
    if (has_word(n, "perc") || has_word(n, "shaker") || has_word(n, "tom")) return KIT_PERC;
    return -1;
}

int act_load_kit(App *a, const char *dir)
{
    char full[DSFL_PATH_MAX + 16];
    storage_find(full, sizeof(full), dir);
    DIR *d = opendir(full);
    if (!d) {
        app_status(a, "Can't open that folder");
        return 0;
    }
    static char names[40][64];
    int n = 0;
    struct dirent *e;
    while ((e = readdir(d)) && n < 40) {
        const char *dot = strrchr(e->d_name, '.');
        if (e->d_name[0] == '.' || !dot || (strcasecmp(dot, ".wav") && strcasecmp(dot, ".ogg") && strcasecmp(dot, ".mp3"))) continue;
        snprintf(names[n++], 64, "%s", e->d_name);
    }
    closedir(d);
    for (int i = 1; i < n; i++)
        for (int j = i; j > 0 && strcasecmp(names[j - 1], names[j]) > 0; j--) {
            char t[64];
            memcpy(t, names[j], 64), memcpy(names[j], names[j - 1], 64), memcpy(names[j - 1], t, 64);
        }
    if (!n) {
        app_status(a, "No WAVs in that folder");
        return 0;
    }
    hist_push(a);
    s_hMute = 1;
    Project *p = &a->proj;
    int used[DSFL_CHANNELS] = { 0 }, loaded = 0, roleDone[101] = { 0 }, extras = 0;
    for (int i = 0; i < n; i++) {
        int role = kit_role(names[i]), ch = -1;
        if (role >= 0 && roleDone[role]) continue;
        if (role < 0 && extras >= 2) continue;
        for (int c = 0; c < p->numChannels && role >= 0 && role < KIT_COUNT; c++)
            if (!used[c] && p->ch[c].type == CH_SAMPLER && p->ch[c].kit == role) {
                ch = c;
                break;
            }
        if (ch < 0) {
            if (p->numChannels >= DSFL_CHANNELS) break;
            ch = act_add_channel(a, CH_SAMPLER, role >= 0 && role < KIT_COUNT ? role : KIT_NONE);
            if (ch < 0) break;
            p->ch[ch].mixTrack = (uint8_t)((role == KIT_HAT || role == 100) ? 2 : 1);
        }
        if (role >= 0) roleDone[role] = 1;
        else extras++;
        char rel[DSFL_PATH_MAX];
        snprintf(rel, sizeof(rel), "%s/%s", dir, names[i]);
        if (act_load_sample(a, ch, rel)) {
            used[ch] = 1;
            loaded++;
            if (role >= 0 && role < KIT_COUNT) p->ch[ch].kit = (uint8_t)role;
        }
    }
    s_hMute = 0;
    char msg[72];
    const char *bn = strrchr(dir, '/');
    snprintf(msg, sizeof(msg), "Kit loaded: %d sounds from %s", loaded, bn ? bn + 1 : dir);
    app_status(a, msg);
    return loaded;
}

int act_apply_bank(App *a, int ch, int bank, int inst, int addNew)
{
    if (addNew) {
        ch = act_add_channel(a, CH_ROMPLER, 0);
        if (ch < 0) return -1;
    } else hist_push(a);
    Channel *c = &a->proj.ch[ch];
    char err[48];
    app_lock();
    int vol = c->vol, mt = c->mixTrack;
    int8_t pan = c->pan;
    instr_apply_rom(c, 0);
    const char *nm = audio_bank_inst(bank, inst);
    snprintf(c->samplePath, DSFL_PATH_MAX, "%s/%s", audio_bank_name(bank), nm);
    c->preset = (uint8_t)inst;
    const uint8_t *bp = audio_bank_params(bank, inst);
    if (bp) {
        c->prm[SP_ATK] = bp[0];
        c->prm[SP_DEC] = bp[1];
        c->prm[SP_SUS] = bp[2];
        c->prm[SP_REL] = bp[3];
        c->prm[SP_CUT] = bp[4];
    }
    name_from_path(c->name, nm);
    if (!addNew) {
        c->vol = (uint8_t)vol;
        c->pan = pan;
        c->mixTrack = (uint8_t)mt;
    }
    app_unlock();
    app_status(a, "Loading instrument...");
    ui_frame_present(a);
    if (!audio_setup_channel(ch, err, sizeof(err))) app_status(a, err[0] ? err : "Couldn't load instrument");
    else app_status(a, nm);
    if (!a->tr.playing) audio_trigger(ch, 0);
    return ch;
}

int act_apply_synth(App *a, int ch, int menuPos, int addNew)
{
    if (addNew) {
        ch = act_add_channel(a, CH_SYNTH, menuPos);
        if (ch >= 0 && !a->tr.playing) audio_trigger(ch, 0);
        return ch;
    }
    hist_push(a);
    Channel *c = &a->proj.ch[ch];
    char err[48];
    int vol = c->vol, mt = c->mixTrack;
    int8_t pan = c->pan;
    app_lock();
    instr_apply_synth(c, instr_synth_at(menuPos));
    c->vol = (uint8_t)vol;
    c->pan = pan;
    c->mixTrack = (uint8_t)mt;
    app_unlock();
    audio_setup_channel(ch, err, sizeof(err));
    if (!a->tr.playing) audio_trigger(ch, 0);
    return ch;
}

static void load_progress(int i, int n, const char *name, void *u)
{
    App *a = (App *)u;
    Surf *s = &a->s;
    if (i == 0) gfx_blend(s, 0, 0, GW, GH, HEXC(0x000000), 6);
    ui_dialog(s, 130, 100, 220, 62, "Opening song");
    gfx_fill(s, 142, 124, 196, 10, C_LCD);
    gfx_fill(s, 142, 124, (i + 1) * 196 / (n ? n : 1), 10, C_ACCENT);
    char b[48];
    snprintf(b, sizeof(b), "%s  (%d/%d)", name, i + 1, n);
    ui_text_box(s, F_SMALL, 142, 137, 196, 13, ui_fit(F_SMALL, b, 196), C_TEXT, AL_C);
    ui_present(s->px);
}

void act_project_changed(App *a, const char *msg)
{
    audio_stop();
    audio_update_clipper();
    ui_frame_present(a);
    char m[64];
    audio_set_load_progress(load_progress, a);
    audio_load_kit_and_channels(m, sizeof(m));
    audio_set_load_progress(NULL, NULL);
    syrum_host_sync(&a->proj);
    if (a->sel >= a->proj.numChannels) a->sel = 0;
    a->rkRow = a->sel;
    a->rkScroll = a->rkPage = a->plScroll = a->prScroll = 0;
    a->plBrush = a->proj.curPat;
    s_hCount = s_hRedo = 0;
    a->dirty = 0;
    if (m[0]) {
        char t[72];
        snprintf(t, sizeof(t), "%s - some samples are missing, built-in sounds used", msg);
        app_status(a, t);
    } else app_status(a, msg);
}

void act_new_project(App *a)
{
    static Project p;
    engine_default_project(&p);
    audio_stop();
    audio_replace_project(&p);
    a->projFile[0] = 0;
    act_project_changed(a, "New project");
}

static void safe_base(const char *src, char *out, int n)
{
    int j = 0;
    for (int i = 0; src[i] && j < n - 1; i++) {
        char c = src[i];
        out[j++] = (char)(((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-') ? c : '_');
    }
    out[j] = 0;
    if (!j) snprintf(out, n, "beat");
}

void act_save(App *a, int asNew)
{
    if (!storage_ok()) {
        app_status(a, "No Memory Stick - can't save");
        return;
    }
    char path[DSFL_PATH_MAX + 16];
    if (asNew || !a->projFile[0]) {
        char base[16];
        safe_base(a->proj.name[0] ? a->proj.name : "beat", base, sizeof(base));
        for (int n = 1; n < 1000; n++) {
            snprintf(a->projFile, sizeof(a->projFile), n == 1 ? "%s.dsfl" : "%s_%d.dsfl", base, n);
            snprintf(path, sizeof(path), "%s/projects/%s", storage_root(), a->projFile);
            FILE *f = fopen(path, "rb");
            if (!f) break;
            fclose(f);
        }
    }
    if (!a->proj.name[0]) snprintf(a->proj.name, sizeof(a->proj.name), "%.15s", a->projFile);
    snprintf(path, sizeof(path), "%s/projects/%s", storage_root(), a->projFile);
    ProjectResult r = project_save(&a->proj, path);
    char msg[72];
    if (r == PRJ_OK) {
        storage_changed();
        snprintf(msg, sizeof(msg), "Saved %s", a->projFile);
        a->dirty = 0;
    } else snprintf(msg, sizeof(msg), "Save failed: %s", project_error_str(r));
    app_status(a, msg);
}

void act_backup(App *a)
{
    if (!storage_ok()) return;
    char name[64], base[16], path[DSFL_PATH_MAX + 32], msg[72];
    snprintf(name, sizeof(name), "%s", a->projFile[0] ? a->projFile : a->proj.name[0] ? a->proj.name : "beat");
    char *dot = strstr(name, ".dsfl");
    if (dot) *dot = 0;
    safe_base(name, base, sizeof(base));
    snprintf(path, sizeof(path), "%s/projects/%s_backup.dsfl", storage_root(), base);
    if (project_save(&a->proj, path) == PRJ_OK) storage_changed(), snprintf(msg, sizeof(msg), "Battery low - backup saved: %s_backup", base);
    else snprintf(msg, sizeof(msg), "Battery low - save your song now");
    app_status(a, msg);
}

void act_open(App *a, const char *file)
{
    static Project p;
    char path[DSFL_PATH_MAX + 16];
    char rel[DSFL_PATH_MAX];
    snprintf(rel, sizeof(rel), "projects/%s", file);
    storage_find(path, sizeof(path), rel);
    ProjectResult r = project_load(&p, path);
    if (r != PRJ_OK && r != PRJ_LOADED_BACKUP) {
        char msg[72];
        snprintf(msg, sizeof(msg), "Can't open: %s", project_error_str(r));
        app_status(a, msg);
        return;
    }
    audio_stop();
    audio_replace_project(&p);
    snprintf(a->projFile, sizeof(a->projFile), "%s", file);
    act_project_changed(a, r == PRJ_LOADED_BACKUP ? "Opened backup copy" : "Opened");
}

static void export_progress(int pct, void *u)
{
    App *a = (App *)u;
    Surf *s = &a->s;
    static int dimmed;
    if (pct == 0 || !dimmed) gfx_blend(s, 0, 0, GW, GH, HEXC(0x000000), 6), dimmed = 1;
    if (pct >= 100) dimmed = 0;
    ui_dialog(s, 140, 104, 200, 58, "Exporting WAV");
    gfx_fill(s, 152, 128, 176, 10, C_LCD);
    gfx_fill(s, 152, 128, pct * 176 / 100, 10, C_ACCENT);
    char b[8];
    snprintf(b, sizeof(b), "%d%%", pct);
    ui_text_box(s, F_SMALL, 152, 141, 176, 13, b, C_TEXT, AL_C);
    ui_present(s->px);
}

void act_export(App *a, int song)
{
    if (!storage_ok()) {
        app_status(a, "No Memory Stick - can't export");
        return;
    }
    audio_stop();
    char base[16], path[DSFL_PATH_MAX + 16], err[48];
    safe_base(song ? (a->proj.name[0] ? a->proj.name : "song") : a->proj.pat[a->proj.curPat].name, base, sizeof(base));
    for (int n = 1; n < 100; n++) {
        snprintf(path, sizeof(path), "%s/exports/%s_%02d.wav", storage_root(), base, n);
        FILE *f = fopen(path, "rb");
        if (!f) break;
        fclose(f);
    }
    int keep = a->proj.songMode;
    a->proj.songMode = (uint8_t)song;
    int ok = audio_export(path, song, export_progress, a, err, sizeof(err));
    a->proj.songMode = (uint8_t)keep;
    char msg[72];
    const char *bn = strrchr(path, '/');
    if (ok) storage_changed(), snprintf(msg, sizeof(msg), "Exported exports/%s", bn ? bn + 1 : path);
    else snprintf(msg, sizeof(msg), "Export failed: %s", err);
    app_status(a, msg);
}

void act_channel_delete(App *a, int ch)
{
    Project *p = &a->proj;
    if (p->numChannels <= 1) {
        app_status(a, "Can't delete the last channel");
        return;
    }
    if (jam_on()) {
        act_channel_clear(a, ch);
        app_status(a, "In a jam channels stay - cleared this pattern instead");
        return;
    }
    hist_push(a);
    audio_stop();
    app_lock();
    engine_channel_delete(p, ch);
    app_unlock();
    audio_channels_shifted(ch);
    if (a->sel >= p->numChannels) a->sel = p->numChannels - 1;
    a->rkRow = a->sel;
    app_status(a, "Channel deleted (L+\x0F undo)");
}

void act_channel_dup(App *a, int ch)
{
    Project *p = &a->proj;
    if (p->ch[ch].type == CH_SYRUM) {
        app_status(a, "One live Syrum per project");
        return;
    }
    if (p->numChannels >= DSFL_CHANNELS) {
        app_status(a, "Channel rack is full (16)");
        return;
    }
    hist_push(a);
    if (!jam_on()) audio_stop();
    app_lock();
    int d;
    if (jam_on()) {
        /* at the end of the rack, so nobody's channels move */
        d = p->numChannels;
        p->ch[d] = p->ch[ch];
        for (int pt = 0; pt < DSFL_PATTERNS; pt++) {
            engine_clear_channel(p, pt, d);
            memcpy(p->pat[pt].steps[d], p->pat[pt].steps[ch], sizeof(p->pat[pt].steps[d]));
        }
        for (int i = 0, n = p->noteCount; i < n; i++)
            if (p->notes[i].ch == ch) {
                Note k = p->notes[i];
                k.ch = (uint8_t)d;
                engine_note_add(p, &k);
            }
        p->numChannels++;
        engine_rebuild_cache(p);
    } else d = engine_channel_dup(p, ch);
    app_unlock();
    if (jam_on()) {
        char err[48];
        audio_setup_channel(d, err, sizeof(err));
    } else audio_channels_shifted(d);
    act_select_channel(a, d);
    app_status(a, "Channel duplicated");
}

void act_channel_clear(App *a, int ch)
{
    Project *p = &a->proj;
    hist_push(a);
    app_lock();
    engine_clear_channel(p, p->curPat, ch);
    engine_rebuild_cache(p);
    app_unlock();
    app_status(a, "Pattern steps + notes cleared");
}

void act_audio_clip(App *a, const char *path)
{
    Project *p = &a->proj;
    int ch = act_add_channel(a, CH_SAMPLER, KIT_NONE);
    if (ch < 0) return;
    if (!act_load_sample(a, ch, path)) return;
    uint32_t fr = audio_frames(ch), rate = audio_sample_rate(ch);
    int bars = 1;
    if (rate) {
        uint64_t barFrames = (uint64_t)rate * 60u * 4u / (p->bpm ? p->bpm : 140);
        bars = (int)((fr + barFrames - 1) / (barFrames ? barFrames : 1));
    }
    if (bars < 1) bars = 1;
    if (bars > 64) bars = 64;
    int at = -1;
    app_lock();
    for (int k = 0; k < DSFL_PL_TRACKS && at < 0; k++) {
        int t = (a->plTrack + k) % DSFL_PL_TRACKS;
        int ok = 1;
        for (int b = a->plBar; b < a->plBar + bars && ok; b++)
            if (engine_auto_at(p, t, b) >= 0) ok = 0;
        if (ok && engine_clip_add_audio(p, t, a->plBar, ch, bars) >= 0) at = t;
    }
    app_unlock();
    char b[72];
    if (at < 0) {
        snprintf(b, sizeof(b), "No room in the playlist at bar %d - loaded as a channel", a->plBar + 1);
        app_status(a, b);
        return;
    }
    a->plTrack = at;
    act_set_screen(a, SC_PLAYLIST);
    if (!p->songMode) p->songMode = 1;
    snprintf(b, sizeof(b), "Audio clip on track %d, bar %d (%d bar%s) - SONG mode on", at + 1, a->plBar + 1, bars, bars == 1 ? "" : "s");
    app_status(a, b);
}

void act_wavetable(App *a, const char *path, int osc)
{
    char full[DSFL_PATH_MAX + 32];
    storage_find(full, sizeof(full), path);
    WavSample w;
    WavResult r = wav_load(full, 16u * 1024 * 1024, &w);
    if (r != WAV_OK) {
        char m[72];
        snprintf(m, sizeof(m), "Can't load wavetable: %s", wav_error_str(r));
        app_status(a, m);
        return;
    }
    uint32_t fs = wav_cycle_len(full);
    if (!fs) fs = w.frames % 2048 == 0 ? 2048 : w.frames <= 4096 ? w.frames : 2048;
    if (fs > w.frames) fs = w.frames;
    uint32_t nf = w.frames / fs ? w.frames / fs : 1;
    static int32_t acc[SYR_FRAMES][SYR_DRAW_N];
    int32_t pk = 1;
    for (int f = 0; f < SYR_FRAMES; f++) {
        uint32_t sf = nf > 1 ? (uint32_t)((f * (nf - 1) + (SYR_FRAMES - 1) / 2) / (SYR_FRAMES - 1)) : 0;
        const int16_t *src = w.data + sf * fs;
        for (int i = 0; i < SYR_DRAW_N; i++) {
            uint32_t a0 = (uint32_t)((uint64_t)i * fs / SYR_DRAW_N), a1 = (uint32_t)((uint64_t)(i + 1) * fs / SYR_DRAW_N);
            if (a1 <= a0) a1 = a0 + 1;
            int64_t s = 0;
            for (uint32_t k = a0; k < a1 && sf * fs + k < w.frames; k++) s += src[k];
            acc[f][i] = (int32_t)(s / (int64_t)(a1 - a0));
            if (abs(acc[f][i]) > pk) pk = abs(acc[f][i]);
        }
    }
    free(w.data);
    int ch = mixer_ext_channel(&a->proj);
    if (ch < 0) {
        ch = act_add_channel(a, CH_SYRUM, 0);
        if (ch < 0) return;
    } else hist_push(a);
    SyrPatch *sp = (SyrPatch *)a->proj.syrum;
    for (int f = 0; f < SYR_FRAMES; f++)
        for (int i = 0; i < SYR_DRAW_N; i++) sp->user[osc][f][i] = (int8_t)(acc[f][i] * 127 / pk);
    sp->p[P_A_TBL + osc * OSC_STRIDE] = SYR_USER_TABLE;
    sp->p[P_A_ON + osc * OSC_STRIDE] = 1;
    syrum_host_sync(&a->proj);
    act_select_channel(a, ch);
    const char *bn = strrchr(path, '/');
    char m[72];
    snprintf(m, sizeof(m), "%.30s in Syrum osc %c (%u frames)", bn ? bn + 1 : path, osc ? 'B' : 'A', (unsigned)nf);
    app_status(a, m);
    if (!a->tr.playing) audio_trigger(ch, 0);
}
