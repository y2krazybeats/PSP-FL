#include <stdio.h>
#include <string.h>
#include "pfl.h"
#include "skin.h"
#include "app.h"
#include "audio_ds.h"

#define RK_STRIP_Y (IN_Y + 1)
#define RK_Y (IN_Y + 6)
#define RK_RH 16
#define RK_ROWS 12
#define LED_CX 11
#define PAN_CX 25
#define VOL_CX 41
#define TRK_X 51
#define NAME_X 66
#define NAME_W 78
#define ST_X0 150
#define ST_W 8
#define RK_VIS 32
#define SELBAR_X 456

static uint8_t s_seen[DSFL_CHANNELS], s_glow[DSFL_CHANNELS];

static int step_x(int i) { return ST_X0 + i * 9 + (i / 4) * 2; }

static Col type_col(int t)
{
    switch (t) {
    case CH_SYNTH: return HEXC(0x56739A);
    case CH_ROMPLER: return HEXC(0x5E8A55);
    case CH_DRAW: return HEXC(0x8562A8);
    case CH_SYRUM: return HEXC(0x3A8890);
    case CH_SLICER: return HEXC(0x9A7759);
    case CH_QUAD: return HEXC(0x9A5C86);
    default: return C_NAME;
    }
}

static int pat_len(App *a)
{
    int n = a->proj.pat[a->proj.curPat].lenSteps;
    return n < 1 ? 16 : n;
}

static void notes_preview(App *a, Surf *s, int ch, int y, int len, int base)
{
    Project *p = &a->proj;
    int x0 = step_x(0), x1 = step_x(RK_VIS - 1) + ST_W;
    gfx_round(s, x0, y + 1, x1 - x0, RK_RH - 2, HEXC(0x2C3A40));
    int lo = 127, hi = 0;
    for (int i = 0; i < p->noteCount; i++) {
        const Note *n = &p->notes[i];
        if (n->pat != p->curPat || n->ch != ch) continue;
        if (n->key < lo) lo = n->key;
        if (n->key > hi) hi = n->key;
    }
    int span = hi - lo + 1 < 6 ? 6 : hi - lo + 1;
    int tStart = base * DSFL_TICKS_PER_STEP, tEnd = (base + RK_VIS < len ? base + RK_VIS : len) * DSFL_TICKS_PER_STEP;
    for (int i = 0; i < p->noteCount; i++) {
        const Note *n = &p->notes[i];
        if (n->pat != p->curPat || n->ch != ch || n->start >= tEnd || n->start + n->len <= tStart) continue;
        int xa = x0 + (n->start - tStart) * (x1 - x0) / (RK_VIS * DSFL_TICKS_PER_STEP);
        int xb = x0 + (n->start + n->len - tStart) * (x1 - x0) / (RK_VIS * DSFL_TICKS_PER_STEP);
        if (xa < x0) xa = x0;
        if (xb > x1) xb = x1;
        int yy = y + RK_RH - 4 - (n->key - lo) * (RK_RH - 7) / span;
        gfx_fill(s, xa, yy, xb - xa > 1 ? xb - xa - 1 : 1, 2, C_NOTE);
    }
}

