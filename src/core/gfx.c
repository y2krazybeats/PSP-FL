#pragma GCC optimize("O3")
#include "gfx.h"
#include "theme.h"
#include "sinetab.h"
#include <string.h>
#include <stdint.h>
#if defined(__arm__) && defined(ARM9) && !defined(DSFL_SIM)
#if __has_include(<nds/ndstypes.h>)
#include <nds/ndstypes.h>
#endif
#pragma GCC target("arm")
#define HOT
#else
#define HOT
#endif

const FFont *F_SMALL = &FONT_SMALL;
const FFont *F_BODY = &FONT_BODY;
const FFont *F_TITLE = &FONT_TITLE;

static inline int clip(int *x, int *y, int *w, int *h)
{
    if (*x < 0) {
        *w += *x;
        *x = 0;
    }
    if (*y < 0) {
        *h += *y;
        *y = 0;
    }
    if (*x + *w > GW) *w = GW - *x;
    if (*y + *h > GH) *h = GH - *y;
    return *w > 0 && *h > 0;
}

#ifdef DSFL_SIM
extern void sim_text_clear(const Surf *s, int x, int y, int w, int h);
extern void sim_text_add(const Surf *s, int x, int y, int w, int h, const char *t);
extern void sim_obj_add(const Surf *s, int x, int y, int w, int h, const char *what);
#endif

static inline void fill32(uint32_t *q, int n2, uint32_t c2)
{
    while (n2 >= 8) {
        q[0] = c2, q[1] = c2, q[2] = c2, q[3] = c2, q[4] = c2, q[5] = c2, q[6] = c2, q[7] = c2;
        q += 8, n2 -= 8;
    }
    while (n2-- > 0) *q++ = c2;
}

HOT void gfx_fill(Surf *s, int x, int y, int w, int h, Col c)
{
#ifdef DSFL_SIM
    sim_text_clear(s, x, y, w, h);
#endif
    if (!clip(&x, &y, &w, &h)) return;
    uint32_t c2 = (uint32_t)c | ((uint32_t)c << 16);
    if (x == 0 && w == GW) {
        fill32((uint32_t *)(s->px + y * GW), w * h / 2, c2);
        return;
    }
    if (w == 1) {
        Col *p = s->px + y * GW + x;
        for (int j = 0; j < h; j++, p += GW) *p = c;
        return;
    }
    Col *row = s->px + y * GW + x;
    for (int j = 0; j < h; j++, row += GW) {
        Col *p = row;
        int n = w;
        if ((uintptr_t)p & 2) {
            *p++ = c;
            n--;
        }
        fill32((uint32_t *)p, n >> 1, c2);
        if (n & 1) p[n - 1] = c;
    }
}

void gfx_hline(Surf *s, int x, int y, int w, Col c) { gfx_fill(s, x, y, w, 1, c); }
void gfx_vline(Surf *s, int x, int y, int h, Col c) { gfx_fill(s, x, y, 1, h, c); }

void gfx_rect(Surf *s, int x, int y, int w, int h, Col c)
{
    gfx_hline(s, x, y, w, c);
    gfx_hline(s, x, y + h - 1, w, c);
    gfx_vline(s, x, y, h, c);
    gfx_vline(s, x + w - 1, y, h, c);
}

void gfx_round(Surf *s, int x, int y, int w, int h, Col c)
{
    if (w < 3 || h < 3) {
        gfx_fill(s, x, y, w, h, c);
        return;
    }
    gfx_fill(s, x + 1, y, w - 2, 1, c);
    gfx_fill(s, x, y + 1, w, h - 2, c);
    gfx_fill(s, x + 1, y + h - 1, w - 2, 1, c);
}

void gfx_round_rect(Surf *s, int x, int y, int w, int h, Col c)
{
    gfx_hline(s, x + 1, y, w - 2, c);
    gfx_hline(s, x + 1, y + h - 1, w - 2, c);
    gfx_vline(s, x, y + 1, h - 2, c);
    gfx_vline(s, x + w - 1, y + 1, h - 2, c);
}

Col gfx_mix(Col a, Col b, int a16)
{
    if (a16 <= 0) return a;
    if (a16 >= 16) return b;
    int ar = a & 31, ag = (a >> 5) & 31, ab = (a >> 10) & 31;
    int br = b & 31, bg = (b >> 5) & 31, bb = (b >> 10) & 31;
    int r = ar + (((br - ar) * a16) >> 4);
    int g = ag + (((bg - ag) * a16) >> 4);
    int bl = ab + (((bb - ab) * a16) >> 4);
    return (Col)(r | (g << 5) | (bl << 10) | 0x8000);
}

