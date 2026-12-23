#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "pfl.h"

#ifdef PFL_AUDIT
typedef struct {
    int x, y, w, h, obj;
    char t[40];
} ABox;
static ABox s_box[900];
static int s_nbox;
static char s_ov[64][120], s_cut[64][120], s_cen[400][96], s_place[64][120];
static int s_nov, s_ncut, s_ncen, s_nplace;
typedef struct {
    int16_t x, y, w, h;
    char t[24];
} AFrame;
static AFrame s_fr[1500];
static int s_nfr;
/* Panels: anything (text or part) whose centre sits inside a panel must keep clear of the panel's
   edges - text by 3 px, parts by 2 px - so nothing ever crowds or touches a frame. */
static AFrame s_pan[120];
static int s_npan;

void audit_frame(void) { s_nbox = s_nov = s_ncut = s_ncen = s_nfr = s_nplace = s_npan = 0; }

void audit_panel(int x, int y, int w, int h, const char *what)
{
    if (w <= 0 || h <= 0 || s_npan >= 120) return;
    AFrame *f = &s_pan[s_npan++];
    f->x = (int16_t)x, f->y = (int16_t)y, f->w = (int16_t)w, f->h = (int16_t)h;
    snprintf(f->t, sizeof(f->t), "%s", what);
}

static void panel_check(void)
{
    for (int i = 0; i < s_nbox; i++) {
        ABox *b = &s_box[i];
        int cx = b->x + b->w / 2, cy = b->y + b->h / 2, best = -1;
        for (int k = 0; k < s_npan; k++) {
            AFrame *f = &s_pan[k];
            if (cx < f->x || cx >= f->x + f->w || cy < f->y || cy >= f->y + f->h) continue;
            if (best < 0 || f->w * f->h < s_pan[best].w * s_pan[best].h) best = k;
        }
        if (best < 0) continue;
        AFrame *f = &s_pan[best];
        int need = b->obj ? 2 : 3;
        int l = b->x - f->x, t = b->y - f->y, r = f->x + f->w - (b->x + b->w), bt = f->y + f->h - (b->y + b->h);
        if ((l < need || t < need || r < need || bt < need) && s_nplace < 64)
            snprintf(s_place[s_nplace++], 120, "too close to %s edge: %s (left %d top %d right %d bottom %d)", f->t, b->t, l, t, r, bt);
    }
}

void audit_line(int x, int y, int w, int h, const char *what)
{
    if (w <= 0 || h <= 0 || s_nfr >= 1500) return;
    AFrame *f = &s_fr[s_nfr++];
    f->x = (int16_t)x, f->y = (int16_t)y, f->w = (int16_t)w, f->h = (int16_t)h;
    snprintf(f->t, sizeof(f->t), "%s", what);
}
void audit_border(int x, int y, int w, int h, int round, const char *what)
{
    int r = round ? 1 : 0;
    audit_line(x + r, y, w - 2 * r, 1, what);
    audit_line(x + r, y + h - 1, w - 2 * r, 1, what);
    audit_line(x, y + r, 1, h - 2 * r, what);
    audit_line(x + w - 1, y + r, 1, h - 2 * r, what);
}
void audit_inside(int x, int y, int w, int h, int px, int py, int pw, int ph, int centreV, const char *what)
{
    int ch = centreV & 2;
    centreV &= 1;
    int l = x - px, t = y - py, r = px + pw - (x + w), b = py + ph - (y + h);
    if ((l < 1 || t < 1 || r < 1 || b < 1 || (centreV && abs(t - b) > 1) || (ch && abs(l - r) > 1)) && s_nplace < 64)
        snprintf(s_place[s_nplace++], 120, "%s: margins left %d top %d right %d bottom %d", what, l, t, r, b);
}