void rack_draw(App *a, Surf *s)
{
    Project *p = &a->proj;
    Pattern *pt = &p->pat[p->curPat];
    int len = pat_len(a), base = a->rkPage * RK_VIS;
    char right[48];
    snprintf(right, sizeof(right), "%d steps%s   swing %d%%", len, len > RK_VIS ? (a->rkPage ? "  (2/2)" : "  (1/2)") : "", p->swing);
    ui_window(s, WIN_X, WIN_Y, WIN_W, WIN_H, "Channel rack", right);

    int head = -1;
    if (a->tr.playing && !p->songMode) head = a->tr.step % len;
    gfx_fill(s, step_x(0), RK_STRIP_Y, step_x(RK_VIS - 1) + ST_W - step_x(0), 3, C_SHADE);
    for (int i = 0; i < RK_VIS && base + i < len; i++)
        if ((base + i) % 4 == 0) gfx_fill(s, step_x(i), RK_STRIP_Y + 1, 1, 1, (base + i) % 16 == 0 ? C_TEXT : HEXC(0x6E7A82));
    if (head >= base && head < base + RK_VIS) gfx_fill(s, step_x(head - base), RK_STRIP_Y, ST_W, 3, C_ACCENT);

    for (int r = 0; r < RK_ROWS; r++) {
        int ch = a->rkScroll + r, y = RK_Y + r * RK_RH;
        if (ch > p->numChannels || (ch == p->numChannels && p->numChannels >= DSFL_CHANNELS)) break;
        if (ch == p->numChannels) {
            int cur = a->rkRow == ch;
            ui_btn(s, NAME_X, y + 1, NAME_W, RK_RH - 2, "+  add", 0, cur);
            break;
        }
        Channel *c = &p->ch[ch];
        uint8_t t = audio_trig_count(ch);
        if (t != s_seen[ch]) {
            s_seen[ch] = t;
            s_glow[ch] = 6;
        } else if (s_glow[ch]) s_glow[ch]--;
        int audible = engine_channel_audible(p, ch);
        ui_led(s, LED_CX, y + 7, audible, c->solo ? C_ACCENT : C_GREEN);
        audit_inside(LED_CX - 4, y + 3, 9, 9, LED_CX - 6, y, 13, RK_RH - 1, 1, "rack led");
        gfx_knob(s, PAN_CX, y + 7, 4, c->pan, -64, 63, 1, 0);
        gfx_knob(s, VOL_CX, y + 7, 4, c->vol, 0, 127, 0, 0);
        audit_obj(PAN_CX - 6, y + 1, 13, 13, "(pan)");
        audit_obj(VOL_CX - 6, y + 1, 13, 13, "(vol)");
        char tb[4];
        snprintf(tb, sizeof(tb), "%d", c->mixTrack);
        gfx_fill(s, TRK_X, y + 2, 12, RK_RH - 4, C_LCD);
        ui_text_box(s, F_SMALL, TRK_X, y + 2, 12, RK_RH - 4, c->mixTrack ? tb : "-", c->mixTrack ? C_LCD_TXT : HEXC(0x6E7A82), AL_C);
        int curName = a->rkRow == ch && a->rkCol < 0;
        Col nb = type_col(c->type);
        if (c->type == CH_SAMPLER && skin_is_light()) nb = C_BTN;
        if (c->color) nb = gfx_mix(HEXC(0x4A555C), PAT_COL(c->color - 1), 11);
        gfx_round(s, NAME_X, y + 1, NAME_W, RK_RH - 2, C_LINE);
        audit_border(NAME_X, y + 1, NAME_W, RK_RH - 2, 1, "name button");
        audit_inside(TRK_X, y + 2, 12, RK_RH - 4, TRK_X - 2, y, 16, RK_RH - 1, 1, "track box");
        gfx_grad(s, NAME_X + 1, y + 2, NAME_W - 2, RK_RH - 4, gfx_mix(nb, HEXC(0xFFFFFF), ch == a->sel ? 4 : 2), nb);
        if (s_glow[ch]) gfx_blend(s, NAME_X + 1, y + 2, NAME_W - 2, RK_RH - 4, HEXC(0xFFFFFF), s_glow[ch]);
        ui_text_box(s, F_SMALL, NAME_X + 5, y + 1, NAME_W - 9, RK_RH - 2, ui_fit(F_SMALL, c->name, NAME_W - 9), audible ? C_TEXT : HEXC(0x9AA6AD), AL_L);
        if (curName) ui_focus(s, NAME_X - 2, y - 1, NAME_W + 4, RK_RH + 2);
        Col fc;
        if (jam_friend_on(ch, &fc)) gfx_round(s, SELBAR_X, y + 2, 5, RK_RH - 4, fc);
        else if (ch == a->sel) gfx_round(s, SELBAR_X, y + 2, 5, RK_RH - 4, C_SEL_GREEN);
        else gfx_round(s, SELBAR_X, y + 2, 5, RK_RH - 4, HEXC(0x2E3539));

        if (p->notesIn[p->curPat][ch]) {
            notes_preview(a, s, ch, y, len, base);
            if (a->rkRow == ch && a->rkCol >= 0) ui_focus(s, step_x(0) - 2, y - 1, step_x(RK_VIS - 1) + ST_W - step_x(0) + 4, RK_RH + 2);
            continue;
        }
        for (int i = 0; i < RK_VIS && base + i < len; i++) {
            int st = base + i, x = step_x(i);
            Step *sp = &pt->steps[ch][st];
            int grp = (st / 4) & 1;
            Col top = grp ? HEXC(0x7D626A) : HEXC(0x606C73), bot = grp ? HEXC(0x6A5058) : HEXC(0x535E65);
            if (sp->on) {
                Col lit = gfx_mix(HEXC(0x9FAAB1), HEXC(0xEEF2F4), 6 + sp->vel * 10 / 127);
                top = lit;
                bot = gfx_mix(lit, HEXC(0x7E8990), 6);
            }
            gfx_round(s, x, y + 1, ST_W, RK_RH - 2, C_LINE);
            audit_border(x, y + 1, ST_W, RK_RH - 2, 1, "step");
            gfx_grad(s, x + 1, y + 2, ST_W - 2, RK_RH - 4, top, bot);
            if (sp->on > 1)
                for (int k = 0; k < sp->on; k++) gfx_fill(s, x + 2, y + 4 + k * 2, 4, 1, C_REC);
            if (sp->on && sp->pitch) gfx_fill(s, x + 2, y + RK_RH - 4, 4, 1, C_ACCENT);
            if (st == head) gfx_blend(s, x + 1, y + 2, ST_W - 2, RK_RH - 4, C_ACCENT, 5);
        }

        if (a->rkRow == ch && a->rkCol >= 0 && a->rkCol < RK_VIS && base + a->rkCol < len)
            ui_focus(s, step_x(a->rkCol) - 1, y, ST_W + 2, RK_RH);
    }
    int rows = p->numChannels + (p->numChannels < DSFL_CHANNELS);
    ui_scroll(s, 466, RK_Y, RK_ROWS * RK_RH, a->rkScroll, RK_ROWS, rows);
}

