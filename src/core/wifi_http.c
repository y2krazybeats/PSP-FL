#include "wifi_http.h"
#include "plat.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <dirent.h>
#include <sys/stat.h>

#define MAX_CONNS 2
#define REQ_BUF_SZ 1024
#define SEND_BUF_SZ 4096
#define HTML_BUF_SZ 16384
#define MAX_EXPORTS 64

enum { CS_FREE = 0, CS_RECV, CS_SEND_MEM, CS_SEND_FILE };

typedef struct {
    int state;
    int fd;
    char req[REQ_BUF_SZ];
    int reqLen;
    char buf[SEND_BUF_SZ];
    int bufLen;
    int bufOff;
    const char *memPtr;
    int memLen;
    int memOff;
    FILE *fp;
    long fileSize;
    long fileSent;
    int isDownload;
    char fileName[48];
    int idleTicks;
} Conn;

typedef struct {
    char name[48];
    uint32_t size;
    int isMp3;
} ExportEnt;

static int s_listenFd = -1;
static char s_dir[256];
static char s_latest[64];
static int s_downloads;
static int s_fileCount;
static Conn s_conn[MAX_CONNS];
static char s_html[HTML_BUF_SZ];

static int is_audio_ext(const char *name, int *isMp3)
{
    const char *dot = strrchr(name, '.');
    if (!dot) return 0;
    if (!strcasecmp(dot, ".mp3")) {
        if (isMp3) *isMp3 = 1;
        return 1;
    }
    if (!strcasecmp(dot, ".wav")) {
        if (isMp3) *isMp3 = 0;
        return 1;
    }
    return 0;
}

static int hex_val(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static int url_decode_name(const char *src, char *dst, int dstLen)
{
    int o = 0;
    for (int i = 0; src[i] && src[i] != '?' && src[i] != ' '; i++) {
        unsigned char ch;
        if (src[i] == '%') {
            int hi = hex_val(src[i + 1]);
            int lo = hi >= 0 ? hex_val(src[i + 2]) : -1;
            if (hi < 0 || lo < 0) return 0;
            ch = (unsigned char)((hi << 4) | lo);
            i += 2;
        } else {
            ch = (unsigned char)src[i];
        }
        if (ch < 0x20 || ch == '/' || ch == '\\' || ch == '"') return 0;
        if (o + 1 >= dstLen) return 0;
        dst[o++] = (char)ch;
    }
    dst[o] = 0;
    if (o == 0 || dst[0] == '.' || strstr(dst, "..")) return 0;
    return is_audio_ext(dst, NULL);
}

static int scan_exports(const char *dir, ExportEnt *list, int max)
{
    DIR *d = opendir(dir);
    if (!d) return 0;
    int n = 0;
    struct dirent *e;
    while ((e = readdir(d)) && n < max) {
        int mp3 = 0;
        if (e->d_name[0] == '.' || !is_audio_ext(e->d_name, &mp3)) continue;
        char full[320];
        snprintf(full, sizeof(full), "%s/%s", dir, e->d_name);
        struct stat st;
        if (stat(full, &st) != 0 || !S_ISREG(st.st_mode)) continue;
        snprintf(list[n].name, sizeof(list[n].name), "%s", e->d_name);
        list[n].size = (uint32_t)st.st_size;
        list[n].isMp3 = mp3;
        n++;
    }
    closedir(d);
    for (int i = 1; i < n; i++) {
        for (int j = i; j > 0 && strcasecmp(list[j - 1].name, list[j].name) > 0; j--) {
            ExportEnt tmp = list[j];
            list[j] = list[j - 1];
            list[j - 1] = tmp;
        }
    }
    return n;
}

int wifi_http_count_exports(const char *exportsDir)
{
    ExportEnt list[MAX_EXPORTS];
    return scan_exports(exportsDir, list, MAX_EXPORTS);
}

static void fmt_size(uint32_t sz, char *out, int outLen)
{
    if (sz >= 1024u * 1024u) {
        uint32_t mb10 = (uint32_t)((uint64_t)sz * 10u / (1024u * 1024u));
        snprintf(out, (size_t)outLen, "%u.%u MB", (unsigned)(mb10 / 10u), (unsigned)(mb10 % 10u));
    } else {
        uint32_t kb = (sz + 512u) / 1024u;
        snprintf(out, (size_t)outLen, "%u KB", (unsigned)(kb ? kb : 1u));
    }
}

static void url_encode(const char *src, char *dst, int dstLen)
{
    static const char hex[] = "0123456789ABCDEF";
    int o = 0;
    for (; *src && o + 4 < dstLen; src++) {
        unsigned char c = (unsigned char)*src;
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
            c == '-' || c == '_' || c == '.' || c == '~') {
            dst[o++] = (char)c;
        } else {
            dst[o++] = '%';
            dst[o++] = hex[c >> 4];
            dst[o++] = hex[c & 15];
        }
    }
    dst[o] = 0;
}

