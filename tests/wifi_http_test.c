#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "plat.h"
#include "wifi_http.h"
#include "qrcodegen.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: " __VA_ARGS__); printf("\n"); fails++; } } while (0)

/* In-memory mock TCP backend for wifi_http */
static int s_listenOpen;
static int s_hasPending;
static char s_inBuf[1024];
static int s_inLen, s_inPos;
static char s_outBuf[65536];
static int s_outLen;
static int s_clientOpen;

int plat_tcp_listen(uint16_t port) { (void)port; s_listenOpen = 1; return 10; }
int plat_tcp_accept(int listenFd)
{
    (void)listenFd;
    if (!s_hasPending) return -1;
    s_hasPending = 0;
    s_clientOpen = 1;
    return 20;
}
int plat_tcp_recv(int fd, void *buf, int len)
{
    (void)fd;
    if (s_inPos >= s_inLen) return 0;
    int n = s_inLen - s_inPos;
    if (n > len) n = len;
    memcpy(buf, s_inBuf + s_inPos, (size_t)n);
    s_inPos += n;
    return n;
}
int plat_tcp_send(int fd, const void *buf, int len)
{
    (void)fd;
    int room = (int)sizeof(s_outBuf) - 1 - s_outLen;
    if (len > room) len = room;
    if (len > 0) {
        memcpy(s_outBuf + s_outLen, buf, (size_t)len);
        s_outLen += len;
        s_outBuf[s_outLen] = 0;
    }
    return len;
}
void plat_tcp_close(int fd)
{
    if (fd == 10) s_listenOpen = 0;
    if (fd == 20) s_clientOpen = 0;
}

static void run_req(const char *req)
{
    snprintf(s_inBuf, sizeof(s_inBuf), "%s", req);
    s_inLen = (int)strlen(s_inBuf);
    s_inPos = 0;
    s_outLen = 0;
    s_outBuf[0] = 0;
    s_hasPending = 1;
    for (int i = 0; i < 64 && (s_hasPending || s_clientOpen); i++) wifi_http_poll();
}

static void write_dummy(const char *path, const char *data, size_t n)
{
    FILE *f = fopen(path, "wb");
    if (!f) return;
    fwrite(data, 1, n, f);
    fclose(f);
}

int main(void)
{
    const char *dir = "wifi_test_exports";
    mkdir(dir, 0777);
    const char mp3Data[] = "\xFF\xFB\x90\x00MP3PAYLOAD12345";
    const char wavData[] = "RIFF\x24\x00\x00\x00WAVEfmt WAVPAYLOAD";
    write_dummy("wifi_test_exports/beat 1.mp3", mp3Data, sizeof(mp3Data) - 1);
    write_dummy("wifi_test_exports/loop.wav", wavData, sizeof(wavData) - 1);
    write_dummy("wifi_test_exports/ignore.dsfl", "SECRET", 6);

    CHECK(wifi_http_count_exports(dir) == 2, "expected 2 audio exports");
    CHECK(wifi_http_start(dir, "beat 1.mp3", WIFI_HTTP_PORT) == 0, "server start");

    /* 1. Index page */
    run_req("GET / HTTP/1.1\r\nHost: 192.168.1.42:8080\r\n\r\n");
    CHECK(strstr(s_outBuf, "HTTP/1.1 200 OK") != NULL, "index 200");
    CHECK(strstr(s_outBuf, "text/html") != NULL, "index html");
    CHECK(strstr(s_outBuf, "card latest") != NULL, "latest highlight");
    CHECK(strstr(s_outBuf, "/dl/beat%201.mp3") != NULL, "encoded mp3 link");
    CHECK(strstr(s_outBuf, "/dl/loop.wav") != NULL, "wav link");
    CHECK(strstr(s_outBuf, "ignore.dsfl") == NULL, "must not list .dsfl");

    /* 2. Download MP3 with space */
    run_req("GET /dl/beat%201.mp3 HTTP/1.1\r\nHost: test\r\n\r\n");
    CHECK(strstr(s_outBuf, "HTTP/1.1 200 OK") != NULL, "mp3 dl 200");
    CHECK(strstr(s_outBuf, "Content-Type: audio/mpeg") != NULL, "mp3 mime");
    CHECK(strstr(s_outBuf, "Content-Disposition: attachment; filename=\"beat 1.mp3\"") != NULL, "mp3 disposition");
    char *body = strstr(s_outBuf, "\r\n\r\n");
    CHECK(body && memcmp(body + 4, mp3Data, sizeof(mp3Data) - 1) == 0, "mp3 payload exact");
    WifiHttpStatus st;
    wifi_http_status(&st);
    CHECK(st.downloads == 1, "downloads == 1 (got %d)", st.downloads);

    /* 3. Inline play WAV */
    run_req("GET /play/loop.wav HTTP/1.1\r\nHost: test\r\n\r\n");
    CHECK(strstr(s_outBuf, "HTTP/1.1 200 OK") != NULL, "wav play 200");
    CHECK(strstr(s_outBuf, "Content-Type: audio/wav") != NULL, "wav mime");
    CHECK(strstr(s_outBuf, "Content-Disposition:") == NULL, "inline play has no attachment");
    body = strstr(s_outBuf, "\r\n\r\n");
    CHECK(body && memcmp(body + 4, wavData, sizeof(wavData) - 1) == 0, "wav payload exact");
    wifi_http_status(&st);
    CHECK(st.downloads == 1, "play does not increment downloads");

    /* 4. Security & error handling */
    run_req("GET /dl/../settings.txt HTTP/1.1\r\n\r\n");
    CHECK(strstr(s_outBuf, "HTTP/1.1 400") != NULL, "reject .. traversal");
    run_req("GET /dl/..%2Fsettings.txt HTTP/1.1\r\n\r\n");
    CHECK(strstr(s_outBuf, "HTTP/1.1 400") != NULL, "reject encoded traversal");
    run_req("GET /dl/ignore.dsfl HTTP/1.1\r\n\r\n");
    CHECK(strstr(s_outBuf, "HTTP/1.1 400") != NULL, "reject non-audio extension");
    run_req("GET /dl/missing.mp3 HTTP/1.1\r\n\r\n");
    CHECK(strstr(s_outBuf, "HTTP/1.1 404") != NULL, "missing file 404");
    run_req("POST / HTTP/1.1\r\n\r\n");
    CHECK(strstr(s_outBuf, "HTTP/1.1 405") != NULL, "reject POST");

    wifi_http_stop();
    CHECK(!s_listenOpen, "listen socket closed");

    /* 5. QR code generation check */
    uint8_t qr[qrcodegen_BUFFER_LEN_FOR_VERSION(6)];
    uint8_t tmp[qrcodegen_BUFFER_LEN_FOR_VERSION(6)];
    bool okQr = qrcodegen_encodeText("http://192.168.1.42:8080/", tmp, qr, qrcodegen_Ecc_LOW, 1, 6, qrcodegen_Mask_AUTO, true);
    CHECK(okQr, "QR encode ok");
    int qsz = qrcodegen_getSize(qr);
    CHECK(qsz >= 21 && qsz <= 33, "QR size reasonable (%d)", qsz);
    CHECK(qrcodegen_getModule(qr, 0, 0) && qrcodegen_getModule(qr, 6, 0) && qrcodegen_getModule(qr, 0, 6), "QR top-left finder");

    remove("wifi_test_exports/beat 1.mp3");
    remove("wifi_test_exports/loop.wav");
    remove("wifi_test_exports/ignore.dsfl");
    remove(dir);

    printf(fails ? "%d FAILED\n" : "wifi_http_test OK\n", fails);
    return fails != 0;
}
