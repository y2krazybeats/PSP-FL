/* A practice friend, for trying Jam Mode with one PSP.   jam_bot SERVER CODE [name]
   Joins the room and adds a hi-hat or a melody every few seconds. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef _WIN32
#include <winsock2.h>
#include <windows.h>
#define closesock closesocket
static void nap(void) { Sleep(16); }
#else
#include <arpa/inet.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
#define closesock close
static void nap(void) { struct timespec t = { 0, 16000000 }; nanosleep(&t, NULL); }
#endif
#include "../src/core/jam.h"

static void a1(void *u, int k, const uint8_t *d, uint32_t n, const char *l) { (void)u, (void)k, (void)d, (void)n, (void)l; }
static void a2(void *u, int c) { (void)u, (void)c; }
static void a3(void *u, int a, int b) { (void)u, (void)a, (void)b; }
static void a4(void *u, int e, const char *w)
{
    (void)u;
    static const char *k[] = { "In the room", "joined", "left", "lost connection", "is back", "Connection lost", "channel moved", "rack full", "sound arrived" };
    printf("%s %s\n", w, k[e]);
    fflush(stdout);
}
static void a5(void *u, int on, int s, int p, int b, uint32_t ms) { (void)u, (void)s, (void)p, (void)b; printf(on ? "Play for everyone, in %u ms\n" : "Stop for everyone\n", (unsigned)ms); }
static int a6(void *u, const char *p, uint64_t *h, uint32_t *z) { (void)u, (void)p, (void)h, (void)z; return 0; }
static int a7(void *u, const char *p, uint32_t o, uint8_t *b, uint32_t n) { (void)u, (void)p, (void)o, (void)b, (void)n; return 0; }
static int a8(void *u, uint64_t h, uint32_t z, const char *n, char *l) { (void)u, (void)h, (void)z, (void)n, (void)l; return 0; }
static int a9(void *u, uint64_t h, uint32_t z, const char *n, uint32_t o, const uint8_t *d, uint32_t k, char *l) { (void)u, (void)h, (void)d, (void)l; if (o + k == z) printf("Got the sound %s\n", n); return 0; }
static void a0(void *u) { (void)u; }
static const JamOps O = { a1, a2, a3, a4, a5, a6, a7, a8, a9, a0, a0 };

static void cook(Project *p, int turn)
{
    static int hats = -1, keys = -1;
    static const uint8_t mel[8] = { 60, 63, 67, 70, 68, 67, 63, 62 };
    if (hats < 0 && p->numChannels < DSFL_CHANNELS) {
        hats = p->numChannels++;
        engine_init_channel(&p->ch[hats], hats);
        engine_set_kit_defaults(&p->ch[hats], KIT_HAT);
        snprintf(p->ch[hats].name, DSFL_LONG_NAME, "Bot hats");
        p->ch[hats].mixTrack = 2, p->ch[hats].vol = 85;
        puts("Added a hi-hat channel");
        return;
    }
    if (keys < 0 && p->numChannels < DSFL_CHANNELS) {
        keys = p->numChannels++;
        engine_init_channel(&p->ch[keys], keys);
        p->ch[keys].type = CH_SYNTH, p->ch[keys].kit = KIT_NONE, p->ch[keys].mixTrack = 3;
        snprintf(p->ch[keys].name, DSFL_LONG_NAME, "Bot keys");
        puts("Added a synth channel");
        return;
    }
    for (int c = 0; c < p->numChannels; c++) {
        if (!strcmp(p->ch[c].name, "Bot hats")) hats = c;
        if (!strcmp(p->ch[c].name, "Bot keys")) keys = c;
    }
    int len = p->pat[0].lenSteps;
    if ((turn & 1) && hats >= 0) {
        int s = rand() % len;
        Step *st = &p->pat[0].steps[hats][s];
        st->on = st->on ? 0 : (uint8_t)(rand() % 5 ? 1 : 3), st->vel = 100;
        printf("Hat on step %d %s\n", s + 1, st->on ? "on" : "off");
    } else if (keys >= 0) {
        Note n;
        memset(&n, 0, sizeof(n));
        n.pat = 0, n.ch = (uint8_t)keys, n.start = (uint16_t)((turn / 2 * 4 % len) * DSFL_TICKS_PER_STEP), n.len = 3 * DSFL_TICKS_PER_STEP;
        n.key = mel[rand() % 8], n.vel = 100;
        for (int i = p->noteCount - 1; i >= 0; i--)
            if (p->notes[i].pat == 0 && p->notes[i].ch == keys && p->notes[i].start == n.start) engine_note_remove(p, i);
        engine_note_add(p, &n);
        printf("Note on step %d\n", n.start / DSFL_TICKS_PER_STEP + 1);
    }
    fflush(stdout);
}

int main(int argc, char **argv)
{
    if (argc < 3) {
        puts("jam_bot SERVER CODE [name]     e.g.  jam_bot 127.0.0.1 ABCDEF");
        return 1;
    }
#ifdef _WIN32
    WSADATA w;
    WSAStartup(MAKEWORD(2, 2), &w);
#endif
    char host[128], code[JAM_CODE + 1];
    snprintf(host, sizeof(host), "%s", argv[1]);
    int port = JAM_PORT;
    char *c = strchr(host, ':');
    if (c) *c = 0, port = atoi(c + 1);
    memset(code, 0, sizeof(code));
    for (int i = 0; i < JAM_CODE && argv[2][i]; i++) code[i] = (char)(argv[2][i] >= 'a' && argv[2][i] <= 'z' ? argv[2][i] - 32 : argv[2][i]);
    static Jam j;
    static Project p;
    uint8_t tok[JAM_TOKEN];
    srand((unsigned)time(NULL));
    for (int i = 0; i < JAM_TOKEN; i++) tok[i] = (uint8_t)rand();
    engine_default_project(&p);
    jam_init(&j, &p, &O, NULL);
    jam_begin(&j, JH_JOIN, argc > 3 ? argv[3] : "Bot", code, tok);
    struct hostent *h = gethostbyname(host);
    if (!h) {
        printf("Can't find %s\n", host);
        return 1;
    }
    uint32_t now = 1000;
    jam_presence(&j, 1, 0, 0, 0);
    int turn = 0;
    while (j.state != JAM_FAILED) {
        struct sockaddr_in a;
        memset(&a, 0, sizeof(a));
        a.sin_family = AF_INET, a.sin_port = htons((unsigned short)port);
        memcpy(&a.sin_addr, h->h_addr_list[0], 4);
        int s = (int)socket(AF_INET, SOCK_STREAM, 0);
        if (connect(s, (struct sockaddr *)&a, sizeof(a)) != 0) {
            puts("The server doesn't answer, trying again...");
            closesock(s);
            for (int i = 0; i < 180; i++) nap(), now += 16;
            continue;
        }
        j.now = now;
        jam_connected(&j);
        uint32_t next = now + 4000;
        for (;;) {
            static uint8_t b[16384];
            fd_set rd;
            FD_ZERO(&rd);
            FD_SET(s, &rd);
            struct timeval tv = { 0, 0 };
            jam_tick(&j, now);
            if (j.outN) {
                int n = (int)send(s, (const char *)j.out, (int)j.outN, 0);
                if (n <= 0) break;
                memmove(j.out, j.out + n, j.outN - (uint32_t)n), j.outN -= (uint32_t)n;
            }
            if (select(s + 1, &rd, NULL, NULL, &tv) > 0) {
                int n = (int)recv(s, (char *)b, sizeof(b), 0);
                if (n <= 0 || !jam_rx(&j, b, (uint32_t)n)) break;
            }
            if (j.state == JAM_LIVE && now > next) {
                cook(&p, turn++);
                jam_presence(&j, 1, 0, turn & 1, 0);
                next = now + 3500;
            }
            nap();
            now += 16;
        }
        closesock(s);
        jam_disconnected(&j);
    }
    puts(j.err == JE_NOROOM ? "No room with that code" : j.err == JE_FULL ? "That room is full" : j.err == JE_LOCKED ? "That room is locked" : j.err == JE_KICKED ? "The host removed me" : j.err == JE_VERSION ? "Different PSP-FL version" : "The server said no");
    return 1;
}