static inline Col mix_pre(Col a, int br, int bg, int bb, int a16)
{
    int ar = a & 31, ag = (a >> 5) & 31, ab = (a >> 10) & 31;
    return (Col)((ar + (((br - ar) * a16) >> 4)) | ((ag + (((bg - ag) * a16) >> 4)) << 5) | ((ab + (((bb - ab) * a16) >> 4)) << 10) |
                 0x8000);
}

void gfx_pixel_blend(Surf *s, int x, int y, Col c, int a16)
{
    if ((unsigned)x >= GW || (unsigned)y >= GH || a16 <= 0) return;
    Col *p = s->px + y * GW + x;
    *p = a16 >= 16 ? c : mix_pre(*p, c & 31, (c >> 5) & 31, (c >> 10) & 31, a16);
}

void gfx_blend(Surf *s, int x, int y, int w, int h, Col c, int a16)
{
    if (!clip(&x, &y, &w, &h)) return;
    int br = c & 31, bg = (c >> 5) & 31, bb = (c >> 10) & 31;
    for (int j = 0; j < h; j++) {
        Col *p = s->px + (y + j) * GW + x;
        for (int i = 0; i < w; i++) p[i] = mix_pre(p[i], br, bg, bb, a16);
    }
}

static const uint8_t k_bayer[4][4] = { { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 } };

HOT void gfx_grad(Surf *s, int x, int y, int w, int h, Col top, Col bot)
{
#ifdef DSFL_SIM
    sim_text_clear(s, x, y, w, h);
#endif
    if (h <= 0 || w <= 0) return;
    int tr = top & 31, tg = (top >> 5) & 31, tb = (top >> 10) & 31;
    int br = bot & 31, bg = (bot >> 5) & 31, bb = (bot >> 10) & 31;
    int x0 = x < 0 ? 0 : x, x1 = x + w > GW ? GW : x + w;
    if (x1 <= x0) return;
    int dither = w >= 120;
    for (int j = 0; j < h; j++) {
        int yy = y + j;
        if (yy < 0 || yy >= GH) continue;
        int t = h > 1 ? (j * 256) / (h - 1) : 0;

        int r16 = tr * 16 + (((br - tr) * 16 * t) >> 8), g16 = tg * 16 + (((bg - tg) * 16 * t) >> 8);
        int b16 = tb * 16 + (((bb - tb) * 16 * t) >> 8);
        Col pat[4];
        for (int k = 0; k < 4; k++) {
            int th = k_bayer[yy & 3][(x0 + k) & 3];
            int r = (r16 >> 4) + ((r16 & 15) > th), g = (g16 >> 4) + ((g16 & 15) > th), b = (b16 >> 4) + ((b16 & 15) > th);
            pat[k] = (Col)((r > 31 ? 31 : r) | (g > 31 ? 31 : g) << 5 | (b > 31 ? 31 : b) << 10 | (top & 0x8000));
        }
        Col *row = s->px + yy * GW;
        if (!dither) {
            gfx_fill(s, x0, yy, x1 - x0, 1, (Col)((r16 + 8) >> 4 | ((g16 + 8) >> 4) << 5 | ((b16 + 8) >> 4) << 10 | (top & 0x8000)));
            continue;
        }
        if (pat[0] == pat[1] && pat[1] == pat[2] && pat[2] == pat[3]) {
            gfx_fill(s, x0, yy, x1 - x0, 1, pat[0]);
            continue;
        }

        int xx = x0;
        if (xx & 1) row[xx] = pat[0], xx++;
        if (xx + 1 < x1) {
            int k = (xx - x0) & 3;
            uint32_t w0 = (uint32_t)pat[k] | (uint32_t)pat[(k + 1) & 3] << 16;
            uint32_t w1 = (uint32_t)pat[(k + 2) & 3] | (uint32_t)pat[(k + 3) & 3] << 16;
            uint32_t *q = (uint32_t *)(row + xx);
            int n2 = (x1 - xx) >> 1;
            for (int i = 0; i + 1 < n2; i += 2) q[i] = w0, q[i + 1] = w1;
            if (n2 & 1) q[n2 - 1] = w0;
            xx += n2 * 2;
        }
        if (xx < x1) row[xx] = pat[(xx - x0) & 3];
    }
}