static void add(int x, int y, int w, int h, const char *t, int obj)
{
    if (w <= 0 || h <= 0) return;
    if (!obj && (x < 0 || y < 0 || x + w > GW || y + h > GH) && s_ncut < 64)
        snprintf(s_cut[s_ncut++], 120, "off screen|%s %d,%d %dx%d", t, x, y, w, h);
    for (int i = 0; i < s_nbox; i++) {
        ABox *b = &s_box[i];
        if (b->obj && obj) continue;
        if (!obj && !b->obj && !strcmp(b->t, t) && b->x == x && b->y == y) continue;
        int g = (b->obj || obj) ? 1 : 0;
        if (x - g < b->x + b->w && b->x - g < x + w && y - g < b->y + b->h && b->y - g < y + h && s_nov < 64)
            snprintf(s_ov[s_nov++], 120, "%s %d,%d %dx%d | %s %d,%d %dx%d", b->t, b->x, b->y, b->w, b->h, t, x, y, w, h);
    }
    if (s_nbox < 900) {
        ABox *b = &s_box[s_nbox++];
        b->x = x, b->y = y, b->w = w, b->h = h, b->obj = obj;
        snprintf(b->t, sizeof(b->t), "%s", t);
    }
}
void audit_obj(int x, int y, int w, int h, const char *what) { add(x, y, w, h, what, 1); }
void audit_overlay(int x, int y, int w, int h)
{
    int j = 0;
    for (int i = 0; i < s_nbox; i++) {
        ABox *b = &s_box[i];
        int hit = x - 2 < b->x + b->w && b->x < x + w + 2 && y - 2 < b->y + b->h && b->y < y + h + 2;
        if (!hit) s_box[j++] = *b;
    }
    s_nbox = j;
    int k = 0;
    for (int i = 0; i < s_ncen; i++) {
        int bx, by, bw, bh;
        if (sscanf(s_cen[i], "%d %d %d %d", &bx, &by, &bw, &bh) == 4 && x < bx + bw && bx < x + w && y < by + bh && by < y + h) continue;
        memcpy(s_cen[k++], s_cen[i], 96);
    }
    s_ncen = k;
    k = 0;
    for (int i = 0; i < s_nfr; i++) {
        AFrame *f = &s_fr[i];
        if (x - 1 < f->x + f->w && f->x < x + w + 1 && y - 1 < f->y + f->h && f->y < y + h + 1) continue;
        s_fr[k++] = *f;
    }
    s_nfr = k;
    k = 0;
    for (int i = 0; i < s_npan; i++) {
        AFrame *f = &s_pan[i];
        if (x < f->x + f->w && f->x < x + w && y < f->y + f->h && f->y < y + h) continue;
        s_pan[k++] = s_pan[i];
    }
    s_npan = k;
}
static void cut(const char *t, int w, int maxw)
{
    if (s_ncut < 64) snprintf(s_cut[s_ncut++], 120, "%d>%d|%s", w, maxw, t);
}
static void centre(int x, int y, int w, int h, const char *t)
{
    if (s_ncen < 400) snprintf(s_cen[s_ncen++], 96, "%d %d %d %d %s", x, y, w, h, t);
}
void audit_shot(const char *name)
{
    panel_check();
    char p[200];
    const char *dir = getenv("PSPFL_SHOTS") ? getenv("PSPFL_SHOTS") : "shots";
    snprintf(p, sizeof(p), "%s/overlap.txt", dir);
    FILE *f = fopen(p, "a");
    if (f) {
        for (int i = 0; i < s_nov; i++) fprintf(f, "%s|%s\n", name, s_ov[i]);
        fclose(f);
    }
    snprintf(p, sizeof(p), "%s/cut.txt", dir);
    f = fopen(p, "a");
    if (f) {
        for (int i = 0; i < s_ncut; i++) fprintf(f, "%s|%s\n", name, s_cut[i]);
        fclose(f);
    }
    snprintf(p, sizeof(p), "%s/place.txt", dir);
    f = fopen(p, "a");
    if (f) {
        for (int i = 0; i < s_nplace; i++) fprintf(f, "%s|%s\n", name, s_place[i]);
        fclose(f);
    }
    snprintf(p, sizeof(p), "%s/%s.frames.txt", dir, name);
    f = fopen(p, "w");
    if (f) {
        for (int i = 0; i < s_nfr; i++) fprintf(f, "%d %d %d %d %s\n", s_fr[i].x, s_fr[i].y, s_fr[i].w, s_fr[i].h, s_fr[i].t);
        fclose(f);
    }
    snprintf(p, sizeof(p), "%s/%s.centre.txt", dir, name);
    f = fopen(p, "w");
    if (f) {
        for (int i = 0; i < s_ncen; i++) fprintf(f, "%s\n", s_cen[i]);
        fclose(f);
    }
}
#else
void audit_frame(void) {}
void audit_obj(int x, int y, int w, int h, const char *what) { (void)x, (void)y, (void)w, (void)h, (void)what; }
void audit_overlay(int x, int y, int w, int h) { (void)x, (void)y, (void)w, (void)h; }
void audit_shot(const char *name) { (void)name; }
void audit_line(int x, int y, int w, int h, const char *what) { (void)x, (void)y, (void)w, (void)h, (void)what; }
void audit_border(int x, int y, int w, int h, int round, const char *what) { (void)x, (void)y, (void)w, (void)h, (void)round, (void)what; }
void audit_panel(int x, int y, int w, int h, const char *what) { (void)x, (void)y, (void)w, (void)h, (void)what; }
void audit_inside(int x, int y, int w, int h, int px, int py, int pw, int ph, int centreV, const char *what)
{
    (void)x, (void)y, (void)w, (void)h, (void)px, (void)py, (void)pw, (void)ph, (void)centreV, (void)what;
}
#define add(x, y, w, h, t, o) ((void)0)
#define cut(t, w, m) ((void)0)
#define centre(x, y, w, h, t) ((void)0)
#endif

#define C_BADGE HEXC(0x56636A)
#include "glyph_masks.h"

static int is_glyph(char c) { return c == 0x05 || c == 0x06 || (c >= 0x0E && c <= 0x13) || (c >= 0x18 && c <= 0x1F); }

