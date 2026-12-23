/* Shared drawing for the plugin windows (Syrum, Quadrosphere): knobs, toggles,
   selector boxes and panels, in two looks: PK_DARK (Syrum) and PK_BLUE (Quadrosphere). */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "pfl.h"
#include "plugskin.h"

typedef struct {
    Col rim, disc, hi, tick, track, arc, val, lab, panel, edge, head0, head1, lcd, lcdEdge, txt;
} Skin;

static const Skin *skin(int st)
{
    static Skin k[2];
    static int init;
    if (!init) {
        init = 1;
        k[PK_DARK] = (Skin){ HEXC(0x0C0E10), HEXC(0x353C43), HEXC(0x4A535B), HEXC(0xF2F6F8), HEXC(0x15181B), HEXC(0x4FA8FF),
            HEXC(0xD5DDE3), HEXC(0x9AA5AE), HEXC(0x2A2F35), HEXC(0x121417), HEXC(0x3B424A), HEXC(0x30363C), HEXC(0x121518),
            HEXC(0x07090A), HEXC(0xDCE3E8) };
        k[PK_BLUE] = (Skin){ HEXC(0x141A3A), HEXC(0x9AA2B4), HEXC(0xDDE1EA), HEXC(0x161B36), HEXC(0x1A2250), HEXC(0x8EC0FF),
            HEXC(0xB8D2FF), HEXC(0xD5DCF2), HEXC(0x2F3F86), HEXC(0x161D45), HEXC(0x4459A8), HEXC(0x34468E), HEXC(0x0E1330),
            HEXC(0x5D72C2), HEXC(0xE8ECFA) };
    }
    return &k[st & 1];
}

static void arc_px(Surf *s, int cx, int cy, float R, float a0, float a1, Col c, int a16)
{
    if (a1 < a0) {
        float t = a0;
        a0 = a1, a1 = t;
    }
    float step = 1.0f / (R > 1 ? R : 1);
    for (float a = a0; a <= a1 + 1e-4f; a += step) {
        float x = cx + R * sinf(a), y = cy - R * cosf(a);
        int ix = (int)floorf(x), iy = (int)floorf(y);
        float fx = x - ix, fy = y - iy;
        gfx_pixel_blend(s, ix, iy, c, (int)(a16 * (1 - fx) * (1 - fy) + 0.5f));
        gfx_pixel_blend(s, ix + 1, iy, c, (int)(a16 * fx * (1 - fy) + 0.5f));
        gfx_pixel_blend(s, ix, iy + 1, c, (int)(a16 * (1 - fx) * fy + 0.5f));
        gfx_pixel_blend(s, ix + 1, iy + 1, c, (int)(a16 * fx * fy + 0.5f));
    }
}

void pk_knob(Surf *s, int cx, int cy, int r, int v, int mn, int mx, int bip, int focus, int st)
{
    const Skin *k = skin(st);
    if (mx <= mn) mx = mn + 1;
    const float A = 2.356f;
    float t = (float)(v - mn) / (float)(mx - mn), av = -A + t * 2 * A;
    float from = bip ? (av < 0 ? av : 0) : -A, to = bip ? (av < 0 ? 0 : av) : av;
    for (float R = r + 2.0f; R <= r + 3.6f; R += 0.8f) {
        arc_px(s, cx, cy, R, -A, A, k->track, 16);
        if (to - from > 0.01f) arc_px(s, cx, cy, R, from, to, k->arc, 16);
    }
    gfx_disc(s, cx, cy, r, k->rim);
    gfx_disc(s, cx, cy, r - 1, k->disc);
    gfx_disc(s, cx - 1, cy - 1, r - 3, gfx_mix(k->disc, k->hi, 8));
    gfx_disc(s, cx - 1, cy - 2, r - 5 > 1 ? r - 5 : 1, gfx_mix(k->disc, k->hi, 13));
    float sx = sinf(av), sy = -cosf(av);
    gfx_line(s, cx + (int)lroundf(sx * (r * 0.3f)), cy + (int)lroundf(sy * (r * 0.3f)), cx + (int)lroundf(sx * (r - 1.5f)),
        cy + (int)lroundf(sy * (r - 1.5f)), k->tick);
    if (focus) gfx_ring(s, cx, cy, r + 4, C_FOCUS);
    int rr = r + 4;
    audit_obj(cx - rr, cy - rr, rr * 2 + 1, rr * 2 + 1, "(knob)");
}

void pk_kcell(Surf *s, const Cell *c, int focus, int st, int noval)
{
    const Skin *k = skin(st);
    if (noval) {
        int cy = c->y + c->h / 2;
        ui_text_box(s, F_SMALL, c->x, cy - 5, c->w - 22, 10, c->label, focus ? C_FOCUS : k->lab, AL_R);
        pk_knob(s, c->x + c->w - 10, cy, 7, c->v, c->mn, c->mx, c->bip, focus, st);
        return;
    }
    int cx = c->x + c->w / 2;
    /* the value shows only on the knob you're on, so rows of knobs stay calm (like hovering in a plugin) */
    if (focus) ui_text_box(s, F_SMALL, c->x, c->y, c->w, 10, ui_fit(F_SMALL, c->val, c->w - 2), k->val, AL_C);
    int ky = c->y + 20;
    pk_knob(s, cx, ky, 6, c->v, c->mn, c->mx, c->bip, focus, st);
    ui_text_box(s, F_SMALL, c->x, ky + 11, c->w, 10, ui_fit(F_SMALL, c->label, c->w - 2), focus ? C_FOCUS : k->lab, AL_C);
}