static uint8_t s_cornerFill[7][7 * 7], s_cornerRing[7][7 * 7], s_cornerOk[7];
static void corner_tables(int r)
{
    if (s_cornerOk[r]) return;
    for (int j = 0; j < r; j++)
        for (int i = 0; i < r; i++) {
            int in = 0, ring = 0;
            for (int sy = 0; sy < 4; sy++)
                for (int sx = 0; sx < 4; sx++) {
                    float px = i + (sx + 0.5f) / 4 - r, py = j + (sy + 0.5f) / 4 - r;
                    float d2 = px * px + py * py;
                    if (d2 <= (float)(r * r)) in++;
                    if (d2 <= (float)(r * r) && d2 >= (float)((r - 1) * (r - 1))) ring++;
                }
            s_cornerFill[r][j * r + i] = (uint8_t)in;
            s_cornerRing[r][j * r + i] = (uint8_t)ring;
        }
    s_cornerOk[r] = 1;
}

static void corners(Surf *s, int x, int y, int w, int h, int r, Col c, const uint8_t *t)
{
    for (int j = 0; j < r; j++)
        for (int i = 0; i < r; i++) {
            int a = t[j * r + i];
            if (!a) continue;
            gfx_pixel_blend(s, x + i, y + j, c, a);
            gfx_pixel_blend(s, x + w - 1 - i, y + j, c, a);
            gfx_pixel_blend(s, x + i, y + h - 1 - j, c, a);
            gfx_pixel_blend(s, x + w - 1 - i, y + h - 1 - j, c, a);
        }
}

void gfx_round_aa(Surf *s, int x, int y, int w, int h, int r, Col c)
{
    if (r > 6) r = 6;
    if (r > w / 2) r = w / 2;
    if (r > h / 2) r = h / 2;
    if (r < 1) {
        gfx_fill(s, x, y, w, h, c);
        return;
    }
    corner_tables(r);
    gfx_fill(s, x + r, y, w - 2 * r, h, c);
    gfx_fill(s, x, y + r, r, h - 2 * r, c);
    gfx_fill(s, x + w - r, y + r, r, h - 2 * r, c);
    corners(s, x, y, w, h, r, c, s_cornerFill[r]);
}

void gfx_round_rect_aa(Surf *s, int x, int y, int w, int h, Col c)
{
    if (w < 5 || h < 5) {
        gfx_rect(s, x, y, w, h, c);
        return;
    }
    gfx_hline(s, x + 2, y, w - 4, c);
    gfx_hline(s, x + 2, y + h - 1, w - 4, c);
    gfx_vline(s, x, y + 2, h - 4, c);
    gfx_vline(s, x + w - 1, y + 2, h - 4, c);
    gfx_pixel_blend(s, x + 1, y + 1, c, 16);
    gfx_pixel_blend(s, x + w - 2, y + 1, c, 16);
    gfx_pixel_blend(s, x + 1, y + h - 2, c, 16);
    gfx_pixel_blend(s, x + w - 2, y + h - 2, c, 16);
}

static const FGlyph *glyph(const FFont *f, char ch)
{
    unsigned c = (unsigned char)ch;
    if (c < 32 || c > 126) c = '?';
    return &f->g[c - 32];
}

int gfx_text_w(const FFont *f, const char *t)
{
    int w = 0;
    for (; *t; t++) w += glyph(f, *t)->adv;
    return w;
}

static const uint8_t k_nibA[16] = { 0, 1, 2, 3, 4, 5, 6, 7, 9, 10, 11, 12, 13, 14, 15, 16 };

static int s_crisp;
void gfx_set_crisp(int on) { s_crisp = on; }
static Col (*s_textMap)(Col);
void gfx_set_text_map(Col (*map)(Col)) { s_textMap = map; }

typedef struct { uint8_t i, j, nib; } Ink;
typedef struct { const FFont *f; Ink *ink; uint16_t start[96], count[96]; } FontInk;
static FontInk s_ink[4];

