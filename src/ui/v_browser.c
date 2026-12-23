#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <dirent.h>
#include <sys/stat.h>
#include "pfl.h"
#include "app.h"
#include "audio_ds.h"
#include "instr.h"
#include "storage.h"
#include "syrum_host.h"
#include "../syrum/presets.h"
#include "../syrum/synth.h"
#include "quad.h"

enum { N_ROOT, N_DIR, N_WAV, N_KIT, N_BANK, N_INST, N_ROM, N_SYNTH, N_SYRUM, N_DRAW, N_SONG, N_QUAD };
enum { R_RECENT, R_SAMPLES, R_KITS, R_DRUMS, R_INSTR, R_SYNTH, R_SYRUM, R_WT, R_QUAD, R_DRAW, R_SONGS, R_N };
static const char *k_root[R_N] = { "Recently added", "Samples", "Drum kits", "Built-in drums", "Instruments", "Citrus presets",
    "Syrum presets", "Wavetables (Serum)", "Quadrosphere", "Wave Draw", "Songs" };
static const int k_rootIcon[R_N] = { IC_STAR, IC_FOLDER, IC_FOLDER, IC_KIT, IC_PIANO, IC_SYNTH, IC_SYNTH, IC_FOLDER, IC_SYNTH, IC_SYNTH, IC_FOLDER };
static const char *k_kitName[KIT_COUNT] = { "808", "Kick", "Clap", "Hi-hat", "Snare", "Perc" };

#define MAXN 700
#define PATHN 112
typedef struct {
    uint8_t kind, depth, open, root;
    int16_t idx;
    char label[44];
    char path[PATHN];
} Node;
static Node s_n[MAXN];
static int s_count, s_dirty = 1, s_idle;
static uint8_t s_rootOpen[R_N];
#define MAXOPEN 24
static char s_open[MAXOPEN][PATHN];
static int s_nopen;

#define TR_X 3
#define TR_W 290
#define TR_RH 14
#define TR_Y (IN_Y + 1)
#define TR_ROWS ((IN_B - TR_Y) / TR_RH)
#define PV_X 297
#define PV_W (GW - 3 - PV_X - 2)

static int is_wav(const char *n)
{
    const char *d = strrchr(n, '.');
    return d && (!strcasecmp(d, ".wav") || !strcasecmp(d, ".ogg") || !strcasecmp(d, ".mp3"));
}

static int dir_open(const char *path)
{
    for (int i = 0; i < s_nopen; i++)
        if (!strcmp(s_open[i], path)) return 1;
    return 0;
}

static void toggle_dir(const char *path)
{
    for (int i = 0; i < s_nopen; i++)
        if (!strcmp(s_open[i], path)) {
            memmove(s_open[i], s_open[i + 1], (size_t)(s_nopen - i - 1) * PATHN);
            s_nopen--;
            return;
        }
    if (s_nopen < MAXOPEN) snprintf(s_open[s_nopen++], PATHN, "%s", path);
}

static Node *push(int kind, int depth, int root, const char *label, const char *path, int idx)
{
    if (s_count >= MAXN) return NULL;
    Node *n = &s_n[s_count++];
    n->kind = (uint8_t)kind, n->depth = (uint8_t)depth, n->root = (uint8_t)root, n->idx = (int16_t)idx;
    snprintf(n->label, sizeof(n->label), "%s", label);
    snprintf(n->path, sizeof(n->path), "%s", path ? path : "");
    n->open = 0;
    return n;
}

typedef struct {
    char name[64];
    uint8_t dir;
} Ent;
static int ent_cmp(const void *x, const void *y)
{
    const Ent *a = x, *b = y;
    if (a->dir != b->dir) return b->dir - a->dir;
    return strcasecmp(a->name, b->name);
}