static int glyph_w(char c)
{
    if (c == 0x1C) return gfx_text_w(F_SMALL, "SELECT") + 6;
    if (c == 0x1D) return gfx_text_w(F_SMALL, "START") + 6;
    return 11;
}

static void glyph_box(Surf *s, int x, int y, const char *t)
{
    int w = gfx_text_w(F_SMALL, t) + 6;
    gfx_round_aa(s, x, y, w, 11, 3, C_BADGE);
    gfx_text(s, F_SMALL, x + 3, y, t, HEXC(0xE6EBEE)); /* letters centred in the badge: 2 px above and below */
}

/* a key badge of a fixed width (so L, R and START line up as equal boxes), text centred by ink */
int ui_key_badge_w(void) { return gfx_text_w(F_SMALL, "START") + 6; }
void ui_key_badge(Surf *s, int x, int y, int w, const char *t)
{
    gfx_round_aa(s, x, y, w, 11, 3, C_BADGE);
    int l, r;
    ui_ink(F_SMALL, t, &l, &r);
    gfx_text(s, F_SMALL, x + (w - (r - l)) / 2 - l, y, t, HEXC(0xE6EBEE)); /* letters: 2 px gap above and below */
    audit_obj(x, y, w, 11, "(key badge)");
}

static void blit_mask(Surf *s, int x, int y, const uint8_t *m, Col c)
{
    for (int j = 0; j < 11; j++)
        for (int i = 0; i < 11; i++)
            if (m[j * 11 + i]) gfx_pixel_blend(s, x + i, y + j, c, m[j * 11 + i]);
}

void ui_btn_glyph(Surf *s, int x, int y, int b)
{
    switch (b) {
    case 0x0E: blit_mask(s, x, y, gm_badge, C_BADGE); blit_mask(s, x, y, gm_cross, HEXC(0x9CC0F5)); break;
    case 0x0F: blit_mask(s, x, y, gm_badge, C_BADGE); blit_mask(s, x, y, gm_circle, HEXC(0xF29292)); break;
    case 0x10: blit_mask(s, x, y, gm_badge, C_BADGE); blit_mask(s, x, y, gm_tri, HEXC(0x86DDB8)); break;
    case 0x11: blit_mask(s, x, y, gm_badge, C_BADGE); blit_mask(s, x, y, gm_square, HEXC(0xEBA4D6)); break;
    case 0x12: glyph_box(s, x, y, "L"); break;
    case 0x13: glyph_box(s, x, y, "R"); break;
    case 0x05: case 0x18: case 0x19: case 0x1A: case 0x1B: case 0x1E: case 0x1F: {
        Col dim = HEXC(0x7F8C93), lit = HEXC(0xE6EBEE);
        int up = b == 0x05 || b == 0x18 || b == 0x1E, dn = b == 0x05 || b == 0x19 || b == 0x1E;
        int lf = b == 0x05 || b == 0x1A || b == 0x1F, rt = b == 0x05 || b == 0x1B || b == 0x1F;
        blit_mask(s, x, y, gm_badge, C_BADGE);
        blit_mask(s, x, y, gm_pad_h, dim);
        blit_mask(s, x, y, gm_pad_v, dim);
        if (up) blit_mask(s, x, y, gm_arm_up, lit);
        if (dn) blit_mask(s, x, y, gm_arm_dn, lit);
        if (lf) blit_mask(s, x, y, gm_arm_lf, lit);
        if (rt) blit_mask(s, x, y, gm_arm_rt, lit);
        break;
    }
    case 0x06:
        blit_mask(s, x, y, gm_badge, C_BADGE);
        blit_mask(s, x, y, gm_stick_ring, HEXC(0x8A979E));
        blit_mask(s, x, y, gm_stick_nub, HEXC(0xE6EBEE));
        break;
    case 0x1C: glyph_box(s, x, y, "SELECT"); break;
    case 0x1D: glyph_box(s, x, y, "START"); break;
    }
}

static int glyph_adv(const char *q) { return glyph_w(*q) + ((q[1] && q[1] != '+' && !is_glyph(q[1])) ? 3 : 1); }

int ui_tw(const FFont *f, const char *t)
{
    int w = 0;
    char one[2] = { 0, 0 };
    for (; *t; t++) {
        if (is_glyph(*t)) w += glyph_adv(t);
        else {
            one[0] = *t;
            w += gfx_text_w(f, one);
        }
    }
    return w;
}

static int has_glyph(const char *t)
{
    for (; *t; t++)
        if (is_glyph(*t)) return 1;
    return 0;
}