static FontInk *font_ink(const FFont *f)
{
    for (int k = 0; k < 4; k++)
        if (s_ink[k].f == f) return &s_ink[k];
    FontInk *fi = NULL;
    for (int k = 0; k < 4 && !fi; k++)
        if (!s_ink[k].f) fi = &s_ink[k];
    if (!fi) return NULL;
    int total = 0;
    for (int c = 0; c < 95; c++) total += f->g[c].w * f->g[c].h;
    static Ink pool[4][8000];
    int slot = (int)(fi - s_ink);
    if (total > 8000) return NULL;
    fi->ink = pool[slot];
    int n = 0;
    for (int c = 0; c < 95; c++) {
        const FGlyph *g = &f->g[c];
        const uint8_t *bits = f->bits + g->off;
        fi->start[c] = (uint16_t)n;
        int b = 0;
        for (int j = 0; j < g->h; j++)
            for (int i = 0; i < g->w; i++, b++) {
                int nib = (bits[b >> 1] >> ((b & 1) * 4)) & 15;
                if (nib) fi->ink[n++] = (Ink){ (uint8_t)i, (uint8_t)j, (uint8_t)nib };
            }
        fi->count[c] = (uint16_t)(n - fi->start[c]);
    }
    fi->f = f;
    return fi;
}

static void draw_glyph(Surf *s, const FFont *f, const FGlyph *g, int x, int y, Col c)
{
    const uint8_t *bits = f->bits + g->off;
    int gx = x + g->x, gy = y + g->y, br = c & 31, bgc = (c >> 5) & 31, bb = (c >> 10) & 31;
    int inside = gx >= 0 && gy >= 0 && gx + g->w <= GW && gy + g->h <= GH;
    int n = 0;
    int thr = (f == &FONT_SMALL && g == glyph(f, '8')) ? 10 : 7;
    if (s_textMap && !s_crisp) {
        Col fm = s_textMap(c);
        int fr = fm & 31, fg = (fm >> 5) & 31, fb = (fm >> 10) & 31;
        for (int j = 0; j < g->h; j++)
            for (int i = 0; i < g->w; i++, n++) {
                int nib = (bits[n >> 1] >> ((n & 1) * 4)) & 15;
                int px = gx + i, py = gy + j;
                if (!nib || (unsigned)px >= GW || (unsigned)py >= GH) continue;
                Col *d = s->px + py * GW + px;
                *d = (Col)((nib == 15 ? fm : mix_pre(s_textMap(*d), fr, fg, fb, k_nibA[nib])) & 0x7FFF);
            }
        return;
    }
    FontInk *fi = inside ? font_ink(f) : NULL;
    if (fi) {
        int gi = (int)(g - f->g);
        const Ink *k = fi->ink + fi->start[gi], *e = k + fi->count[gi];
        Col *base = s->px + gy * GW + gx;
        if (s_crisp) {
            for (; k < e; k++)
                if (k->nib >= thr) base[k->j * GW + k->i] = c;
            return;
        }
        for (; k < e; k++) {
            Col *d = base + k->j * GW + k->i;
            *d = k->nib == 15 ? c : mix_pre(*d, br, bgc, bb, k_nibA[k->nib]);
        }
        return;
    }
    for (int j = 0; j < g->h; j++) {
        Col *row = s->px + (gy + j) * GW + gx;
        for (int i = 0; i < g->w; i++, n++) {
            int nib = (bits[n >> 1] >> ((n & 1) * 4)) & 15;
            if (!nib) continue;
            if (s_crisp) {
                if (nib < thr) continue;
                nib = 15;
            }
            if (inside) row[i] = nib == 15 ? c : mix_pre(row[i], br, bgc, bb, k_nibA[nib]);
            else gfx_pixel_blend(s, gx + i, gy + j, c, k_nibA[nib]);
        }
    }
}

int gfx_text(Surf *s, const FFont *f, int x, int y, const char *t, Col c)
{
#ifdef DSFL_SIM
    sim_text_add(s, x, y + 2, gfx_text_w(f, t), f->height - 3, t);
#endif
    int x0 = x;
    for (; *t; t++) {
        const FGlyph *g = glyph(f, *t);
        if (g->w) draw_glyph(s, f, g, x, y, c);
        x += g->adv;
    }
    return x - x0;
}