static void list_dir(const char *rel, int depth, int root)
{
    Ent *e = (Ent *)malloc(sizeof(Ent) * 160);
    if (!e) return;
    int n = 0;
    char full[PATHN + 32];
    /* Both the app's own folder and (on Vita) the PSP version's folder, merged by name. */
    for (int root2 = 0; root2 < 2; root2++) {
        if (!root2) storage_path(full, sizeof(full), rel);
        else if (!storage_alt_path(full, sizeof(full), rel)) break;
        DIR *d = opendir(full);
        if (!d) continue;
        struct dirent *de;
        while ((de = readdir(d)) && n < 160) {
            if (de->d_name[0] == '.') continue;
            char p[PATHN * 2];
            snprintf(p, sizeof(p), "%s/%s", full, de->d_name);
            struct stat st;
            int isd = stat(p, &st) == 0 && S_ISDIR(st.st_mode);
            if (!isd && !is_wav(de->d_name)) continue;
            int dup = 0;
            for (int i = 0; i < n && !dup; i++) dup = e[i].dir == isd && !strcmp(e[i].name, de->d_name);
            if (dup) continue;
            snprintf(e[n].name, sizeof(e[n].name), "%s", de->d_name);
            e[n++].dir = (uint8_t)isd;
        }
        closedir(d);
    }
    if (!n) {
        free(e);
        return;
    }
    qsort(e, (size_t)n, sizeof(Ent), ent_cmp);
    for (int i = 0; i < n; i++) {
        char p[PATHN];
        snprintf(p, sizeof(p), "%s/%s", rel, e[i].name);
        Node *nd = push(e[i].dir ? N_DIR : N_WAV, depth, root, e[i].name, p, 0);
        if (nd && e[i].dir && depth < 4 && dir_open(p)) {
            nd->open = 1;
            list_dir(p, depth + 1, root);
        }
    }
    free(e);
}

typedef struct {
    long t;
    char path[PATHN];
} Recent;
static Recent s_rec[24];
static int s_nrec, s_recDone;

#define KNOWN_MAX 4096
static uint32_t s_known[KNOWN_MAX];
static int s_nKnown, s_compare;
static uint32_t path_hash(const char *s)
{
    uint32_t h = 2166136261u;
    for (; *s; s++) h = (h ^ (uint8_t)*s) * 16777619u;
    return h ? h : 1;
}
static int known(uint32_t h)
{
    for (int i = 0; i < s_nKnown; i++)
        if (s_known[i] == h) return 1;
    return 0;
}
static void rec_scan_in(const char *full, const char *rel, int depth);
static void rec_scan(const char *rel, int depth)
{
    char full[PATHN + 32];
    storage_path(full, sizeof(full), rel);
    rec_scan_in(full, rel, depth);
    if (storage_alt_path(full, sizeof(full), rel)) rec_scan_in(full, rel, depth);
}
static void rec_scan_in(const char *full, const char *rel, int depth)
{
    DIR *d = opendir(full);
    if (!d) return;
    struct dirent *de;
    while ((de = readdir(d))) {
        if (de->d_name[0] == '.') continue;
        char p[PATHN * 2], r[PATHN];
        snprintf(p, sizeof(p), "%s/%s", full, de->d_name);
        snprintf(r, sizeof(r), "%s/%s", rel, de->d_name);
        struct stat st;
        if (stat(p, &st)) continue;
        if (S_ISDIR(st.st_mode)) {
            if (depth < 3) rec_scan_in(p, r, depth + 1);
            continue;
        }
        if (!is_wav(de->d_name)) continue;
        int seen = 0;
        for (int i = 0; i < s_nrec && !seen; i++) seen = !strcmp(s_rec[i].path, r);
        if (seen) continue;
        long t = (long)st.st_mtime;
        if (s_compare && !known(path_hash(r))) t = 0x7FFFFFFF;
        int at = s_nrec < 24 ? s_nrec : 24;
        while (at > 0 && s_rec[at - 1].t < t) at--;
        if (at >= 24) continue;
        int last = s_nrec < 24 ? s_nrec : 23;
        memmove(&s_rec[at + 1], &s_rec[at], (size_t)(last - at) * sizeof(Recent));
        s_rec[at].t = t;
        snprintf(s_rec[at].path, PATHN, "%s", r);
        if (s_nrec < 24) s_nrec++;
    }
    closedir(d);
}