static void cap_rows(const FFont *f, int *top, int *h);
static int s_boxY = -1, s_boxH;
static int draw_run(Surf *s, const FFont *f, int x, int y, int maxw, const char *t, Col c)
{
    if (!t[0]) return 0;
    int w = ui_tw(f, t);
    if (w > maxw) cut(t, w, maxw);
    add(x, y + 2, w > maxw ? maxw : w, f->height - 4, t, 0);
    if (!has_glyph(t)) return gfx_text_fit(s, f, x, y, maxw, t, c);
    char run[96];
    int n = 0, x0 = x;
    for (const char *q = t;; q++) {
        if (!*q || is_glyph(*q)) {
            run[n] = 0;
            if (n) x += gfx_text_fit(s, f, x, y, x0 + maxw - x, run, c);
            n = 0;
            if (!*q) break;
            if (x + glyph_w(*q) > x0 + maxw) break;
            int top, chh;
            cap_rows(f, &top, &chh);
            int gy = y + top + (chh - 1) / 2 - 5;
            ui_btn_glyph(s, x, gy, *q);
            if (s_boxY >= 0) audit_inside(x, gy, glyph_w(*q), 11, x - 1, s_boxY, glyph_w(*q) + 2, s_boxH, 1, "button glyph");
            x += glyph_adv(q);
        } else if (n < 94) run[n++] = *q;
    }
    return x - x0;
}

void ui_text(Surf *s, const FFont *f, int x, int y, int maxw, const char *t, Col c) { draw_run(s, f, x, y, maxw, t, c); }

const char *ui_fit(const FFont *f, const char *t, int maxw)
{
    static char buf[4][48];
    static int k;
    if (ui_tw(f, t) <= maxw) return t;
    char *b = buf[k = (k + 1) & 3];
    int n = (int)strlen(t);
    if (n > 44) n = 44;
    for (; n > 0; n--) {
        while (n > 0 && t[n - 1] == ' ') n--;
        snprintf(b, 48, "%.*s..", n, t);
        if (ui_tw(f, b) <= maxw) return b;
    }
    return "..";
}

static void pixel_ink(const FFont *f, const char *t, int *l, int *r)
{
    static struct {
        const FFont *f;
        char t[40];
        int l, r;
    } cache[96];
    static int next;
    for (int i = 0; i < 96; i++)
        if (cache[i].f == f && !strncmp(cache[i].t, t, 39)) {
            *l = cache[i].l, *r = cache[i].r;
            return;
        }
    static Col px[GW * 24];
    Surf sc = { px };
    int w = gfx_text_w(f, t);
    if (w > GW - 8) w = GW - 8;
    for (int y = 0; y < f->height && y < 24; y++) memset(px + y * GW, 0, (size_t)(w + 4) * 2);
    gfx_text(&sc, f, 2, 0, t, HEXC(0xFFFFFF));
    int lo = 1 << 20, hi = -1, top = 0;
    for (int y = 0; y < f->height && y < 24; y++)
        for (int x = 0; x < w + 4; x++) {
            Col c = px[y * GW + x];
            int v = (c & 31) + ((c >> 5) & 31) + ((c >> 10) & 31);
            if (v > top) top = v;
        }
    for (int y = 0; y < f->height && y < 24; y++)
        for (int x = 0; x < w + 4; x++) {
            Col c = px[y * GW + x];
            if (((c & 31) + ((c >> 5) & 31) + ((c >> 10) & 31)) * 10 > top * 2) {
                if (x - 2 < lo) lo = x - 2;
                if (x - 2 > hi) hi = x - 2;
            }
        }
    if (hi < 0) lo = 0, hi = w - 1;
    *l = lo, *r = hi + 1;
    cache[next].f = f;
    snprintf(cache[next].t, 40, "%s", t);
    cache[next].l = *l, cache[next].r = *r;
    next = (next + 1) % 96;
}

static void ink(const FFont *f, const char *t, int *l, int *r)
{
    if (!has_glyph(t)) {
        pixel_ink(f, t, l, r);
        return;
    }

    *l = 0;
    char lastc = t[strlen(t) - 1];
    (void)lastc;
    *r = ui_tw(f, t) - 1;
    const char *e = t + strlen(t);
    if (!is_glyph(e[-1])) {
        const char *q = e;
        while (q > t && !is_glyph(q[-1])) q--;
        int rl, rr, rw = gfx_text_w(f, q);
        pixel_ink(f, q, &rl, &rr);
        *r = ui_tw(f, t) - rw + rr;
    }
    if (!is_glyph(t[0])) {
        char run[64];
        int n = 0;
        while (t[n] && !is_glyph(t[n]) && n < 63) run[n] = t[n], n++;
        run[n] = 0;
        int rl, rr;
        pixel_ink(f, run, &rl, &rr);
        *l = rl;
    }
}

/* the pixels a string really covers: first column l and one past the last r */
void ui_ink(const FFont *f, const char *t, int *l, int *r)
{
    if (!t[0]) {
        *l = *r = 0;
        return;
    }
    ink(f, t, l, r);
}

void ui_text_c(Surf *s, const FFont *f, int x, int w, int y, const char *t, Col c)
{
    if (!t[0]) return;
    int l, r;
    ink(f, t, &l, &r);
    if (r - l > w) {
        draw_run(s, f, x, y, w, t, c);
        return;
    }
    centre(x, y, w, f->height, t);
    draw_run(s, f, x + (w - (r - l)) / 2 - l, y, ui_tw(f, t) + 2, t, c);
}

