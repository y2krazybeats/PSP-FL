/* Slyce-X chop editor: put slice points by hand.
   ←→ / stick move the cursor, ↑↓ jump between slices, ✕ hears from the cursor, △ cuts,
   L+△ removes the cut, L+↑↓ zooms, L = auto chop, R = even slices, START = play till end. */
#include <stdio.h>
#include <string.h>
#include "pfl.h"
#include "audio_ds.h"
#include "skin.h"
#include "app.h"

#define KX 6
#define KY (TB_H + 3)
#define KW (GW - 12)
#define KH (GH - HINT_H - KY - 3)
#define WX (KX + 8)
#define WY (KY + TITLE_H + 21)
#define WW (KW - 16)
#define WH 100
#define OVY (WY + WH + 4)
#define OVH 10
#define BY (OVY + OVH + 6)
#define BH 17
#define BW ((WW - 12) / 3)
#define NOTE_Y (BY + BH + 5)
#define MAXZ 64

static int s_ch = -1, s_zoom = 1, s_tillEnd = 1, s_even = 2, s_held;
static uint32_t s_cur, s_view, s_playA, s_playB;
static uint64_t s_playT;
static int8_t s_lo[WW], s_hi[WW], s_olo[WW], s_ohi[WW];
static uint32_t s_pkA = 1, s_pkB, s_pkLen;
static int s_pkCh = -1;
static const int k_even[] = { 4, 8, 16, 32, 64 };

static uint32_t len_(void) { return audio_chop_len(s_ch); }
static uint32_t span(void)
{
    uint32_t l = len_(), sp = l / (uint32_t)s_zoom;
    return sp < (uint32_t)WW ? (l < (uint32_t)WW ? (l ? l : 1) : (uint32_t)WW) : sp;
}

/* slice starts in playback frames, sorted, first is 0 */
static int marks(uint32_t *m)
{
    Channel *c = &G->proj.ch[s_ch];
    if (c->type != CH_SLICER || c->nSlices < 1) {
        m[0] = 0;
        return 1;
    }
    int n = c->nSlices > DSFL_SLICES ? DSFL_SLICES : c->nSlices;
    for (int i = 0; i < n; i++) m[i] = audio_chop_to_play(s_ch, c->slice[i]);
    m[0] = 0;
    return n;
}

static int slice_at(const uint32_t *m, int n, uint32_t pos)
{
    int i = 0;
    while (i + 1 < n && m[i + 1] <= pos) i++;
    return i;
}

static void store(App *a, const uint32_t *m, int n)
{
    Channel *c = &a->proj.ch[s_ch];
    app_lock();
    if (c->type != CH_SLICER) {
        c->type = CH_SLICER;
        c->prm[SP_ATK] = 0;
        c->prm[SP_DEC] = 0;
        c->prm[SP_SUS] = 127;
        c->prm[SP_REL] = 8;
    }
    for (int i = 0; i < DSFL_SLICES; i++) c->slice[i] = i < n ? audio_chop_to_src(s_ch, m[i]) : 0;
    c->slice[0] = 0;
    c->nSlices = (uint8_t)n;
    app_unlock();
    audio_slicer_refresh(s_ch);
    chan_mark_custom(s_ch);
}

static void keep_cursor_in_view(void)
{
    uint32_t l = len_(), sp = span();
    if (s_cur >= l) s_cur = l ? l - 1 : 0;
    if (s_zoom == 1 || sp >= l) {
        s_view = 0;
        return;
    }
    uint32_t edge = sp / 8;
    if (s_cur < s_view + edge) s_view = s_cur > edge ? s_cur - edge : 0;
    if (s_cur > s_view + sp - edge) s_view = s_cur + edge - sp;
    if (s_view + sp > l) s_view = l - sp;
}

