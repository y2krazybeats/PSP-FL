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
/* vertical rhythm: 8 px side margins, 4-6 px between blocks, 8 px at the bottom */
#define IY (KY + TITLE_H + 4)
#define WY (IY + 17)
#define WW (KW - 16)
#define LGH 34
#define LGY (KY + KH - 8 - LGH)
#define BH 17
#define BY (LGY - 6 - BH)
#define OVH 10
#define OVY (BY - 6 - OVH)
#define WH (OVY - 4 - WY)
#define BG 10
#define BW ((WW - 2 * BG) / 3) /* 3 equal buttons, flush with the waveform on both sides */
#define MAXZ 64

static int s_ch = -1, s_zoom = 1, s_tillEnd = 1, s_held;
static uint32_t s_cur, s_view, s_playA, s_playB;
static uint64_t s_playT;
static int8_t s_lo[WW], s_hi[WW], s_olo[WW], s_ohi[WW];
static uint32_t s_pkA = 1, s_pkB, s_pkLen;
static int s_pkCh = -1;
/* timed: slices on the song's beat grid. steps of a 16-step bar */
static const int k_tsteps[] = { 16, 8, 4, 2, 1 };
static const char *const k_tname[] = { "1 bar", "1/2", "1/4", "1/8", "1/16" };
static int s_timed = 2, s_scrubT, s_timedOn;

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
    s_timedOn = 0;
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
    s_timedOn = 0;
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
    s_timedOn = 0;
    hist_push(a);
    int got = audio_slicer_make(s_ch, 0);
    if (got < 2) got = audio_slicer_make(s_ch, 8);
    chan_mark_custom(s_ch);
    char b[48];
    snprintf(b, sizeof(b), "Auto chop: %d slices at the hits", got);
    app_status(a, b);
}

/* cut every 1 bar / 1/2 / 1/4 / 1/8 / 1/16 at the song's tempo, starting at the beginning */
static void timed(App *a, int next)
{
    if (next && s_timedOn) s_timed = (s_timed + 1) % 5;
    s_timedOn = 1;
    uint32_t l = len_(), r = audio_chop_rate(s_ch), bpm = a->proj.bpm ? a->proj.bpm : 120;
    uint64_t step = (uint64_t)r * 60 * (uint32_t)k_tsteps[s_timed] / 4 / bpm; /* frames per division */
    if (!step) step = 1;
    uint32_t m[DSFL_SLICES];
    int n = 0;
    m[n++] = 0;
    for (uint64_t pos = step; pos < l && n < DSFL_SLICES; pos += step) m[n++] = (uint32_t)pos;
    hist_push(a);
    store(a, m, n);
    s_timedOn = 1;
    char b[64];
    snprintf(b, sizeof(b), "Every %s at %u BPM: %d slices%s - R for smaller", k_tname[s_timed], (unsigned)bpm, n, n >= DSFL_SLICES ? " (64 max)" : "");
    app_status(a, b);
}

/* nudge the cut at the start of the slice under the cursor; it can't pass its neighbours */
static void move_cut(App *a, int64_t d)
{
    uint32_t m[DSFL_SLICES];
    int n = marks(m), i = slice_at(m, n, s_cur);
    if (i == 0) {
        app_status(a, "Put the cursor in a slice after a cut to move that cut");
        return;
    }
    uint32_t gap = audio_chop_rate(s_ch) / 100, lo = m[i - 1] + gap, hi = i + 1 < n ? m[i + 1] - gap : len_() - gap;
    int64_t v = (int64_t)m[i] + d;
    if (v < (int64_t)lo) v = lo;
    if (v > (int64_t)hi) v = hi;
    if ((uint32_t)v == m[i]) return;
    m[i] = (uint32_t)v;
    store(a, m, n);
    s_cur = m[i];
    s_scrubT = 1;
    char b[48], t[16];
    uint32_t r = audio_chop_rate(s_ch);
    unsigned ms = r ? (unsigned)((uint64_t)m[i] * 1000 / r) : 0;
    snprintf(t, sizeof(t), "%u.%03u", ms / 1000, ms % 1000);
    snprintf(b, sizeof(b), "Cut %d moved to %s s", i, t);
    app_status(a, b);
}