static void html_escape(const char *src, char *dst, int dstLen)
{
    int o = 0;
    for (; *src && o + 6 < dstLen; src++) {
        if (*src == '&') { memcpy(dst + o, "&amp;", 5); o += 5; }
        else if (*src == '<') { memcpy(dst + o, "&lt;", 4); o += 4; }
        else if (*src == '>') { memcpy(dst + o, "&gt;", 4); o += 4; }
        else if (*src == '"') { memcpy(dst + o, "&quot;", 6); o += 6; }
        else dst[o++] = *src;
    }
    dst[o] = 0;
}

static int append_card(char *buf, int off, int cap, const ExportEnt *e, int isLatest)
{
    char enc[144], esc[128], sz[24];
    url_encode(e->name, enc, sizeof(enc));
    html_escape(e->name, esc, sizeof(esc));
    fmt_size(e->size, sz, sizeof(sz));
    int n = snprintf(buf + off, (size_t)(cap - off),
        "<div class=\"card%s\"><div class=\"row\">"
        "<span class=\"tag %s\">%s</span>"
        "<span class=\"name\">%s</span>"
        "<span class=\"sz\">%s</span>"
        "</div><audio controls preload=\"none\" src=\"/play/%s\"></audio>"
        "<a class=\"btn\" href=\"/dl/%s\">Download</a></div>",
        isLatest ? " latest" : "",
        e->isMp3 ? "mp3" : "wav",
        e->isMp3 ? "MP3" : "WAV",
        esc, sz, enc, enc);
    if (n < 0 || off + n >= cap) return cap - 1;
    return off + n;
}

static int build_index_response(void)
{
    static ExportEnt list[MAX_EXPORTS];
    int n = scan_exports(s_dir, list, MAX_EXPORTS);
    s_fileCount = n;

    static char body[HTML_BUF_SZ - 256];
    int o = 0, cap = (int)sizeof(body);
    o += snprintf(body + o, (size_t)(cap - o),
        "<!doctype html><html><head><meta charset=\"utf-8\">"
        "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">"
        "<title>PSP-FL Exports</title><style>"
        "body{margin:0;padding:16px;background:#1e2427;color:#dce2e6;font-family:system-ui,-apple-system,sans-serif;max-width:560px;margin:0 auto}"
        "h1{font-size:20px;margin:0 0 4px;color:#f7941d}p.sub{margin:0 0 16px;color:#9aa6ad;font-size:13px}"
        ".card{background:#343d43;border:1px solid #4a555c;border-radius:8px;padding:12px;margin-bottom:12px}"
        ".card.latest{border-color:#f7941d}"
        ".row{display:flex;align-items:center;gap:8px;margin-bottom:8px}"
        ".tag{font-size:11px;font-weight:700;padding:2px 6px;border-radius:4px;color:#1e2427}"
        ".tag.mp3{background:#f7941d}.tag.wav{background:#7dd34f}"
        ".name{flex:1;font-weight:600;word-break:break-all;font-size:14px}.sz{color:#aeb9c0;font-size:12px}"
        "audio{width:100%%;height:36px;margin-bottom:8px}"
        ".btn{display:block;text-align:center;background:#f7941d;color:#1e2427;text-decoration:none;font-weight:700;padding:9px;border-radius:6px;font-size:14px}"
        ".empty{background:#2a3237;padding:20px;border-radius:8px;text-align:center;color:#aeb9c0}"
        "</style></head><body><h1>PSP-FL Wi-Fi Share</h1>"
        "<p class=\"sub\">%d exported beat%s ready to download</p>",
        n, n == 1 ? "" : "s");

    if (n == 0) {
        o += snprintf(body + o, (size_t)(cap - o),
            "<div class=\"empty\">No exported MP3 or WAV files yet.<br>Use SELECT &gt; Export audio on your PSP first.</div>");
    } else {
        int latestIdx = -1;
        if (s_latest[0]) {
            for (int i = 0; i < n; i++)
                if (!strcasecmp(list[i].name, s_latest)) { latestIdx = i; break; }
        }
        if (latestIdx >= 0) o = append_card(body, o, cap - 32, &list[latestIdx], 1);
        for (int i = 0; i < n; i++) {
            if (i == latestIdx) continue;
            o = append_card(body, o, cap - 32, &list[i], 0);
        }
    }
    o += snprintf(body + o, (size_t)(cap - o), "</body></html>");

    int hlen = snprintf(s_html, sizeof(s_html),
        "HTTP/1.1 200 OK\r\n"
        "Content-Type: text/html; charset=utf-8\r\n"
        "Content-Length: %d\r\n"
        "Cache-Control: no-store\r\n"
        "Connection: close\r\n\r\n", o);
    if (hlen < 0 || hlen + o >= (int)sizeof(s_html)) return 0;
    memcpy(s_html + hlen, body, (size_t)o);
    return hlen + o;
}

