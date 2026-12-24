#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include "pfl.h"
#include "app.h"
#include "audio_ds.h"
#include "jam.h"
#include "jam_net.h"
#include "storage.h"
#include "syrum_host.h"

/* Jam online: the window, the Wi-Fi and server connection, and the sound files that travel with a jam. */

enum { JU_OFF = 0, JU_WIFI, JU_FIND, JU_LINK, JU_RUN, JU_REST };
static Jam *s_j;
static int s_st, s_sel, s_err, s_tries, s_joining, s_prof, s_nProf;
static uint32_t s_ms, s_us, s_at;
static char s_profs[8][32], s_name[JAM_NAME + 1] = "Player", s_server[64], s_code[JAM_CODE + 1], s_ip[20], s_msg[72];
static uint32_t s_reload;
static struct { int on, song, pat, bar; uint32_t at; } s_play;
static const Col k_col[JAM_SLOTS] = { HEXC(0x5FB8E8), HEXC(0xE87FB0), HEXC(0xF2C14E), HEXC(0xA594F2) };

int jam_on(void) { return s_st != JU_OFF; }

int jam_blocks(App *a, const char *what)
{
    if (!jam_on()) return 0;
    char m[72];
    snprintf(m, sizeof(m), "%s - leave the jam first", what);
    a->overlay = OV_NONE;
    app_status(a, m);
    return 1;
}

static void cfg(int save)
{
    char p[DSFL_PATH_MAX], line[96];
    storage_path(p, sizeof(p), "jam.txt");
    FILE *f = fopen(p, save ? "w" : "r");
    if (!f) return;
    if (save) fprintf(f, "name=%s\r\nserver=%s\r\ncode=%s\r\n", s_name, s_server, s_code);
    else
        while (fgets(line, sizeof(line), f)) {
            line[strcspn(line, "\r\n")] = 0;
            if (!strncmp(line, "name=", 5) && line[5]) snprintf(s_name, sizeof(s_name), "%.12s", line + 5);
            if (!strncmp(line, "server=", 7)) snprintf(s_server, sizeof(s_server), "%.63s", line + 7);
            if (!strncmp(line, "code=", 5)) snprintf(s_code, sizeof(s_code), "%.6s", line + 5);
        }
    fclose(f);
}

/* ---- sound files ---- */

#define IDS 48
static struct { char path[DSFL_PATH_MAX]; uint64_t h; uint32_t size; unsigned gen; } s_id[IDS];
static int s_idAt;

static int file_id(void *u, const char *path, uint64_t *h, uint32_t *size)
{
    (void)u;
    *h = 0, *size = 0;
    if (!path[0] || !engine_path_ok(path)) return 0;
    for (int i = 0; i < IDS; i++)
        if (s_id[i].path[0] && !strcmp(s_id[i].path, path) && (s_id[i].size || s_id[i].gen == storage_gen())) {
            *h = s_id[i].h, *size = s_id[i].size;
            return s_id[i].size != 0;
        }
    char full[DSFL_PATH_MAX + 128];
    static uint8_t b[16384];
    storage_find(full, sizeof(full), path);
    FILE *f = fopen(full, "rb");
    uint64_t v = JAM_HASH0;
    uint32_t n = 0;
    if (f) {
        size_t k;
        while ((k = fread(b, 1, sizeof(b), f)) > 0) v = jam_hash64(v, b, (uint32_t)k), n += (uint32_t)k;
        fclose(f);
    }
    int i = s_idAt++ % IDS;
    snprintf(s_id[i].path, DSFL_PATH_MAX, "%s", path);
    s_id[i].h = v, s_id[i].size = n, s_id[i].gen = storage_gen();
    *h = v, *size = n;
    return n != 0;
}

static FILE *s_rf;
static char s_rPath[DSFL_PATH_MAX];
static int file_read(void *u, const char *path, uint32_t off, uint8_t *b, uint32_t n)
{
    (void)u;
    if (!engine_path_ok(path)) return 0;
    if (!s_rf || strcmp(s_rPath, path)) {
        if (s_rf) fclose(s_rf);
        char full[DSFL_PATH_MAX + 128];
        storage_find(full, sizeof(full), path);
        s_rf = fopen(full, "rb");
        snprintf(s_rPath, sizeof(s_rPath), "%s", path);
        if (!s_rf) return 0;
    }
    return fseek(s_rf, (long)off, SEEK_SET) == 0 && fread(b, 1, n, s_rf) == n;
}

