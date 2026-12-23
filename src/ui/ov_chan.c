#include <stdio.h>
#include <string.h>
#include "pfl.h"
#include "app.h"
#include "audio_ds.h"
#include "syrum_host.h"
#include "quad.h"
#include "../syrum/synth.h"

#define CW_X 44
#define CW_W 392
static int s_cwh = 222;
#define CW_H s_cwh
#define CW_Y (26 + (220 - s_cwh) / 2) /* leaves 4+ rows of window below the shadow, so no 1 px strip */
#define CX0 (CW_X + 8)
#define CXW (CW_W - 16)
#define CY (CW_Y + TITLE_H + 1)

enum {
    K_SOUND = 1, K_TRACK, K_VOL, K_PAN, K_PITCH, K_FINE, K_DRIVE, K_ATK, K_DEC, K_SUS, K_REL, K_CUT, K_RES, K_ARP, K_RATE, K_OCT, B_MUTE,
    B_SOLO, B_NAME, B_CLONE, B_CLEAR, B_DEL, B_SYRUM, B_COLOR, K_SLICE, K_REV
};

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

static const int k_sliceModes[] = { 0, 4, 8, 16, 32 };
#define N_SLICE_MODES 5
static int8_t s_sliceMode[DSFL_CHANNELS];

static const char *type_name(const Channel *c)
{
    if (c->type == CH_ROMPLER && audio_bank_of(c->samplePath, NULL) >= 0) return "Instrument";
    switch (c->type) {
    case CH_SYNTH: return "Citrus";
    case CH_ROMPLER: return "Rompler";
    case CH_SLICER: return "Slyce-X";
    case CH_DRAW: return "Wave Draw";
    case CH_SYRUM: return "Syrum";
    case CH_QUAD: return "Quadrosphere";
    default: return "Sampler";
    }
}

static void knob(Cell *k, int id, const char *lab, int v, int mn, int mx, int bip)
{
    memset(k, 0, sizeof(*k));
    k->kind = CK_KNOB;
    k->id = id;
    k->label = lab;
    k->v = v, k->mn = mn, k->mx = mx, k->bip = bip;
}

static void row(Cell *c, int n, int y)
{
    int w = CXW / n;
    for (int i = 0; i < n; i++) {
        c[i].x = (int16_t)(CX0 + (CXW - w * n) / 2 + i * w);
        c[i].y = (int16_t)y;
        c[i].w = (int16_t)w;
        c[i].h = 41;
    }
}