static void rack_combo(App *a, In *in)
{
    Project *p = &a->proj;
    int ch = a->rkRow, len = pat_len(a);
    char b[40];
    if (in->down & BT_SQU) {
        hist_push(a);
        app_lock();
        int d = engine_pattern_clone(p, p->curPat);
        app_unlock();
        if (d < 0) app_status(a, "No empty pattern to clone into");
        else {
            act_set_pattern(a, d);
            app_status(a, "Pattern cloned - editing the copy");
        }
        return;
    }
    if (ch >= p->numChannels) return;
    Channel *c = &p->ch[ch];
    if (in->down & BT_TRI) {
        act_channel_dup(a, ch);
        return;
    }
    if (in->down & BT_CIR) {
        hist_push(a);
        c->mute ^= 1;
        app_status(a, c->mute ? "Channel muted" : "Channel unmuted");
        return;
    }
    if (in->down & BT_CRO) {
        hist_push(a);
        c->solo ^= 1;
        app_status(a, c->solo ? "Channel solo on" : "Channel solo off");
        return;
    }
    Step *row = p->pat[p->curPat].steps[ch];
    if (in->rep & (BT_LEFT | BT_RIGHT)) {
        if (p->notesIn[p->curPat][ch]) {
            app_status(a, "Uses the piano roll - shift notes there");
            return;
        }
        hist_push(a);
        app_lock();
        Step t;
        if (in->rep & BT_RIGHT) {
            t = row[len - 1];
            memmove(&row[1], &row[0], sizeof(Step) * (len - 1));
            row[0] = t;
        } else {
            t = row[0];
            memmove(&row[0], &row[1], sizeof(Step) * (len - 1));
            row[len - 1] = t;
        }
        app_unlock();
        app_status(a, (in->rep & BT_RIGHT) ? "Steps shifted right" : "Steps shifted left");
        return;
    }
    if (in->rep & (BT_UP | BT_DOWN)) {
        int dv = (in->rep & BT_UP) ? 8 : -8, any = 0, last = 100;
        hist_push(a);
        app_lock();
        for (int i = 0; i < len; i++)
            if (row[i].on) {
                int v = (row[i].vel ? row[i].vel : 100) + dv;
                row[i].vel = (uint8_t)(v < 8 ? 8 : v > 127 ? 127 : v);
                last = row[i].vel, any = 1;
            }
        app_unlock();
        if (any) snprintf(b, sizeof(b), "Step velocity %d", last);
        else snprintf(b, sizeof(b), "No steps on this channel");
        app_status(a, b);
    }
}

