#include <pspkernel.h>
#include <pspdisplay.h>
#include <pspctrl.h>
#include <pspaudio.h>
#include <psppower.h>
#include <pspgu.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <sys/stat.h>
#include <pspusb.h>
#include <pspusbstor.h>
#include <kubridge.h>
#include <psputility.h>
#include <pspnet.h>
#include <pspnet_inet.h>
#include <pspnet_apctl.h>
#include <pspnet_resolver.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <pspsdk.h>
#include "plat.h"

PSP_MODULE_INFO("PSP-FL", PSP_MODULE_USER, 1, 0);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER | THREAD_ATTR_VFPU);
PSP_HEAP_SIZE_KB(-1024);
PSP_MAIN_THREAD_STACK_SIZE_KB(512);

#define VRAM ((uint16_t *)0x44000000)
#define STRIDE 512

static volatile int s_running = 1;
static int s_buf;

static unsigned int __attribute__((aligned(16))) s_gelist[256];
static int s_ge;
static SceUID s_sema = -1;
static volatile SceUID s_owner = -1;
static volatile int s_depth;

static int exit_cb(int a, int b, void *c)
{
    (void)a; (void)b; (void)c;
    s_running = 0;
    return 0;
}
static int cb_thread(SceSize args, void *argp)
{
    (void)args; (void)argp;
    int id = sceKernelCreateCallback("exit", exit_cb, NULL);
    sceKernelRegisterExitCallback(id);
    sceKernelSleepThreadCB();
    return 0;
}

int plat_init(void)
{
    int th = sceKernelCreateThread("cb", cb_thread, 0x11, 0xFA0, 0, 0);
    if (th >= 0) sceKernelStartThread(th, 0, 0);
    scePowerSetClockFrequency(333, 333, 166);
    s_sema = sceKernelCreateSema("pfl", 0, 1, 1, 0);
    memset(VRAM, 0, STRIDE * 272 * 2 * 2);
    sceGuInit();
    sceGuStart(GU_DIRECT, s_gelist);
    sceGuDrawBuffer(GU_PSM_5551, (void *)0, STRIDE);
    sceGuFinish();
    sceGuSync(0, 0);
    s_ge = 1;
    sceDisplaySetMode(0, 480, 272);
    sceDisplaySetFrameBuf((void *)0x04000000, STRIDE, PSP_DISPLAY_PIXEL_FORMAT_5551, PSP_DISPLAY_SETBUF_NEXTFRAME);
    sceCtrlSetSamplingCycle(0);
    sceCtrlSetSamplingMode(PSP_CTRL_MODE_ANALOG);
    return 1;
}

void plat_quit(void)
{
    plat_audio_close();
    sceKernelExitGame();
}

int plat_running(void) { return s_running; }

#ifdef PFL_AUTOTEST