static int build(App *a, Cell *c)
{
    Channel *ch = &a->proj.ch[a->sel];
    int n = 0;
    memset(c, 0, sizeof(Cell) * 2);
    c[0].kind = CK_WIDE, c[0].id = K_SOUND, c[0].label = type_name(ch);
    c[0].x = CX0, c[0].y = CY + 6, c[0].w = 252, c[0].h = 16;
    const char *lab = ch->type == CH_SYRUM ? (const char *)a->proj.syrum : audio_label(a->sel);
    if (ch->type == CH_QUAD) lab = quad_preset_name(quad_params(ch)[QG_PRESET]);
    if (ch->type == CH_ROMPLER && strchr(ch->samplePath, '/')) lab = strrchr(ch->samplePath, '/') + 1;
    if (lab[0] >= '0' && lab[0] <= '9' && lab[1] >= '0' && lab[1] <= '9' && lab[2] >= '0' && lab[2] <= '9' && lab[3] == ' ') lab += 4;
    if (!strncmp(lab, "samples/", 8)) lab += 8;
    snprintf(c[0].val, sizeof(c[0].val), "%s", lab);
    c[1].kind = CK_WIDE, c[1].id = K_TRACK, c[1].label = "Mixer";
    c[1].x = CX0 + 260, c[1].y = CY + 6, c[1].w = CXW - 260, c[1].h = 16;
    c[1].v = ch->mixTrack, c[1].mx = DSFL_MIX_INSERTS;
    snprintf(c[1].val, sizeof(c[1].val), "%d %s", ch->mixTrack, ch->mixTrack ? a->proj.mix[ch->mixTrack].name : "Master");
    n = 2;
    Cell *r1 = &c[n];
    knob(&c[n++], K_VOL, "VOL", ch->vol, 0, 127, 0);
    snprintf(c[n - 1].val, 28, "%d%%", ch->vol * 100 / 100);
    knob(&c[n++], K_PAN, "PAN", ch->pan, -64, 63, 1);
    if (ch->pan) snprintf(c[n - 1].val, 28, "%c%d", ch->pan < 0 ? 'L' : 'R', ch->pan < 0 ? -ch->pan : ch->pan);
    else snprintf(c[n - 1].val, 28, "C");
    knob(&c[n++], K_PITCH, "PITCH", ch->pitch, -24, 24, 1);
    snprintf(c[n - 1].val, 28, "%+d", ch->pitch);
    knob(&c[n++], K_FINE, "FINE", ch->fine, -50, 50, 1);
    snprintf(c[n - 1].val, 28, "%+dc", ch->fine);
    knob(&c[n++], K_DRIVE, "DRIVE", ch->drive, 0, 127, 0);
    if (ch->drive) snprintf(c[n - 1].val, 28, "%d%%", ch->drive * 100 / 127);
    else snprintf(c[n - 1].val, 28, "off");
    row(r1, 5, CY + 72);
    int env = ch->type == CH_SYNTH || ch->type == CH_ROMPLER || ch->type == CH_DRAW || ch->type == CH_QUAD;
    int arp = ch->type != CH_SAMPLER && ch->type != CH_SLICER;
    int smp = !arp;
    s_cwh = 222;
    if (smp) {
        int w = (CXW - 8) / 2;
        memset(&c[n], 0, sizeof(Cell) * 2);
        c[n].kind = CK_WIDE, c[n].id = K_SLICE, c[n].label = "Slyce-X";
        c[n].x = (int16_t)CX0, c[n].y = (int16_t)(CY + 128), c[n].w = (int16_t)w, c[n].h = 16;
        if (ch->type == CH_SLICER) {
            int m = s_sliceMode[a->sel];
            if (m == 5) snprintf(c[n].val, sizeof(c[n].val), "%d slices (chopped)", ch->nSlices);
            else snprintf(c[n].val, sizeof(c[n].val), m ? "%d even slices" : "%d slices (auto)", ch->nSlices);
        } else snprintf(c[n].val, sizeof(c[n].val), "off");
        n++;
        c[n].kind = CK_WIDE, c[n].id = K_REV, c[n].label = "Reverse";
        c[n].x = (int16_t)(CX0 + w + 8), c[n].y = (int16_t)(CY + 128), c[n].w = (int16_t)(CXW - w - 8), c[n].h = 16;
        snprintf(c[n].val, sizeof(c[n].val), "%s", (ch->flags & CH_FLAG_REV) ? "on" : "off");
        n++;
    }
    if (env || arp) {
        Cell *r2 = &c[n];
        int m = 0;
        if (env) {
            static const char *l[] = { "ATK", "DEC", "SUS", "REL", "CUT", "RES" };
            static const int k[] = { SP_ATK, SP_DEC, SP_SUS, SP_REL, SP_CUT, SP_RES };
            int cnt = ch->type == CH_SYNTH ? 6 : 5;
            for (int i = 0; i < cnt; i++) {
                knob(&c[n++], K_ATK + i, (i == 4 && ch->type != CH_SYNTH) ? "TONE" : l[i], ch->prm[k[i]], 0, 127, 0);
                snprintf(c[n - 1].val, 28, "%d", ch->prm[k[i]] * 100 / 127);
                m++;
            }
        }
        knob(&c[n++], K_ARP, "ARP", ch->arpMode, 0, ARP_MODES - 1, 0);
        snprintf(c[n - 1].val, 28, "%.5s", engine_arp_mode_name(ch->arpMode));
        knob(&c[n++], K_RATE, "RATE", ch->arpRate, 0, ARP_RATES - 1, 0);
        snprintf(c[n - 1].val, 28, "%.5s", engine_arp_rate_name(ch->arpRate));
        m += 2;
        if (!env) {
            knob(&c[n++], K_OCT, "OCT", ch->arpOct ? ch->arpOct : 1, 1, 3, 0);
            snprintf(c[n - 1].val, 28, "%d", ch->arpOct ? ch->arpOct : 1);
            m++;
        }
        row(r2, m, CY + 120);
    }
    static const struct {
        int id;
        const char *l;
    } btn[] = { { B_MUTE, "MUTE" }, { B_SOLO, "SOLO" }, { B_NAME, "RENAME" }, { B_COLOR, "COLOR" }, { B_CLONE, "CLONE" },
        { B_CLEAR, "CLEAR" }, { B_DEL, "DELETE" } };
    int nb = 7, gap = 6, bx = CX0, bw = (CXW - 6 * gap) / 7, by = CW_Y + CW_H - 24;
    if (ch->type == CH_SYRUM || ch->type == CH_QUAD) {
        memset(&c[n], 0, sizeof(Cell));
        c[n].kind = CK_BTN, c[n].id = B_SYRUM, c[n].label = ch->type == CH_QUAD ? "EDIT" : "SYRUM";
        c[n].x = (int16_t)bx, c[n].y = (int16_t)by, c[n].w = 46, c[n].h = 16;
        n++;
        bx += 51;
        gap = 5;
        bw = (CXW - 51 - 6 * gap) / 7;
    }
    for (int i = 0; i < nb; i++) {
        memset(&c[n], 0, sizeof(Cell));
        c[n].kind = CK_BTN, c[n].id = btn[i].id, c[n].label = btn[i].l;
        c[n].x = (int16_t)(bx + i * (bw + gap)), c[n].y = (int16_t)by, c[n].w = (int16_t)bw, c[n].h = 16;
        c[n].on = (btn[i].id == B_MUTE && ch->mute) || (btn[i].id == B_SOLO && ch->solo);
        n++;
    }
    return n;
}