static int s_newCount;
static void walk(const char *rel, int depth, int remember)
{
    char full[PATHN + 32];
    storage_path(full, sizeof(full), rel);
    DIR *d = opendir(full);
    if (!d) return;
    struct dirent *de;
    while ((de = readdir(d))) {
        if (de->d_name[0] == '.') continue;
        char p[PATHN * 2], r[PATHN];
        snprintf(p, sizeof(p), "%s/%s", full, de->d_name);
        snprintf(r, sizeof(r), "%s/%s", rel, de->d_name);
        struct stat st;
        if (stat(p, &st)) continue;
        if (S_ISDIR(st.st_mode)) {
            if (depth < 3) walk(r, depth + 1, remember);
            continue;
        }
        if (!is_wav(de->d_name)) continue;
        uint32_t h = path_hash(r);
        if (remember) {
            if (s_nKnown < KNOWN_MAX) s_known[s_nKnown++] = h;
        } else if (!known(h)) s_newCount++;
    }
    closedir(d);
}

void browser_usb_begin(void)
{
    s_nKnown = 0;
    s_compare = 0;
    walk("samples", 0, 1);
    walk("kits", 0, 1);
}

int browser_usb_end(void)
{
    s_newCount = 0;
    walk("samples", 0, 0);
    walk("kits", 0, 0);
    s_compare = 1;
    s_recDone = 0;
    s_rootOpen[R_RECENT] = 1;
    s_dirty = 1;
    return s_newCount;
}

static void rebuild(void)
{
    s_count = 0;
    for (int r = 0; r < R_N; r++) {
        Node *h = push(N_ROOT, 0, r, k_root[r], NULL, r);
        if (!h) break;
        h->open = s_rootOpen[r];
        if (!h->open) continue;
        switch (r) {
        case R_RECENT:
            if (!s_recDone) {
                s_nrec = 0;
                rec_scan("samples", 0);
                rec_scan("kits", 0);
                s_recDone = 1;
            }
            for (int i = 0; i < s_nrec; i++) {
                const char *bn = strrchr(s_rec[i].path, '/');
                push(N_WAV, 1, r, bn ? bn + 1 : s_rec[i].path, s_rec[i].path, 0);
            }
            break;
        case R_SAMPLES: list_dir("samples", 1, r); break;
        case R_KITS: list_dir("kits", 1, r); break;
        case R_DRUMS:
            for (int k = 0; k < KIT_COUNT; k++) push(N_KIT, 1, r, k_kitName[k], NULL, k);
            break;
        case R_INSTR:
            for (int b = 0; b < audio_bank_count(); b++) {
                Node *bn = push(N_BANK, 1, r, audio_bank_name(b), audio_bank_name(b), b);
                if (bn && dir_open(audio_bank_name(b))) {
                    bn->open = 1;
                    for (int i = 0; i < audio_bank_size(b); i++) push(N_INST, 2, r, audio_bank_inst(b, i), NULL, (int)(b << 8 | i));
                }
            }
            for (int i = 0; i < instr_rom_count(); i++) push(N_ROM, 1, r, instr_rom(i)->name, NULL, i);
            break;
        case R_SYNTH:
            for (int i = 0; i < instr_synth_menu_count(); i++) push(N_SYNTH, 1, r, instr_synth(instr_synth_at(i))->name, NULL, i);
            break;
        case R_SYRUM:
            for (int i = 0; i < syrum_preset_count(); i++) {
                static SyrPatch tmp;
                syrum_preset_get(i, &tmp);
                push(N_SYRUM, 1, r, tmp.name, syrum_preset_category(i), i);
            }
            break;
        case R_DRAW: push(N_DRAW, 1, r, "Wave Draw synth", NULL, 0); break;
        case R_WT: list_dir("wavetables", 1, r); break;
        case R_QUAD:
            for (int i = 0; i < quad_preset_count(); i++) push(N_QUAD, 1, r, quad_preset_name(i), quad_preset_group(i), i);
            break;
        case R_SONGS: {
            char full[PATHN];
            int first = s_count;
            for (int root2 = 0; root2 < 2; root2++) {
                if (!root2) storage_path(full, sizeof(full), "projects");
                else if (!storage_alt_path(full, sizeof(full), "projects")) break;
                DIR *d = opendir(full);
                struct dirent *de;
                while (d && (de = readdir(d))) {
                    const char *dot = strrchr(de->d_name, '.');
                    if (de->d_name[0] == '.' || !dot || strcasecmp(dot, ".dsfl")) continue;
                    int dup = 0;
                    for (int i = first; i < s_count && !dup; i++) dup = !strcmp(s_n[i].path, de->d_name);
                    if (!dup) push(N_SONG, 1, r, de->d_name, de->d_name, 0);
                }
                if (d) closedir(d);
            }
            break;
        }
        }
    }
    s_dirty = 0;
}