/* Friends' sounds only ever go into samples/Jam, under a name made here. */
static void jam_path(uint64_t h, const char *name, char *out)
{
    char n[64];
    int j = 0;
    const char *dot = strrchr(name, '.');
    for (const char *q = name; *q && q != dot && j < 48; q++) {
        unsigned char c = (unsigned char)*q;
        n[j++] = (char)((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == ' ' || c == '-' ? c : '_');
    }
    n[j] = 0;
    const char *ext = dot && !strcasecmp(dot, ".mp3") ? ".mp3" : dot && !strcasecmp(dot, ".ogg") ? ".ogg" : ".wav";
    snprintf(out, DSFL_PATH_MAX, "samples/Jam/%s %08x%s", j ? n : "sound", (unsigned)(h ^ (h >> 32)), ext);
}

static int blob_have(void *u, uint64_t h, uint32_t size, const char *name, char *local)
{
    char p[DSFL_PATH_MAX];
    uint64_t v;
    uint32_t n;
    jam_path(h, name, p);
    if (!file_id(u, p, &v, &n) || v != h || n != size) return 0;
    snprintf(local, DSFL_PATH_MAX, "%s", p);
    return 1;
}

static FILE *s_wf;
static uint64_t s_wh, s_wv;
static uint32_t s_wn, s_got;
#define GOT_MAX (128u * 1024 * 1024) /* sounds one jam may put on the Memory Stick */
static int blob_put(void *u, uint64_t h, uint32_t size, const char *name, uint32_t off, const uint8_t *d, uint32_t n, char *local)
{
    (void)u;
    char part[DSFL_PATH_MAX + 128], full[DSFL_PATH_MAX + 128];
    storage_path(part, sizeof(part), "samples/Jam/_incoming.part");
    if (off == 0) {
        if (s_wf) fclose(s_wf);
        s_wf = NULL;
        if (size > GOT_MAX - s_got) return 0;
        storage_path(full, sizeof(full), "samples/Jam");
        mkdir(full, 0777);
        s_wf = fopen(part, "wb");
        s_wh = h, s_wv = JAM_HASH0, s_wn = 0;
    }
    if (!s_wf || h != s_wh || off != s_wn) return 0;
    if (fwrite(d, 1, n, s_wf) != n) {
        fclose(s_wf);
        s_wf = NULL;
        return 0;
    }
    s_wv = jam_hash64(s_wv, d, n), s_wn += n;
    if (s_wn < size) return 0;
    int ok = fclose(s_wf) == 0 && s_wv == h;
    s_wf = NULL;
    jam_path(h, name, local);
    storage_path(full, sizeof(full), local);
    if (ok) remove(full), ok = rename(part, full) == 0;
    if (!ok) {
        remove(part);
        return 0;
    }
    s_got += size;
    storage_changed();
    return 1;
}

/* ---- the song changed because of a friend ---- */

static void on_applied(void *u, int key, const uint8_t *d, uint32_t n, const char *local)
{
    App *a = (App *)u;
    hist_remote(key, d, n, local);
    a->tr.seqOk = 0;
    a->dirty = 1;
    a->edits++;
    if (key == JK_SONG) audio_update_clipper();
    if (key == JK_SYR) syrum_host_sync(&a->proj);
}
static void on_channel(void *u, int ch) { (void)u; s_reload |= 1u << ch; }
static void on_moved(void *u, int from, int to)
{
    App *a = (App *)u;
    hist_moved(from, to);
    s_reload |= 1u << to;
    if (a->sel == from) a->sel = to;
    if (a->rkRow == from) a->rkRow = to;
}
static void on_event(void *u, int ev, const char *who)
{
    App *a = (App *)u;
    char m[72];
    switch (ev) {
    case JEV_LIVE: snprintf(m, sizeof(m), "%s", s_tries ? "Back in the jam" : "You're in the jam"); break;
    case JEV_JOINED: snprintf(m, sizeof(m), "%s joined", who); break;
    case JEV_LEFT: snprintf(m, sizeof(m), "%s left", who); break;
    case JEV_DROPPED: snprintf(m, sizeof(m), "%s lost connection", who); break;
    case JEV_BACK: snprintf(m, sizeof(m), "%s is back", who); break;
    case JEV_LOST: snprintf(m, sizeof(m), "Connection lost - keep going, it reconnects by itself"); break;
    case JEV_MOVED: snprintf(m, sizeof(m), "Your new channel %.20s moved to the end", who); break;
    case JEV_FULL: snprintf(m, sizeof(m), "Rack full (16) - %.20s didn't fit", who); break;
    default: snprintf(m, sizeof(m), "Sound arrived: %.30s", who); break;
    }
    app_status(a, m);
}
static void on_play(void *u, int on, int song, int pat, int bar, uint32_t ms)
{
    (void)u;
    s_play.on = on ? 2 : 1, s_play.song = song, s_play.pat = pat, s_play.bar = bar, s_play.at = s_ms + ms;
}
static void lock(void *u) { (void)u; app_lock(); }
static void unlock(void *u) { (void)u; app_unlock(); }
static const JamOps k_ops = { on_applied, on_channel, on_moved, on_event, on_play, file_id, file_read, blob_have, blob_put, lock, unlock };

static void reload_one(App *a)
{
    int ch = 0;
    while (!((s_reload >> ch) & 1)) ch++;
    s_reload &= ~(1u << ch);
    if (ch >= a->proj.numChannels) return;
    Channel *c = &a->proj.ch[ch];
    char err[48], keep[DSFL_PATH_MAX];
    snprintf(keep, sizeof(keep), "%s", c->samplePath);
    int ok = audio_setup_channel(ch, err, sizeof(err));
    if (keep[0] && !c->samplePath[0] && s_j->snd[ch].on) {
        /* doesn't fit or can't be read here: play the stand-in, but don't take the sound away from the others */
        s_j->snd[ch].local[0] = 0;
        s_j->snd[ch].missing = 2;
    }
    if (c->type == CH_SYRUM) syrum_host_sync(&a->proj);
    if (!ok && err[0]) {
        char m[72];
        snprintf(m, sizeof(m), "%.20s: %s", c->name, err);
        app_status(a, m);
    }
}

/* ---- connection ---- */

static void stop_all(void)
{
    jnet_close();
    plat_net_stop();
    if (s_rf) fclose(s_rf);
    if (s_wf) fclose(s_wf);
    s_rf = s_wf = NULL;
    s_st = JU_OFF, s_reload = 0, s_play.on = 0;
}

static void fail(App *a, const char *m)
{
    snprintf(s_msg, sizeof(s_msg), "%s", m);
    s_err = 1;
    stop_all();
    app_status(a, m);
}

static int port_of(char *host, int n)
{
    snprintf(host, (size_t)n, "%s", s_server);
    char *c = strpbrk(host, ": ");
    int p = JAM_PORT;
    if (c) *c = 0, p = atoi(c + 1);
    return p > 0 && p < 65536 ? p : JAM_PORT;
}

static int wifi(void) { return plat_net_start(s_nProf ? (atoi(s_profs[s_prof]) > 0 ? atoi(s_profs[s_prof]) : 1) : 1); }

static void start(App *a, int join)
{
    s_err = 0, s_msg[0] = 0;
    if (!s_server[0]) {
        snprintf(s_msg, sizeof(s_msg), "Set the jam server first (the address your friend uses too)");
        s_err = 1;
        return;
    }
    if (!s_j) s_j = (Jam *)malloc(sizeof(Jam));
    if (!s_j) {
        snprintf(s_msg, sizeof(s_msg), "Not enough memory");
        s_err = 1;
        return;
    }
    if (a->tr.playing) act_play_toggle(a);
    /* friends can change everything, so keep the song as it is now, whoever starts the jam */
    if (!save_copy(a, "_beforejam.dsfl")) {
        snprintf(s_msg, sizeof(s_msg), "Couldn't keep a copy of your song - is the Memory Stick full?");
        s_err = 1;
        return;
    }
    s_joining = join;
    s_got = 0;
    uint8_t tok[JAM_TOKEN];
    uint32_t v = plat_us() ^ (uint32_t)(uintptr_t)s_j, k = a->frame * 2654435761u;
    for (int i = 0; i < JAM_TOKEN; i++) v = v * 1664525u + 1013904223u + k, tok[i] = (uint8_t)(v >> 24);
    for (const char *q = s_name; *q; q++) tok[(q - s_name) % JAM_TOKEN] ^= (uint8_t)*q;
    jam_init(s_j, &a->proj, &k_ops, a);
    s_tries = 0;
    cfg(1);
    if (wifi() != 0) {
        fail(a, "Couldn't start Wi-Fi - is the switch on?");
        return;
    }
    jam_begin(s_j, join ? JH_JOIN : JH_CREATE, s_name, join ? s_code : "", tok);
    s_st = JU_WIFI, s_at = s_ms;
}

static void rest(void)
{
    static const uint16_t k_wait[] = { 1000, 2000, 3000, 5000, 8000 };
    jnet_close();
    jam_disconnected(s_j);
    s_at = s_ms + k_wait[s_tries < 4 ? s_tries : 4];
    s_tries++;
    s_st = JU_REST;
}

/* Everything online happens here, once per frame. */
void jam_ui_tick(App *a)
{
    uint32_t us = plat_us();
    static uint32_t frac;
    frac += us - s_us;
    s_us = us;
    s_ms += frac / 1000, frac %= 1000;
    if (s_st == JU_OFF) return;
    int never = !s_j->epoch;
    switch (s_st) {
    case JU_WIFI: {
        char ip[32];
        int st = plat_net_state(ip, sizeof(ip));
        if (st == 4) s_st = JU_FIND;
        else if (st < 0 || s_ms - s_at > 20000) {
            if (never) {
                fail(a, "Wi-Fi didn't connect");
                return;
            }
            rest();
        }
        break;
    }
    case JU_FIND: {
        char host[64];
        int port = port_of(host, sizeof(host));
        if (plat_net_resolve(host, s_ip, sizeof(s_ip)) && jnet_open(s_ip, port, s_ms) == 0) s_st = JU_LINK;
        else if (never) fail(a, "Can't find the jam server - check its address");
        else rest();
        if (s_st == JU_OFF) return;
        break;
    }
    case JU_LINK:
    case JU_RUN: {
        int r = jnet_poll(s_j, s_ms);
        if (s_j->state == JAM_FAILED) {
            static const char *k[] = { "The server closed the jam", "Different PSP-FL version - update both", "No room with that code", "That room is full (4)", "The server is full", "The server closed the jam",
                "The host locked that room", "The host removed you from the jam" };
            fail(a, k[s_j->err >= 0 && s_j->err <= JE_KICKED ? s_j->err : 0]);
            return;
        }
        if (r < 0) {
            if (never && ++s_tries > 2) {
                fail(a, "The jam server doesn't answer");
                return;
            }
            rest();
        } else if (r > 0) s_st = JU_RUN;
        break;
    }
    case JU_REST:
        if ((int32_t)(s_ms - s_at) >= 0) {
            char ip[32];
            if (plat_net_state(ip, sizeof(ip)) == 4) s_st = JU_FIND;
            else {
                plat_net_stop();
                wifi();
                s_st = JU_WIFI, s_at = s_ms;
            }
        }
        break;
    }
    if (s_j->state == JAM_LIVE && s_tries && s_st == JU_RUN) s_tries = 0;
    if (s_j->state == JAM_LIVE && s_joining) {
        s_joining = 0;
        a->projFile[0] = 0;
        a->sel = a->rkRow = a->rkScroll = a->rkPage = 0;
        a->plBrush = a->proj.curPat;
        snprintf(s_code, sizeof(s_code), "%s", s_j->code);
    }
    if (s_j->state == JAM_LIVE && strcmp(s_code, s_j->code)) snprintf(s_code, sizeof(s_code), "%s", s_j->code), cfg(1);
    jam_presence(s_j, a->scr, a->proj.curPat, a->sel, a->tr.playing);
    jam_tick(s_j, s_ms);
    if (s_reload) reload_one(a);
    if (s_play.on && (int32_t)(s_ms - s_play.at) >= 0) {
        int on = s_play.on == 2;
        s_play.on = 0;
        audio_stop();
        if (on) {
            a->proj.songMode = (uint8_t)(s_play.song != 0);
            if (s_play.pat < DSFL_PATTERNS) a->proj.curPat = (uint8_t)s_play.pat;
            audio_play_ex(0, a->proj.songMode ? s_play.bar : 0);
        }
    }
}

int jam_friend_on(int ch, Col *c)
{
    if (s_st != JU_RUN || s_j->state != JAM_LIVE) return 0;
    for (int i = 0; i < JAM_SLOTS; i++)
        if (i != s_j->slot && s_j->m[i].used && s_j->m[i].online && s_j->m[i].ch == ch) {
            *c = k_col[i];
            return 1;
        }
    return 0;
}

/* ---- window ---- */

#define JW 380
#define JX ((GW - JW) / 2)
#define JY (TB_H + 20)
#define ROW_H 17
#define ROOM_H 178
#define LIST_H (TITLE_H + 8 + J_N * ROW_H + 30)
#define BW 112
enum { J_START, J_JOIN, J_NAME, J_SERVER, J_WIFI, J_N };
enum { R_PLAY, R_STOP, R_LEAVE, R_N, R_LOCK = R_N, R_MEM }; /* R_MEM + slot = a friend, for the host */
static int s_kick = -1;
static uint32_t s_kickAt;
#define GREY HEXC(0xAEB9C0)

void jam_open(App *a)
{
    static int loaded;
    if (!loaded++) cfg(0);
    s_kick = -1;
    if (!jam_on()) s_nProf = plat_net_profiles(s_profs, 8);
    if (s_prof >= s_nProf) s_prof = 0;
    s_sel = 0;
    a->overlay = OV_JAM;
}

static const char *prof(void)
{
    if (!s_nProf) return "none saved on this PSP";
    const char *b = strchr(s_profs[s_prof], '|');
    return b ? b + 1 : s_profs[s_prof];
}

static void list_draw(Surf *s)
{
    static const char *k[J_N] = { "Start a jam with this song", "Join a friend's jam", "Your name", "Jam server", "Wi-Fi" };
    static const char *h[J_N] = { "You get a 6-letter code. A copy is kept as projects/_beforejam", "Opens their song. Yours is kept as projects/_beforejam",
        "What your friends see", "Same address for everyone. Longer ones go in PSPFL/jam.txt", "The networks saved in the PSP's own settings" };
    ui_dialog(s, JX, JY, JW, LIST_H, "Jam online");
    int y = JY + TITLE_H + 5;
    for (int i = 0; i < J_N; i++, y += ROW_H) {
        int cur = i == s_sel;
        if (cur) gfx_fill(s, JX + 4, y, JW - 8, ROW_H - 1, HEXC(0x4A555C));
        ui_text_box(s, F_SMALL, JX + 12, y, 170, ROW_H - 1, k[i], cur ? HEXC(0xFFC27A) : C_TEXT, AL_L);
        const char *v = i == J_NAME ? s_name : i == J_SERVER ? (s_server[0] ? s_server : "not set") : i == J_WIFI ? prof() : "";
        ui_text_box(s, F_SMALL, JX + 190, y, JW - 202, ROW_H - 1, ui_fit(F_SMALL, v, JW - 202), GREY, AL_R);
    }
    gfx_hline(s, JX + 6, y + 3, JW - 12, C_LINE);
    const char *m = s_err ? s_msg : h[s_sel];
    ui_text_box(s, F_SMALL, JX + 12, y + 6, JW - 24, 16, ui_fit(F_SMALL, m, JW - 24), s_err ? C_REC : GREY, AL_L);
}

static void member_text(App *a, const JamMember *m, int me, char *b, int n)
{
    static const char *k[] = { "Browser", "Channel rack", "Piano roll", "Playlist", "Mixer" };
    if (!m->online) snprintf(b, (size_t)n, "reconnecting...");
    else if (m->ch >= a->proj.numChannels) snprintf(b, (size_t)n, me ? "you" : "just joined");
    else snprintf(b, (size_t)n, "%s: %s", k[m->scr < SC_COUNT ? m->scr : 1], m->scr == SC_PLAYLIST || m->scr == SC_MIXER ? (m->playing ? "playing" : "editing") : a->proj.ch[m->ch].name);
}

#define LOCK_Y 74

static int can_kick(int i) { return s_j->state == JAM_LIVE && s_st == JU_RUN && jam_is_host(s_j) && i != s_j->slot && s_j->m[i].used; }

/* Up and down: the buttons, the lock, then each friend the host could remove. */
static void room_move(int d)
{
    int host = s_j->state == JAM_LIVE && s_st == JU_RUN && jam_is_host(s_j);
    int k = s_sel < R_N ? 0 : s_sel;
    s_kick = -1;
    if (!host) return;
    do {
        k = k == 0 ? (d > 0 ? R_LOCK : R_MEM + JAM_SLOTS - 1) : k + d;
        if (k < R_LOCK || k >= R_MEM + JAM_SLOTS) k = 0;
    } while (k >= R_MEM && !can_kick(k - R_MEM));
    s_sel = k;
}

static void room_draw(App *a, Surf *s)
{
    /* the friend left, or somebody else is the host now */
    if ((s_sel >= R_MEM && !can_kick(s_sel - R_MEM)) || (s_sel == R_LOCK && !(s_j->state == JAM_LIVE && jam_is_host(s_j)))) s_sel = 0, s_kick = -1;
    if (s_kick >= 0 && s_ms - s_kickAt > 4000) s_kick = -1;
    char b[96];
    ui_dialog(s, JX, JY, JW, ROOM_H, "Jam online");
    int live = s_st == JU_RUN && s_j->state == JAM_LIVE, x = JX + 10, y = JY + TITLE_H + 7, lw = 116;
    ui_text_box(s, F_SMALL, x, y, lw, 13, "Room code", GREY, AL_C);
    gfx_fill(s, x, y + 15, lw, 30, C_LCD);
    audit_border(x, y + 15, lw, 1, 0, "code box");
    for (int i = 0; i < JAM_CODE; i++) b[i * 2] = s_j->code[0] ? s_j->code[i] : '-', b[i * 2 + 1] = i < JAM_CODE - 1 ? ' ' : 0;
    ui_text_box(s, F_TITLE, x, y + 15, lw, 30, b, C_ACCENT, AL_C);
    ui_text_box(s, F_SMALL, x, y + 50, lw, 13, "Send it to your friends.", GREY, AL_C);
    int host = live && jam_is_host(s_j);
    if (host) ui_btn(s, x, y + LOCK_Y, lw, 18, s_j->locked ? "Unlock the room" : "Lock the room", 0, s_sel == R_LOCK);
    else ui_text_box(s, F_SMALL, x, y + LOCK_Y, lw, 18, s_j->locked ? "Locked by the host" : "PSP and Vita, up to 4", GREY, AL_C);
    int mx = x + lw + 12, mw = JX + JW - 10 - mx;
    for (int i = 0; i < JAM_SLOTS; i++) {
        int my = y + i * 24;
        const JamMember *m = &s_j->m[i];
        gfx_fill(s, mx, my, mw, 22, s_sel == R_MEM + i ? HEXC(0x4A555C) : HEXC(0x333C41));
        if (!m->used) {
            ui_text_box(s, F_SMALL, mx + 14, my, mw - 20, 22, "free", HEXC(0x7E8A92), AL_L);
            continue;
        }
        gfx_fill(s, mx + 4, my + 5, 4, 12, m->online ? k_col[i] : HEXC(0x5A666D));
        snprintf(b, sizeof(b), "%s%s", m->name, i == s_j->slot ? " (you)" : i == s_j->host ? " (host)" : "");
        ui_text_box(s, F_SMALL, mx + 14, my, 92, 22, ui_fit(F_SMALL, b, 92), C_TEXT, AL_L);
        char t[64];
        member_text(a, m, i == s_j->slot, t, sizeof(t));
        if (s_sel == R_MEM + i) snprintf(t, sizeof(t), s_kick == i ? "\x0E again: remove" : "\x0E remove");
        ui_text_box(s, F_SMALL, mx + 110, my, mw - 116, 22, ui_fit(F_SMALL, t, mw - 116), GREY, AL_R);
    }
    y += 4 * 24 + 4;
    int miss = jam_missing(s_j);
    Col c = GREY;
    if (s_st == JU_WIFI) snprintf(b, sizeof(b), "Connecting to Wi-Fi...");
    else if (s_st == JU_FIND || s_st == JU_LINK) snprintf(b, sizeof(b), "Calling the jam server...");
    else if (s_st == JU_REST) snprintf(b, sizeof(b), s_j->epoch ? "Connection lost - trying again. Your edits are safe." : "No answer yet - trying again...");
    else if (s_j->state == JAM_WAIT) snprintf(b, sizeof(b), "Waiting for the host's song...");
    else if (!live) snprintf(b, sizeof(b), "Loading the song...");
    else if (miss && s_j->dlSize) snprintf(b, sizeof(b), "Getting sounds: %d left, %u%%", miss, (unsigned)((uint64_t)s_j->dlGot * 100 / s_j->dlSize));
    else if (miss) snprintf(b, sizeof(b), "Waiting for %d sound%s from your friends...", miss, miss == 1 ? "" : "s");
    else snprintf(b, sizeof(b), s_j->rtt >= 0 ? "Connected - %d ms. Close this and make the beat together." : "Connected.", s_j->rtt), c = C_GREEN;
    if (s_st == JU_REST) c = C_ACCENT;
    ui_text_box(s, F_SMALL, JX + 10, y, JW - 20, 14, ui_fit(F_SMALL, b, JW - 20), c, AL_C);
    static const char *k[R_N] = { "Play for everyone", "Stop for everyone", "Leave the jam" };
    int gap = (JW - 20 - R_N * BW) / (R_N - 1);
    for (int i = 0; i < R_N; i++) ui_btn(s, JX + 10 + i * (BW + gap), JY + ROOM_H - 26, BW, 18, k[i], 0, i == s_sel);
}

void jam_draw(App *a, Surf *s)
{
    if (jam_on()) room_draw(a, s);
    else list_draw(s);
}

int jam_in_room(void) { return jam_on(); }

void jam_input(App *a, In *in)
{
    if (in->down & BT_CIR) {
        a->overlay = OV_NONE;
        if (jam_on()) app_status(a, "The jam goes on - Menu > Jam online to see who's in");
        return;
    }
    if (jam_on()) {
        if (in->rep & BT_UP) room_move(-1);
        if (in->rep & BT_DOWN) room_move(1);
        if ((in->rep & BT_LEFT) && s_sel < R_N) s_sel = (s_sel + R_N - 1) % R_N;
        if ((in->rep & BT_RIGHT) && s_sel < R_N) s_sel = (s_sel + 1) % R_N;
        if (!(in->down & BT_CRO)) return;
        if (s_sel == R_LOCK) {
            jam_lock(s_j, !s_j->locked);
            return;
        }
        if (s_sel >= R_MEM) {
            int i = s_sel - R_MEM;
            if (!can_kick(i)) return;
            if (s_kick != i) {
                s_kick = i, s_kickAt = s_ms;
                return;
            }
            char m[72];
            snprintf(m, sizeof(m), "%s removed - the room is locked now", s_j->m[i].name);
            jam_kick(s_j, i);
            s_kick = -1, s_sel = 0;
            app_status(a, m);
            return;
        }
        if (s_sel == R_LEAVE) {
            jam_leave(s_j);
            if (s_st == JU_RUN) jnet_poll(s_j, s_ms);
            stop_all();
            s_err = 0, s_sel = 0;
            a->overlay = OV_NONE;
            app_status(a, "Left the jam - the song stays open, save it to keep it");
        } else if (s_j->state == JAM_LIVE && s_st == JU_RUN)
            jam_play_all(s_j, s_sel == R_PLAY, a->proj.songMode, a->proj.curPat, a->proj.songMode ? a->proj.playFrom : 0);
        return;
    }
    if (in->rep & BT_UP) s_sel = (s_sel + J_N - 1) % J_N, s_err = 0;
    if (in->rep & BT_DOWN) s_sel = (s_sel + 1) % J_N, s_err = 0;
    int d = (in->rep & BT_RIGHT) || (in->down & BT_CRO) ? 1 : (in->rep & BT_LEFT) ? -1 : 0;
    if (s_sel == J_WIFI && d && s_nProf) s_prof = (s_prof + d + s_nProf) % s_nProf;
    if (!(in->down & BT_CRO)) return;
    if (s_sel == J_START) start(a, 0);
    if (s_sel == J_JOIN) kb_open(a, KB_JAMCODE, s_code);
    if (s_sel == J_NAME) kb_open(a, KB_JAMNAME, s_name);
    if (s_sel == J_SERVER) kb_open(a, KB_JAMSERVER, strlen(s_server) < DSFL_LONG_NAME ? s_server : "");
}

/* The on-screen keyboard is done. */
void jam_typed(App *a, int what, const char *t)
{
    a->overlay = OV_JAM;
    s_err = 0;
    if (what == KB_JAMNAME && t[0]) snprintf(s_name, sizeof(s_name), "%.12s", t);
    if (what == KB_JAMSERVER) {
        int i = 0;
        for (; t[i] && i < (int)sizeof(s_server) - 1; i++) s_server[i] = (char)(t[i] >= 'A' && t[i] <= 'Z' ? t[i] + 32 : t[i]);
        s_server[i] = 0;
    }
    if (what == KB_JAMCODE) {
        int n = 0;
        memset(s_code, 0, sizeof(s_code));
        for (; *t && n < JAM_CODE; t++) {
            char c = (char)(*t >= 'a' && *t <= 'z' ? *t - 32 : *t);
            if (c >= 'A' && c <= 'Z') s_code[n++] = c;
        }
        if (n < JAM_CODE) {
            snprintf(s_msg, sizeof(s_msg), "The room code is 6 letters");
            s_err = 1;
            return;
        }
        start(a, 1);
        s_sel = 0;
        return;
    }
    cfg(1);
}

int jam_touch(App *a, In *in)
{
    if (!in->tDown) return 1;
    In f;
    memset(&f, 0, sizeof(f));
    int h = jam_on() ? ROOM_H : LIST_H;
    if (in->tx < JX || in->tx >= JX + JW || in->ty < JY || in->ty >= JY + h) f.down = BT_CIR;
    else if (jam_on()) {
        int gap = (JW - 20 - R_N * BW) / (R_N - 1);
        int top = JY + TITLE_H + 7, host = s_j->state == JAM_LIVE && s_st == JU_RUN && jam_is_host(s_j);
        if (host && in->tx >= JX + 10 && in->tx < JX + 126 && in->ty >= top + LOCK_Y && in->ty < top + LOCK_Y + 18) s_sel = R_LOCK, f.down = BT_CRO;
        else if (in->tx >= JX + 138 && in->ty >= top && in->ty < top + JAM_SLOTS * 24) {
            int i = (in->ty - top) / 24;
            if (can_kick(i)) s_sel = R_MEM + i, f.down = BT_CRO;
        }
        if (f.down) jam_input(a, &f);
        if (in->ty < JY + ROOM_H - 30) return 1;
        for (int i = 0; i < R_N; i++)
            if (in->tx >= JX + 10 + i * (BW + gap) && in->tx < JX + 10 + i * (BW + gap) + BW) s_sel = i, f.down = BT_CRO;
    } else {
        int i = (in->ty - (JY + TITLE_H + 5)) / ROW_H;
        if (in->ty >= JY + TITLE_H + 5 && i < J_N) s_sel = i, f.down = BT_CRO;
    }
    if (f.down) jam_input(a, &f);
    return 1;
}