static void display(App *a, Surf *s, int x, int y, int w, int h)
{
    Channel *ch = &a->proj.ch[a->sel];
    gfx_fill(s, x, y, w, h, C_LCD);
    gfx_hline(s, x, y + h / 2, w, HEXC(0x2A3438));
    if (ch->type == CH_SYRUM && syrum_host_ready()) {
        static int16_t wv[400];
        int n = w - 4 > 400 ? 400 : w - 4;
        syrum_morph_view(0, wv, n);
        for (int i = 1; i < n; i++)
            gfx_line(s, x + 2 + i - 1, y + h / 2 - wv[i - 1] * (h / 2 - 3) / 32768, x + 2 + i, y + h / 2 - wv[i] * (h / 2 - 3) / 32768,
                HEXC(0x4FD6E0));
        return;
    }
    if (ch->type == CH_SYNTH || ch->type == CH_ROMPLER || ch->type == CH_DRAW || ch->type == CH_QUAD) {
        int at = ch->prm[SP_ATK], de = ch->prm[SP_DEC], su = ch->prm[SP_SUS], re = ch->prm[SP_REL];
        int tot = at + de + re + 64;
        int x1 = x + 4 + (w - 8) * at / tot, x2 = x1 + (w - 8) * de / tot, x3 = x2 + (w - 8) * 64 / tot, x4 = x3 + (w - 8) * re / tot;
        int top = y + 4, bot = y + h - 4, sy = bot - (bot - top) * su / 127;
        gfx_line(s, x + 4, bot, x1, top, C_GREEN);
        gfx_line(s, x1, top, x2, sy, C_GREEN);
        gfx_line(s, x2, sy, x3, sy, C_GREEN);
        gfx_line(s, x3, sy, x4, bot, C_GREEN);
        return;
    }
    const int8_t *wv = audio_wave(a->sel);
    if (wv) ui_wave16(s, x + 2, y + 2, w - 4, h - 4, wv, C_GREEN);
    uint32_t tot = audio_slice_frames(a->sel);
    if (ch->type == CH_SLICER && tot)
        for (int i = 1; i < ch->nSlices && i < DSFL_SLICES; i++) {
            int lx = x + 2 + (int)((uint64_t)ch->slice[i] * (uint32_t)(w - 4) / tot);
            if (lx > x + 2 && lx < x + w - 2) gfx_vline(s, lx, y + 2, h - 4, C_ACCENT);
        }
}