void ui_text_r(Surf *s, const FFont *f, int xr, int y, int maxw, const char *t, Col c)
{
    if (!t[0]) return;
    int l, r;
    ink(f, t, &l, &r);
    if (r - l > maxw) {
        draw_run(s, f, xr - maxw, y, maxw, t, c);
        return;
    }
    draw_run(s, f, xr - r, y, ui_tw(f, t) + 2, t, c);
}

static int s_cap[3][2];
static void cap_rows(const FFont *f, int *top, int *h)
{
    int i = f == F_SMALL ? 0 : f == F_BODY ? 1 : 2;
    if (!s_cap[i][1]) {
        static Col px[GW * 24];
        Surf t = { px };
        memset(px, 0, sizeof(px));
        gfx_text(&t, f, 0, 0, "HE", HEXC(0xFFFFFF));
        int a = -1, b = -1;
        for (int y = 0; y < f->height && y < 24; y++)
            for (int x = 0; x < 24; x++)
                if (px[y * GW + x] & 0x7FFF) {
                    if (a < 0) a = y;
                    b = y;
                }
        s_cap[i][0] = a < 0 ? 2 : a;
        s_cap[i][1] = a < 0 ? f->height - 4 : b - a + 1;
    }
    *top = s_cap[i][0];
    *h = s_cap[i][1];
}

void ui_text_box(Surf *s, const FFont *f, int x, int y, int w, int h, const char *t, Col c, int align)
{
    int top, ch;
    cap_rows(f, &top, &ch);
    int ty = y + (h - ch) / 2 - top;
    s_boxY = y, s_boxH = h;
    if (align == AL_C) ui_text_c(s, f, x, w, ty, t, c);
    else if (align == AL_R) ui_text_r(s, f, x + w, ty, w, t, c);
    else ui_text(s, f, x, ty, w, t, c);
    s_boxY = -1;
}

void ui_fruit(Surf *s, int x, int y)
{
    gfx_disc(s, x + 6, y + 8, 6, HEXC(0x8C4A12));
    gfx_disc(s, x + 6, y + 8, 5, HEXC(0xF7941D));
    gfx_disc(s, x + 4, y + 6, 1, HEXC(0xFFC98A));
    gfx_fill(s, x + 7, y, 4, 2, HEXC(0x7DD34F));
    gfx_fill(s, x + 6, y + 1, 1, 2, HEXC(0x5E9440));
}
void ui_fruit_s(Surf *s, int x, int y)
{
    gfx_disc(s, x + 4, y + 6, 4, HEXC(0x8C4A12));
    gfx_disc(s, x + 4, y + 6, 3, HEXC(0xF7941D));
    gfx_pixel_blend(s, x + 3, y + 5, HEXC(0xFFC98A), 12);
    gfx_fill(s, x + 5, y, 3, 2, HEXC(0x7DD34F));
    gfx_fill(s, x + 4, y + 1, 1, 1, HEXC(0x5E9440));
}

void ui_window(Surf *s, int x, int y, int w, int h, const char *title, const char *right)
{
    gfx_fill(s, x, y, w, h, C_WINBG);
    gfx_rect(s, x, y, w, h, C_LINE);
    gfx_grad(s, x + 1, y + 1, w - 2, TITLE_H - 1, HEXC(0x515C63), HEXC(0x444D53));
    gfx_hline(s, x + 1, y + TITLE_H, w - 2, C_LINE);
    gfx_hline(s, x + 1, y + 1, w - 2, HEXC(0x5E6A71));
    ui_fruit_s(s, x + 5, y + 3);
    audit_inside(x + 5, y + 3, 9, 11, x + 1, y + 2, w - 2, TITLE_H - 2, 1, "title fruit");
    audit_border(x, y, w, h, 0, "window");
    audit_line(x + 1, y + TITLE_H, w - 2, 1, "title line");
    audit_line(x + 1, y + 1, w - 2, 1, "title top");
    int rw = right && right[0] ? ui_tw(F_SMALL, right) + 8 : 0;
    ui_text_box(s, F_SMALL, x + 19, y + 2, w - 25 - rw, TITLE_H - 2, ui_fit(F_SMALL, title, w - 25 - rw), C_TEXT, AL_L);
    if (rw) ui_text_box(s, F_SMALL, x + w - rw - 2, y + 2, rw - 4, TITLE_H - 2, right, HEXC(0xAEB9C0), AL_R);
}

void ui_shadow(Surf *s, int x, int y, int w, int h, int a16)
{
    gfx_blend(s, x + w, y + 3, 3, h, HEXC(0x000000), a16);
    gfx_blend(s, x + 3, y + h, w - 3, 3, HEXC(0x000000), a16);
}

void ui_dialog(Surf *s, int x, int y, int w, int h, const char *title)
{
    audit_overlay(x, y, w + 4, h + 4);
    ui_shadow(s, x, y, w, h, 7);
    ui_window(s, x, y, w, h, title, NULL);
    gfx_rect(s, x - 1, y - 1, w + 2, h + 2, HEXC(0x1A1F22));
    audit_border(x - 1, y - 1, w + 2, h + 2, 0, "dialog edge");
}