static void conn_close(Conn *c)
{
    if (c->fp) {
        fclose(c->fp);
        c->fp = NULL;
    }
    if (c->fd >= 0) {
        plat_tcp_close(c->fd);
        c->fd = -1;
    }
    c->state = CS_FREE;
    c->fileName[0] = 0;
}

static void start_error(Conn *c, int code, const char *text)
{
    int n = snprintf(c->buf, sizeof(c->buf),
        "HTTP/1.1 %d %s\r\n"
        "Content-Type: text/plain\r\n"
        "Content-Length: %d\r\n"
        "Connection: close\r\n\r\n%s",
        code, text, (int)strlen(text), text);
    c->memPtr = c->buf;
    c->memLen = n > 0 ? n : 0;
    c->memOff = 0;
    c->state = CS_SEND_MEM;
}

static int html_in_use(const Conn *self)
{
    for (int i = 0; i < MAX_CONNS; i++)
        if (&s_conn[i] != self && s_conn[i].state == CS_SEND_MEM && s_conn[i].memPtr == s_html) return 1;
    return 0;
}

static void handle_request(Conn *c)
{
    char method[8], target[192];
    if (sscanf(c->req, "%7s %191s", method, target) != 2) {
        start_error(c, 400, "Bad Request");
        return;
    }
    if (strcmp(method, "GET") != 0) {
        start_error(c, 405, "Method Not Allowed");
        return;
    }
    if (!strcmp(target, "/") || !strcmp(target, "/index.html")) {
        if (html_in_use(c)) return;
        int total = build_index_response();
        if (total <= 0) {
            start_error(c, 500, "Internal Error");
            return;
        }
        c->memPtr = s_html;
        c->memLen = total;
        c->memOff = 0;
        c->state = CS_SEND_MEM;
        return;
    }

    int isDl = !strncmp(target, "/dl/", 4);
    int isPlay = !strncmp(target, "/play/", 6);
    if (!isDl && !isPlay) {
        start_error(c, 404, "Not Found");
        return;
    }

    char name[48];
    if (!url_decode_name(target + (isDl ? 4 : 6), name, sizeof(name))) {
        start_error(c, 400, "Invalid Filename");
        return;
    }

    char path[320];
    snprintf(path, sizeof(path), "%s/%s", s_dir, name);
    FILE *f = fopen(path, "rb");
    if (!f) {
        start_error(c, 404, "Not Found");
        return;
    }
    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        start_error(c, 500, "Read Error");
        return;
    }
    long sz = ftell(f);
    if (sz < 0 || fseek(f, 0, SEEK_SET) != 0) {
        fclose(f);
        start_error(c, 500, "Read Error");
        return;
    }

    int isMp3 = 0;
    is_audio_ext(name, &isMp3);
    const char *mime = isMp3 ? "audio/mpeg" : "audio/wav";
    int hlen;
    if (isDl) {
        hlen = snprintf(c->buf, sizeof(c->buf),
            "HTTP/1.1 200 OK\r\n"
            "Content-Type: %s\r\n"
            "Content-Disposition: attachment; filename=\"%s\"\r\n"
            "Content-Length: %ld\r\n"
            "Connection: close\r\n\r\n",
            mime, name, sz);
    } else {
        hlen = snprintf(c->buf, sizeof(c->buf),
            "HTTP/1.1 200 OK\r\n"
            "Content-Type: %s\r\n"
            "Content-Length: %ld\r\n"
            "Connection: close\r\n\r\n",
            mime, sz);
    }

    c->fp = f;
    c->fileSize = sz;
    c->fileSent = 0;
    c->bufLen = hlen > 0 ? hlen : 0;
    c->bufOff = 0;
    c->isDownload = isDl;
    snprintf(c->fileName, sizeof(c->fileName), "%s", name);
    c->state = CS_SEND_FILE;
}