void chan_draw(App *a, Surf *s)
{
    Cell c[32];
    int n = build(a, c);
    if (a->chSel >= n) a->chSel = n - 1;
    char t[40];
    snprintf(t, sizeof(t), "Channel settings - %s", a->proj.ch[a->sel].name);
    ui_dialog(s, CW_X, CW_Y, CW_W, CW_H, t);
    display(a, s, CX0, CY + 28, CXW, 36);
    cells_draw(s, c, n, a->chSel);
}

static void set(App *a, int id, int v)
{
    Channel *c = &a->proj.ch[a->sel];
    app_lock();
    switch (id) {
    case K_TRACK: c->mixTrack = (uint8_t)clampi(v, 0, DSFL_MIX_INSERTS); break;
    case K_VOL: c->vol = (uint8_t)clampi(v, 0, 127); break;
    case K_PAN: c->pan = (int8_t)clampi(v, -64, 63); break;
    case K_PITCH: c->pitch = (int8_t)clampi(v, -24, 24); break;
    case K_FINE: c->fine = (int8_t)clampi(v, -50, 50); break;
    case K_DRIVE: c->drive = (uint8_t)clampi(v, 0, 127); break;
    case K_ATK: c->prm[SP_ATK] = (uint8_t)clampi(v, 0, 127); break;
    case K_DEC: c->prm[SP_DEC] = (uint8_t)clampi(v, 0, 127); break;
    case K_SUS: c->prm[SP_SUS] = (uint8_t)clampi(v, 0, 127); break;
    case K_REL: c->prm[SP_REL] = (uint8_t)clampi(v, 0, 127); break;
    case K_CUT: c->prm[SP_CUT] = (uint8_t)clampi(v, 0, 127); break;
    case K_RES: c->prm[SP_RES] = (uint8_t)clampi(v, 0, 127); break;
    case K_ARP: c->arpMode = (uint8_t)clampi(v, 0, ARP_MODES - 1); break;
    case K_RATE: c->arpRate = (uint8_t)clampi(v, 0, ARP_RATES - 1); break;
    case K_OCT: c->arpOct = (uint8_t)clampi(v, 1, 3); break;
    }
    app_unlock();
}

void chan_mark_custom(int ch)
{
    if (ch >= 0 && ch < DSFL_CHANNELS) s_sliceMode[ch] = 5;
}

int chan_focus_slice(App *a)
{
    Cell c[32];
    int n = build(a, c);
    return a->chSel >= 0 && a->chSel < n && c[a->chSel].id == K_SLICE;
}