void chop_open(App *a)
{
    s_ch = a->sel;
    s_cur = 0;
    s_view = 0;
    s_zoom = 1;
    s_playB = 0;
    s_pkCh = -1;
    a->overlay = OV_CHOP;
    app_status(a, "Slyce-X chop: \x10 cuts at the cursor, \x0E hears it");
}

static void close_(App *a)
{
    audio_preview_stop();
    s_playB = 0;
    a->overlay = OV_CHAN;
    Channel *c = &a->proj.ch[s_ch];
    char b[64];
    if (c->type == CH_SLICER) {
        char k1[8], k2[8];
        snprintf(b, sizeof(b), "%d slices on %s - %s", c->nSlices, key_name(DSFL_ROOT_KEY, k1), key_name(DSFL_ROOT_KEY + c->nSlices - 1, k2));
    } else snprintf(b, sizeof(b), "No cuts - plays the whole sample");
    app_status(a, b);
}

static void play_from(uint32_t from)
{
    uint32_t m[DSFL_SLICES];
    int n = marks(m), i = slice_at(m, n, from);
    uint32_t to = s_tillEnd || i + 1 >= n ? len_() : m[i + 1];
    audio_chop_play(s_ch, from, to);
    s_playA = from;
    s_playB = to;
    s_playT = plat_us();
}

static uint32_t playhead(void)
{
    if (!s_playB) return 0;
    uint64_t el = plat_us() - s_playT;
    uint32_t pos = s_playA + (uint32_t)(el * audio_chop_rate(s_ch) / 1000000u);
    if (pos >= s_playB) {
        s_playB = 0;
        return 0;
    }
    return pos;
}

static void cut(App *a, uint32_t pos)
{
    uint32_t m[DSFL_SLICES + 1];
    int n = marks(m);
    uint32_t gap = audio_chop_rate(s_ch) / 100; /* 10 ms: no zero-length slices */
    if (pos < gap || pos + gap >= len_()) {
        app_status(a, "Too close to the start or end");
        return;
    }
    for (int i = 0; i < n; i++)
        if ((m[i] > pos ? m[i] - pos : pos - m[i]) < gap) {
            app_status(a, "There's already a cut here");
            return;
        }
    if (n >= DSFL_SLICES) {
        app_status(a, "64 slices is the most");
        return;
    }
    hist_push(a);
    int at = slice_at(m, n, pos) + 1;
    memmove(&m[at + 1], &m[at], (size_t)(n - at) * sizeof(uint32_t));
    m[at] = pos;
    store(a, m, n + 1);
    char b[48], k[8];
    snprintf(b, sizeof(b), "Cut - slice %d now starts here (%s)", at + 1, key_name(DSFL_ROOT_KEY + at, k));
    app_status(a, b);
}

static void uncut(App *a)
{
    uint32_t m[DSFL_SLICES];
    int n = marks(m), i = slice_at(m, n, s_cur);
    if (i == 0) {
        app_status(a, "Slice 1 always starts at the beginning");
        return;
    }
    hist_push(a);
    memmove(&m[i], &m[i + 1], (size_t)(n - i - 1) * sizeof(uint32_t));
    store(a, m, n - 1);
    app_status(a, "Cut removed");
}

static void auto_chop(App *a)
{
    hist_push(a);
    int got = audio_slicer_make(s_ch, 0);
    if (got < 2) got = audio_slicer_make(s_ch, 8);
    chan_mark_custom(s_ch);
    char b[48];
    snprintf(b, sizeof(b), "Auto chop: %d slices at the hits", got);
    app_status(a, b);
}

static void even(App *a)
{
    hist_push(a);
    s_even = (s_even + 1) % 5;
    int got = audio_slicer_make(s_ch, k_even[s_even]);
    chan_mark_custom(s_ch);
    char b[48];
    snprintf(b, sizeof(b), "%d even slices - R again for %d", got, k_even[(s_even + 1) % 5]);
    app_status(a, b);
}