static FILE *s_script;
static int s_waitLeft, s_holdLeft, s_stickLeft, s_ax, s_ay, s_started;
static uint32_t s_holdMask;
static char s_pendingShot[64];
static uint32_t btn(const char *n)
{
    static const struct { const char *n; uint32_t b; } k[] = { { "up", BT_UP }, { "down", BT_DOWN }, { "left", BT_LEFT }, { "right", BT_RIGHT },
        { "x", BT_CRO }, { "o", BT_CIR }, { "sq", BT_SQU }, { "tri", BT_TRI }, { "l", BT_L }, { "r", BT_R }, { "start", BT_START },
        { "select", BT_SELECT } };
    for (unsigned i = 0; i < sizeof(k) / sizeof(k[0]); i++)
        if (!strcmp(k[i].n, n)) return k[i].b;
    return 0;
}
static void step_script(void)
{
    if (!s_started) {
        char path[128];
        snprintf(path, sizeof(path), "%s/autotest.txt", plat_root());
        s_script = fopen(path, "r");
        snprintf(path, sizeof(path), "%s/shots", plat_root());
        sceIoMkdir(path, 0777);
        s_started = 1;
    }
    if (s_stickLeft > 0 && --s_stickLeft == 0) s_ax = s_ay = 0;
    if (s_holdLeft > 0) { if (--s_holdLeft == 0) s_holdMask = 0; return; }
    if (s_waitLeft > 0) { s_waitLeft--; return; }
    if (!s_script) return;
    char line[256];
    while (fgets(line, sizeof(line), s_script)) {
        char *t = strtok(line, " \t\r\n");
        if (!t || t[0] == '#') continue;
        if (!strcmp(t, "wait")) { s_waitLeft = atoi(strtok(NULL, " \t\r\n")); return; }
        if (!strcmp(t, "shot")) { snprintf(s_pendingShot, sizeof(s_pendingShot), "%s", strtok(NULL, " \t\r\n")); return; }
        if (!strcmp(t, "quit")) { plat_log("autotest done"); s_running = 0; return; }
        if (!strcmp(t, "stick")) {
            s_ax = atoi(strtok(NULL, " \t\r\n")); s_ay = atoi(strtok(NULL, " \t\r\n")); s_stickLeft = atoi(strtok(NULL, " \t\r\n"));
            continue;
        }
        if (!strcmp(t, "tap") || !strcmp(t, "hold")) {
            int isHold = t[0] == 'h', n = 2; uint32_t m = 0; char *a;
            while ((a = strtok(NULL, " \t\r\n"))) { if (a[0] >= '0' && a[0] <= '9') n = atoi(a); else m |= btn(a); }
            s_holdMask = m; s_holdLeft = isHold ? n : 2; s_waitLeft = isHold ? 1 : 2;
            return;
        }
    }
    fclose(s_script);
    s_script = NULL;
    plat_log("autotest done");
    s_running = 0;
}
static char s_vramShot[64];
static void write_ppm(const char *name, const uint16_t *px, int stride)
{
    char p[128];
    snprintf(p, sizeof(p), "%s/shots/%s.ppm", plat_root(), name);
    FILE *f = fopen(p, "wb");
    if (!f) return;
    fprintf(f, "P6 480 272 255\n");
    static unsigned char row[480 * 3];
    for (int y = 0; y < 272; y++) {
        for (int x = 0; x < 480; x++) {
            uint16_t c = px[y * stride + x];
            row[x * 3] = (unsigned char)((c & 31) * 255 / 31), row[x * 3 + 1] = (unsigned char)(((c >> 5) & 31) * 255 / 31),
            row[x * 3 + 2] = (unsigned char)(((c >> 10) & 31) * 255 / 31);
        }
        fwrite(row, 1, sizeof(row), f);
    }
    fclose(f);
}
static void save_shot(const uint16_t *fb)
{
    write_ppm(s_pendingShot, fb, 480);
    snprintf(s_vramShot, sizeof(s_vramShot), "%s_vram", s_pendingShot);
    s_pendingShot[0] = 0;
}
#endif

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
#ifdef PFL_AUTOTEST
    step_script();
    p->held = s_holdMask, p->ax = s_ax, p->ay = s_ay;
    return;
#endif
    SceCtrlData d;
    sceCtrlPeekBufferPositive(&d, 1);
    p->held = d.Buttons & 0xF3F9;
    int ax = (int)d.Lx - 128, ay = (int)d.Ly - 128;
    p->ax = stick_axis(ax);
    p->ay = stick_axis(ay);
}

#ifdef PFL_RECORD

static FILE *s_recV, *s_recA;
static const uint16_t *s_recFb;
static uint32_t s_recT0, s_recFrames;
static uint64_t s_recSamples;
static void rec_open(void)
{
    char p[128];
    snprintf(p, sizeof(p), "%s/rec_video.raw", plat_root());
    s_recV = fopen(p, "wb");
    snprintf(p, sizeof(p), "%s/rec_audio.raw", plat_root());
    s_recA = fopen(p, "wb");
    s_recT0 = plat_us();
    plat_log("rec: video starts");
}

