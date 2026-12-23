#ifndef PSPFL_PLAT_H
#define PSPFL_PLAT_H
#include <stdint.h>

enum {
    BT_SELECT = 1 << 0, BT_START = 1 << 3, BT_UP = 1 << 4, BT_RIGHT = 1 << 5, BT_DOWN = 1 << 6, BT_LEFT = 1 << 7,
    BT_L = 1 << 8, BT_R = 1 << 9, BT_TRI = 1 << 12, BT_CIR = 1 << 13, BT_CRO = 1 << 14, BT_SQU = 1 << 15
};

typedef struct {
    uint32_t held;
    int ax, ay;
    int touch, tx, ty;
    int rear;
} PadRaw;

typedef void (*PlatAudioCb)(int16_t *out, uint32_t frames);

int plat_init(void);
void plat_quit(void);
int plat_running(void);
void plat_pad(PadRaw *p);
void plat_present(const uint16_t *fb);
uint32_t plat_us(void);
void plat_wait_vblank(void);
void plat_set_cpu(int mhz);
int plat_shot_pending(void);
void plat_audio_open(uint32_t rate, uint32_t frames, PlatAudioCb cb);
void plat_audio_close(void);
void plat_lock(void);
void plat_unlock(void);
const char *plat_root(void);
/* Another PSP-FL folder to read sounds and songs from (or NULL). */
const char *plat_alt_root(void);
/* 1 when there is a touch screen / rear pad (Vita, simulator). */
int plat_has_touch(void);
/* Bytes of RAM the app can spend on samples (measured at start-up on PSP). */
uint32_t plat_sample_budget(void);
void plat_set_exe_path(const char *argv0);
void plat_migrate_old_root(void);
void plat_log(const char *msg);
void plat_check_unlocked(void);
void plat_set_shot_hook(void (*hook)(const char *name));
int plat_battery(void);
int plat_usb_start(void);
void plat_usb_stop(void);
int plat_usb_state(void);
void plat_set_deadzone(int d);
int plat_charging(void);

int plat_net_profiles(char names[][32], int max);
int plat_net_start(int profile);
int plat_net_state(char *ip, int n);
void plat_net_stop(void);
int plat_net_port(void);
/* Server name to "1.2.3.4". Can take a few seconds. 0 = not found. */
int plat_net_resolve(const char *host, char *ip, int n);
#endif