static unsigned s_gen;
void br_prepare(void)
{
    s_rootOpen[R_RECENT] = 1;
    s_rootOpen[R_KITS] = 1;
    s_gen = storage_gen();
    s_recDone = 0;
    rebuild();
}

void br_enter(App *a)
{
    (void)a;
    if (storage_gen() != s_gen) {
        s_gen = storage_gen();
        s_dirty = 1;
    }
    s_idle = -1;
}

static int target(App *a) { return a->sndTarget >= 0 && a->sndTarget < a->proj.numChannels ? a->sndTarget : -1; }

void br_draw(App *a, Surf *s)
{
    if (s_dirty) rebuild();
    if (a->brSel >= s_count) a->brSel = s_count - 1;
    if (a->brSel < 0) a->brSel = 0;
    a->brScroll = ui_keep_visible(a->brSel, a->brScroll, TR_ROWS, s_count);
    ui_window(s, WIN_X, WIN_Y, WIN_W, WIN_H, "Browser - All", "PSP/GAME/PSPFL");
    gfx_fill(s, TR_X, IN_Y, TR_W + 2, IN_B - IN_Y + 1, C_WINBG2);
    for (int r = 0; r < TR_ROWS; r++) {
        int i = a->brScroll + r;
        if (i >= s_count) break;
        Node *n = &s_n[i];
        int y = TR_Y + r * TR_RH, cur = i == a->brSel;
        if (cur) gfx_fill(s, TR_X + 1, y, TR_W - 7, TR_RH, HEXC(0x55626A));
        int x = TR_X + 5 + n->depth * 12;
        if (n->kind == N_ROOT || n->kind == N_DIR || n->kind == N_BANK) {
            gfx_tri(s, x, y + (n->open ? 5 : 3), n->open ? 7 : 4, n->open ? 4 : 7, n->open ? 2 : 0, HEXC(0x9AA6AD));
            x += 9;
        }
        int ic = n->kind == N_ROOT ? k_rootIcon[n->root] : n->kind == N_DIR ? IC_FOLDER : n->kind == N_WAV ? IC_WAVE : n->kind == N_KIT ? IC_KIT
            : n->kind == N_BANK ? IC_FOLDER : n->kind == N_SONG ? IC_SONG : (n->kind == N_INST || n->kind == N_ROM) ? IC_PIANO : IC_SYNTH;
        ui_icon(s, x, y + 1, ic, n->kind == N_ROOT ? HEXC(0x8C979E) : C_FOLDER);
        audit_inside(x, y + 1, 12, 12, x - 2, y, 16, TR_RH, 1, "tree icon");
        Col tc = cur ? HEXC(0xFFC27A) : n->kind == N_ROOT ? C_TEXT : HEXC(0xC5CED3);
        char lab[48];
        snprintf(lab, sizeof(lab), "%s", n->label);
        if (n->kind == N_WAV && strlen(lab) > 4) lab[strlen(lab) - 4] = 0;
        ui_text_box(s, n->kind == N_ROOT ? F_SMALL : F_SMALL, x + 16, y, TR_X + TR_W - 10 - (x + 16), TR_RH, lab, tc, AL_L);
    }
    ui_scroll(s, TR_X + TR_W - 5, TR_Y, TR_ROWS * TR_RH, a->brScroll, TR_ROWS, s_count);

    gfx_fill(s, PV_X, IN_Y + 1, PV_W, IN_B - IN_Y - 1, C_WINBG2);
    gfx_rect(s, PV_X, IN_Y + 1, PV_W, IN_B - IN_Y - 1, C_LINE);
    audit_border(PV_X, IN_Y + 1, PV_W, IN_B - IN_Y - 1, 0, "preview panel");
    Node *n = s_count ? &s_n[a->brSel] : NULL;
    char b[64];
    int y = IN_Y + 5;
    gfx_fill(s, PV_X + 5, y, PV_W - 10, 52, C_LCD);
    gfx_hline(s, PV_X + 5, y + 26, PV_W - 10, HEXC(0x2A3438));
    const int8_t *w = audio_preview_wave();
    if (n && n->kind == N_WAV && w) ui_wave16(s, PV_X + 7, y + 2, PV_W - 14, 48, w, C_GREEN);
    else if (n && n->kind != N_WAV) ui_icon(s, PV_X + PV_W / 2 - 6, y + 20, n->kind == N_ROOT ? k_rootIcon[n->root] : n->kind == N_DIR ? IC_FOLDER : IC_PIANO, C_FOLDER);
    y += 56;
    if (n) {
        snprintf(b, sizeof(b), "%s", n->label);
        ui_text_box(s, F_SMALL, PV_X + 6, y, PV_W - 12, 14, b, C_TEXT, AL_L);
        y += 14;
        if (n->kind == N_WAV && w && audio_preview_rate()) {
            uint32_t ms = (uint32_t)((uint64_t)audio_preview_frames() * 1000 / audio_preview_rate());
            snprintf(b, sizeof(b), "%u.%02u s   %u Hz", (unsigned)(ms / 1000), (unsigned)(ms % 1000 / 10), (unsigned)audio_preview_rate());
        } else if (n->kind == N_SYRUM) snprintf(b, sizeof(b), "Syrum %s", n->path);
        else if (n->kind == N_QUAD) snprintf(b, sizeof(b), "Quadrosphere  %s", n->path);
        else if (n->kind == N_DIR) snprintf(b, sizeof(b), "Folder");
        else if (n->kind == N_SONG) snprintf(b, sizeof(b), "DS-FL / PSP-FL song");
        else b[0] = 0;
        ui_text_box(s, F_SMALL, PV_X + 6, y, PV_W - 12, 14, b, HEXC(0xAEB9C0), AL_L);
    }
    y = IN_Y + 92;
    gfx_hline(s, PV_X + 5, y, PV_W - 10, C_LINE);
    y += 4;
    int tg = target(a);
    const char *xs = "";
    char xb[48];
    if (n && (n->kind == N_ROOT || n->kind == N_DIR || n->kind == N_BANK)) xs = n->open ? "\x0E close folder" : "\x0E open folder";
    else if (n && n->kind == N_SONG) xs = "\x0E open this song";
    else if (tg >= 0) {
        snprintf(xb, sizeof(xb), "\x0E replace %s's sound", a->proj.ch[tg].name);
        xs = xb;
    } else if (n && n->kind == N_WAV && n->root == R_WT) xs = "\x0E load into Syrum osc A";
    else xs = "\x0E load in a new channel";
    ui_text_box(s, F_SMALL, PV_X + 6, y, PV_W - 12, 16, xs, C_TEXT, AL_L);
    y += 17;
    const char *ts = "";
    if (n && ((n->kind == N_DIR && n->root != R_WT) || (n->kind == N_ROOT && n->root == R_DRUMS))) ts = "\x10 load folder as a kit";
    else if (n && n->kind == N_WAV && n->root == R_WT) ts = "\x10 load into Syrum osc B";
    else if (n && n->kind == N_WAV) ts = "\x10 drop it in the playlist";

    ui_text_box(s, F_SMALL, PV_X + 6, y, PV_W - 12, 16, ts, C_TEXT, AL_L);
    y += 17;
    if (n && n->kind == N_WAV) ui_text_box(s, F_SMALL, PV_X + 6, y, PV_W - 12, 16, "plays when you stop on it", HEXC(0xAEB9C0), AL_L);

    int ty = IN_B - 58;
    gfx_round(s, PV_X + 5, ty, PV_W - 10, 54, HEXC(0x2B3337));
    ui_icon(s, PV_X + 10, ty + 5, IC_WAVE, C_FOLDER);
    ui_text_box(s, F_SMALL, PV_X + 26, ty + 3, PV_W - 34, 14, "Add your sounds", C_ACCENT, AL_L);
    ui_text_box(s, F_SMALL, PV_X + 10, ty + 19, PV_W - 20, 13, "Menu \x1C > USB: add sounds,", C_TEXT, AL_L);
    ui_text_box(s, F_SMALL, PV_X + 10, ty + 33, PV_W - 20, 13, "then drop WAVs in from a PC", C_TEXT, AL_L);
}