static void glyph_cols(const FFont *f, const FGlyph *g, int *c0, int *c1)
{
    const uint8_t *bits = f->bits + g->off;
    int lo = g->w, hi = 0, n = 0;
    for (int j = 0; j < g->h; j++)
        for (int i = 0; i < g->w; i++, n++)
            if (((bits[n >> 1] >> ((n & 1) * 4)) & 15) >= 4) {
                if (i < lo) lo = i;
                if (i + 1 > hi) hi = i + 1;
            }
    *c0 = lo;
    *c1 = hi;
}

static void ink_span(const FFont *f, const char *t, int *l, int *r)
{
    int pen = 0, lo = 1 << 20, hi = -(1 << 20);
    for (; *t; t++) {
        const FGlyph *g = glyph(f, *t);
        int c0, c1;
        glyph_cols(f, g, &c0, &c1);
        if (c1 > c0) {
            if (pen + g->x + c0 < lo) lo = pen + g->x + c0;
            if (pen + g->x + c1 > hi) hi = pen + g->x + c1;
        }
        pen += g->adv;
    }
    if (hi < lo) {
        lo = 0;
        hi = pen;
    }
    *l = lo;
    *r = hi;
}

void gfx_text_ink(const FFont *f, const char *t, int *l, int *r) { ink_span(f, t, l, r); }

void gfx_text_c(Surf *s, const FFont *f, int x, int w, int y, const char *t, Col c)
{
    int l, r;
    ink_span(f, t, &l, &r);
    gfx_text(s, f, x + (w - (r - l)) / 2 - l, y, t, c);
}

void gfx_text_r(Surf *s, const FFont *f, int xr, int y, const char *t, Col c)
{
    int l, r;
    ink_span(f, t, &l, &r);
    gfx_text(s, f, xr - r, y, t, c);
}

int gfx_text_fit(Surf *s, const FFont *f, int x, int y, int maxw, const char *t, Col c)
{
    if (gfx_text_w(f, t) <= maxw) return gfx_text(s, f, x, y, t, c);
#ifdef DSFL_SIM
    {
        extern void sim_log_cut(const char *t, int w, int maxw);
        sim_log_cut(t, gfx_text_w(f, t), maxw);
    }
#endif
    int dots = gfx_text_w(f, "..");
    int w = 0, x0 = x;
    for (; *t; t++) {
        const FGlyph *g = glyph(f, *t);
        if (w + g->adv + dots > maxw) break;
        if (g->w) draw_glyph(s, f, g, x, y, c);
        x += g->adv;
        w += g->adv;
    }
    x += gfx_text(s, f, x, y, "..", c);
    return x - x0;
}

static int cover(int px, int py, int cx4, int cy4, int r4in2, int r4out2)
{
    int n = 0;
    for (int sy = 0; sy < 4; sy++)
        for (int sx = 0; sx < 4; sx++) {
            int dx = px * 4 + sx * 1 + 0 - cx4 + 0, dy = py * 4 + sy - cy4;
            dx = dx * 2 + 1;
            dy = dy * 2 + 1;
            int d2 = dx * dx + dy * dy;
            if (d2 <= r4out2 && d2 >= r4in2) n++;
        }
    return n;
}

#define MASK_RMAX 16
static uint8_t *s_discMask[MASK_RMAX + 1], *s_ringMask[MASK_RMAX + 1];
static uint8_t s_maskBuf[2][MASK_RMAX + 1][(2 * MASK_RMAX + 3) * (2 * MASK_RMAX + 3)];

static const uint8_t *mask_for(int r, int ring)
{
    if (r < 0 || r > MASK_RMAX) return NULL;
    uint8_t **slot = ring ? &s_ringMask[r] : &s_discMask[r];
    if (*slot) return *slot;
    uint8_t *m = s_maskBuf[ring][r];
    int d = 2 * r + 3, cx4 = (r + 1) * 4 + 2, cy4 = cx4;
    int ro = (r * 4 + 2) * 2;
    ro *= ro;
    int ri = (r * 4 - 2) * 2;
    ri = ring ? ri * ri : -1;
    for (int y = 0; y < d; y++)
        for (int x = 0; x < d; x++) m[y * d + x] = (uint8_t)cover(x, y, cx4, cy4, ri, ro);
    *slot = m;
    return m;
}