static void rack_fill(App *a, int ch)
{
    static const int k_every[3] = { 4, 2, 8 };
    static int s_i, s_ch = -1, s_pat = -1;
    Project *p = &a->proj;
    if (p->notesIn[p->curPat][ch]) {
        app_status(a, "Uses the piano roll - can't fill steps");
        return;
    }
    if (s_ch == ch && s_pat == p->curPat) s_i = (s_i + 1) % 3;
    else s_i = 0;
    s_ch = ch, s_pat = p->curPat;
    int n = k_every[s_i], len = pat_len(a);
    Step *row = p->pat[p->curPat].steps[ch];
    hist_push(a);
    app_lock();
    for (int i = 0; i < len; i++) {
        row[i].on = (uint8_t)(i % n == 0);
        if (row[i].on && !row[i].vel) row[i].vel = 100;
    }
    app_unlock();
    char b[40];
    snprintf(b, sizeof(b), "Filled every %d steps (L+\x11 again)", n);
    app_status(a, b);
}

void rack_input(App *a, In *in)
{
    Project *p = &a->proj;
    int len = pat_len(a);
    int base = a->rkPage * RK_VIS;
    int visCols = len - base < RK_VIS ? len - base : RK_VIS;
    if (in->L && in->R) {
        rack_combo(a, in);
        return;
    }
    if (in->L && (in->down & BT_SQU)) {
        if (a->rkRow < p->numChannels) rack_fill(a, a->rkRow);
        return;
    }
    if (in->R && (in->down & BT_SQU)) {
        if (a->rkRow < p->numChannels) act_channel_clear(a, a->rkRow);
        return;
    }
    if (in->L) {
        if (in->rep & BT_UP) p->bpm = (uint16_t)engine_clamp_bpm(p->bpm + 1);
        if (in->rep & BT_DOWN) p->bpm = (uint16_t)engine_clamp_bpm(p->bpm - 1);
        if (in->rep & (BT_LEFT | BT_RIGHT)) {
            hist_push(a);
            int n = len + ((in->rep & BT_RIGHT) ? 4 : -4);
            if (n < 4) n = 4;
            if (n > DSFL_MAX_STEPS) n = DSFL_MAX_STEPS;
            app_lock();
            p->pat[p->curPat].lenSteps = (uint8_t)n;
            app_unlock();
            if (a->rkPage * RK_VIS >= n) a->rkPage = 0;
            char b[32];
            snprintf(b, sizeof(b), "Pattern length: %d steps", n);
            app_status(a, b);
        }
        return;
    }
    if (in->R) {
        if (in->rep & BT_UP) act_set_pattern(a, p->curPat - 1);
        if (in->rep & BT_DOWN) act_set_pattern(a, p->curPat + 1);
        if (in->rep & BT_RIGHT && (a->rkPage + 1) * RK_VIS < len) a->rkPage++;
        if (in->rep & BT_LEFT && a->rkPage > 0) a->rkPage--;
        if ((in->down & BT_CRO) && a->rkCol >= 0 && a->rkRow < p->numChannels) {
            Step *sp = &p->pat[p->curPat].steps[a->rkRow][base + a->rkCol];
            hist_push(a);
            app_lock();
            sp->on = (uint8_t)(sp->on >= 4 ? 1 : sp->on + 1);
            app_unlock();
        }
        return;
    }
    int rows = p->numChannels + (p->numChannels < DSFL_CHANNELS);
    if (in->rep & BT_UP) a->rkRow = (a->rkRow + rows - 1) % rows;
    if (in->rep & BT_DOWN) a->rkRow = (a->rkRow + 1) % rows;
    if (in->rep & BT_LEFT) a->rkCol = a->rkCol < 0 ? visCols - 1 : a->rkCol - 1;
    if (in->rep & BT_RIGHT) a->rkCol = a->rkCol >= visCols - 1 ? -1 : a->rkCol + 1;
    if (a->rkCol >= visCols) a->rkCol = visCols - 1;
    a->rkScroll = ui_keep_visible(a->rkRow, a->rkScroll, RK_ROWS, rows);
    if (a->rkRow < p->numChannels) a->sel = a->rkRow;

    if (a->rkRow >= p->numChannels) {
        if (in->down & (BT_CRO | BT_TRI)) {
            a->sndTarget = -1;
            act_set_screen(a, SC_BROWSER);
            app_status(a, "Pick a sound for the new channel");
        }
        return;
    }
    Channel *c = &p->ch[a->rkRow];
    if (in->down & BT_TRI) {
        a->overlay = OV_CHAN;
        a->chSel = 0;
        return;
    }
    if (a->rkCol < 0 || p->notesIn[p->curPat][a->rkRow]) {
        if (in->down & BT_CRO) {
            if (a->rkCol < 0) audio_trigger(a->rkRow, 0);
            else {
                act_set_screen(a, SC_ROLL);
                return;
            }
        }
        if (in->down & BT_CIR) {
            hist_push(a);
            c->mute ^= 1;
        }
        int dv = ui_knob_delta(in, 0, 127);
        if (dv) {
            int v = c->vol + dv;
            c->vol = (uint8_t)(v < 0 ? 0 : v > 127 ? 127 : v);
        }
        if (in->stickX) {
            int v = c->pan + in->stickX;
            c->pan = (int8_t)(v < -64 ? -64 : v > 63 ? 63 : v);
        }
        return;
    }
    Step *sp = &p->pat[p->curPat].steps[a->rkRow][base + a->rkCol];
    if (in->down & BT_CRO) {
        hist_push(a);
        app_lock();
        if (sp->on) sp->on = 0;
        else {
            sp->on = 1;
            if (!sp->vel) sp->vel = 100;
        }
        app_unlock();
        if (sp->on && !a->tr.playing) audio_trigger(a->rkRow, sp->pitch);
    }
    if (in->down & BT_CIR) {
        hist_push(a);
        app_lock();
        sp->on = 0;
        sp->pitch = 0;
        sp->vel = 100;
        app_unlock();
    }
    if (sp->on && in->stickY) {
        int v = sp->vel - in->stickY * 2;
        sp->vel = (uint8_t)(v < 1 ? 1 : v > 127 ? 127 : v);
        char b[24];
        snprintf(b, sizeof(b), "Velocity %d", sp->vel);
        app_status(a, b);
        a->statusT = 40;
    }
    if (sp->on && in->stickX) {
        int v = engine_clamp_pitch(sp->pitch + in->stickX);
        if (v != sp->pitch) {
            sp->pitch = (int8_t)v;
            if (!a->tr.playing) audio_trigger(a->rkRow, v);
            char b[24], kn[8];
            snprintf(b, sizeof(b), "Pitch %s", key_name(60 + v, kn));
            app_status(a, b);
            a->statusT = 40;
        }
    }
}

