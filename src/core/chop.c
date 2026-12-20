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
    uint32_t nw = frames / CHOP_WIN;
    if (nw > CHOP_MAXW) nw = CHOP_MAXW;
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
        uint32_t prev = w >= 2 ? (e[w - 1] + e[w - 2]) / 2 : (w ? e[w - 1] : 0);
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

uint32_t chop_snap_zero(const int16_t *data, uint32_t frames, uint32_t pos, uint32_t radius)
{
    if (!data || frames < 2) return pos;
    if (pos >= frames) pos = frames - 1;
    uint32_t lo = pos > radius ? pos - radius : 1;
    uint32_t hi = pos + radius < frames ? pos + radius : frames - 1;
    if (lo > hi) return pos;
    uint32_t bestZero = pos, bestDist = radius + 1;
    uint32_t bestMin = pos;
    int bestAmp = abs(data[pos]);
    for (uint32_t i = lo; i <= hi; i++) {
        int a = data[i - 1], b = data[i];
        int amp = abs(b);
        if (amp < bestAmp) {
            bestAmp = amp;
            bestMin = i;
        }
        if ((a <= 0 && b >= 0) || (a >= 0 && b <= 0)) {
            uint32_t d = i > pos ? i - pos : pos - i;
            if (d < bestDist) {
                bestDist = d;
                bestZero = i;
            }
        }
    }
    return bestDist <= radius ? bestZero : bestMin;
}

int chop_insert(uint32_t *slices, int *n, int max, uint32_t pos, uint32_t totalFrames, uint32_t minGap)
{
    if (!slices || !n || *n < 1 || *n >= max || totalFrames <= minGap * 2) return -1;
    if (pos < minGap || pos + minGap > totalFrames) return -1;
    int at = *n;
    for (int i = 0; i < *n; i++) {
        uint32_t d = slices[i] > pos ? slices[i] - pos : pos - slices[i];
        if (d < minGap) return -1;
        if (slices[i] > pos) {
            at = i;
            break;
        }
    }
    for (int i = *n; i > at; i--) slices[i] = slices[i - 1];
    slices[at] = pos;
    (*n)++;
    return at;
}

int chop_split(uint32_t *slices, int *n, int max, int idx, uint32_t totalFrames, uint32_t minGap)
{
    if (!slices || !n || *n < 1 || *n >= max || idx < 0 || idx >= *n) return -1;
    uint32_t st = slices[idx];
    uint32_t en = idx + 1 < *n ? slices[idx + 1] : totalFrames;
    if (en <= st || en - st < minGap * 2) return -1;
    return chop_insert(slices, n, max, st + (en - st) / 2, totalFrames, minGap);
}

int chop_delete(uint32_t *slices, int *n, int idx)
{
    if (!slices || !n || *n <= 1 || idx <= 0 || idx >= *n) return 0;
    for (int i = idx; i < *n - 1; i++) slices[i] = slices[i + 1];
    slices[*n - 1] = 0;
    (*n)--;
    return 1;
}

int chop_move(uint32_t *slices, int n, int idx, int64_t delta, uint32_t totalFrames, uint32_t minGap)
{
    if (!slices || idx <= 0 || idx >= n || totalFrames <= minGap * 2) return 0;
    uint32_t lo = slices[idx - 1] + minGap;
    uint32_t next = idx + 1 < n ? slices[idx + 1] : totalFrames;
    if (next <= minGap) return 0;
    uint32_t hi = next - minGap;
    if (lo > hi) return 0;
    int64_t np = (int64_t)slices[idx] + delta;
    if (np < (int64_t)lo) np = (int64_t)lo;
    if (np > (int64_t)hi) np = (int64_t)hi;
    if ((uint32_t)np == slices[idx]) return 0;
    slices[idx] = (uint32_t)np;
    return 1;
}