static void draw_mask(Surf *s, int cx, int cy, int r, Col c, int ring)
{
    const uint8_t *m = mask_for(r, ring);
    if (!m) return;
    int d = 2 * r + 3, x0 = cx - r - 1, y0 = cy - r - 1;
    int br = c & 31, bg = (c >> 5) & 31, bb = (c >> 10) & 31;
    int inside = x0 >= 0 && y0 >= 0 && x0 + d <= GW && y0 + d <= GH;
    for (int y = 0; y < d; y++) {
        Col *row = s->px + (y0 + y) * GW + x0;
        for (int x = 0; x < d; x++) {
            int a = m[y * d + x];
            if (!a) continue;
            if (inside) row[x] = a >= 16 ? c : mix_pre(row[x], br, bg, bb, a);
            else gfx_pixel_blend(s, x0 + x, y0 + y, c, a);
        }
    }
}

void gfx_disc(Surf *s, int cx, int cy, int r, Col c) { draw_mask(s, cx, cy, r, c, 0); }
void gfx_ring(Surf *s, int cx, int cy, int r, Col c) { draw_mask(s, cx, cy, r, c, 1); }

void gfx_line(Surf *s, int x0, int y0, int x1, int y1, Col c)
{
    int dx = x1 - x0, dy = y1 - y0;
    int adx = dx < 0 ? -dx : dx, ady = dy < 0 ? -dy : dy;
    if (adx == 0 && ady == 0) {
        gfx_pixel_blend(s, x0, y0, c, 16);
        return;
    }
    if (adx >= ady) {
        if (x1 < x0) {
            int t = x0;
            x0 = x1;
            x1 = t;
            t = y0;
            y0 = y1;
            y1 = t;
            dy = -dy;
        }
        int grad = (dy * 256) / adx, y = y0 * 256 + 128;
        for (int x = x0; x <= x1; x++, y += grad) {
            int yi = y >> 8, fr = (y & 255) >> 4;
            gfx_pixel_blend(s, x, yi, c, 16 - fr);
            gfx_pixel_blend(s, x, yi + 1, c, fr);
        }
    } else {
        if (y1 < y0) {
            int t = x0;
            x0 = x1;
            x1 = t;
            t = y0;
            y0 = y1;
            y1 = t;
            dx = -dx;
        }
        int grad = (dx * 256) / ady, x = x0 * 256 + 128;
        for (int y = y0; y <= y1; y++, x += grad) {
            int xi = x >> 8, fr = (x & 255) >> 4;
            gfx_pixel_blend(s, xi, y, c, 16 - fr);
            gfx_pixel_blend(s, xi + 1, y, c, fr);
        }
    }
}

void gfx_tri(Surf *s, int x, int y, int w, int h, int dir, Col c)
{
    for (int i = 0; i < (dir < 2 ? w : h); i++) {
        if (dir == 0) {
            int hh = h - (2 * i * h) / (2 * w);
            gfx_vline(s, x + i, y + (h - hh) / 2, hh, c);
        } else if (dir == 1) {
            int hh = h - (2 * (w - 1 - i) * h) / (2 * w);
            gfx_vline(s, x + i, y + (h - hh) / 2, hh, c);
        } else if (dir == 2) {
            int ww = w - (2 * i * w) / (2 * h);
            gfx_hline(s, x + (w - ww) / 2, y + i, ww, c);
        } else {
            int ww = w - (2 * (h - 1 - i) * w) / (2 * h);
            gfx_hline(s, x + (w - ww) / 2, y + i, ww, c);
        }
    }
}

static void polar(int cx, int cy, int r16, int ang256, int *x, int *y)
{
    int sn = g_sine256[ang256 & 255], cs = g_sine256[(ang256 + 64) & 255];
    *x = cx * 16 + ((sn * r16) >> 15);
    *y = cy * 16 - ((cs * r16) >> 15);
}