void rack_touch(App *a, In *in)
{
    Project *p = &a->proj;
    if (!in->tDown) return;
    int rows = p->numChannels + (p->numChannels < DSFL_CHANNELS);
    if (in->ty < RK_Y) return;
    int row = a->rkScroll + (in->ty - RK_Y) / RK_RH;
    if (row < 0 || row >= rows || row >= a->rkScroll + RK_ROWS) return;
    In f;
    memset(&f, 0, sizeof(f));
    a->rkRow = row;
    if (row < p->numChannels) a->sel = row;
    if (in->tx < NAME_X) {
        if (row < p->numChannels && in->tx < 18) {
            a->rkCol = -1;
            f.down = BT_CIR;
            rack_input(a, &f);
        }
        return;
    }
    if (in->tx < NAME_X + NAME_W) {
        a->rkCol = -1;
        f.down = in->tDouble && row < p->numChannels ? BT_TRI : BT_CRO;
        rack_input(a, &f);
        return;
    }
    int len = pat_len(a), base = a->rkPage * RK_VIS;
    for (int i = 0; i < RK_VIS && base + i < len; i++)
        if (in->tx >= step_x(i) && in->tx < step_x(i) + ST_W + 1) {
            a->rkCol = i;
            f.down = BT_CRO;
            rack_input(a, &f);
            return;
        }
}