/* short burst at the cursor while it moves, like scrubbing in FL */
static void scrub(void)
{
    uint32_t r = audio_chop_rate(s_ch);
    audio_chop_play(s_ch, s_cur, s_cur + r * 7 / 100);
    s_playA = s_cur;
    s_playB = s_cur + r * 7 / 100;
    s_playT = plat_us();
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

    /* info row: three equal columns - slice | slice range | time */
    char b[96], k[8], k2[8], t1[16], t2[16];
    int cw = WW / 3;
    snprintf(b, sizeof(b), "Slice %02d of %02d   %s", cs + 1, n, key_name(DSFL_ROOT_KEY + cs, k));
    ui_text_box(s, F_SMALL, WX, IY, cw, 13, b, C_TEXT, AL_L);
    if (n > 1) snprintf(b, sizeof(b), "%d slices   %s - %s", n, key_name(DSFL_ROOT_KEY, k), key_name(DSFL_ROOT_KEY + n - 1, k2));
    else snprintf(b, sizeof(b), "No cuts yet");
    ui_text_box(s, F_SMALL, WX + cw, IY, WW - 2 * cw, 13, b, HEXC(0xAEB9C0), AL_C);
    time_text(t1, sizeof(t1), s_cur);
    time_text(t2, sizeof(t2), l);
    snprintf(b, sizeof(b), "%s / %s s", t1, t2);
    ui_text_box(s, F_SMALL, WX + WW - cw, IY, cw, 13, b, C_TEXT, AL_R);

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
    if (s_zoom > 1) {
        snprintf(b, sizeof(b), "x%d", s_zoom);
        ui_text_box(s, F_SMALL, WX + WW - 31, WY + 2, 28, 12, b, HEXC(0xFFC27A), AL_R);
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

    /* three mode buttons: same layout in each - key badge at a fixed inset, label centred on the button */
    static const char *const key[3] = { "L", "R", "START" };
    char tb[24];
    snprintf(tb, sizeof(tb), "Timed  %s", k_tname[s_timed]);
    const char *lb[3] = { "Auto chop", tb, s_tillEnd ? "Till end  on" : "Till end  off" };
    for (int i = 0; i < 3; i++) {
        int bx = i == 2 ? WX + WW - BW : WX + i * (BW + BG);
        ui_btn(s, bx, BY, BW, BH, "", 0, 0);
        /* same-size badge in every button, centred top to bottom; the label is centred in the space
           right of the badge, so all three buttons are built the same way */
        int kw = ui_key_badge_w(), kx = bx + 4, ky = BY + (BH - 11) / 2;
        ui_key_badge(s, kx, ky, kw, key[i]);
        int ax = kx + kw, aw = bx + BW - 4 - ax;
        ui_text_box(s, F_SMALL, ax, BY, aw, BH, lb[i], i == 2 && s_tillEnd ? HEXC(0xFFC27A) : C_TEXT, AL_C);
    }

    /* key map: 2 rows x 4 columns; badges right-aligned on one column so every label starts in line */
    gfx_fill(s, WX, LGY, WW, LGH, HEXC(0x2E373C));
    gfx_rect(s, WX, LGY, WW, LGH, C_LINE);
    audit_panel(WX, LGY, WW, LGH, "chop keys");
    static const char *const kk[8] = { "\x1F", "\x10", "\x12+\x10", "\x13+\x1F", "\x0E", "\x1E", "\x12+\x1E", "\x0F" };
    static const char *const kl[8] = { "scrub", "cut", "remove cut", "move cut", "listen", "next slice", "zoom", "done" };
    int colw = WW / 4, bcol = 38;
    for (int i = 0; i < 8; i++) {
        int cx = WX + (i % 4) * colw, cy = LGY + 4 + (i / 4) * 15;
        int gl, gr;
        ui_ink(F_SMALL, kk[i], &gl, &gr);
        ui_text(s, F_SMALL, cx + bcol - gr, cy, gr + 1, kk[i], C_TEXT);
        ui_text(s, F_SMALL, cx + bcol + 5, cy, colw - bcol - 8, kl[i], HEXC(0xC9D3D9));
    }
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
        timed(a, 1);
        return;
    }
    if (in->R && !in->L && ((in->rep & (BT_LEFT | BT_RIGHT)) || in->stickX)) {
        if (in->down & (BT_LEFT | BT_RIGHT)) hist_push(a);
        s_held = (in->down & (BT_LEFT | BT_RIGHT)) ? 0 : s_held + 1;
        int64_t step = (int64_t)px * (s_held > 24 ? 8 : s_held > 8 ? 2 : 1);
        int64_t d = (in->rep & BT_RIGHT) ? step : (in->rep & BT_LEFT) ? -step : (int64_t)in->stickX * (int64_t)px;
        move_cut(a, d);
        keep_cursor_in_view();
        if (s_scrubT) scrub(), s_scrubT = 0;
        return;
    }
    if (in->down & BT_START) {
        s_tillEnd ^= 1;
        app_status(a, s_tillEnd ? "\x0E plays from the cursor to the end" : "\x0E plays just the slice under the cursor");
        return;
    }
    if (in->L || in->R) return;
    uint32_t was = s_cur;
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
    if (s_cur != was && !(in->rep & (BT_UP | BT_DOWN))) scrub();
    if (in->down & BT_TRI) cut(a, s_cur);
    if (in->down & BT_CRO) play_from(s_cur);
    keep_cursor_in_view();
}

int chop_touch(App *a, In *in)
{
    if (!(in->tDown || in->tHeld)) return 0;
    int tx = in->tx, ty = in->ty;
    if (in->tDown && ty >= BY && ty < BY + BH && tx >= WX && tx < WX + WW) {
        int i = (tx - WX) / (BW + BG);
        if (i > 2) i = 2;
        if (i == 0) auto_chop(a);
        else if (i == 1) timed(a, 1);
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
    static int grab = -1;
    uint32_t at = s_view + (uint32_t)((uint64_t)(tx - WX) * sp / WW);
    if (at >= l) at = l - 1;
    uint32_t m[DSFL_SLICES];
    int n = marks(m);
    if (in->tDown) {
        grab = -1;
        for (int i = 1; i < n; i++) /* touching a cut line grabs it */
            if (m[i] >= s_view && m[i] < s_view + sp) {
                int x = WX + col_of(m[i], s_view, sp);
                if (tx >= x - 4 && tx <= x + 4) grab = i;
            }
        if (grab > 0) hist_push(a);
    }
    if (grab > 0 && in->tHeld) {
        s_cur = m[grab];
        move_cut(a, (int64_t)at - (int64_t)m[grab]);
        if (s_scrubT) scrub(), s_scrubT = 0;
        return 1;
    }
    s_cur = at;
    if (in->tDown && in->tDouble) cut(a, s_cur);
    else if (in->tDown) play_from(s_cur);
    else if (in->tHeld && in->tMoved) scrub();
    return 1;
}