static void load(App *a, Node *n, int addNew)
{
    int ch = addNew ? -1 : target(a);
    char err[48];
    switch (n->kind) {
    case N_KIT:
        if (ch < 0) ch = act_add_channel(a, CH_SAMPLER, n->idx);
        else {
            hist_push(a);
            Channel *c = &a->proj.ch[ch];
            app_lock();
            c->type = CH_SAMPLER;
            c->samplePath[0] = 0;
            engine_set_kit_defaults(c, n->idx);
            app_unlock();
            audio_setup_channel(ch, err, sizeof(err));
        }
        if (ch >= 0) {
            snprintf(a->proj.ch[ch].name, sizeof(a->proj.ch[ch].name), "%s", k_kitName[n->idx]);
            if (!a->tr.playing) audio_trigger(ch, 0);
        }
        break;
    case N_WAV:
        if (n->root == R_WT) {
            act_wavetable(a, n->path, 0);
            return;
        }
        if (ch < 0) ch = act_add_channel(a, CH_SAMPLER, KIT_NONE);
        if (ch >= 0) act_load_sample(a, ch, n->path);
        break;
    case N_INST: ch = act_apply_bank(a, ch < 0 ? 0 : ch, n->idx >> 8, n->idx & 255, ch < 0); break;
    case N_ROM:
        if (ch < 0) ch = act_add_channel(a, CH_ROMPLER, n->idx);
        else {
            hist_push(a);
            app_lock();
            instr_apply_rom(&a->proj.ch[ch], n->idx);
            app_unlock();
            audio_setup_channel(ch, err, sizeof(err));
        }
        if (ch >= 0 && !a->tr.playing) audio_trigger(ch, 0);
        break;
    case N_SYNTH: ch = act_apply_synth(a, ch < 0 ? 0 : ch, n->idx, ch < 0); break;
    case N_SYRUM: {
        int have = mixer_ext_channel(&a->proj);
        if (have < 0) {
            have = act_add_channel(a, CH_SYRUM, 0);
            if (have < 0) return;
        } else hist_push(a);
        static SyrPatch sp;
        syrum_preset_get(n->idx, &sp);
        memset(a->proj.syrum, 0, sizeof(a->proj.syrum));
        memcpy(a->proj.syrum, &sp, sizeof(sp));
        syrum_host_sync(&a->proj);
        act_select_channel(a, have);
        ch = have;
        app_status(a, sp.name);
        if (!a->tr.playing) audio_trigger(have, 0);
        break;
    }
    case N_DRAW:
        ch = act_add_channel(a, CH_DRAW, 0);
        if (ch >= 0 && !a->tr.playing) audio_trigger(ch, 0);
        break;
    case N_SONG: song_guard(a, P_OPENFILE, n->path); return;
    case N_QUAD:
        if (ch < 0) {
            app_status(a, "Rendering Quadrosphere...");
            ui_frame_present(a);
            ch = act_add_channel(a, CH_QUAD, n->idx);
        } else {
            hist_push(a);
            Channel *c = &a->proj.ch[ch];
            int vol = c->vol, mt = c->mixTrack;
            int8_t pan = c->pan;
            app_lock();
            c->type = CH_QUAD;
            c->kit = KIT_NONE;
            c->samplePath[0] = 0;
            quad_apply_preset(c, n->idx);
            c->vol = (uint8_t)vol, c->pan = pan, c->mixTrack = (uint8_t)mt;
            app_unlock();
            app_status(a, "Rendering Quadrosphere...");
            ui_frame_present(a);
            audio_setup_channel(ch, err, sizeof(err));
        }
        if (ch >= 0) {
            app_status(a, quad_preset_name(n->idx));
            if (!a->tr.playing) audio_trigger(ch, 0);
        }
        break;
    default: return;
    }
    if (ch < 0) return;
    if (!addNew && target(a) >= 0) {
        a->sndTarget = -1;
        act_select_channel(a, ch);
        act_set_screen(a, SC_RACK);
        char b[48];
        snprintf(b, sizeof(b), "%s: new sound", a->proj.ch[ch].name);
        app_status(a, b);
        return;
    }
    act_select_channel(a, ch);
}