void ui_btn(Surf *s, int x, int y, int w, int h, const char *label, int on, int focus)
{
    Col top = on ? HEXC(0xF7A647) : C_BTN_HI, bot = on ? HEXC(0xD9821A) : C_BTN;
    gfx_round(s, x, y, w, h, C_LINE);
    gfx_grad(s, x + 1, y + 1, w - 2, h - 2, top, bot);
    gfx_hline(s, x + 2, y + 1, w - 4, on ? HEXC(0xFFC27A) : HEXC(0x7E8A92));
    audit_border(x, y, w, h, 1, "button");
    ui_text_box(s, F_SMALL, x + 2, y, w - 4, h, label, on ? HEXC(0x1E2427) : C_TEXT, AL_C);
    if (focus) ui_focus(s, x - 2, y - 2, w + 4, h + 4);
}

void ui_focus(Surf *s, int x, int y, int w, int h) { gfx_round_rect_aa(s, x, y, w, h, C_FOCUS); }

void ui_led(Surf *s, int cx, int cy, int on, Col c)
{
    gfx_disc(s, cx, cy, 4, C_LINE);
    gfx_disc(s, cx, cy, 3, on ? c : HEXC(0x434C52));
    if (on) gfx_pixel_blend(s, cx - 1, cy - 1, HEXC(0xFFFFFF), 10);
    audit_obj(cx - 4, cy - 4, 9, 9, "(led)");
}

void ui_mknob(Surf *s, int cx, int cy, int r, int v, int mn, int mx, int bip, int focus)
{
    gfx_knob(s, cx, cy, r, v, mn, mx, bip, focus);
    int rr = focus ? r + 4 : r + 2;
    audit_obj(cx - rr, cy - rr, rr * 2 + 1, rr * 2 + 1, "(knob)");
}

void ui_lcd(Surf *s, int x, int y, int w, int h, const char *t, Col c)
{
    gfx_fill(s, x, y, w, h, C_LCD);
    gfx_hline(s, x, y + h - 1, w, HEXC(0x4E585F));
    audit_line(x, y + h - 1, w, 1, "lcd edge");
    ui_text_box(s, F_SMALL, x + 2, y, w - 4, h - 1, t, c, AL_C);
}

void ui_hint_bg(Surf *s)
{
    int y = GH - HINT_H;
    gfx_grad(s, 0, y, GW, HINT_H, HEXC(0x353E43), HEXC(0x22282C));
    gfx_hline(s, 0, y, GW, C_LINE);
    gfx_hline(s, 0, y + 1, GW, HEXC(0x434D53));
    audit_line(0, y, GW, 1, "hint line");
}

void ui_hints(Surf *s, const char *const *items, int n)
{
    int y = GH - HINT_H;
    ui_hint_bg(s);
    int x0 = HINT_PAD, w = GW - HINT_PAD * 2;
    for (int i = 0; i < n; i++) {
        int sx = x0 + w * i / n, sw = x0 + w * (i + 1) / n - sx;
        if (i) {
            gfx_vline(s, sx, y + 4, HINT_H - 7, HEXC(0x3E484E));
            audit_line(sx, y + 4, 1, HINT_H - 7, "hint divider");
        }
        ui_text_box(s, F_SMALL, sx + 3, y + 1, sw - 6, HINT_H - 1, items[i], HEXC(0xB5C0C6), AL_C);
    }
}

void ui_scroll(Surf *s, int x, int y, int h, int first, int vis, int total)
{
    gfx_fill(s, x, y, 5, h, C_SHADE);
    if (total <= vis) return;
    int th = h * vis / total;
    if (th < 10) th = 10;
    int ty = y + (h - th) * first / (total - vis);
    gfx_round(s, x, ty, 5, th, C_BTN_HI);
}

void ui_wave16(Surf *s, int x, int y, int w, int h, const int8_t *wave, Col c)
{
    if (!wave || w < 2) return;
    int mid = y + h / 2;
    for (int i = 0; i < w; i++) {
        int b = i * 128 / w;
        int lo = wave[b * 2], hi = wave[b * 2 + 1];
        int y0 = mid - hi * (h / 2) / 128, y1 = mid - lo * (h / 2) / 128;
        if (y1 < y0) {
            int t = y0;
            y0 = y1;
            y1 = t;
        }
        gfx_vline(s, x + i, y0, y1 - y0 + 1, c);
    }
}