static void time_text(char *b, int n, uint32_t f)
{
    uint32_t r = audio_chop_rate(s_ch);
    uint32_t ms = r ? (uint32_t)((uint64_t)f * 1000 / r) : 0;
    unsigned v = (unsigned)ms;
    if (v >= 60000) snprintf(b, n, "%u:%02u.%03u", v / 60000, v / 1000 % 60, v % 1000);
    else snprintf(b, n, "%u.%03u", v / 1000, v % 1000);
}

static int col_of(uint32_t pos, uint32_t v0, uint32_t sp) { return (int)((int64_t)(pos - v0) * WW / (int64_t)sp); }

void chop_draw(App *a, Surf *s)
{
    if (s_ch < 0 || s_ch >= DSFL_CHANNELS) return;
    Channel *c = &a->proj.ch[s_ch];
    char t[48];
    snprintf(t, sizeof(t), "Slyce-X chop - %s", c->name);
    ui_dialog(s, KX, KY, KW, KH, t);
    uint32_t l = len_(), sp = span();
    uint32_t m[DSFL_SLICES];
    int n = marks(m), cs = slice_at(m, n, s_cur);

    /* info row: slice + key | zoom | time */
    char b[48], k[8], t1[16], t2[16];
    int iy = KY + TITLE_H + 4;
    snprintf(b, sizeof(b), "Slice %02d / %02d   %s", cs + 1, n, key_name(DSFL_ROOT_KEY + cs, k));
    ui_text_box(s, F_SMALL, WX, iy, 150, 13, b, C_TEXT, AL_L);
    snprintf(b, sizeof(b), "\x12+\x1E zoom  x%d", s_zoom);
    int zw = ui_tw(F_SMALL, b); /* badge + text measured together, so it centres on the whole thing */
    ui_text(s, F_SMALL, WX + (WW - zw) / 2, iy + 1, zw + 1, b, HEXC(0xAEB9C0));
    time_text(t1, sizeof(t1), s_cur);
    time_text(t2, sizeof(t2), l);
    snprintf(b, sizeof(b), "%s / %s s", t1, t2);
    ui_text_box(s, F_SMALL, WX + WW - 150, iy, 150, 13, b, C_TEXT, AL_R);

    /* waveform panel */
    gfx_fill(s, WX, WY, WW, WH, C_LCD);
    audit_panel(WX, WY, WW, WH, "chop wave");
    if (s_pkCh != s_ch || s_pkA != s_view || s_pkB != s_view + sp || s_pkLen != l) {
        audio_chop_peaks(s_ch, s_view, s_view + sp, WW, s_lo, s_hi);
        if (s_pkCh != s_ch || s_pkLen != l) audio_chop_peaks(s_ch, 0, l, WW, s_olo, s_ohi);
        s_pkCh = s_ch, s_pkA = s_view, s_pkB = s_view + sp, s_pkLen = l;
    }
    /* slice regions: the one under the cursor is lighter */
    for (int i = 0; i < n; i++) {
        uint32_t a0 = m[i], a1 = i + 1 < n ? m[i + 1] : l;
        if (a1 <= s_view || a0 >= s_view + sp) continue;
        int x0 = a0 <= s_view ? 0 : col_of(a0, s_view, sp), x1 = a1 >= s_view + sp ? WW : col_of(a1, s_view, sp);
        if (x1 <= x0) continue;
        Col bg = i == cs ? HEXC(0x2C3A3F) : (i & 1) ? HEXC(0x20272A) : C_LCD;
        gfx_fill(s, WX + x0, WY, x1 - x0, WH, bg);
    }
    int mid = WY + WH / 2, half = WH / 2 - 3;
    gfx_hline(s, WX, mid, WW, HEXC(0x34403F));
    for (int x = 0; x < WW; x++) {
        int y0 = mid - s_hi[x] * half / 128, y1 = mid - s_lo[x] * half / 128;
        if (y1 < y0 + 1) y1 = y0 + 1;
        gfx_vline(s, WX + x, y0, y1 - y0, C_GREEN);
    }
    /* cut lines + slice numbers where there's room */
    for (int i = 1; i < n; i++) {
        if (m[i] < s_view || m[i] >= s_view + sp) continue;
        int x = WX + col_of(m[i], s_view, sp);
        gfx_vline(s, x, WY + 1, WH - 2, C_ACCENT);
    }
    for (int i = 0; i < n; i++) {
        uint32_t a0 = m[i], a1 = i + 1 < n ? m[i + 1] : l;
        if (a0 < s_view || a0 >= s_view + sp) continue;
        int x0 = col_of(a0, s_view, sp), x1 = a1 >= s_view + sp ? WW : col_of(a1, s_view, sp);
        if (x1 - x0 < 20) continue;
        snprintf(b, sizeof(b), "%d", i + 1);
        ui_text_box(s, F_SMALL, WX + x0 + 3, WY + 2, 16, 12, b, i == cs ? HEXC(0xFFC27A) : HEXC(0x8C989F), AL_L);
    }
    /* playhead + cursor */
    uint32_t ph = playhead();
    if (s_playB && ph >= s_view && ph < s_view + sp) gfx_vline(s, WX + col_of(ph, s_view, sp), WY + 1, WH - 2, C_SEL_GREEN);
    if (s_cur >= s_view && s_cur < s_view + sp) {
        int x = WX + col_of(s_cur, s_view, sp);
        gfx_vline(s, x, WY + 1, WH - 2, HEXC(0xFFFFFF));
        for (int d = 0; d < 4; d++) gfx_hline(s, x - 3 + d, WY + 1 + d, 7 - 2 * d, HEXC(0xFFFFFF));
    }

    /* overview of the whole sample with the zoom window */
    gfx_fill(s, WX, OVY, WW, OVH, C_LCD);
    int om = OVY + OVH / 2;
    for (int x = 0; x < WW; x++) {
        int y0 = om - s_ohi[x] * (OVH / 2 - 1) / 128, y1 = om - s_olo[x] * (OVH / 2 - 1) / 128;
        if (y1 < y0 + 1) y1 = y0 + 1;
        gfx_vline(s, WX + x, y0, y1 - y0, HEXC(0x5E8A55));
    }
    if (l && s_zoom > 1) {
        int vx = (int)((uint64_t)s_view * WW / l), vw = (int)((uint64_t)sp * WW / l);
        if (vw < 3) vw = 3;
        gfx_rect(s, WX + vx, OVY, vw, OVH, C_ACCENT);
    }
    if (l) gfx_vline(s, WX + (int)((uint64_t)s_cur * (WW - 1) / l), OVY, OVH, HEXC(0xFFFFFF));

    /* three shortcut buttons */
    static const char *const key[3] = { "\x12", "\x13", "\x1D" };
    const char *lb[3] = { "Auto chop", "Even slices", s_tillEnd ? "Play till end: on" : "Play till end: off" };
    for (int i = 0; i < 3; i++) {
        int bx = WX + i * (BW + 6), on = i == 2 && s_tillEnd;
        ui_btn(s, bx, BY, BW, BH, "", on, 0);
        int gw = ui_tw(F_SMALL, key[i]);
        ui_text(s, F_SMALL, bx + 5, BY + 2, gw + 1, key[i], C_TEXT);
        ui_text_box(s, F_SMALL, bx + gw + 9, BY, BW - gw - 14, BH, lb[i], on ? HEXC(0x1E2427) : C_TEXT, AL_C);
    }

    char k2[8];
    if (n > 1) snprintf(b, sizeof(b), "%d slices - piano roll keys %s to %s", n, key_name(DSFL_ROOT_KEY, k), key_name(DSFL_ROOT_KEY + n - 1, k2));
    else snprintf(b, sizeof(b), "No cuts yet - move the cursor and press \x10");
    ui_text_box(s, F_SMALL, WX, NOTE_Y, WW, 13, b, HEXC(0xAEB9C0), AL_C);
}