void chan_input(App *a, In *in)
{
    Cell c[32];
    int n = build(a, c);
    if ((in->down & BT_TRI) && a->chSel >= 0 && a->chSel < n && c[a->chSel].id == K_SLICE) {
        if (!audio_frames(a->sel)) app_status(a, "Load a sample first");
        else chop_open(a);
        return;
    }
    if (in->down & (BT_CIR | BT_TRI)) {
        a->overlay = OV_NONE;
        return;
    }
    In nav = *in;
    if (in->L || in->R) nav.rep = 0;
    a->chSel = cells_nav(c, n, a->chSel, &nav);
    Cell *k = &c[a->chSel];
    int d = ui_knob_delta(in, k->mn, k->mx);
    if (d && (k->kind == CK_KNOB || k->id == K_TRACK)) {
        if (in->rep & (BT_UP | BT_DOWN | BT_LEFT | BT_RIGHT)) hist_push(a);
        set(a, k->id, k->v + d);
        if ((k->id == K_PITCH || k->id == K_FINE) && !a->tr.playing && (in->rep & (BT_UP | BT_DOWN | BT_LEFT | BT_RIGHT))) audio_trigger(a->sel, 0);
    }
    if (!(in->down & BT_CRO)) return;
    Channel *ch = &a->proj.ch[a->sel];
    switch (k->id) {
    case K_SOUND:
        a->sndTarget = a->sel;
        act_set_screen(a, SC_BROWSER);
        app_status(a, "Pick the new sound for this channel");
        break;
    case K_TRACK:
        hist_push(a);
        set(a, K_TRACK, (ch->mixTrack + 1) % (DSFL_MIX_INSERTS + 1));
        break;
    case K_SLICE: {
        if (!audio_frames(a->sel)) {
            app_status(a, "Load a sample first");
            break;
        }
        hist_push(a);
        int m = ch->type == CH_SLICER ? s_sliceMode[a->sel] + 1 : 0;
        if (m >= N_SLICE_MODES) {
            audio_slicer_off(a->sel);
            s_sliceMode[a->sel] = 0;
            app_status(a, "Slyce-X off - plays the whole sample");
            break;
        }
        s_sliceMode[a->sel] = (int8_t)m;
        int got = audio_slicer_make(a->sel, k_sliceModes[m]);
        char b[64], kn[8], kn2[8];
        if (m == 0 && got < 2) {
            s_sliceMode[a->sel] = 2;
            got = audio_slicer_make(a->sel, k_sliceModes[2]);
            snprintf(b, sizeof(b), "No clear hits - cut into %d even slices (%s up)", got, key_name(DSFL_ROOT_KEY, kn));
        } else if (got > 0)
            snprintf(b, sizeof(b), "%d slices on %s - %s, play them in the piano roll", got, key_name(DSFL_ROOT_KEY, kn),
                key_name(DSFL_ROOT_KEY + got - 1, kn2));
        else snprintf(b, sizeof(b), "Couldn't slice this sample");
        app_status(a, b);
        break;
    }
    case K_REV:
        hist_push(a);
        if (audio_reverse(a->sel)) {
            app_status(a, (ch->flags & CH_FLAG_REV) ? "Reversed" : "Reverse off");
            if (!a->tr.playing) audio_trigger(a->sel, 0);
        } else app_status(a, "Reverse works on WAVs you loaded");
        break;
    case B_SYRUM:
        if (ch->type == CH_QUAD) {
            quad_open(a);
            break;
        }
        a->overlay = OV_SYRUM;
        a->syPage = a->sySel = 0;
        break;
    case B_MUTE: hist_push(a); ch->mute ^= 1; break;
    case B_SOLO: hist_push(a); ch->solo ^= 1; break;
    case B_NAME: kb_open(a, KB_CHANNEL, ch->name); break;
    case B_COLOR: colour_open(a, COL_CHANNEL, a->sel); break;
    case B_CLONE: act_channel_dup(a, a->sel); a->overlay = OV_NONE; break;
    case B_CLEAR: act_channel_clear(a, a->sel); break;
    case B_DEL: act_channel_delete(a, a->sel); a->overlay = OV_NONE; break;
    default: if (!a->tr.playing) audio_trigger(a->sel, 0); break;
    }
}

int chan_touch(App *a, In *in)
{
    Cell c[32];
    int n = build(a, c);
    static int drag = -1, v0;
    if (in->tUp) {
        drag = -1;
        return 1;
    }
    if (in->tDown) {
        if (in->tx < CW_X || in->tx >= CW_X + CW_W || in->ty < CW_Y || in->ty >= CW_Y + CW_H) {
            a->overlay = OV_NONE;
            return 1;
        }
        int i = cells_hit(c, n, in->tx, in->ty);
        if (i < 0) return 1;
        a->chSel = i;
        if (c[i].kind == CK_KNOB) {
            drag = i, v0 = c[i].v;
            hist_push(a);
            return 1;
        }
        In f;
        memset(&f, 0, sizeof(f));
        f.down = BT_CRO;
        chan_input(a, &f);
        return 1;
    }
    if (drag >= 0 && drag < n && c[drag].kind == CK_KNOB) {
        int range = c[drag].mx - c[drag].mn;
        int v = v0 + (in->tsy - in->ty) * range / 80;
        set(a, c[drag].id, v);
    }
    return 1;
}