static void rec_frame(void)
{
    if (!s_recV || !s_recFb) return;
    uint32_t want = (uint32_t)((uint64_t)(plat_us() - s_recT0) * 30 / 1000000) + 1;
    while (s_recFrames < want) fwrite(s_recFb, 2, 480 * 272, s_recV), s_recFrames++;
}
static void rec_audio(const int16_t *buf, int frames)
{
    if (!s_recA || !s_recT0) return;
    uint64_t want = (uint64_t)(plat_us() - s_recT0) * 44100 / 1000000;
    static int16_t zero[2048 * 2];
    while (s_recSamples + (uint64_t)frames * 2 < want) {
        int n = (int)(want - s_recSamples - frames) > 2048 ? 2048 : (int)(want - s_recSamples - frames);
        fwrite(zero, 4, n, s_recA), s_recSamples += n;
    }
    fwrite(buf, 4, frames, s_recA), s_recSamples += frames;
}
#endif

void plat_present(const uint16_t *fb)
{
#ifdef PFL_AUTOTEST
    if (s_pendingShot[0]) save_shot(fb);
#endif

    uint16_t *back = VRAM + (s_buf ? STRIDE * 272 : 0);
    if (s_ge && !((uintptr_t)fb & 15)) {
        sceKernelDcacheWritebackRange(fb, 480 * 272 * 2);
        sceGuStart(GU_DIRECT, s_gelist);
        sceGuCopyImage(GU_PSM_5551, 0, 0, 480, 272, 480, (void *)fb, 0, 0, STRIDE,
            (void *)(0x04000000 + (s_buf ? STRIDE * 272 * 2 : 0)));
        sceGuTexSync();
        sceGuFinish();
        sceGuSync(0, 0);
    } else {
        for (int y = 0; y < 272; y++) memcpy(back + y * STRIDE, fb + y * 480, 480 * 2);
    }
#ifdef PFL_AUTOTEST
    if (s_vramShot[0]) {
        write_ppm(s_vramShot, back, STRIDE);
        s_vramShot[0] = 0;
    }
#endif
    sceDisplaySetFrameBuf((void *)(0x04000000 + (s_buf ? STRIDE * 272 * 2 : 0)), STRIDE, PSP_DISPLAY_PIXEL_FORMAT_5551,
        PSP_DISPLAY_SETBUF_NEXTFRAME);
    sceDisplayWaitVblankStart();
    s_buf ^= 1;
#ifdef PFL_RECORD
    if (!s_recV) rec_open();
    s_recFb = fb;
    rec_frame();
#endif
}

uint32_t plat_us(void) { return (uint32_t)sceKernelGetSystemTimeLow(); }

void plat_wait_vblank(void)
{
    sceDisplayWaitVblankStart();
#ifdef PFL_RECORD
    rec_frame();
#endif
}
#ifdef PFL_AUTOTEST
int plat_shot_pending(void) { return s_pendingShot[0] != 0; }
#else
int plat_shot_pending(void) { return 0; }
#endif

void plat_set_cpu(int mhz)
{
    if (mhz != 222 && mhz != 266 && mhz != 333) mhz = 333;
    scePowerSetClockFrequency(mhz, mhz, mhz / 2);
}

void plat_lock(void)
{
    SceUID me = sceKernelGetThreadId();
    if (s_owner == me) {
        s_depth++;
        return;
    }
    sceKernelWaitSema(s_sema, 1, 0);
    s_owner = me;
    s_depth = 1;
}
void plat_unlock(void)
{
    if (--s_depth > 0) return;
    s_owner = -1;
    sceKernelSignalSema(s_sema, 1);
}

static PlatAudioCb s_cb;
static int s_ach = -1, s_athread = -1, s_src;
static volatile int s_aquit;
static uint32_t s_frames;
static int16_t s_abuf[2][2048 * 2] __attribute__((aligned(64)));

