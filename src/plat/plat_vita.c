#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/display.h>
#include <psp2/ctrl.h>
#include <psp2/touch.h>
#include <psp2/audioout.h>
#include <psp2/power.h>
#include <psp2/sysmodule.h>
#include <psp2/net/net.h>
#include <psp2/net/netctl.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <dirent.h>
#include <netdb.h>
#include <sys/stat.h>
#include "plat.h"

#define SW 960
#define SH 544
#define FB_SIZE (2 * 1024 * 1024)

int _newlib_heap_size_user = 160 * 1024 * 1024;

static int s_running = 1;
static SceUID s_fbBlock[2];
static uint32_t *s_fb[2];
static int s_cur;
static uint32_t s_lut[65536];
static SceUID s_mutex = -1;

int plat_init(void)
{
    scePowerSetArmClockFrequency(444);
    scePowerSetBusClockFrequency(222);
    for (int i = 0; i < 2; i++) {
        s_fbBlock[i] = sceKernelAllocMemBlock("pfl_fb", SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW, FB_SIZE, NULL);
        if (s_fbBlock[i] < 0) return 0;
        sceKernelGetMemBlockBase(s_fbBlock[i], (void **)&s_fb[i]);
        memset(s_fb[i], 0, SW * SH * 4);
    }
    for (int c = 0; c < 65536; c++) {
        uint32_t r = (c & 31) * 255 / 31, g = ((c >> 5) & 31) * 255 / 31, b = ((c >> 10) & 31) * 255 / 31;
        s_lut[c] = 0xFF000000u | (b << 16) | (g << 8) | r;
    }
    s_mutex = sceKernelCreateMutex("pfl", SCE_KERNEL_MUTEX_ATTR_RECURSIVE, 0, NULL);
    sceCtrlSetSamplingMode(SCE_CTRL_MODE_ANALOG_WIDE);
    sceTouchSetSamplingState(SCE_TOUCH_PORT_FRONT, SCE_TOUCH_SAMPLING_STATE_START);
    sceTouchSetSamplingState(SCE_TOUCH_PORT_BACK, SCE_TOUCH_SAMPLING_STATE_START);
    return 1;
}

void plat_quit(void)
{
    plat_audio_close();
    s_running = 0;
    sceKernelExitProcess(0);
}

int plat_running(void) { return s_running; }

static int s_dead = 40;
void plat_set_deadzone(int d) { s_dead = d < 10 ? 10 : d > 100 ? 100 : d; }
static int stick_axis(int v)
{
    int m = v < 0 ? -v : v;
    if (m < s_dead) return 0;
    if (m > 127) m = 127;
    int o = 40 + (m - s_dead) * 87 / (127 - s_dead);
    return v < 0 ? -o : o;
}

void plat_pad(PadRaw *p)
{
    SceCtrlData d;
    memset(&d, 0, sizeof(d));
    sceCtrlPeekBufferPositive(0, &d, 1);
    uint32_t b = d.buttons;
    uint32_t h = b & 0xF3F9;
    if (b & 0x500) h |= BT_L;
    if (b & 0xA00) h |= BT_R;
    p->held = h;
    p->ax = stick_axis((int)d.lx - 128);
    p->ay = stick_axis((int)d.ly - 128);
    SceTouchData t;
    memset(&t, 0, sizeof(t));
    p->touch = 0;
    if (sceTouchPeek(SCE_TOUCH_PORT_FRONT, &t, 1) >= 0 && t.reportNum > 0) {
        p->touch = 1;
        p->tx = t.report[0].x * 480 / 1920;
        p->ty = t.report[0].y * 272 / 1088;
    }
    p->rear = 0;
    memset(&t, 0, sizeof(t));
    if (sceTouchPeek(SCE_TOUCH_PORT_BACK, &t, 1) >= 0)
        for (int i = 0; i < t.reportNum && i < 4; i++) p->rear |= t.report[i].x < 960 ? 1 : 2;
}

