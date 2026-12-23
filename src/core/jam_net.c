#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/time.h>
#include <sys/socket.h>
#include <sys/select.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include "jam_net.h"

#ifdef MSG_NOSIGNAL
#define SEND_FLAGS MSG_NOSIGNAL
#else
#define SEND_FLAGS 0
#endif
#ifndef TCP_NODELAY
#define TCP_NODELAY 1
#endif
#define CONNECT_MS 12000
#define QUIET_MS 15000

static int s_fd = -1, s_up;
static uint32_t s_t0;

void jnet_close(void)
{
    if (s_fd >= 0) close(s_fd);
    s_fd = -1, s_up = 0;
}

int jnet_open(const char *ip, int port, uint32_t now)
{
    jnet_close();
    struct sockaddr_in a;
    memset(&a, 0, sizeof(a));
    a.sin_family = AF_INET;
    a.sin_port = htons((uint16_t)port);
    a.sin_addr.s_addr = inet_addr(ip);
    if (a.sin_addr.s_addr == 0xFFFFFFFFu || !a.sin_addr.s_addr) return -1;
    s_fd = socket(PF_INET, SOCK_STREAM, 0);
    if (s_fd < 0) return -1;
    int one = 1;
    setsockopt(s_fd, IPPROTO_TCP, TCP_NODELAY, (const char *)&one, sizeof(one));
    fcntl(s_fd, F_SETFL, fcntl(s_fd, F_GETFL, 0) | O_NONBLOCK);
    /* returns "in progress"; jnet_poll sees when it's really up */
    connect(s_fd, (struct sockaddr *)&a, sizeof(a));
    s_t0 = now;
    return 0;
}

static int again(void) { return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR; }

int jnet_poll(Jam *j, uint32_t now)
{
    static uint8_t b[8192];
    if (s_fd < 0) return -1;
    j->now = now;
    for (int round = 0; round < 6; round++) {
        fd_set rd, wr;
        FD_ZERO(&rd);
        FD_ZERO(&wr);
        FD_SET(s_fd, &rd);
        if (!s_up || j->outN) FD_SET(s_fd, &wr);
        struct timeval tv = { 0, 0 };
        int r = select(s_fd + 1, &rd, &wr, NULL, &tv), did = 0;
        if (!s_up) {
            if (r <= 0 || !FD_ISSET(s_fd, &wr)) {
                if (now - s_t0 < CONNECT_MS) return 0;
                jnet_close();
                return -1;
            }
            int e = 0;
            socklen_t l = sizeof(e);
            if (getsockopt(s_fd, SOL_SOCKET, SO_ERROR, (char *)&e, &l) == 0 && e) {
                jnet_close();
                return -1;
            }
            s_up = 1;
            jam_connected(j);
            continue;
        }
        if (r > 0 && FD_ISSET(s_fd, &rd)) {
            int n = (int)recv(s_fd, b, sizeof(b), 0);
            if (n == 0 || (n < 0 && !again()) || (n > 0 && !jam_rx(j, b, (uint32_t)n))) {
                jnet_close();
                return -1;
            }
            did = n > 0;
        }
        if (r > 0 && j->outN && FD_ISSET(s_fd, &wr)) {
            uint32_t want = j->outN > 4096 ? 4096 : j->outN;
            int n = (int)send(s_fd, j->out, want, SEND_FLAGS);
            if (n < 0 && !again()) {
                jnet_close();
                return -1;
            }
            if (n > 0) memmove(j->out, j->out + n, j->outN - (uint32_t)n), j->outN -= (uint32_t)n, did = 1;
        }
        if (!did) break;
    }
    if (now - j->lastRx > QUIET_MS) {
        jnet_close();
        return -1;
    }
    return 1;
}