static int audio_thread(SceSize args, void *argp)
{
    (void)args; (void)argp;
    int b = 0, n = 0;
    while (!s_aquit) {
        if (++n == 200) plat_log("audio running (200 buffers out)");
        plat_lock();
        if (s_cb) s_cb(s_abuf[b], s_frames);
#ifdef PFL_RECORD
        if (!s_src) rec_audio(s_abuf[b], s_frames);
#endif
        else memset(s_abuf[b], 0, s_frames * 4);
        plat_unlock();
        sceKernelDcacheWritebackRange(s_abuf[b], s_frames * 4);
        int r = s_src ? sceAudioSRCOutputBlocking(PSP_AUDIO_VOLUME_MAX, s_abuf[b])
                      : sceAudioOutputPannedBlocking(s_ach, PSP_AUDIO_VOLUME_MAX, PSP_AUDIO_VOLUME_MAX, s_abuf[b]);
        if (r < 0) {
            if (n < 5) plat_log("audio output error");
            sceKernelDelayThread(10000);
        }
        b ^= 1;
    }
    return 0;
}

void plat_audio_open(uint32_t rate, uint32_t frames, PlatAudioCb cb)
{
    plat_audio_close();
    s_frames = PSP_AUDIO_SAMPLE_ALIGN(frames > 2048 ? 2048 : frames);
    s_cb = cb;
    s_src = rate != 44100;
    int ok = 0;
    for (int tries = 0; tries < 20 && !ok; tries++) {
        if (s_src) ok = sceAudioSRCChReserve(s_frames, rate, 2) >= 0;
        else ok = (s_ach = sceAudioChReserve(PSP_AUDIO_NEXT_CHANNEL, s_frames, PSP_AUDIO_FORMAT_STEREO)) >= 0;
        if (!ok) sceKernelDelayThread(10000);
    }
    char msg[64];
    snprintf(msg, sizeof(msg), "audio open: %u Hz, %u frames%s", (unsigned)rate, (unsigned)s_frames, ok ? "" : " - FAILED");
    plat_log(msg);
    if (!ok) {
        s_src = 0;
        s_ach = -1;
        return;
    }
    s_aquit = 0;
    s_athread = sceKernelCreateThread("audio", audio_thread, 0x12, 0x10000, THREAD_ATTR_USER, 0);
    if (s_athread >= 0) sceKernelStartThread(s_athread, 0, 0);
}

void plat_audio_close(void)
{
    if (s_athread >= 0) {
        s_aquit = 1;

        int held = s_owner == sceKernelGetThreadId() ? s_depth : 0;
        if (held) { s_depth = 1; plat_unlock(); }
        sceKernelWaitThreadEnd(s_athread, 0);
        if (held) { plat_lock(); s_depth = held; }
        sceKernelDeleteThread(s_athread);
        s_athread = -1;
    }

    for (int tries = 0; tries < 40; tries++) {
        int r = s_src ? sceAudioSRCChRelease() : s_ach >= 0 ? sceAudioChRelease(s_ach) : 0;
        if (r >= 0) break;
        sceKernelDelayThread(5000);
    }
    s_ach = -1;
    s_src = 0;
    s_cb = NULL;
}

static char s_root[96];

void plat_set_exe_path(const char *argv0)
{
    if (!argv0 || !strchr(argv0, ':')) return;
    snprintf(s_root, sizeof(s_root), "%s", argv0);
    char *slash = strrchr(s_root, '/');
    if (slash && slash > strchr(s_root, ':') + 1) *slash = 0; else s_root[0] = 0;
}

const char *plat_alt_root(void) { return NULL; }
int plat_has_touch(void) { return 0; }
/* PSP-1000 has about 24 MB for the app, Slim/3000/Go about 52 MB. Find the biggest block we can
   get right now and keep 6 MB back for everything that isn't a sample. */
uint32_t plat_sample_budget(void)
{
    uint32_t lo = 0, hi = 64u << 20;
    while (hi - lo > (256u << 10)) {
        uint32_t mid = lo + (hi - lo) / 2;
        void *p = malloc(mid);
        if (p) {
            free(p);
            lo = mid;
        } else hi = mid;
    }
    uint32_t keep = 6u << 20;
    return lo > keep + (4u << 20) ? lo - keep : (4u << 20);
}
const char *plat_root(void)
{
#ifdef PFL_FAKE_ROOT
    return PFL_FAKE_ROOT;
#endif
    if (!s_root[0]) snprintf(s_root, sizeof(s_root), "ms0:/PSP/GAME/PSPFL");
    return s_root;
}

