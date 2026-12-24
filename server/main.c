/* PSP-FL jam server.   jam_server [port]
   Every PSP and Vita connects out to this program, so the players never have to touch their routers.
   Nothing is written to disk: a room lives in memory and is gone 30 minutes after the last player. */
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "jam_server.h"
#include "../src/core/jam_proto.h"

#ifdef _WIN32
#define FD_SETSIZE 512
#include <winsock2.h>
#include <ws2tcpip.h>
typedef SOCKET Sock;
#define BAD INVALID_SOCKET
#define closesock closesocket
#define SFL 0
static uint32_t now_ms(void) { return (uint32_t)GetTickCount64(); }
static int blocked(void) { int e = WSAGetLastError(); return e == WSAEWOULDBLOCK || e == WSAEINTR; }
static void nonblock(Sock s) { u_long on = 1; ioctlsocket(s, FIONBIO, &on); }
unsigned int __stdcall rand_s(unsigned int *v);
static uint32_t rnd(void) { unsigned v = 0; rand_s(&v); return v; }
#else
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
typedef int Sock;
#define BAD (-1)
#define closesock close
#define SFL MSG_NOSIGNAL
static uint32_t now_ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (uint32_t)(t.tv_sec * 1000ull + (uint64_t)t.tv_nsec / 1000000); }
static int blocked(void) { return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR; }
static void nonblock(Sock s) { fcntl(s, F_SETFL, fcntl(s, F_GETFL, 0) | O_NONBLOCK); }
static uint32_t rnd(void)
{
    static FILE *f;
    uint32_t v = 0;
    if (!f) f = fopen("/dev/urandom", "rb");
    if (!f || fread(&v, 4, 1, f) != 1) v = (uint32_t)rand() ^ now_ms();
    return v;
}
#endif

#define PER_IP 8
#define TRIES 20 /* room codes one address may get wrong per minute */

static Sock s_s[JS_MAXC];
static uint32_t s_ip[JS_MAXC];
static struct { uint32_t ip, at; int n; } s_try[1024];

static int allowed(uint32_t ip, uint32_t now)
{
    int same = 0;
    for (int i = 0; i < JS_MAXC; i++) same += s_s[i] != BAD && s_ip[i] == ip;
    if (same >= PER_IP) return 0;
    /* look through a few places, so two addresses that share one can't wipe each other's count */
    unsigned h = (ip * 2654435761u) >> 22;
    int k = -1;
    for (unsigned i = 0; i < 16 && k < 0; i++)
        if (s_try[(h + i) & 1023].ip == ip) k = (int)((h + i) & 1023);
    for (unsigned i = 0; i < 16 && k < 0; i++) {
        unsigned q = (h + i) & 1023;
        if (!s_try[q].ip || now - s_try[q].at > 60000) k = (int)q, s_try[k].ip = ip, s_try[k].n = 0;
    }
    if (k < 0) return 0;
    if (!s_try[k].n || now - s_try[k].at > 60000) s_try[k].at = now, s_try[k].n = 0;
    return ++s_try[k].n <= TRIES;
}

static void drop(int c, uint32_t now)
{
    js_close(c, now);
    closesock(s_s[c]);
    s_s[c] = BAD;
}