void ui_icon(Surf *s, int x, int y, int ic, Col c)
{
    switch (ic) {
    case IC_FOLDER:
        gfx_fill(s, x + 1, y + 2, 5, 2, HEXC(0xC9A65A));
        gfx_round(s, x, y + 3, 12, 8, HEXC(0xC9A65A));
        gfx_round(s, x, y + 5, 12, 6, HEXC(0xE0BE6C));
        break;
    case IC_WAVE:
        for (int i = 0; i < 6; i++) {
            static const int8_t h[6] = { 4, 8, 12, 6, 10, 4 };
            gfx_round(s, x + i * 2, y + 6 - h[i] / 2, 1, h[i], HEXC(0x7FB7D6));
        }
        break;
    case IC_PIANO:
        gfx_fill(s, x, y + 1, 12, 10, HEXC(0xE6E9EB));
        for (int i = 0; i < 4; i++) gfx_fill(s, x + 2 + i * 3, y + 1, 2, 6, HEXC(0x262B2E));
        break;
    case IC_SYNTH:
        gfx_round(s, x, y + 1, 12, 10, HEXC(0x2E5F6A));
        gfx_line(s, x + 1, y + 8, x + 4, y + 3, HEXC(0x4FD6E0));
        gfx_line(s, x + 4, y + 3, x + 7, y + 8, HEXC(0x4FD6E0));
        gfx_line(s, x + 7, y + 8, x + 10, y + 3, HEXC(0x4FD6E0));
        break;
    case IC_KIT:
        gfx_disc(s, x + 6, y + 7, 4, HEXC(0x8C939A));
        gfx_disc(s, x + 6, y + 7, 2, HEXC(0xD9DEE1));
        gfx_line(s, x + 1, y, x + 5, y + 4, HEXC(0xC9A75B));
        break;
    case IC_STAR:
        gfx_disc(s, x + 6, y + 6, 4, HEXC(0xF7C04A));
        gfx_disc(s, x + 6, y + 6, 2, HEXC(0xFFE6A0));
        break;
    case IC_SONG: {
        Col pg = HEXC(0xDCE2E6), fold = HEXC(0xA9B4BA);
        gfx_fill(s, x + 2, y, 6, 12, pg);
        gfx_fill(s, x + 8, y + 3, 3, 9, pg);
        gfx_fill(s, x + 8, y, 1, 3, fold);
        gfx_fill(s, x + 9, y + 1, 1, 2, fold);
        gfx_pixel_blend(s, x + 10, y + 2, fold, 16);
        gfx_fill(s, x + 4, y + 5, 5, 1, HEXC(0x7A868D));
        gfx_fill(s, x + 4, y + 8, 5, 1, HEXC(0x7A868D));
        break;
    }

    case IC_PLAYLIST:
        gfx_fill(s, x, y + 1, 7, 3, c);
        gfx_fill(s, x + 4, y + 5, 8, 3, c);
        gfx_fill(s, x + 1, y + 9, 6, 3, c);
        break;
    case IC_RACK: {
        Col dim = gfx_mix(c, HEXC(0x1E2427), 6);
        for (int r = 0; r < 2; r++)
            for (int k = 0; k < 4; k++) gfx_fill(s, x + k * 3, y + 2 + r * 5, 2, 4, (k + r) & 1 ? dim : c);
        break;
    }
    case IC_ROLL: {
        Col gap = gfx_mix(c, HEXC(0x1E2427), 7), blk = gfx_mix(c, HEXC(0x1E2427), 14);
        gfx_round(s, x, y + 1, 12, 10, c);
        gfx_vline(s, x + 4, y + 2, 8, gap);
        gfx_vline(s, x + 8, y + 2, 8, gap);
        gfx_fill(s, x + 3, y + 1, 3, 6, blk);
        gfx_fill(s, x + 7, y + 1, 3, 6, blk);
        break;
    }
    case IC_MIXER:
        for (int k = 0; k < 3; k++) {
            gfx_vline(s, x + 2 + k * 4, y, 12, gfx_mix(c, HEXC(0x1E2427), 8));
            gfx_fill(s, x + k * 4, y + (k == 1 ? 7 : k == 0 ? 3 : 1), 5, 3, c);
        }
        break;
    case IC_BROWSER: {
        Col back = gfx_mix(c, HEXC(0x1E2427), 5);
        gfx_round(s, x, y + 1, 5, 3, back);
        gfx_round(s, x, y + 3, 12, 8, back);
        gfx_round(s, x, y + 5, 12, 6, c);
        break;
    }
    }
    audit_obj(x, y, 12, 12, "(icon)");
}

void cells_draw(Surf *s, const Cell *c, int n, int sel)
{
    for (int i = 0; i < n; i++) {
        const Cell *k = &c[i];
        int foc = i == sel;
        if (k->kind == CK_KNOB) {
            int cx = k->x + k->w / 2;
            ui_text_c(s, F_SMALL, k->x, k->w, k->y - 2, k->val, C_TEXT);
            ui_mknob(s, cx, k->y + 22, 8, k->v, k->mn, k->mx, k->bip, foc);
            ui_text_c(s, F_SMALL, k->x, k->w, k->y + 34, k->label, foc ? C_FOCUS : HEXC(0xAEB9C0));
        } else if (k->kind == CK_BTN) {
            ui_btn(s, k->x, k->y, k->w, k->h, k->label, k->on, foc);
        } else {
            gfx_round(s, k->x, k->y, k->w, k->h, C_LCD);
            int lw = ui_tw(F_SMALL, k->label) + 2;
            ui_text_box(s, F_SMALL, k->x + 6, k->y, lw, k->h, k->label, HEXC(0xAEB9C0), AL_L);
            ui_text_box(s, F_SMALL, k->x + lw + 12, k->y, k->w - lw - 28, k->h, k->val, C_TEXT, AL_R);
            gfx_tri(s, k->x + k->w - 10, k->y + (k->h - 7) / 2, 4, 7, 0, C_TEXT);
            audit_inside(k->x + k->w - 10, k->y + (k->h - 7) / 2, 4, 7, k->x + k->w - 14, k->y, 14, k->h, 1, "picker arrow");
            if (foc) ui_focus(s, k->x - 2, k->y - 2, k->w + 4, k->h + 4);
        }
    }
}