static void copy_file(const char *from, const char *to)
{
    SceUID in = sceIoOpen(from, PSP_O_RDONLY, 0);
    if (in < 0) return;
    SceUID out = sceIoOpen(to, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_EXCL, 0777);
    if (out >= 0) {
        static char buf[16384];
        int n;
        while ((n = sceIoRead(in, buf, sizeof(buf))) > 0) sceIoWrite(out, buf, n);
        sceIoClose(out);
    }
    sceIoClose(in);
}

void plat_migrate_old_root(void)
{
    static const char *dirs[] = { "projects", "exports", "samples", "midi", "kits" };
    const char *root = plat_root();
    char old[32];
    snprintf(old, sizeof(old), "%.3s:/PSPFL", root);
    if (strcmp(old, root) == 0) return;
    SceUID od = sceIoDopen(old);
    if (od < 0) return;
    sceIoDclose(od);
    int moved = 0;
    for (unsigned i = 0; i < sizeof(dirs) / sizeof(dirs[0]); i++) {
        char from[128], to[128];
        snprintf(from, sizeof(from), "%s/%s", old, dirs[i]);
        snprintf(to, sizeof(to), "%s/%s", root, dirs[i]);
        SceUID d = sceIoDopen(from);
        if (d < 0) continue;
        sceIoMkdir(to, 0777);
        SceIoDirent e;
        memset(&e, 0, sizeof(e));
        while (sceIoDread(d, &e) > 0) {
            if (FIO_S_ISREG(e.d_stat.st_mode)) {
                char f[256], t[256];
                snprintf(f, sizeof(f), "%s/%s", from, e.d_name);
                snprintf(t, sizeof(t), "%s/%s", to, e.d_name);
                copy_file(f, t);
                moved++;
            }
            memset(&e, 0, sizeof(e));
        }
        sceIoDclose(d);
    }
    char msg[64];
    snprintf(msg, sizeof(msg), "checked old PSPFL folder (%d files)", moved);
    plat_log(msg);
}

static int s_usbLoaded, s_usbOn;
static int usb_load(void)
{
    static const char *mods[] = { "flash0:/kd/semawm.prx", "flash0:/kd/usbstor.prx", "flash0:/kd/usbstormgr.prx",
        "flash0:/kd/usbstorms.prx", "flash0:/kd/usbstorboot.prx" };
    if (s_usbLoaded) return 0;
    for (unsigned i = 0; i < sizeof(mods) / sizeof(mods[0]); i++) {
        SceUID id = kuKernelLoadModule(mods[i], 0, NULL);
        if (id >= 0) {
            int st;
            sceKernelStartModule(id, 0, NULL, &st, NULL);
        } else if (id != (SceUID)0x80020139) {
            char m[96];
            snprintf(m, sizeof(m), "USB: can't load %s (%08X)", mods[i], (unsigned)id);
            plat_log(m);
            if (i > 0) return -1;
        }
    }
    s_usbLoaded = 1;
    return 0;
}

int plat_usb_start(void)
{
    if (s_usbOn) return 0;
    if (usb_load() < 0) return -1;
    if (sceUsbStart(PSP_USBBUS_DRIVERNAME, 0, 0) < 0) return -2;
    if (sceUsbStart(PSP_USBSTOR_DRIVERNAME, 0, 0) < 0) {
        sceUsbStop(PSP_USBBUS_DRIVERNAME, 0, 0);
        return -2;
    }
    sceUsbstorBootSetCapacity(0x800000);
    if (sceUsbActivate(0x1c8) < 0) {
        sceUsbStop(PSP_USBSTOR_DRIVERNAME, 0, 0);
        sceUsbStop(PSP_USBBUS_DRIVERNAME, 0, 0);
        return -3;
    }
    s_usbOn = 1;
    return 0;
}

void plat_usb_stop(void)
{
    if (!s_usbOn) return;
    sceUsbDeactivate(0x1c8);
    sceUsbStop(PSP_USBSTOR_DRIVERNAME, 0, 0);
    sceUsbStop(PSP_USBBUS_DRIVERNAME, 0, 0);
    s_usbOn = 0;
    sceKernelDelayThread(300 * 1000);
}