void br_input(App *a, In *in)
{
    if (s_dirty) rebuild();
    if (!s_count) return;
    int moved = 0, step = (in->L || in->R) ? TR_ROWS - 1 : 1;
    if (in->rep & BT_UP) a->brSel = a->brSel - step < 0 ? (step > 1 ? 0 : s_count - 1) : a->brSel - step, moved = 1;
    if (in->rep & BT_DOWN) a->brSel = a->brSel + step >= s_count ? (step > 1 ? s_count - 1 : 0) : a->brSel + step, moved = 1;
    if (in->stickY) {
        a->brSel += in->stickY;
        a->brSel = a->brSel < 0 ? 0 : a->brSel >= s_count ? s_count - 1 : a->brSel;
        moved = 1;
    }
    Node *n = &s_n[a->brSel];
    int folder = n->kind == N_ROOT || n->kind == N_DIR || n->kind == N_BANK;
    if ((in->rep & BT_RIGHT) && folder && !n->open) {
        if (n->kind == N_ROOT) s_rootOpen[n->root] = 1;
        else toggle_dir(n->path);
        s_dirty = 1;
    } else if (((in->rep & BT_LEFT) || (in->down & BT_CIR)) && !(folder && n->open)) {
        for (int i = a->brSel - 1; i >= 0; i--)
            if (s_n[i].depth < n->depth) {
                a->brSel = i;
                moved = 1;
                break;
            }
        if ((in->down & BT_CIR) && n->depth == 0) act_set_screen(a, SC_RACK);
    } else if (((in->rep & BT_LEFT) || (in->down & BT_CIR)) && folder && n->open) {
        if (n->kind == N_ROOT) s_rootOpen[n->root] = 0;
        else toggle_dir(n->path);
        s_dirty = 1;
    }
    if (in->down & BT_CRO) {
        if (folder) {
            if (n->kind == N_ROOT) s_rootOpen[n->root] ^= 1;
            else toggle_dir(n->path);
            s_dirty = 1;
        } else load(a, n, target(a) < 0);
    }
    if (in->down & BT_TRI) {
        if (n->kind == N_WAV && n->root == R_WT) {
            act_wavetable(a, n->path, 1);
            return;
        }
        if (n->kind == N_WAV) {
            audio_preview_stop();
            act_audio_clip(a, n->path);
            return;
        }
        if (n->kind == N_DIR && n->root != R_WT) act_load_kit(a, n->path);
        else if (n->kind == N_ROOT && n->root == R_DRUMS)
            for (int k = 0; k < KIT_COUNT; k++) {
                Node t = { N_KIT, 1, 0, R_DRUMS, (int16_t)k, "", "" };
                load(a, &t, 1);
            }
    }
    if (moved) s_idle = 0;
    else if (s_idle >= 0) s_idle++;
    if (s_idle == 10) {
        n = &s_n[a->brSel];
        if (n->kind == N_WAV) {
            char p[PATHN + 32], err[48];
            storage_find(p, sizeof(p), n->path);
            if (!a->tr.playing || 1) audio_preview_file(p, err, sizeof(err));
        } else audio_preview_stop();
        s_idle = -1;
    }
}

void br_touch(App *a, In *in)
{
    if (!in->tDown || in->tx >= TR_X + TR_W - 6 || in->ty < TR_Y) return;
    if (s_dirty) rebuild();
    int i = a->brScroll + (in->ty - TR_Y) / TR_RH;
    if (i < 0 || i >= s_count || i >= a->brScroll + TR_ROWS) return;
    if (i != a->brSel) {
        a->brSel = i;
        s_idle = 0;
        return;
    }
    In f;
    memset(&f, 0, sizeof(f));
    f.down = BT_CRO;
    br_input(a, &f);
}