void plat_present(const uint16_t *fb)
{
    uint32_t *dst = s_fb[s_cur ^ 1];
    for (int y = 0; y < 272; y++) {
        const uint16_t *src = fb + y * 480;
        uint32_t *r0 = dst + (y * 2) * SW, *r1 = r0 + SW;
        for (int x = 0; x < 480; x++) {
            uint32_t c = s_lut[src[x]];
            r0[x * 2] = c, r0[x * 2 + 1] = c;
        }
        memcpy(r1, r0, SW * 4);
    }
    SceDisplayFrameBuf f;
    memset(&f, 0, sizeof(f));
    f.size = sizeof(f);
    f.base = dst;
    f.pitch = SW;
    f.pixelformat = SCE_DISPLAY_PIXELFORMAT_A8B8G8R8;
    f.width = SW;
    f.height = SH;
    sceDisplaySetFrameBuf(&f, SCE_DISPLAY_SETBUF_NEXTFRAME);
    sceDisplayWaitVblankStart();
    s_cur ^= 1;
}

uint32_t plat_us(void) { return (uint32_t)sceKernelGetProcessTimeWide(); }
void plat_wait_vblank(void) { sceDisplayWaitVblankStart(); }
int plat_shot_pending(void) { return 0; }

void plat_set_cpu(int mhz) { scePowerSetArmClockFrequency(mhz >= 333 ? 444 : 333); }

void plat_lock(void) { sceKernelLockMutex(s_mutex, 1, NULL); }
void plat_unlock(void) { sceKernelUnlockMutex(s_mutex, 1); }
void plat_check_unlocked(void) {}

static PlatAudioCb s_cb;
static int s_port = -1;
static SceUID s_athread = -1;
static volatile int s_aquit;
static uint32_t s_frames;
static int16_t s_abuf[2][2048 * 2] __attribute__((aligned(64)));

static int audio_thread(SceSize args, void *argp)
{
    (void)args;
    (void)argp;
    int b = 0;
    while (!s_aquit) {
        plat_lock();
        if (s_cb) s_cb(s_abuf[b], s_frames);
        else memset(s_abuf[b], 0, s_frames * 4);
        plat_unlock();
        sceAudioOutOutput(s_port, s_abuf[b]);
        b ^= 1;
    }
    return 0;
}

void plat_audio_open(uint32_t rate, uint32_t frames, PlatAudioCb cb)
{
    plat_audio_close();
    if (frames > 2048) frames = 2048;
    frames = (frames + 63) & ~63u;
    s_frames = frames;
    s_cb = cb;
    s_port = sceAudioOutOpenPort(SCE_AUDIO_OUT_PORT_TYPE_BGM, (int)frames, (int)rate, SCE_AUDIO_OUT_MODE_STEREO);
    char m[64];
    snprintf(m, sizeof(m), "audio open: %u Hz, %u frames%s", (unsigned)rate, (unsigned)frames, s_port < 0 ? " - FAILED" : "");
    plat_log(m);
    if (s_port < 0) return;
    int vol[2] = { SCE_AUDIO_VOLUME_0DB, SCE_AUDIO_VOLUME_0DB };
    sceAudioOutSetVolume(s_port, SCE_AUDIO_VOLUME_FLAG_L_CH | SCE_AUDIO_VOLUME_FLAG_R_CH, vol);
    s_aquit = 0;
    s_athread = sceKernelCreateThread("pfl_audio", audio_thread, 0x10000100 - 10, 0x10000, 0, 0, NULL);
    if (s_athread >= 0) sceKernelStartThread(s_athread, 0, NULL);
}

void plat_audio_close(void)
{
    if (s_athread >= 0) {
        s_aquit = 1;
        sceKernelWaitThreadEnd(s_athread, NULL, NULL);
        sceKernelDeleteThread(s_athread);
        s_athread = -1;
    }
    if (s_port >= 0) sceAudioOutReleasePort(s_port);
    s_port = -1;
    s_cb = NULL;
}

const char *plat_root(void) { return "ux0:data/PSPFL"; }
int plat_has_touch(void) { return 1; }
/* 160 MB heap: leave room for the app, Gross Beef buffers and the UI */
uint32_t plat_sample_budget(void) { return 120u * 1024 * 1024; }
const char *plat_alt_root(void)
{
    /* The PSP version inside Adrenaline: use its kits, samples and songs too. */
    static const char *k[] = { "ux0:pspemu/PSP/GAME/PSPFL", "ux0:pspemu/PSP/GAME/PSP-FL", "ur0:pspemu/PSP/GAME/PSPFL",
        "uma0:pspemu/PSP/GAME/PSPFL", "imc0:pspemu/PSP/GAME/PSPFL" };
    struct stat st;
    for (unsigned i = 0; i < sizeof(k) / sizeof(k[0]); i++)
        if (stat(k[i], &st) == 0 && S_ISDIR(st.st_mode)) return k[i];
    return NULL;
}
void plat_set_exe_path(const char *argv0) { (void)argv0; }