int cells_nav(const Cell *c, int n, int sel, const In *in)
{
    if (n <= 0) return 0;
    if (sel < 0 || sel >= n) sel = 0;
    const Cell *k = &c[sel];
    int cx = k->x + k->w / 2, cy = k->y;
    int dx = (in->rep & BT_RIGHT) ? 1 : (in->rep & BT_LEFT) ? -1 : 0;
    int dy = (in->rep & BT_DOWN) ? 1 : (in->rep & BT_UP) ? -1 : 0;
    if (!dx && !dy) return sel;
    int best = -1, bestD = 1 << 30;
    for (int i = 0; i < n; i++) {
        if (i == sel) continue;
        int ix = c[i].x + c[i].w / 2, iy = c[i].y;
        int d;
        if (dx) {
            if (iy != cy || (ix - cx) * dx <= 0) continue;
            d = (ix - cx) * dx;
        } else {
            if ((iy - cy) * dy <= 0) continue;
            d = (iy - cy) * dy * 4 + abs(ix - cx);
        }
        if (d < bestD) bestD = d, best = i;
    }
    if (best < 0 && dx) {
        int far = sel, fx = cx;
        for (int i = 0; i < n; i++)
            if (c[i].y == cy && (c[i].x + c[i].w / 2 - fx) * -dx > 0) far = i, fx = c[i].x + c[i].w / 2;
        best = far;
    }
    if (best < 0 && dy) {
        int far = sel, fy = cy;
        for (int i = 0; i < n; i++)
            if ((c[i].y - fy) * -dy > 0 || (c[i].y == fy && abs(c[i].x + c[i].w / 2 - cx) < abs(c[far].x + c[far].w / 2 - cx)))
                far = i, fy = c[i].y;
        best = far;
    }
    return best < 0 ? sel : best;
}

int ui_keep_visible(int sel, int scroll, int vis, int total)
{
    if (sel < scroll) scroll = sel;
    if (sel >= scroll + vis) scroll = sel - vis + 1;
    if (scroll > total - vis) scroll = total - vis;
    if (scroll < 0) scroll = 0;
    return scroll;
}

const char *key_name(int key, char *buf)
{
    static const char *n[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    sprintf(buf, "%s%d", n[key % 12], key / 12 - 1);
    return buf;
}

int key_black(int key)
{
    int k = key % 12;
    return k == 1 || k == 3 || k == 6 || k == 8 || k == 10;
}

int ui_knob_delta(const In *in, int mn, int mx)
{
    static int acc;
    int range = mx - mn, fine = in->L || in->R, d = 0;
    if (range < 1) range = 1;
    if (g_set.knobDpad) {
        static int hold;
        int dir = fine ? ((in->held & BT_UP) ? 1 : (in->held & BT_DOWN) ? -1 : 0) : 0;
        if (!dir) hold = 0;
        else if (++hold > 18) {
            int t = hold - 18 > 90 ? 90 : hold - 18;
            int step = (range * 256 / 60) * t / 90;
            if (step < 40) step = 40;
            acc += dir * step;
            d = acc / 256;
            acc -= d * 256;
            return d;
        }
        if (fine) {
            if (in->rep & BT_UP) d++;
            if (in->rep & BT_DOWN) d--;
            if (in->rep & BT_RIGHT) d += range / 10 + 1;
            if (in->rep & BT_LEFT) d -= range / 10 + 1;
        }
        return d;
    }
    if (in->ay) {
        int m = in->ay < 0 ? -in->ay : in->ay;
        int t = (m - 40) * 256 / 87;
        if (t > 256) t = 256;

        int sps = 51 + (512 * t / 256) * t / 256;
        if (fine) sps /= 10;
        int step = sps * range / 60;
        if (step < 6) step = 6;
        acc += in->ay < 0 ? step : -step;
        d = acc / 256;
        acc -= d * 256;
    } else acc = 0;
    if (fine) {
        if (in->rep & BT_UP) d++;
        if (in->rep & BT_DOWN) d--;
        if (in->rep & BT_RIGHT) d += range / 10 + 1;
        if (in->rep & BT_LEFT) d -= range / 10 + 1;
    }
    return d;
}