int plat_usb_state(void)
{
    if (!s_usbOn) return 0;
    int st = sceUsbGetState();
    if (st & PSP_USB_CONNECTION_ESTABLISHED) return 3;
    if (st & PSP_USB_CABLE_CONNECTED) return 2;
    return 1;
}

void plat_log(const char *msg)
{
    static int first = 1, lines;
    if (s_usbOn) return;
    if (++lines > 400) return;
    char path[128];
    snprintf(path, sizeof(path), "%s/boot_log.txt", plat_root());
    FILE *f = fopen(path, first ? "w" : "a");
    first = 0;
    if (!f) return;
    fprintf(f, "%u ms  %s\r\n", (unsigned)(sceKernelGetSystemTimeLow() / 1000), msg);
    fclose(f);
}

void plat_set_shot_hook(void (*hook)(const char *name)) { (void)hook; }

int plat_battery(void) { return scePowerIsBatteryExist() ? scePowerGetBatteryLifePercent() : -1; }
int plat_charging(void) { return scePowerIsBatteryExist() && (scePowerIsPowerOnline() || scePowerIsBatteryCharging()); }

void plat_check_unlocked(void) {}

static int s_netUp, s_netMods;

int plat_net_profiles(char names[][32], int max)
{
    int n = 0;
    for (int i = 1; i <= 10 && n < max; i++) {
        if (sceUtilityCheckNetParam(i) != 0) continue;
        netData d;
        memset(&d, 0, sizeof(d));
        sceUtilityGetNetParam(i, PSP_NETPARAM_NAME, &d);
        snprintf(names[n], 32, "%d|%.28s", i, d.asString[0] ? d.asString : "Wi-Fi");
        n++;
    }
    return n;
}

int plat_net_start(int profile)
{
    if (!s_netMods) {
        if (sceUtilityLoadNetModule(PSP_NET_MODULE_COMMON) < 0) return -1;
        if (sceUtilityLoadNetModule(PSP_NET_MODULE_INET) < 0) {
            sceUtilityUnloadNetModule(PSP_NET_MODULE_COMMON);
            return -1;
        }
        s_netMods = 1;
    }
    if (!s_netUp) {
        if (pspSdkInetInit() != 0) return -2;
        s_netUp = 1;
    }
    return sceNetApctlConnect(profile) == 0 ? 0 : -3;
}

int plat_net_state(char *ip, int n)
{
    if (!s_netUp) return -1;
    int st = 0;
    if (sceNetApctlGetState(&st) != 0) return -1;
    if (st == 4) {
        union SceNetApctlInfo info;
        memset(&info, 0, sizeof(info));
        if (sceNetApctlGetInfo(8, &info) == 0) snprintf(ip, n, "%s", info.ip);
        else snprintf(ip, n, "?");
    }
    return st;
}

void plat_net_stop(void)
{
    if (s_netUp) {
        sceNetApctlDisconnect();
        pspSdkInetTerm();
        s_netUp = 0;
    }
    if (s_netMods) {
        sceUtilityUnloadNetModule(PSP_NET_MODULE_INET);
        sceUtilityUnloadNetModule(PSP_NET_MODULE_COMMON);
        s_netMods = 0;
    }
}

int plat_net_port(void) { return 80; }

int plat_net_resolve(const char *host, char *ip, int n)
{
    if (inet_addr(host) != 0xFFFFFFFFu) {
        snprintf(ip, n, "%s", host);
        return 1;
    }
    static char buf[1024];
    struct in_addr a;
    int id = -1, ok = 0;
    if (sceNetResolverCreate(&id, buf, sizeof(buf)) < 0) return 0;
    if (sceNetResolverStartNtoA(id, host, &a, 2, 3) >= 0) {
        const uint8_t *b = (const uint8_t *)&a;
        snprintf(ip, n, "%d.%d.%d.%d", b[0], b[1], b[2], b[3]);
        ok = 1;
    }
    sceNetResolverDelete(id);
    return ok;
}
