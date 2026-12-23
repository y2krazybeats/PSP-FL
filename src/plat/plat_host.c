#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <netdb.h>
#include <time.h>
#include "plat.h"

static FILE *s_script, *s_wav;
static const char *s_shots = "shots";
static uint64_t s_frame;
static uint32_t s_rate = 44100, s_chunk = 512;
static PlatAudioCb s_cb;
static double s_carry;
static uint32_t s_wavFrames;
static int s_waitLeft, s_holdLeft, s_running = 1;
static uint32_t s_holdMask;
static int s_ax, s_ay, s_stickLeft;
static int s_tLeft, s_tTotal, s_tx0, s_ty0, s_tx1, s_ty1, s_rear, s_rearLeft;
static char s_pendingShot[64];
static int s_lockDepth;
static uint16_t s_last[480 * 272];
static void (*s_hook)(const char *);
void plat_set_shot_hook(void (*hook)(const char *)) { s_hook = hook; }

static uint32_t btn(const char *n)
{
    static const struct { const char *n; uint32_t b; } k[] = { { "up", BT_UP }, { "down", BT_DOWN }, { "left", BT_LEFT }, { "right", BT_RIGHT },
        { "x", BT_CRO }, { "o", BT_CIR }, { "sq", BT_SQU }, { "tri", BT_TRI }, { "l", BT_L }, { "r", BT_R }, { "start", BT_START },
        { "select", BT_SELECT } };
    for (unsigned i = 0; i < sizeof(k) / sizeof(k[0]); i++)
        if (!strcmp(k[i].n, n)) return k[i].b;
    fprintf(stderr, "bad button %s\n", n);
    return 0;
}

static void wav_hdr(FILE *f, uint32_t frames)
{
    uint32_t data = frames * 4, riff = 36 + data, fmt = 16, rate = s_rate, br = s_rate * 4;
    uint16_t pcm = 1, ch = 2, ba = 4, bits = 16;
    fseek(f, 0, SEEK_SET);
    fwrite("RIFF", 1, 4, f); fwrite(&riff, 4, 1, f); fwrite("WAVEfmt ", 1, 8, f); fwrite(&fmt, 4, 1, f);
    fwrite(&pcm, 2, 1, f); fwrite(&ch, 2, 1, f); fwrite(&rate, 4, 1, f); fwrite(&br, 4, 1, f); fwrite(&ba, 2, 1, f); fwrite(&bits, 2, 1, f);
    fwrite("data", 1, 4, f); fwrite(&data, 4, 1, f);
    fseek(f, 0, SEEK_END);
}

int plat_init(void)
{
    const char *sc = getenv("PSPFL_SCRIPT");
    if (sc) s_script = fopen(sc, "r");
    if (getenv("PSPFL_SHOTS")) s_shots = getenv("PSPFL_SHOTS");
    mkdir(s_shots, 0777);
    char p[256];
    snprintf(p, sizeof(p), "%s/session.wav", s_shots);
    s_wav = fopen(p, "wb");
    if (s_wav) wav_hdr(s_wav, 0);
    return 1;
}

void plat_quit(void)
{
    if (s_wav) {
        wav_hdr(s_wav, s_wavFrames);
        fclose(s_wav);
        s_wav = NULL;
    }
}

static void save_shot(const char *name)
{
    char p[256];
    snprintf(p, sizeof(p), "%s/%s.ppm", s_shots, name);
    FILE *f = fopen(p, "wb");
    if (!f) return;
    if (s_hook) s_hook(name);
    fprintf(f, "P6 480 272 255\n");
    for (int i = 0; i < 480 * 272; i++) {
        uint16_t c = s_last[i];
        unsigned char rgb[3] = { (unsigned char)((c & 31) * 255 / 31), (unsigned char)(((c >> 5) & 31) * 255 / 31),
            (unsigned char)(((c >> 10) & 31) * 255 / 31) };
        fwrite(rgb, 1, 3, f);
    }
    fclose(f);
}