void gfx_knob(Surf *s, int cx, int cy, int r, int val, int min, int max, int bipolar, int focus)
{
    if (max <= min) max = min + 1;
    int t = (val - min) * 192 / (max - min);
    int a0 = -96, aVal = -96 + t, aMid = 0;
    gfx_disc(s, cx, cy, r + 2, C_BORDER);
    gfx_disc(s, cx, cy, r, HEXC(0x3E484F));
    gfx_disc(s, cx, cy - 1, r - 2, HEXC(0x4B565E));
    int from = bipolar ? (aVal < aMid ? aVal : aMid) : a0, to = bipolar ? (aVal < aMid ? aMid : aVal) : aVal;
    for (int a = -96; a <= 96; a += 2) {
        int x, y;
        polar(cx, cy, (r + 2) * 16, a, &x, &y);
        int on = a >= from && a <= to;
        gfx_pixel_blend(s, (x + 8) >> 4, (y + 8) >> 4, on ? C_ACCENT : HEXC(0x2A3237), on ? 16 : 10);
    }
    int ex, ey;
    polar(cx, cy, (r - 1) * 16, aVal, &ex, &ey);
    gfx_line(s, cx, cy, (ex + 8) >> 4, (ey + 8) >> 4, C_TEXT);
    if (focus) gfx_ring(s, cx, cy, r + 4, C_ACCENT);
#ifdef DSFL_SIM
    int rr = focus ? r + 4 : r + 2;
    sim_obj_add(s, cx - rr, cy - rr, rr * 2 + 1, rr * 2 + 1, "(knob)");
#endif
}

void gfx_led(Surf *s, int cx, int cy, int on, Col onCol)
{
    gfx_disc(s, cx, cy, 4, C_BORDER);
    gfx_disc(s, cx, cy, 3, on ? onCol : HEXC(0x3A4247));
    if (on) gfx_disc(s, cx - 1, cy - 1, 1, gfx_mix(onCol, HEXC(0xFFFFFF), 8));
}

void gfx_meter(Surf *s, int x, int y, int w, int h, int pct)
{
    if (pct > 100) pct = 100;
    int fillH = pct * h / 100, g70 = h * 70 / 100, g90 = h * 90 / 100;
    gfx_fill(s, x, y, w, h - fillH, HEXC(0x161B1D));
    int a = fillH < g70 ? fillH : g70;
    gfx_fill(s, x, y + h - a, w, a, HEXC(0x6CC54A));
    if (fillH > g70) {
        int b = (fillH < g90 ? fillH : g90) - g70;
        gfx_fill(s, x, y + h - g70 - b, w, b, HEXC(0xE0C341));
    }
    if (fillH > g90) gfx_fill(s, x, y + h - fillH, w, fillH - g90, HEXC(0xE45B45));
}

int gfx_text_big(Surf *s, const FFont *f, int x, int y, const char *t, int scale, Col top, Col bot, Col outline, int shine)
{
    int h = f->height * scale, w = 0;
    for (const char *q = t; *q; q++) w += glyph(f, *q)->adv * scale;
    for (int pass = 0; pass < 2; pass++) {
        int cx = x;
        for (const char *q = t; *q; q++) {
            const FGlyph *gl = glyph(f, *q);
            const uint8_t *bits = f->bits + gl->off;
            int n = 0;
            for (int j = 0; j < gl->h; j++)
                for (int i = 0; i < gl->w; i++, n++) {
                    int nib = (bits[n >> 1] >> ((n & 1) * 4)) & 15;
                    if (!nib || (pass == 0 && nib < 6)) continue;
                    int px = cx + (gl->x + i) * scale, py = y + (gl->y + j) * scale;
                    if (pass == 0) {
                        gfx_fill(s, px - 1, py - 1, scale + 2, scale + 2, outline);
                        continue;
                    }
                    int rel = (py - y) * 16 / (h ? h : 1);
                    Col c = gfx_mix(top, bot, rel);
                    int d = (px - x) + (py - y) / 2 - shine;
                    if (d >= 0 && d < 10) c = gfx_mix(c, 0xFFFF, d < 5 ? 8 + d : 18 - d);
                    if (nib >= 14) gfx_fill(s, px, py, scale, scale, c);
                    else gfx_blend(s, px, py, scale, scale, c, k_nibA[nib]);
                }
            cx += gl->adv * scale;
        }
    }
    return w;
}

static const uint16_t k_tiny[11] = { 075557, 026227, 071747, 071717, 055711, 074717, 074757, 071111, 075757, 075717, 011244 };
int gfx_tiny(Surf *s, int x, int y, const char *t, Col c)
{
    int x0 = x;
    for (; *t; t++) {
        int k = *t >= '0' && *t <= '9' ? *t - '0' : *t == '/' ? 10 : -1;
        if (k >= 0)
            for (int j = 0; j < 5; j++)
                for (int i = 0; i < 3; i++)
                    if (k_tiny[k] >> (14 - (j * 3 + i)) & 1) gfx_pixel_blend(s, x + i, y + j, c, 16);
        x += 4;
    }
    return x - x0 - 1;
}