static int s_copied;
static void copy_tree(const char *from, const char *to, int depth)
{
    DIR *d = opendir(from);
    if (!d) return;
    mkdir(to, 0777);
    struct dirent *e;
    static char buf[65536];
    while ((e = readdir(d))) {
        if (e->d_name[0] == '.') continue;
        char f[512], t[512];
        snprintf(f, sizeof(f), "%s/%s", from, e->d_name);
        snprintf(t, sizeof(t), "%s/%s", to, e->d_name);
        struct stat st;
        if (stat(f, &st) != 0) continue;
        if (S_ISDIR(st.st_mode)) {
            if (depth < 6) copy_tree(f, t, depth + 1);
            continue;
        }
        if (stat(t, &st) == 0) continue;
        FILE *in = fopen(f, "rb");
        if (!in) continue;
        FILE *out = fopen(t, "wb");
        if (out) {
            size_t n;
            while ((n = fread(buf, 1, sizeof(buf), in)) > 0) fwrite(buf, 1, n, out);
            fclose(out);
            s_copied++;
        }
        fclose(in);
    }
    closedir(d);
}

void plat_migrate_old_root(void)
{
    mkdir("ux0:data", 0777);
    mkdir(plat_root(), 0777);
    copy_tree("app0:PSPFL", plat_root(), 0);
    char m[64];
    snprintf(m, sizeof(m), "installed %d starter files", s_copied);
    plat_log(m);
}

void plat_log(const char *msg)
{
    static int first = 1, lines;
    if (++lines > 400) return;
    char path[128];
    snprintf(path, sizeof(path), "%s/boot_log.txt", plat_root());
    FILE *f = fopen(path, first ? "w" : "a");
    first = 0;
    if (!f) return;
    fprintf(f, "%u ms  %s\r\n", (unsigned)(plat_us() / 1000), msg);
    fclose(f);
}

void plat_set_shot_hook(void (*hook)(const char *name)) { (void)hook; }
int plat_battery(void) { return scePowerGetBatteryLifePercent(); }
int plat_charging(void) { return scePowerIsBatteryCharging() || scePowerIsPowerOnline(); }

int plat_usb_start(void) { return -1; }
void plat_usb_stop(void) {}
int plat_usb_state(void) { return -1; }

static int s_netInit;
static char s_netMem[1024 * 1024];

int plat_net_profiles(char names[][32], int max)
{
    if (max < 1) return 0;
    snprintf(names[0], 32, "1|Vita Wi-Fi");
    return 1;
}

int plat_net_start(int profile)
{
    (void)profile;
    if (s_netInit) return 0;
    if (sceSysmoduleLoadModule(SCE_SYSMODULE_NET) < 0) return -1;
    SceNetInitParam p;
    p.memory = s_netMem;
    p.size = sizeof(s_netMem);
    p.flags = 0;
    int r = sceNetInit(&p);
    if (r < 0 && r != (int)SCE_NET_ERROR_EEXIST) return -2;
    if (sceNetCtlInit() < 0) return -3;
    s_netInit = 1;
    return 0;
}

int plat_net_state(char *ip, int n)
{
    if (!s_netInit) return -1;
    int st = 0;
    if (sceNetCtlInetGetState(&st) < 0) return -1;
    if (st == SCE_NETCTL_STATE_CONNECTED) {
        SceNetCtlInfo info;
        memset(&info, 0, sizeof(info));
        if (sceNetCtlInetGetInfo(SCE_NETCTL_INFO_GET_IP_ADDRESS, &info) < 0) return 1;
        snprintf(ip, n, "%s", info.ip_address);
        return 4;
    }
    return st == SCE_NETCTL_STATE_DISCONNECTED ? -1 : 1;
}

void plat_net_stop(void)
{
    if (!s_netInit) return;
    sceNetCtlTerm();
    sceNetTerm();
    sceSysmoduleUnloadModule(SCE_SYSMODULE_NET);
    s_netInit = 0;
}

int plat_net_port(void) { return 8080; }

int plat_net_resolve(const char *host, char *ip, int n)
{
    struct hostent *h = gethostbyname(host);
    if (!h || !h->h_addr_list[0]) return 0;
    const uint8_t *b = (const uint8_t *)h->h_addr_list[0];
    snprintf(ip, n, "%d.%d.%d.%d", b[0], b[1], b[2], b[3]);
    return 1;
}