int main(int argc, char **argv)
{
    int port = argc > 1 ? atoi(argv[1]) : JAM_PORT;
#ifdef _WIN32
    WSADATA w;
    WSAStartup(MAKEWORD(2, 2), &w);
#else
    signal(SIGPIPE, SIG_IGN);
#endif
    for (int i = 0; i < JS_MAXC; i++) s_s[i] = BAD;
    js_init(rnd);
    Sock ls = socket(AF_INET, SOCK_STREAM, 0);
    int one = 1;
#ifndef _WIN32
    setsockopt(ls, SOL_SOCKET, SO_REUSEADDR, (const char *)&one, sizeof(one));
#endif
    struct sockaddr_in a;
    memset(&a, 0, sizeof(a));
    a.sin_family = AF_INET, a.sin_port = htons((unsigned short)port), a.sin_addr.s_addr = htonl(INADDR_ANY);
    if (ls == BAD || bind(ls, (struct sockaddr *)&a, sizeof(a)) != 0 || listen(ls, 32) != 0) {
        printf("Can't open port %d - is the jam server already running?\n", port);
        return 1;
    }
    nonblock(ls);
    printf("PSP-FL jam server is running on port %d. Leave this window open.\n", port);
    fflush(stdout);
    static uint8_t buf[65536];
    int lastR = -1, lastP = -1;
    uint32_t lastPrint = 0;
    for (;;) {
        fd_set rd, wr;
        FD_ZERO(&rd);
        FD_ZERO(&wr);
        FD_SET(ls, &rd);
        Sock mx = ls;
        for (int i = 0; i < JS_MAXC; i++) {
            if (s_s[i] == BAD) continue;
            uint32_t n;
            js_out(i, &n);
            FD_SET(s_s[i], &rd);
            if (n) FD_SET(s_s[i], &wr);
            if (s_s[i] > mx) mx = s_s[i];
        }
        struct timeval tv = { 0, 20000 };
        int r = select((int)mx + 1, &rd, &wr, NULL, &tv);
        uint32_t now = now_ms();
        if (r > 0) {
            if (FD_ISSET(ls, &rd)) {
                struct sockaddr_in ca;
                socklen_t cl = sizeof(ca);
                Sock s = accept(ls, (struct sockaddr *)&ca, &cl);
                if (s != BAD) {
                    int c = -1;
#ifndef _WIN32
                    if (s < FD_SETSIZE)
#endif
                        if (allowed(ca.sin_addr.s_addr, now)) c = js_open(now);
                    if (c < 0) closesock(s);
                    else {
                        nonblock(s);
                        setsockopt(s, IPPROTO_TCP, TCP_NODELAY, (const char *)&one, sizeof(one));
                        /* a short queue: a friend's step must not wait behind a big sound */
                        int q = 32768;
                        setsockopt(s, SOL_SOCKET, SO_SNDBUF, (const char *)&q, sizeof(q));
                        s_s[c] = s, s_ip[c] = ca.sin_addr.s_addr;
                        js_set_ip(c, s_ip[c]);
                    }
                }
            }
            for (int i = 0; i < JS_MAXC; i++) {
                if (s_s[i] == BAD || !FD_ISSET(s_s[i], &rd)) continue;
                int n = (int)recv(s_s[i], (char *)buf, sizeof(buf), 0);
                if (n == 0 || (n < 0 && !blocked())) drop(i, now);
                else if (n > 0 && !js_dead(i) && !js_data(i, buf, (uint32_t)n, now)) drop(i, now);
            }
        }
        js_tick(now);
        for (int i = 0; i < JS_MAXC; i++) {
            if (s_s[i] == BAD) continue;
            uint32_t n;
            const uint8_t *o = js_out(i, &n);
            if (n) {
                int k = (int)send(s_s[i], (const char *)o, n > 65536 ? 65536 : (int)n, SFL);
                if (k > 0) js_sent(i, (uint32_t)k);
                else if (k < 0 && !blocked()) {
                    drop(i, now);
                    continue;
                }
                js_out(i, &n);
            }
            if (js_dead(i) && (!n || js_overdue(i, now))) drop(i, now);
        }
        if (now - lastPrint > 2000) {
            int rooms, players;
            uint32_t bytes;
            js_stats(&rooms, &players, &bytes);
            if (rooms != lastR || players != lastP) printf("%d room%s, %d player%s, %u KB of sounds\n", rooms, rooms == 1 ? "" : "s", players, players == 1 ? "" : "s", (unsigned)(bytes / 1024));
            fflush(stdout);
            lastR = rooms, lastP = players, lastPrint = now;
        }
    }
}