static void step_script(void)
{
    if (s_stickLeft > 0 && --s_stickLeft == 0) s_ax = s_ay = 0;
    if (s_tLeft > 0) s_tLeft--;
    if (s_rearLeft > 0 && --s_rearLeft == 0) s_rear = 0;
    if (s_tLeft > 0) return;
    if (s_holdLeft > 0) {
        if (--s_holdLeft == 0) s_holdMask = 0;
        return;
    }
    if (s_waitLeft > 0) {
        s_waitLeft--;
        return;
    }
    if (!s_script) {
        if (s_frame > 600) s_running = 0;
        return;
    }
    char line[256];
    while (fgets(line, sizeof(line), s_script)) {
        char *t = strtok(line, " \t\r\n");
        if (!t || t[0] == '#') continue;
        if (!strcmp(t, "wait")) {
            s_waitLeft = atoi(strtok(NULL, " \t\r\n"));
            return;
        }
        if (!strcmp(t, "shot")) {
            snprintf(s_pendingShot, sizeof(s_pendingShot), "%s", strtok(NULL, " \t\r\n"));
            return;
        }
        if (!strcmp(t, "quit")) {
            s_running = 0;
            return;
        }
        if (!strcmp(t, "touch") || !strcmp(t, "drag")) {
            int drag = t[0] == 'd';
            s_tx0 = s_tx1 = atoi(strtok(NULL, " \t\r\n"));
            s_ty0 = s_ty1 = atoi(strtok(NULL, " \t\r\n"));
            if (drag) {
                s_tx1 = atoi(strtok(NULL, " \t\r\n"));
                s_ty1 = atoi(strtok(NULL, " \t\r\n"));
            }
            char *n = strtok(NULL, " \t\r\n");
            s_tTotal = s_tLeft = n ? atoi(n) : 3;
            s_waitLeft = 2;
            return;
        }
        if (!strcmp(t, "rear")) {
            char *w = strtok(NULL, " \t\r\n");
            s_rear = (strchr(w, 'l') ? 1 : 0) | (strchr(w, 'r') ? 2 : 0);
            char *n = strtok(NULL, " \t\r\n");
            s_rearLeft = n ? atoi(n) : 30;
            continue;
        }
        if (!strcmp(t, "stick")) {
            s_ax = atoi(strtok(NULL, " \t\r\n"));
            s_ay = atoi(strtok(NULL, " \t\r\n"));
            s_stickLeft = atoi(strtok(NULL, " \t\r\n"));
            continue;
        }
        if (!strcmp(t, "tap") || !strcmp(t, "hold")) {
            int isHold = t[0] == 'h';
            uint32_t m = 0;
            int n = 2;
            char *a;
            while ((a = strtok(NULL, " \t\r\n"))) {
                if (a[0] >= '0' && a[0] <= '9') n = atoi(a);
                else m |= btn(a);
            }
            s_holdMask = m;
            s_holdLeft = isHold ? n : 2;
            s_waitLeft = isHold ? 1 : 2;
            return;
        }
        fprintf(stderr, "bad script line %s\n", t);
    }
    fclose(s_script);
    s_script = NULL;
    s_waitLeft = 30;
}

int plat_running(void) { return s_running; }

void plat_pad(PadRaw *p)
{
    step_script();
    p->held = s_holdMask;
    p->touch = s_tLeft > 0;
    if (p->touch && s_tTotal > 0) {
        int k = s_tTotal - s_tLeft;
        p->tx = s_tx0 + (s_tx1 - s_tx0) * k / (s_tTotal > 1 ? s_tTotal - 1 : 1);
        p->ty = s_ty0 + (s_ty1 - s_ty0) * k / (s_tTotal > 1 ? s_tTotal - 1 : 1);
    }
    p->rear = s_rear;
    p->ax = s_ax;
    p->ay = s_ay;
}

void plat_present(const uint16_t *fb)
{
    if (fb != s_last) memcpy(s_last, fb, sizeof(s_last));
    if (s_pendingShot[0]) {
        save_shot(s_pendingShot);
        s_pendingShot[0] = 0;
    }
    if (getenv("PSPFL_VIDEO") && (s_frame & 1) == 0) {
        static FILE *vf;
        if (!vf) vf = fopen(getenv("PSPFL_VIDEO"), "wb");
        if (vf) fwrite(fb, 2, 480 * 272, vf);
    }
    s_frame++;
    if (getenv("PSPFL_REALTIME")) {
        struct timespec t = { 0, 15000000 };
        nanosleep(&t, NULL);
    }
    if (s_cb) {
        static int16_t buf[4096 * 2];
        s_carry += s_rate / 60.0;
        while (s_carry >= s_chunk) {
            s_cb(buf, s_chunk);
            if (s_wav) fwrite(buf, 4, s_chunk, s_wav);
            s_wavFrames += s_chunk;
            s_carry -= s_chunk;
        }
    }
}