int wifi_http_start(const char *exportsDir, const char *latestFile, uint16_t port)
{
    wifi_http_stop();
    snprintf(s_dir, sizeof(s_dir), "%s", exportsDir ? exportsDir : "");
    snprintf(s_latest, sizeof(s_latest), "%s", latestFile ? latestFile : "");
    s_downloads = 0;
    s_fileCount = wifi_http_count_exports(s_dir);
    for (int i = 0; i < MAX_CONNS; i++) {
        s_conn[i].state = CS_FREE;
        s_conn[i].fd = -1;
        s_conn[i].fp = NULL;
    }
    s_listenFd = plat_tcp_listen(port);
    return s_listenFd >= 0 ? 0 : -1;
}

void wifi_http_stop(void)
{
    for (int i = 0; i < MAX_CONNS; i++) conn_close(&s_conn[i]);
    if (s_listenFd >= 0) {
        plat_tcp_close(s_listenFd);
        s_listenFd = -1;
    }
}

void wifi_http_poll(void)
{
    if (s_listenFd < 0) return;

    for (int i = 0; i < MAX_CONNS; i++) {
        if (s_conn[i].state != CS_FREE) continue;
        int fd = plat_tcp_accept(s_listenFd);
        if (fd < 0) break;
        memset(&s_conn[i], 0, sizeof(s_conn[i]));
        s_conn[i].state = CS_RECV;
        s_conn[i].fd = fd;
    }

    for (int i = 0; i < MAX_CONNS; i++) {
        Conn *c = &s_conn[i];
        if (c->state == CS_FREE) continue;

        if (c->state == CS_RECV) {
            int r = plat_tcp_recv(c->fd, c->req + c->reqLen, REQ_BUF_SZ - 1 - c->reqLen);
            if (r < 0) {
                conn_close(c);
                continue;
            }
            if (r == 0) {
                if (strstr(c->req, "\r\n\r\n") || strstr(c->req, "\n\n")) {
                    handle_request(c);
                } else if (++c->idleTicks > 300) {
                    conn_close(c);
                }
                continue;
            }
            c->idleTicks = 0;
            c->reqLen += r;
            c->req[c->reqLen] = 0;
            if (strstr(c->req, "\r\n\r\n") || strstr(c->req, "\n\n") || c->reqLen >= REQ_BUF_SZ - 1) {
                handle_request(c);
            }
        }

        if (c->state == CS_SEND_MEM) {
            for (int step = 0; step < 8 && c->memOff < c->memLen; step++) {
                int w = plat_tcp_send(c->fd, c->memPtr + c->memOff, c->memLen - c->memOff);
                if (w < 0) { conn_close(c); break; }
                if (w == 0) break;
                c->memOff += w;
                c->idleTicks = 0;
            }
            if (c->state == CS_SEND_MEM && c->memOff >= c->memLen) conn_close(c);
        }

        if (c->state == CS_SEND_FILE) {
            for (int step = 0; step < 8 && c->state == CS_SEND_FILE; step++) {
                if (c->bufOff < c->bufLen) {
                    int w = plat_tcp_send(c->fd, c->buf + c->bufOff, c->bufLen - c->bufOff);
                    if (w < 0) { conn_close(c); break; }
                    if (w == 0) break;
                    c->bufOff += w;
                    c->idleTicks = 0;
                } else {
                    size_t nr = fread(c->buf, 1, sizeof(c->buf), c->fp);
                    if (nr == 0) {
                        if (c->isDownload && c->fileSent >= c->fileSize) s_downloads++;
                        conn_close(c);
                        break;
                    }
                    c->bufLen = (int)nr;
                    c->bufOff = 0;
                    c->fileSent += (long)nr;
                }
            }
        }
    }
}

void wifi_http_status(WifiHttpStatus *out)
{
    memset(out, 0, sizeof(*out));
    out->active = s_listenFd >= 0;
    out->fileCount = s_fileCount;
    out->downloads = s_downloads;
    for (int i = 0; i < MAX_CONNS; i++) {
        if (s_conn[i].state == CS_SEND_FILE && s_conn[i].fileSize > 0) {
            out->busy = 1;
            int pct = (int)((uint64_t)s_conn[i].fileSent * 100u / (uint64_t)s_conn[i].fileSize);
            if (pct > 100) pct = 100;
            out->progressPct = pct;
            snprintf(out->currentFile, sizeof(out->currentFile), "%s", s_conn[i].fileName);
            break;
        }
    }
}
