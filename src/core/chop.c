#include "chop.h"
#include <stdlib.h>

int chop_even(uint32_t frames, int n, uint32_t *out)
{
    if (n < 1) n = 1;
    for (int i = 0; i < n; i++) out[i] = (uint32_t)((uint64_t)frames * (uint32_t)i / (uint32_t)n);
    return n;
}

#define CHOP_WIN 256
#define CHOP_MAXW 4096

int chop_detect(const int16_t *d, uint32_t frames, uint32_t rate, int max, uint32_t *out)
{
    if (max < 1) return 0;
    out[0] = 0;
    if (!d || frames < CHOP_WIN * 4) return 1;
    /* windows of at least 10 ms: shorter ones see a low note's own wobble as new hits */
    uint32_t wmin = rate / 100 > CHOP_WIN ? rate / 100 : CHOP_WIN;
    uint32_t nw = frames / wmin;
    if (nw > CHOP_MAXW) nw = CHOP_MAXW;
    if (nw < 4) return 1;
    uint32_t win = frames / nw;
    static uint32_t e[CHOP_MAXW];
    static int32_t flux[CHOP_MAXW];
    uint32_t peak = 1;
    for (uint32_t w = 0; w < nw; w++) {
        uint32_t s = 0;
        const int16_t *p = d + (uint64_t)w * win;
        for (uint32_t i = 0; i < win; i += 2) s += (uint32_t)abs(p[i]);
        e[w] = s / (win / 2);
        if (e[w] > peak) peak = e[w];
    }
    for (uint32_t w = 0; w < nw; w++) {
        /* a hit has to jump well above the loudest of the last ~30 ms, not just their average */
        uint32_t prev = 0, sum = 0, cnt = 0;
        for (uint32_t k = w >= 3 ? w - 3 : 0; k < w; k++) {
            sum += e[k], cnt++;
            if (e[k] > prev) prev = e[k];
        }
        /* between the recent average and the recent peak */
        if (cnt) prev = (prev + sum / cnt) / 2;
        int32_t r = (int32_t)e[w] - (int32_t)(prev + prev / 2);
        flux[w] = (e[w] > peak / 12 && r > (int32_t)(peak / 16)) ? r : 0;
    }
    uint32_t gap = (uint32_t)((uint64_t)rate * 70 / 1000 / win);
    if (gap < 1) gap = 1;
    int n = 1;
    while (n < max) {
        int32_t best = 0;
        uint32_t bw = 0;
        for (uint32_t w = 1; w < nw; w++)
            if (flux[w] > best) {
                best = flux[w];
                bw = w;
            }
        if (best <= 0) break;
        for (uint32_t k = bw > gap ? bw - gap : 0; k < bw + gap && k < nw; k++) flux[k] = 0;
        uint32_t pos = bw * win;
        if (pos < gap * win) continue;
        out[n++] = pos;
    }
    for (int i = 1; i < n; i++)
        for (int j = i; j > 0 && out[j] < out[j - 1]; j--) {
            uint32_t t = out[j];
            out[j] = out[j - 1];
            out[j - 1] = t;
        }
    for (int i = 1; i < n; i++) {
        uint32_t p = out[i], lo = p > win ? p - win : 0, bestp = p;
        int bestv = 1 << 20;
        for (uint32_t q = p; q > lo; q--) {
            int v = abs(d[q]);
            if (v < bestv) {
                bestv = v;
                bestp = q;
            }
            if (v < 64) break;
        }
        out[i] = bestp;
    }
    return n;
}