uint32_t plat_us(void) { return (uint32_t)(s_frame * 1000000ull / 60); }
void plat_wait_vblank(void) { plat_present(s_last); }
int plat_shot_pending(void) { return s_pendingShot[0] != 0; }
void plat_audio_open(uint32_t rate, uint32_t frames, PlatAudioCb cb)
{
    s_rate = rate;
    s_chunk = frames;
    s_cb = cb;
}
void plat_audio_close(void) { s_cb = NULL; }

void plat_lock(void) { s_lockDepth++; }
void plat_unlock(void)
{
    if (--s_lockDepth < 0) { fprintf(stderr, "LOCK ERROR: unlock without lock\n"); exit(3); }
}
const char *plat_root(void)
{
    const char *r = getenv("PSPFL_ROOT");
    return r ? r : "simms/PSPFL";
}
const char *plat_alt_root(void) { return getenv("PSPFL_ALT"); }
int plat_has_touch(void) { return 1; }
uint32_t plat_sample_budget(void) { const char *e = getenv("PSPFL_BUDGET_MB"); return (e ? (uint32_t)atoi(e) : 128u) * 1024 * 1024; }

void plat_set_deadzone(int d) { (void)d; }

static int s_usb, s_usbFrames;
int plat_usb_start(void) { if (getenv("PSPFL_USB") && !strcmp(getenv("PSPFL_USB"), "fail")) return -1; s_usb = 1; s_usbFrames = 0; return 0; }
void plat_usb_stop(void)
{
    const char *add = getenv("PSPFL_USB_ADD");
    if (s_usb && add) {
        char dir[512], dst[600];
        snprintf(dir, sizeof(dir), "%s/samples/From PC", plat_root());
        mkdir(dir, 0755);
        const char *bn = strrchr(add, '/');
        snprintf(dst, sizeof(dst), "%s/%s", dir, bn ? bn + 1 : add);
        FILE *i = fopen(add, "rb"), *o = fopen(dst, "wb");
        if (i && o) {
            char b[4096];
            size_t n;
            while ((n = fread(b, 1, sizeof(b), i)) > 0) fwrite(b, 1, n, o);
        }
        if (i) fclose(i);
        if (o) fclose(o);
    }
    s_usb = 0;
}
int plat_usb_state(void) { return !s_usb ? 0 : ++s_usbFrames > 90 ? 3 : s_usbFrames > 45 ? 2 : 1; }
int plat_battery(void) { const char *b = getenv("PSPFL_BATTERY"); return b ? atoi(b) : 87; }
int plat_charging(void) { return getenv("PSPFL_CHARGING") != NULL; }

void plat_log(const char *msg) { (void)msg; }
void plat_set_exe_path(const char *argv0) { (void)argv0; }
void plat_migrate_old_root(void) {}
void plat_set_cpu(int mhz) { (void)mhz; }

void plat_check_unlocked(void)
{
    if (s_lockDepth) { fprintf(stderr, "LOCK ERROR: frame %llu ended holding the audio lock (depth %d)\n", (unsigned long long)s_frame, s_lockDepth); exit(3); }
}

int plat_net_profiles(char names[][32], int max)
{
    if (max < 1) return 0;
    snprintf(names[0], 32, "PC network");
    return 1;
}
static int s_net;
int plat_net_start(int profile) { (void)profile; s_net = 1; return 0; }
int plat_net_state(char *ip, int n)
{
    if (!s_net) return -1;
    snprintf(ip, n, "127.0.0.1");
    return 4;
}
void plat_net_stop(void) { s_net = 0; }
int plat_net_port(void) { return 8080; }

int plat_net_resolve(const char *host, char *ip, int n)
{
    struct hostent *h = gethostbyname(host);
    if (!h || !h->h_addr_list[0]) return 0;
    const uint8_t *b = (const uint8_t *)h->h_addr_list[0];
    snprintf(ip, n, "%d.%d.%d.%d", b[0], b[1], b[2], b[3]);
    return 1;
}