void chop_input(App *a, In *in)
{
    if (s_ch < 0 || !len_()) {
        close_(a);
        return;
    }
    if (in->down & BT_CIR) {
        close_(a);
        return;
    }
    uint32_t l = len_(), sp = span(), px = sp / WW ? sp / WW : 1;
    uint32_t m[DSFL_SLICES];
    int n = marks(m);
    if (in->L && (in->rep & (BT_UP | BT_DOWN))) {
        int z = s_zoom;
        if (in->rep & BT_UP) z = z < MAXZ ? z * 2 : z;
        else z = z > 1 ? z / 2 : 1;
        s_zoom = z;
        uint32_t nsp = span();
        s_view = s_cur > nsp / 2 ? s_cur - nsp / 2 : 0;
        if (s_view + nsp > l) s_view = l > nsp ? l - nsp : 0;
        keep_cursor_in_view();
        return;
    }
    if (in->L && (in->down & BT_TRI)) {
        uncut(a);
        return;
    }
    if (in->lTap) {
        auto_chop(a);
        return;
    }
    if (in->rTap) {
        even(a);
        return;
    }
    if (in->down & BT_START) {
        s_tillEnd ^= 1;
        app_status(a, s_tillEnd ? "\x0E plays from the cursor to the end" : "\x0E plays just the slice under the cursor");
        return;
    }
    if (in->L || in->R) return;
    if (in->rep & (BT_LEFT | BT_RIGHT)) {
        s_held = (in->down & (BT_LEFT | BT_RIGHT)) ? 0 : s_held + 1;
        uint32_t step = px * (s_held > 24 ? 16 : s_held > 8 ? 4 : 1);
        if (in->rep & BT_RIGHT) s_cur = s_cur + step < l ? s_cur + step : l - 1;
        else s_cur = s_cur > step ? s_cur - step : 0;
    }
    if (in->stickX) {
        int64_t d = (int64_t)in->stickX * (int64_t)px * 3;
        int64_t c = (int64_t)s_cur + d;
        s_cur = c < 0 ? 0 : c >= (int64_t)l ? l - 1 : (uint32_t)c;
    }
    if (in->rep & (BT_UP | BT_DOWN)) {
        int i = slice_at(m, n, s_cur);
        if (in->rep & BT_DOWN) s_cur = i + 1 < n ? m[i + 1] : m[i];
        else s_cur = s_cur > m[i] ? m[i] : i > 0 ? m[i - 1] : 0;
        play_from(s_cur);
    }
    if (in->down & BT_TRI) cut(a, s_cur);
    if (in->down & BT_CRO) play_from(s_cur);
    keep_cursor_in_view();
}

int chop_touch(App *a, In *in)
{
    if (!(in->tDown || in->tHeld)) return 0;
    int tx = in->tx, ty = in->ty;
    if (in->tDown && ty >= BY && ty < BY + BH && tx >= WX && tx < WX + WW) {
        int i = (tx - WX) / (BW + 6);
        if (i == 0) auto_chop(a);
        else if (i == 1) even(a);
        else s_tillEnd ^= 1;
        return 1;
    }
    uint32_t l = len_(), sp = span();
    if (ty >= OVY && ty < OVY + OVH && tx >= WX && tx < WX + WW && l) {
        s_cur = (uint32_t)((uint64_t)(tx - WX) * l / WW);
        keep_cursor_in_view();
        return 1;
    }
    if (ty < WY || ty >= WY + WH || tx < WX || tx >= WX + WW) return in->tDown;
    s_cur = s_view + (uint32_t)((uint64_t)(tx - WX) * sp / WW);
    if (s_cur >= l) s_cur = l - 1;
    if (in->tDown && in->tDouble) cut(a, s_cur);
    else if (in->tDown) play_from(s_cur);
    return 1;
}
