#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <dirent.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/select.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#include "share.h"
#include "storage.h"
#include "plat.h"

#define MAXC 3
#define REQ_MAX 2048
#define CHUNK 16384
#define IDLE_US 15000000u  /* a phone that stops talking gives its place back */
#define WRONG_MAX 10       /* wrong codes before the page pauses */
#define PAUSE_US 60000000u

enum { C_FREE = 0, C_READ, C_SEND };

typedef struct {
    int fd, state;
    char req[REQ_MAX];
    int reqLen;
    char *mem;
    int memLen, memPos;
    FILE *f;
    uint32_t left, at;
} Client;

static int s_ls = -1;
static Client s_c[MAXC];
static unsigned s_files;
static char s_last[64];
static uint8_t s_buf[CHUNK];
static char s_code[SHARE_CODE + 1];
static int s_wrong, s_paused;
static uint32_t s_pause;

static void cl_close(Client *c)
{
    if (c->fd >= 0) close(c->fd);
    if (c->f) fclose(c->f);
    free(c->mem);
    memset(c, 0, sizeof(*c));
    c->fd = -1;
}

const char *share_code(void) { return s_code; }

/* A new code every time the window opens. */
static void new_code(void)
{
    static uint32_t seed;
    seed = (seed ^ plat_us()) * 2654435761u + 0x9E3779B9u;
    uint32_t v = seed ^ (seed >> 15);
    for (int i = 0; i < SHARE_CODE; i++, v /= 10) s_code[i] = (char)('0' + v % 10);
    s_code[SHARE_CODE] = 0;
    s_wrong = s_paused = 0;
}

