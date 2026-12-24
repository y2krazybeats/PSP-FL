#ifndef PSPFL_JAM_H
#define PSPFL_JAM_H
/* Online jam: keeps one song the same on every PSP in the room.
   No sockets, files or screens in here, so the tests can run whole rooms in memory. */
#include "engine.h"
#include "jam_proto.h"

enum { JAM_OFF = 0, JAM_HELLO, JAM_WAIT, JAM_SNAP, JAM_LIVE, JAM_LOST, JAM_FAILED };
enum { JEV_LIVE = 0, JEV_JOINED, JEV_LEFT, JEV_DROPPED, JEV_BACK, JEV_LOST, JEV_MOVED, JEV_FULL, JEV_SOUND };

typedef struct {
    char name[JAM_NAME + 1];
    uint8_t used, online;
    uint8_t scr, pat, ch, playing;
} JamMember;

typedef struct {
    /* the song changed because of someone else: update undo history (local = this PSP's path of the sound, or NULL) */
    void (*applied)(void *u, int key, const uint8_t *d, uint32_t n, const char *local);
    void (*channel)(void *u, int ch);
    void (*moved)(void *u, int from, int to);
    void (*event)(void *u, int ev, const char *who);
    void (*play)(void *u, int on, int song, int pat, int bar, uint32_t inMs);
    /* sound files: paths are the ones saved in songs */
    int (*file_id)(void *u, const char *path, uint64_t *h, uint32_t *size);
    int (*file_read)(void *u, const char *path, uint32_t off, uint8_t *b, uint32_t n);
    int (*blob_have)(void *u, uint64_t h, uint32_t size, const char *name, char *local);
    int (*blob_put)(void *u, uint64_t h, uint32_t size, const char *name, uint32_t off, const uint8_t *d, uint32_t n, char *local);
    void (*lock)(void *u);
    void (*unlock)(void *u);
} JamOps;

#define JAM_BUF (JAM_MAX_MSG * 2 + 4096)
typedef struct {
    Project *p;
    const JamOps *ops;
    void *u;
    int state, err, mode, fresh, ready, rebase, met;
    char name[JAM_NAME + 1], code[JAM_CODE + 1];
    uint8_t token[JAM_TOKEN], slot, host, locked;
    uint32_t epoch, lastSeq, now, lastRx, lastPing, lastPres, lastCheck;
    int rtt, clockOk, bestRtt;
    uint32_t clockOff;
    JamMember m[JAM_SLOTS];
    JamMember me;
    uint32_t sh[JK_N], sent[JK_N];
    uint8_t pend[JK_N], tag[JK_N], seen[JK_N];
    uint16_t known;
    int phase, cleanRun, dirtySeen, held;
    /* the sound of each channel as the room knows it, next to where it is on this PSP */
    struct {
        char wire[DSFL_PATH_MAX], local[DSFL_PATH_MAX];
        uint64_t h;
        uint32_t size;
        uint8_t on, missing;
    } snd[DSFL_CHANNELS];
    struct {
        uint64_t h;
        uint32_t size, off;
        char path[DSFL_PATH_MAX];
        uint8_t used, sending;
    } up[DSFL_CHANNELS];
    uint32_t dlGot, dlSize, dlAt;
    uint8_t in[JAM_BUF], out[JAM_BUF];
    uint32_t inN, outN;
    uint32_t bytesIn, bytesOut, sets, applied, moves, desync, resyncAt;
} Jam;

void jam_init(Jam *j, Project *p, const JamOps *ops, void *u);
void jam_begin(Jam *j, int mode, const char *name, const char *code, const uint8_t token[JAM_TOKEN]);
void jam_connected(Jam *j);
void jam_disconnected(Jam *j);
void jam_leave(Jam *j);
int jam_rx(Jam *j, const uint8_t *d, uint32_t n);
void jam_tick(Jam *j, uint32_t nowMs);
void jam_presence(Jam *j, int scr, int pat, int ch, int playing);
void jam_play_all(Jam *j, int on, int song, int pat, int bar);
int jam_idle(const Jam *j);
uint32_t jam_digest(const Jam *j);
int jam_missing(const Jam *j);
/* Only the host can. Removing someone also locks the room. */
int jam_is_host(const Jam *j);
void jam_lock(Jam *j, int on);
void jam_kick(Jam *j, int slot);

void jam_blank(Project *p);
int jam_key_set(Project *p, int key, const uint8_t *d, uint32_t n, const char *local);
void jam_channel_move(Project *p, int from, int to);
#endif