void pk_toggle(Surf *s, const Cell *c, int focus, int st)
{
    const Skin *k = skin(st);
    int bx = c->x + 2, by = c->y + (c->h - 8) / 2;
    gfx_fill(s, bx, by, 8, 8, k->rim);
    gfx_fill(s, bx + 1, by + 1, 6, 6, c->on ? k->arc : k->lcd);
    if (c->on) gfx_fill(s, bx + 2, by + 2, 2, 2, gfx_mix(k->arc, HEXC(0xFFFFFF), 10));
    audit_obj(bx, by, 8, 8, "(toggle)");
    ui_text_box(s, F_SMALL, c->x + 14, c->y, c->w - 16, c->h, c->label, c->on ? k->txt : k->lab, AL_L);
    if (focus) ui_focus(s, c->x - 1, c->y - 1, c->w + 2, c->h + 2);
}

void pk_select(Surf *s, const Cell *c, int focus, int st)
{
    const Skin *k = skin(st);
    gfx_fill(s, c->x, c->y, c->w, c->h, k->lcdEdge);
    gfx_fill(s, c->x + 1, c->y + 1, c->w - 2, c->h - 2, k->lcd);
    int ah = c->h - 6 > 7 ? 7 : c->h - 6;
    gfx_tri(s, c->x + 4, c->y + (c->h - ah) / 2, 4, ah, 1, k->lab);
    gfx_tri(s, c->x + c->w - 8, c->y + (c->h - ah) / 2, 4, ah, 0, k->lab);
    audit_obj(c->x + 4, c->y + (c->h - ah) / 2, 4, ah, "(arrow)");
    audit_obj(c->x + c->w - 8, c->y + (c->h - ah) / 2, 4, ah, "(arrow)");
    ui_text_box(s, F_SMALL, c->x + 11, c->y, c->w - 22, c->h, ui_fit(F_SMALL, c->val, c->w - 24), k->txt, AL_C);
    if (focus) ui_focus(s, c->x - 2, c->y - 2, c->w + 4, c->h + 4);
}

void pk_tab(Surf *s, const Cell *c, int focus, int st)
{
    const Skin *k = skin(st);
    gfx_grad(s, c->x, c->y, c->w, c->h, c->on ? k->head0 : k->panel, c->on ? k->head1 : k->edge);
    gfx_rect(s, c->x, c->y, c->w, c->h, k->edge);
    if (c->on) gfx_hline(s, c->x + 1, c->y + 1, c->w - 2, gfx_mix(k->head0, HEXC(0xFFFFFF), 5));
    ui_text_box(s, F_SMALL, c->x + 1, c->y, c->w - 2, c->h, c->label, c->on ? k->txt : k->lab, AL_C);
    if (focus) ui_focus(s, c->x - 1, c->y - 1, c->w + 2, c->h + 2);
}

void pk_panel(Surf *s, int x, int y, int w, int h, const char *title, int st)
{
    const Skin *k = skin(st);
    gfx_fill(s, x, y, w, h, k->edge);
    gfx_fill(s, x + 1, y + 1, w - 2, h - 2, k->panel);
    audit_panel(x, y, w, h, title && title[0] ? title : "panel");
    if (title) {
        gfx_grad(s, x + 1, y + 1, w - 2, 12, k->head0, k->head1);
        gfx_hline(s, x + 1, y + 13, w - 2, k->edge);
        if (title[0]) ui_text_box(s, F_SMALL, x + 5, y + 1, w - 10, 12, title, k->txt, AL_L);
    }
}

void pk_screen(Surf *s, int x, int y, int w, int h, int st)
{
    const Skin *k = skin(st);
    gfx_fill(s, x, y, w, h, k->lcdEdge);
    gfx_fill(s, x + 1, y + 1, w - 2, h - 2, k->lcd);
    audit_panel(x, y, w, h, "screen");
}

void pk_grid(Surf *s, int x, int y, int w, int h, int nx, int ny, Col c)
{
    for (int i = 1; i < nx; i++) gfx_vline(s, x + i * w / nx, y, h, c);
    for (int j = 1; j < ny; j++) gfx_hline(s, x, y + j * h / ny, w, c);
}

void pk_poly(Surf *s, const int16_t *ys, int n, int x, int base, Col line, Col fill, int fillA)
{
    for (int i = 0; i < n; i++) {
        if (fill && fillA) {
            int y0 = ys[i] < base ? ys[i] : base, y1 = ys[i] < base ? base : ys[i];
            gfx_blend(s, x + i, y0, 1, y1 - y0 + 1, fill, fillA);
        }
        if (i) gfx_line(s, x + i - 1, ys[i - 1], x + i, ys[i], line);
    }
}