int share_start(int port)
{
    share_stop();
    new_code();
    for (int i = 0; i < MAXC; i++) {
        memset(&s_c[i], 0, sizeof(s_c[i]));
        s_c[i].fd = -1;
    }
    s_ls = socket(PF_INET, SOCK_STREAM, 0);
    if (s_ls < 0) return -1;
    int one = 1;
    setsockopt(s_ls, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
    struct sockaddr_in a;
    memset(&a, 0, sizeof(a));
    a.sin_family = AF_INET;
    a.sin_port = htons((uint16_t)port);
    a.sin_addr.s_addr = htonl(INADDR_ANY);
    if (bind(s_ls, (struct sockaddr *)&a, sizeof(a)) < 0 || listen(s_ls, 4) < 0) {
        close(s_ls);
        s_ls = -1;
        return -2;
    }
    s_files = 0;
    s_last[0] = 0;
    return 0;
}

void share_stop(void)
{
    for (int i = 0; i < MAXC; i++)
        if (s_c[i].state != C_FREE) cl_close(&s_c[i]);
    if (s_ls >= 0) close(s_ls);
    s_ls = -1;
}

int share_running(void) { return s_ls >= 0; }
unsigned share_files_sent(void) { return s_files; }
const char *share_last(void) { return s_last; }

int share_busy(void)
{
    for (int i = 0; i < MAXC; i++)
        if (s_c[i].state == C_SEND) return 1;
    return 0;
}

static int safe_name(const char *n)
{
    if (!n[0] || n[0] == '.') return 0;
    for (const char *p = n; *p; p++)
        if (*p == '/' || *p == '\\' || *p == ':' || (unsigned char)*p < 32) return 0;
    return 1;
}

static void url_decode(char *s)
{
    char *o = s;
    for (; *s; s++) {
        if (*s == '%' && s[1] && s[2]) {
            char h[3] = { s[1], s[2], 0 };
            *o++ = (char)strtol(h, NULL, 16);
            s += 2;
        } else if (*s == '+') *o++ = ' ';
        else *o++ = *s;
    }
    *o = 0;
}

static void url_encode(const char *s, char *o, int n)
{
    static const char hx[] = "0123456789ABCDEF";
    int j = 0;
    for (; *s && j < n - 4; s++) {
        unsigned char c = (unsigned char)*s;
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.') o[j++] = (char)c;
        else o[j++] = '%', o[j++] = hx[c >> 4], o[j++] = hx[c & 15];
    }
    o[j] = 0;
}

static void html_escape(const char *s, char *o, int n)
{
    int j = 0;
    for (; *s && j < n - 7; s++) {
        if (*s == '<') memcpy(o + j, "&lt;", 4), j += 4;
        else if (*s == '>') memcpy(o + j, "&gt;", 4), j += 4;
        else if (*s == '&') memcpy(o + j, "&amp;", 5), j += 5;
        else if (*s == '"') memcpy(o + j, "&quot;", 6), j += 6;
        else o[j++] = *s;
    }
    o[j] = 0;
}

typedef struct {
    char *b;
    int n, cap;
} Buf;

static void put(Buf *b, const char *s)
{
    int l = (int)strlen(s);
    if (b->n + l + 1 > b->cap) {
        int nc = (b->cap ? b->cap * 2 : 8192);
        while (nc < b->n + l + 1) nc *= 2;
        char *nb = (char *)realloc(b->b, (size_t)nc);
        if (!nb) return;
        b->b = nb, b->cap = nc;
    }
    memcpy(b->b + b->n, s, (size_t)l + 1);
    b->n += l;
}

static int ent_cmp(const void *x, const void *y) { return strcasecmp((const char *)x, (const char *)y); }

static void list_section(Buf *b, const char *dir, const char *title, const char *ext, const char *icon)
{
    char full[160];
    storage_path(full, sizeof(full), dir);
    DIR *d = opendir(full);
    static char names[200][96];
    int n = 0;
    if (d) {
        struct dirent *e;
        while ((e = readdir(d)) && n < 200) {
            const char *dot = strrchr(e->d_name, '.');
            if (e->d_name[0] == '.' || !dot || strcasecmp(dot, ext)) continue;
            snprintf(names[n++], 96, "%s", e->d_name);
        }
        closedir(d);
    }
    qsort(names, (size_t)n, 96, ent_cmp);
    char line[512], esc[200], enc[200];
    snprintf(line, sizeof(line), "<div class=w><div class=t>%s <span>%d</span></div>", title, n);
    put(b, line);
    if (!n) put(b, "<p class=e>Nothing here yet</p>");
    for (int i = 0; i < n; i++) {
        char p[256];
        snprintf(p, sizeof(p), "%s/%s", full, names[i]);
        struct stat st;
        long kb = stat(p, &st) == 0 ? (long)(st.st_size / 1024) : 0;
        html_escape(names[i], esc, sizeof(esc));
        url_encode(names[i], enc, sizeof(enc));
        snprintf(line, sizeof(line), "<a class=r href=\"/%s/f/%s/%s\" download><b>%s</b>%s<i>%ld KB</i></a>", s_code, dir, enc, icon, esc, kb);
        put(b, line);
    }
    put(b, "</div>");
}

static const char *k_head =
            "<!DOCTYPE html><html><head><meta charset=utf-8><meta name=viewport content=\"width=device-width,initial-scale=1\">"
            "<title>PSP-FL</title><style>"
            "body{margin:0;background:#2b3236;font:15px/1.35 Verdana,Arial,sans-serif;color:#dfe6ea;padding:12px}"
            ".h{display:flex;align-items:center;gap:8px;margin:2px 0 12px}.h b{font-size:20px}.h small{color:#9aa6ad}"
            ".dot{width:14px;height:14px;border-radius:50%;background:#f7a445;box-shadow:inset -3px -3px 0 #c76f1c}"
            ".w{background:#3b454b;border:1px solid #1a1f22;margin:0 0 14px;box-shadow:2px 2px 0 #1a1f22}"
            ".t{background:linear-gradient(#56626a,#454f56);padding:6px 10px;font-weight:bold;border-bottom:1px solid #1a1f22}"
            ".t span{float:right;color:#f7a445}"
            ".r{display:flex;gap:10px;align-items:center;padding:12px 10px;color:#dfe6ea;text-decoration:none;border-bottom:1px solid #2a3236}"
            ".r:active{background:#55626a}.r b{color:#f7a445;font-size:12px;width:34px}.r i{margin-left:auto;color:#9aa6ad;font-style:normal;font-size:12px}"
            ".e{color:#9aa6ad;padding:4px 10px}.f{color:#7e8a92;font-size:12px}"
            "</style></head><body><div class=h><div class=dot></div><b>PSP-FL</b><small>";

static char *page(int *len)
{
    Buf b = { 0, 0, 0 };
    put(&b, k_head);
    put(&b, "tap a file to save it</small></div>");
    list_section(&b, "exports", "Exports (WAV)", ".wav", "WAV");
    list_section(&b, "projects", "Songs (.dsfl)", ".dsfl", "SONG");
    put(&b, "<p class=f>Your PSP shares these while the Share window is open. Close it on the PSP when you're done.</p></body></html>");
    *len = b.n;
    return b.b;
}

static char *ask_page(int *len, const char *why)
{
    Buf b = { 0, 0, 0 };
    put(&b, k_head);
    put(&b, "type the code from the PSP</small></div><form class=w action=\"/\" style=padding:14px><p style=margin-top:0>");
    put(&b, why);
    put(&b, "</p><input name=c inputmode=numeric autocomplete=off maxlength=4 autofocus style=\"font-size:26px;width:5em;text-align:center\"> "
            "<button style=\"font-size:20px;padding:6px 16px\">Open</button></form></body></html>");
    *len = b.n;
    return b.b;
}

static void respond_mem(Client *c, const char *status, const char *type, char *body, int bodyLen)
{
    char h[256];
    int hl = snprintf(h, sizeof(h), "HTTP/1.0 %s\r\nContent-Type: %s\r\nContent-Length: %d\r\nCache-Control: no-store\r\nConnection: close\r\n\r\n",
        status, type, bodyLen);
    c->mem = (char *)malloc((size_t)(hl + bodyLen));
    if (!c->mem) {
        cl_close(c);
        return;
    }
    memcpy(c->mem, h, (size_t)hl);
    if (bodyLen) memcpy(c->mem + hl, body, (size_t)bodyLen);
    c->memLen = hl + bodyLen;
    c->memPos = 0;
    c->state = C_SEND;
}

static void respond_file(Client *c, const char *dir, const char *name)
{
    char full[256];
    snprintf(full, sizeof(full), "%s/%s/%s", storage_root(), dir, name);
    FILE *f = fopen(full, "rb");
    if (!f) {
        respond_mem(c, "404 Not Found", "text/plain", "Not found", 9);
        return;
    }
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    char h[400];
    int hl = snprintf(h, sizeof(h),
        "HTTP/1.0 200 OK\r\nContent-Type: application/octet-stream\r\nContent-Length: %ld\r\n"
        "Content-Disposition: attachment; filename=\"%s\"\r\nConnection: close\r\n\r\n", sz, name);
    if (hl >= (int)sizeof(h)) hl = (int)sizeof(h) - 1;
    c->mem = (char *)malloc((size_t)hl);
    if (!c->mem) {
        fclose(f);
        cl_close(c);
        return;
    }
    memcpy(c->mem, h, (size_t)hl);
    c->memLen = hl;
    c->memPos = 0;
    c->f = f;
    c->left = (uint32_t)sz;
    c->state = C_SEND;
    s_files++;
    snprintf(s_last, sizeof(s_last), "%.60s", name);
}

static void handle_req(Client *c)
{
    char *sp = strchr(c->req, ' ');
    if (!sp || strncmp(c->req, "GET ", 4)) {
        respond_mem(c, "405 Method Not Allowed", "text/plain", "GET only", 8);
        return;
    }
    char path[512];
    char *end = strchr(sp + 1, ' ');
    int l = end ? (int)(end - sp - 1) : (int)strlen(sp + 1);
    if (l >= (int)sizeof(path)) l = sizeof(path) - 1;
    memcpy(path, sp + 1, (size_t)l);
    path[l] = 0;
    char *q = strchr(path, '?');
    if (q) *q++ = 0;
    if (s_paused && plat_us() - s_pause > PAUSE_US) s_paused = 0, s_wrong = 0;
    /* everything lives under /CODE/ : it's in the QR code, or typed in on the front page */
    int typed = !strcmp(path, "/") && q && !strncmp(q, "c=", 2);
    const char *got = typed ? q + 2 : path + 1;
    int digits = 0;
    while (got[digits] >= '0' && got[digits] <= '9') digits++;
    int right = !s_paused && digits == SHARE_CODE && !memcmp(got, s_code, SHARE_CODE) && (!got[digits] || got[digits] == '/' || typed);
    if (!right) {
        int tried = !s_paused && (typed || digits == SHARE_CODE);
        if (tried && ++s_wrong >= WRONG_MAX) s_paused = 1, s_pause = plat_us();
        if (typed || digits || !strcmp(path, "/")) {
            int n;
            char *b = ask_page(&n, s_paused ? "Too many wrong codes. Try again in a minute." : tried ? "That code isn't right. Look at the PSP's screen." : "It's on the PSP's screen, next to the QR code.");
            if (!b) cl_close(c);
            else respond_mem(c, "200 OK", "text/html; charset=utf-8", b, n);
            free(b);
            return;
        }
        respond_mem(c, "404 Not Found", "text/plain", "Not found", 9);
        return;
    }
    if (typed || !got[digits]) {
        char h[160];
        int hl = snprintf(h, sizeof(h), "HTTP/1.0 302 Found\r\nLocation: /%s/\r\nContent-Length: 0\r\nConnection: close\r\n\r\n", s_code);
        c->mem = (char *)malloc((size_t)hl);
        if (!c->mem) {
            cl_close(c);
            return;
        }
        memcpy(c->mem, h, (size_t)hl);
        c->memLen = hl, c->memPos = 0, c->state = C_SEND;
        return;
    }
    memmove(path, path + 1 + SHARE_CODE, strlen(path + 1 + SHARE_CODE) + 1);
    if (!strcmp(path, "/")) {
        int n;
        char *b = page(&n);
        if (!b) {
            cl_close(c);
            return;
        }
        respond_mem(c, "200 OK", "text/html; charset=utf-8", b, n);
        free(b);
        return;
    }
    const char *dir = NULL;
    if (!strncmp(path, "/f/exports/", 11)) dir = "exports";
    else if (!strncmp(path, "/f/projects/", 12)) dir = "projects";
    if (dir) {
        char *name = path + 3 + strlen(dir) + 1;
        url_decode(name);
        if (safe_name(name)) {
            respond_file(c, dir, name);
            return;
        }
    }
    respond_mem(c, "404 Not Found", "text/plain", "Not found", 9);
}

void share_poll(void)
{
    if (s_ls < 0) return;
    uint32_t now = plat_us();
    for (int i = 0; i < MAXC; i++)
        if (s_c[i].state != C_FREE && now - s_c[i].at > IDLE_US) cl_close(&s_c[i]);
    fd_set rd, wr;
    FD_ZERO(&rd);
    FD_ZERO(&wr);
    FD_SET(s_ls, &rd);
    int mx = s_ls;
    for (int i = 0; i < MAXC; i++) {
        Client *c = &s_c[i];
        if (c->state == C_READ) FD_SET(c->fd, &rd);
        else if (c->state == C_SEND) FD_SET(c->fd, &wr);
        else continue;
        if (c->fd > mx) mx = c->fd;
    }
    struct timeval tv = { 0, 0 };
    if (select(mx + 1, &rd, &wr, NULL, &tv) <= 0) return;
    if (FD_ISSET(s_ls, &rd)) {
        struct sockaddr_in ca;
        socklen_t cl = sizeof(ca);
        int fd = accept(s_ls, (struct sockaddr *)&ca, &cl);
        if (fd >= 0) {
            int slot = -1;
            for (int i = 0; i < MAXC && slot < 0; i++)
                if (s_c[i].state == C_FREE) slot = i;
            if (slot < 0) close(fd);
            else {
                memset(&s_c[slot], 0, sizeof(s_c[slot]));
                s_c[slot].fd = fd;
                s_c[slot].state = C_READ;
                s_c[slot].at = now;
            }
        }
    }
    for (int i = 0; i < MAXC; i++) {
        Client *c = &s_c[i];
        if (c->state == C_READ && FD_ISSET(c->fd, &rd)) {
            int r = (int)recv(c->fd, c->req + c->reqLen, (size_t)(REQ_MAX - 1 - c->reqLen), 0);
            if (r <= 0) {
                cl_close(c);
                continue;
            }
            c->reqLen += r;
            c->req[c->reqLen] = 0;
            if (strstr(c->req, "\r\n\r\n") || strstr(c->req, "\n\n")) handle_req(c);
            else if (c->reqLen >= REQ_MAX - 1) cl_close(c);
        } else if (c->state == C_SEND && FD_ISSET(c->fd, &wr)) {
            if (c->memPos < c->memLen) {
                int w = (int)send(c->fd, c->mem + c->memPos, (size_t)(c->memLen - c->memPos), 0);
                if (w <= 0) {
                    cl_close(c);
                    continue;
                }
                c->memPos += w, c->at = now;
                continue;
            }
            if (c->f && c->left) {
                size_t want = c->left < CHUNK ? c->left : CHUNK;
                size_t got = fread(s_buf, 1, want, c->f);
                if (!got) {
                    cl_close(c);
                    continue;
                }
                int w = (int)send(c->fd, s_buf, got, 0);
                if (w <= 0) {
                    cl_close(c);
                    continue;
                }
                if ((size_t)w < got) fseek(c->f, (long)w - (long)got, SEEK_CUR);
                c->left -= (uint32_t)w, c->at = now;
                continue;
            }
            cl_close(c);
        }
    }
}
