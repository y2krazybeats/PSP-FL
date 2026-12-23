#include "presets.h"
#include <string.h>
#include <stdio.h>
#include <math.h>

#define S(id, v) p->p[id] = (int8_t)(v)
#define WT_FRAME(f) ((f) * 127 / 7)

static void osc(SyrPatch *p, int o, int tbl, int wt, int uni, int det, int oct, int lvl)
{
    int b = o * OSC_STRIDE;
    S(P_A_ON + b, 1);
    S(P_A_TBL + b, tbl);
    S(P_A_WT + b, wt);
    S(P_A_UNI + b, uni);
    S(P_A_DET + b, det);
    S(P_A_OCT + b, oct);
    S(P_A_LVL + b, lvl);
}
static void env1(SyrPatch *p, int a, int d, int s, int r)
{
    S(P_E1_A, a);
    S(P_E1_D, d);
    S(P_E1_S, s);
    S(P_E1_R, r);
}
static void env2(SyrPatch *p, int a, int d, int s, int r, int amt)
{
    S(P_E2_A, a);
    S(P_E2_D, d);
    S(P_E2_S, s);
    S(P_E2_R, r);
    S(P_E2_AMT, amt);
}
static void filt(SyrPatch *p, int type, int cut, int res)
{
    S(P_F_ON, 1);
    S(P_F_TYPE, type);
    S(P_F_CUT, cut);
    S(P_F_RES, res);
}
static void lfo(SyrPatch *p, int i, int shape, int rate, int depth, int dest)
{
    int b = i * LFO_STRIDE;
    S(P_L1_SHAPE + b, shape);
    S(P_L1_RATE + b, rate);
    S(P_L1_DEPTH + b, depth);
    S(P_L1_DEST + b, dest);
}
static void verb(SyrPatch *p, int size, int mix)
{
    S(P_RV_SIZE, size);
    S(P_RV_MIX, mix);
}
static void dly(SyrPatch *p, int time, int fb, int mix)
{
    S(P_DL_TIME, time);
    S(P_DL_FDBK, fb);
    S(P_DL_MIX, mix);
}
static void dist(SyrPatch *p, int mode, int drive, int mix)
{
    S(P_D_MODE, mode);
    S(P_D_DRIVE, drive);
    S(P_D_MIX, mix);
}

static void p_init(SyrPatch *p) { osc(p, 0, 0, WT_FRAME(4), 1, 25, 0, 95); }
static void p_supersaw(SyrPatch *p)
{
    osc(p, 0, 0, WT_FRAME(4), 7, 42, 0, 100);
    S(P_A_BLEND, 92);
    osc(p, 1, 0, WT_FRAME(4), 4, 30, 1, 45);
    filt(p, FT_LP12, 104, 14);
    env1(p, 2, 80, 105, 62);
    verb(p, 96, 42);
    dly(p, 82, 45, 22);
}
static void p_globell(SyrPatch *p)
{
    osc(p, 0, 4, 64, 1, 0, 0, 100);
    osc(p, 1, 0, 0, 1, 0, 1, 55);
    S(P_F_ON, 0);
    env1(p, 0, 78, 0, 74);
    verb(p, 104, 52);
    dly(p, 82, 52, 30);
}
static void p_pluck(SyrPatch *p)
{
    osc(p, 0, 0, 40, 3, 22, 0, 100);
    filt(p, FT_LP24, 48, 34);
    env2(p, 0, 58, 0, 50, 44);
    env1(p, 0, 72, 22, 48);
    verb(p, 80, 30);
}
static void p_reese(SyrPatch *p)
{
    osc(p, 0, 0, WT_FRAME(4), 2, 36, -1, 100);
    osc(p, 1, 0, WT_FRAME(4), 2, 55, -1, 85);
    filt(p, FT_LP24, 46, 22);
    S(P_F_DRIVE, 44);
    lfo(p, 1, LS_SINE, 28, 34, LD_CUT);
    lfo(p, 0, LS_SINE, 60, 0, LD_OFF);
    S(P_POLY, 1);
    S(P_LEGATO, 1);
    S(P_GLIDE, 52);
    dist(p, DM_TUBE, 30, 30);
    env1(p, 0, 80, 127, 30);
}
static void p_wobble(SyrPatch *p)
{
    osc(p, 0, 5, 30, 2, 18, -1, 100);
    lfo(p, 0, LS_SINE, 70, 100, LD_WTA);
    lfo(p, 1, LS_SINE, 70, 80, LD_CUT);
    filt(p, FT_LP12, 66, 62);
    S(P_POLY, 1);
    S(P_LEGATO, 1);
    dist(p, DM_TUBE, 50, 38);
    env1(p, 0, 80, 127, 24);
}
static void p_choir(SyrPatch *p)
{
    osc(p, 0, 2, 0, 5, 24, 0, 100);
    lfo(p, 0, LS_TRI, 22, 70, LD_WTA);
    filt(p, FT_LP12, 96, 10);
    env1(p, 62, 90, 112, 84);
    verb(p, 116, 66);
}
static void p_sweep(SyrPatch *p)
{
    osc(p, 0, 3, 20, 4, 30, 0, 100);
    osc(p, 1, 1, 40, 2, 20, -1, 55);
    lfo(p, 0, LS_SINE, 14, 112, LD_WTA);
    lfo(p, 1, LS_TRI, 18, 50, LD_WTB);
    env1(p, 74, 90, 104, 92);
    verb(p, 112, 70);
    dly(p, 90, 50, 26);
}
static void p_sync(SyrPatch *p)
{
    osc(p, 0, 6, 54, 3, 24, 0, 100);
    lfo(p, 0, LS_TRI, 56, 52, LD_WTA);
    S(P_POLY, 1);
    S(P_LEGATO, 1);
    S(P_GLIDE, 40);
    dly(p, 82, 48, 30);
    dist(p, DM_TUBE, 30, 25);
    env1(p, 0, 80, 110, 40);
}
static void p_fold(SyrPatch *p)
{
    osc(p, 0, 7, 50, 1, 0, -1, 100);
    lfo(p, 0, LS_SAW, 64, 92, LD_WTA);
    filt(p, FT_LP12, 72, 40);
    S(P_F_DRIVE, 50);
    S(P_POLY, 1);
    dist(p, DM_HARD, 40, 30);
    env1(p, 0, 80, 127, 26);
}
static void p_chip(SyrPatch *p)
{
    osc(p, 0, 8, 84, 1, 0, 0, 100);
    S(P_F_ON, 0);
    env1(p, 0, 60, 64, 26);
    dly(p, 66, 56, 38);
    S(P_POLY, 4);
}
static void p_strings(SyrPatch *p)
{
    osc(p, 0, 1, 18, 5, 32, 0, 100);
    lfo(p, 0, LS_TRI, 30, 52, LD_WTA);
    filt(p, FT_LP12, 84, 8);
    env1(p, 56, 90, 110, 82);
    verb(p, 108, 58);
}
static void p_sub(SyrPatch *p)
{
    osc(p, 0, 0, 0, 1, 0, -1, 110);
    S(P_F_ON, 0);
    env1(p, 0, 98, 0, 60);
    S(P_GLIDE, 44);
    S(P_POLY, 1);
    S(P_LEGATO, 1);
    dist(p, DM_TUBE, 36, 42);
}
static void p_darkkeys(SyrPatch *p)
{
    osc(p, 0, 0, 36, 2, 14, 0, 100);
    osc(p, 1, 4, 40, 1, 0, 0, 42);
    filt(p, FT_LP12, 58, 18);
    env2(p, 0, 70, 20, 60, 24);
    env1(p, 0, 86, 60, 70);
    verb(p, 96, 48);
}
static void p_digilead(SyrPatch *p)
{
    osc(p, 0, 5, 90, 4, 30, 0, 100);
    lfo(p, 0, LS_SINE, 76, 4, LD_PITCH);
    S(P_L1_RISE, 82);
    S(P_POLY, 1);
    S(P_LEGATO, 1);
    S(P_GLIDE, 30);
    dly(p, 82, 40, 28);
    verb(p, 90, 28);
    env1(p, 0, 80, 115, 40);
}
static void p_drawme(SyrPatch *p)
{
    osc(p, 0, SYR_USER_TABLE, 0, 3, 24, 0, 100);
    lfo(p, 0, LS_TRI, 30, 0, LD_WTA);
    filt(p, FT_LP12, 110, 10);
    env1(p, 0, 80, 100, 50);
    verb(p, 90, 34);
    for (int f = 0; f < SYR_FRAMES; f++)
        for (int i = 0; i < SYR_DRAW_N; i++) {
            double t = i / (double)SYR_DRAW_N, k = f / 7.0;
            double s = sin(2 * M_PI * t), w = 1.0 - 2.0 * t;
            p->user[0][f][i] = (int8_t)(110 * ((1 - k) * s + k * w));
        }
}

enum { T_BASIC, T_PWM, T_FORMANT, T_SWEEP, T_BELL, T_MONSTER, T_SYNC, T_FOLD, T_BITSTEP, T_8BIT };
static void vib(SyrPatch *p, int depth, int rise)
{
    lfo(p, 0, LS_SINE, 80, depth, LD_PITCH);
    S(P_L1_RISE, rise);
}

static void p_munni(SyrPatch *p)
{
    osc(p, 0, T_8BIT, 40, 2, 12, 0, 100);
    osc(p, 1, T_8BIT, 64, 1, 0, 0, 40);
    lfo(p, 1, LS_TRI, 38, 40, LD_WTAB);
    filt(p, FT_LP12, 110, 8);
    env1(p, 0, 80, 105, 40);
    vib(p, 3, 82);
    dly(p, 81, 36, 22);
    verb(p, 76, 18);
    S(P_POLY, 4);
    S(P_MASTER, 118);
}
static void p_rage(SyrPatch *p)
{
    osc(p, 0, T_BASIC, 82, 7, 55, 0, 100);
    S(P_A_BLEND, 110);
    osc(p, 1, T_BASIC, 82, 3, 30, -1, 70);
    lfo(p, 0, LS_TRI, 38, 45, LD_WTAB);
    filt(p, FT_LP12, 116, 6);
    S(P_F_DRIVE, 40);
    env1(p, 0, 80, 120, 42);
    dist(p, DM_TUBE, 62, 55);
    S(P_D_TONE, 92);
    S(P_POLY, 1);
    S(P_LEGATO, 1);
    S(P_GLIDE, 46);
    verb(p, 96, 30);
    dly(p, 81, 30, 14);
    S(P_MASTER, 40);
}
static void p_glolead(SyrPatch *p)
{
    osc(p, 0, T_PWM, 64, 3, 20, 0, 100);
    osc(p, 1, T_BASIC, WT_FRAME(6), 1, 0, 1, 38);
    lfo(p, 1, LS_SINE, 38, 60, LD_WTA);
    filt(p, FT_LP12, 100, 10);
    env1(p, 10, 85, 92, 55);
    vib(p, 4, 72);
    verb(p, 92, 30);
    dly(p, 106, 30, 20);
}
static void p_pluggbell(SyrPatch *p)
{
    osc(p, 0, T_BELL, 64, 1, 0, 0, 100);
    lfo(p, 0, LS_TRI, 46, 56, LD_WTA);
    osc(p, 1, T_BASIC, 0, 1, 0, 1, 55);
    S(P_F_ON, 0);
    env1(p, 0, 82, 0, 78);
    dly(p, 96, 46, 30);
    verb(p, 102, 40);
}
static void p_pluggkeys(SyrPatch *p)
{
    osc(p, 0, T_BASIC, WT_FRAME(2), 2, 8, 0, 100);
    osc(p, 1, T_FOLD, 50, 1, 0, 0, 34);
    lfo(p, 0, LS_SINE, 38, 50, LD_WTAB);
    filt(p, FT_LP12, 80, 12);
    env2(p, 0, 70, 20, 60, 25);
    env1(p, 0, 92, 35, 70);
    dist(p, DM_TUBE, 20, 25);
    verb(p, 90, 30);
}
static void p_futurechords(SyrPatch *p)
{
    osc(p, 0, T_BASIC, WT_FRAME(4), 7, 48, 0, 100);
    osc(p, 1, T_BASIC, WT_FRAME(4), 5, 40, 1, 60);
    filt(p, FT_LP12, 98, 15);
    env1(p, 5, 90, 110, 70);
    lfo(p, 1, LS_RAMP, 82, 110, LD_LEVEL);
    lfo(p, 0, LS_TRI, 53, 50, LD_WTAB);
    verb(p, 110, 45);
}
static void p_brass(SyrPatch *p)
{
    osc(p, 0, T_BASIC, WT_FRAME(4), 4, 25, 0, 100);
    osc(p, 1, T_PWM, 64, 1, 0, 0, 60);
    lfo(p, 0, LS_TRI, 53, 60, LD_WTB);
    filt(p, FT_LP24, 50, 20);
    env2(p, 30, 72, 40, 50, 50);
    env1(p, 20, 80, 90, 45);
    verb(p, 90, 25);
}
static void p_flute(SyrPatch *p)
{
    osc(p, 0, T_FORMANT, 64, 1, 0, 0, 100);
    lfo(p, 1, LS_SINE, 38, 62, LD_WTA);
    osc(p, 1, T_BASIC, 0, 1, 0, 1, 60);
    filt(p, FT_LP12, 95, 5);
    env1(p, 45, 90, 110, 60);
    vib(p, 5, 85);
    S(P_POLY, 1);
    S(P_LEGATO, 1);
    S(P_GLIDE, 25);
    verb(p, 105, 45);
    S(P_A_LVL, 127);
    S(P_MASTER, 127);
}
static void p_vocalchop(SyrPatch *p)
{
    osc(p, 0, T_FORMANT, 64, 2, 12, 0, 100);
    lfo(p, 0, LS_SH, 97, 64, LD_WTA);
    filt(p, FT_LP12, 105, 8);
    env1(p, 0, 75, 60, 40);
    dly(p, 81, 30, 25);
    verb(p, 90, 30);
}
static void p_sadpad(SyrPatch *p)
{
    osc(p, 0, T_PWM, 64, 5, 35, 0, 100);
    osc(p, 1, T_FORMANT, 64, 3, 25, 0, 50);
    lfo(p, 0, LS_TRI, 38, 62, LD_WTAB);
    filt(p, FT_LP12, 88, 8);
    env1(p, 80, 100, 110, 95);
    verb(p, 120, 70);
    S(P_MASTER, 78);
}
static void p_growl(SyrPatch *p)
{
    osc(p, 0, T_MONSTER, 64, 2, 15, -1, 100);
    osc(p, 1, T_FORMANT, 0, 1, 0, -1, 60);
    lfo(p, 0, LS_SINE, 97, 110, LD_WTAB);
    lfo(p, 1, LS_TRI, 97, 70, LD_CUT);
    filt(p, FT_LP12, 80, 70);
    S(P_F_DRIVE, 70);
    dist(p, DM_FOLD, 40, 40);
    S(P_POLY, 1);
    S(P_LEGATO, 1);
    S(P_GLIDE, 20);
    env1(p, 0, 80, 127, 25);
    S(P_MASTER, 82);
}
static void p_acid(SyrPatch *p)
{
    osc(p, 0, T_BASIC, 82, 1, 0, -1, 100);
    lfo(p, 0, LS_TRI, 53, 45, LD_WTA);
    filt(p, FT_LP24, 40, 110);
    S(P_F_DRIVE, 40);
    env2(p, 0, 65, 0, 40, 55);
    S(P_POLY, 1);
    S(P_LEGATO, 1);
    S(P_GLIDE, 30);
    dist(p, DM_TUBE, 50, 45);
    dly(p, 81, 35, 20);
    env1(p, 0, 80, 120, 30);
    S(P_MASTER, 38);
}
static void p_hyper(SyrPatch *p)
{
    osc(p, 0, T_SYNC, 64, 5, 45, 0, 100);
    lfo(p, 0, LS_SINE, 90, 6, LD_PITCH);
    S(P_L1_RISE, 60);
    lfo(p, 1, LS_TRI, 38, 64, LD_WTA);
    dist(p, DM_HARD, 30, 25);
    S(P_POLY, 1);
    S(P_LEGATO, 1);
    S(P_GLIDE, 30);
    verb(p, 90, 25);
    env1(p, 0, 80, 115, 40);
    S(P_MASTER, 118);
}
static void p_blip(SyrPatch *p)
{
    osc(p, 0, T_8BIT, 64, 1, 0, 0, 100);
    lfo(p, 0, LS_SAW, 53, 64, LD_WTA);
    S(P_F_ON, 0);
    env1(p, 0, 62, 0, 40);
    dly(p, 96, 55, 35);
    verb(p, 85, 25);
    S(P_POLY, 6);
    S(P_A_LVL, 127);
    S(P_MASTER, 127);
}

static void p_ragesiren(SyrPatch *p)
{
    osc(p, 0, T_SYNC, 64, 7, 60, 0, 100);
    S(P_A_BLEND, 112);
    osc(p, 1, T_MONSTER, 64, 3, 30, 1, 50);
    lfo(p, 0, LS_TRI, 38, 58, LD_WTA);
    lfo(p, 1, LS_SINE, 53, 52, LD_WTB);
    filt(p, FT_LP12, 114, 18);
    S(P_F_DRIVE, 50);
    env1(p, 0, 80, 120, 40);
    dist(p, DM_TUBE, 70, 60);
    S(P_D_TONE, 90);
    S(P_POLY, 1);
    S(P_LEGATO, 1);
    S(P_GLIDE, 40);
    dly(p, 81, 30, 14);
    verb(p, 96, 26);
    S(P_MASTER, 42);
}
static void p_drop(SyrPatch *p)
{
    osc(p, 0, T_BASIC, 82, 7, 72, 0, 100);
    S(P_A_BLEND, 116);
    osc(p, 1, T_SWEEP, 64, 5, 50, 1, 58);
    lfo(p, 0, LS_SINE, 38, 48, LD_WTAB);
    lfo(p, 1, LS_RAMP, 82, 112, LD_LEVEL);
    filt(p, FT_LP12, 108, 14);
    env2(p, 0, 80, 40, 60, 14);
    env1(p, 2, 90, 115, 62);
    verb(p, 110, 42);
    S(P_MASTER, 84);
}
static void p_neuro(SyrPatch *p)
{
    osc(p, 0, T_MONSTER, 64, 2, 16, -1, 100);
    osc(p, 1, T_FOLD, 64, 1, 0, -1, 70);
    lfo(p, 0, LS_SAW, 97, 62, LD_WTAB);
    lfo(p, 1, LS_TRI, 82, 70, LD_CUT);
    filt(p, FT_LP24, 72, 62);
    S(P_F_DRIVE, 80);
    S(P_F_FAT, 60);
    dist(p, DM_FOLD, 52, 45);
    S(P_POLY, 1);
    S(P_LEGATO, 1);
    S(P_GLIDE, 14);
    env1(p, 0, 80, 127, 22);
    S(P_MASTER, 54);
}
static void p_laser(SyrPatch *p)
{
    osc(p, 0, T_SYNC, 30, 5, 42, 0, 100);
    osc(p, 1, T_BASIC, 82, 1, 0, 1, 40);
    lfo(p, 0, LS_SAW, 53, 60, LD_WTA);
    lfo(p, 1, LS_TRI, 38, 50, LD_WTB);
    filt(p, FT_LP24, 52, 42);
    env2(p, 0, 55, 0, 40, 42);
    env1(p, 0, 80, 0, 50);
    dly(p, 96, 50, 30);
    verb(p, 96, 30);
    S(P_POLY, 6);
    S(P_MASTER, 127);
}
static void p_ravestab(SyrPatch *p)
{
    osc(p, 0, T_PWM, 64, 7, 56, 0, 100);
    osc(p, 1, T_FORMANT, 64, 3, 26, 0, 60);
    lfo(p, 0, LS_SQUARE, 82, 44, LD_WTA);
    lfo(p, 1, LS_TRI, 53, 56, LD_WTB);
    filt(p, FT_LP12, 100, 30);
    env2(p, 0, 70, 30, 50, 22);
    env1(p, 0, 78, 40, 50);
    dist(p, DM_HARD, 30, 28);
    verb(p, 100, 34);
    S(P_MASTER, 80);
}
static void p_scream(SyrPatch *p)
{
    osc(p, 0, T_FORMANT, 64, 3, 22, 0, 100);
    osc(p, 1, T_SYNC, 64, 5, 45, 0, 70);
    lfo(p, 0, LS_SINE, 82, 48, LD_WTA);
    lfo(p, 1, LS_TRI, 38, 58, LD_WTB);
    filt(p, FT_LP12, 118, 24);
    dist(p, DM_HARD, 80, 52);
    S(P_D_TONE, 86);
    S(P_POLY, 1);
    S(P_LEGATO, 1);
    S(P_GLIDE, 34);
    env1(p, 0, 80, 118, 40);
    dly(p, 81, 28, 14);
    verb(p, 92, 24);
    S(P_MASTER, 66);
}
static void p_crystal(SyrPatch *p)
{
    osc(p, 0, T_BELL, 64, 5, 40, 0, 100);
    osc(p, 1, T_SWEEP, 64, 5, 34, 1, 50);
    lfo(p, 0, LS_TRI, 25, 62, LD_WTA);
    lfo(p, 1, LS_SINE, 38, 60, LD_WTB);
    filt(p, FT_LP12, 98, 16);
    env1(p, 82, 100, 112, 96);
    dly(p, 106, 40, 18);
    verb(p, 125, 68);
    S(P_MASTER, 84);
}
static void p_bitrage(SyrPatch *p)
{
    osc(p, 0, T_8BIT, 64, 7, 56, 0, 100);
    osc(p, 1, T_8BIT, 64, 3, 24, -1, 60);
    lfo(p, 0, LS_SAW, 53, 62, LD_WTA);
    lfo(p, 1, LS_TRI, 38, 52, LD_WTB);
    filt(p, FT_LP12, 115, 10);
    dist(p, DM_CRUSH, 56, 40);
    S(P_POLY, 1);
    S(P_LEGATO, 1);
    S(P_GLIDE, 30);
    env1(p, 0, 80, 118, 40);
    dly(p, 81, 32, 16);
    verb(p, 90, 22);
    S(P_MASTER, 104);
}

static void p_hardgrowl(SyrPatch *p)
{
    osc(p, 0, T_MONSTER, 64, 3, 18, -1, 100);
    osc(p, 1, T_FOLD, 64, 1, 0, -1, 72);
    lfo(p, 0, LS_TRI, 82, 64, LD_WTAB);
    lfo(p, 1, LS_SINE, 82, 62, LD_CUT);
    filt(p, FT_LP12, 80, 56);
    S(P_F_DRIVE, 92);
    S(P_F_FAT, 70);
    dist(p, DM_FOLD, 62, 55);
    S(P_POLY, 1);
    S(P_LEGATO, 1);
    S(P_GLIDE, 12);
    env1(p, 0, 80, 127, 20);
    S(P_MASTER, 40);
}
static void p_riddim(SyrPatch *p)
{
    osc(p, 0, T_PWM, 0, 1, 0, -1, 100);
    osc(p, 1, T_BASIC, 0, 1, 0, -2, 70);
    lfo(p, 0, LS_SQUARE, 97, 52, LD_WTA);
    lfo(p, 1, LS_TRI, 106, 64, LD_CUT);
    filt(p, FT_LP24, 70, 34);
    S(P_F_DRIVE, 104);
    dist(p, DM_HARD, 72, 60);
    S(P_POLY, 1);
    S(P_LEGATO, 1);
    S(P_GLIDE, 8);
    env1(p, 0, 80, 127, 18);
    S(P_MASTER, 40);
}
static void p_yoi(SyrPatch *p)
{
    osc(p, 0, T_FORMANT, 64, 3, 30, 0, 100);
    osc(p, 1, T_SYNC, 64, 3, 40, 1, 55);
    lfo(p, 0, LS_TRI, 112, 64, LD_WTA);
    lfo(p, 1, LS_SAW, 97, 60, LD_WTB);
    filt(p, FT_BP12, 104, 40);
    S(P_F_DRIVE, 80);
    dist(p, DM_HARD, 96, 70);
    S(P_D_TONE, 100);
    S(P_POLY, 1);
    S(P_LEGATO, 1);
    S(P_GLIDE, 26);
    env1(p, 0, 80, 120, 24);
    verb(p, 80, 14);
    S(P_MASTER, 64);
}
static void p_megawobble(SyrPatch *p)
{
    osc(p, 0, T_SWEEP, 64, 3, 22, -1, 100);
    osc(p, 1, T_BASIC, 82, 3, 30, -1, 70);
    lfo(p, 0, LS_SINE, 97, 124, LD_CUT);
    lfo(p, 1, LS_SINE, 97, 60, LD_WTAB);
    filt(p, FT_LP24, 58, 74);
    S(P_F_DRIVE, 84);
    dist(p, DM_TUBE, 60, 46);
    S(P_POLY, 1);
    S(P_LEGATO, 1);
    S(P_GLIDE, 16);
    env1(p, 0, 80, 127, 22);
    S(P_MASTER, 38);
}


/* ---- v1.1 bank: modelled on the folders of a big wavetable synth's factory library
   (Bass, Lead, Pad, Pluck, Keys, Synth, Arp/Seq, FX) - all sounds are our own recipes ---- */
static void mono(SyrPatch *p, int glide)
{
    S(P_POLY, 1);
    S(P_LEGATO, 1);
    S(P_GLIDE, glide);
}
static void b_808glide(SyrPatch *p)
{
    osc(p, 0, T_BASIC, 0, 1, 0, -1, 118);
    osc(p, 1, T_BASIC, WT_FRAME(2), 1, 0, 0, 20);
    S(P_F_ON, 0);
    env1(p, 0, 104, 0, 66);
    mono(p, 62);
    dist(p, DM_TUBE, 58, 55);
}
static void b_808hard(SyrPatch *p)
{
    osc(p, 0, T_BASIC, WT_FRAME(1), 1, 0, -1, 118);
    filt(p, FT_LP24, 92, 8);
    env1(p, 0, 100, 0, 60);
    mono(p, 48);
    dist(p, DM_HARD, 84, 70);
}
static void b_808fold(SyrPatch *p)
{
    osc(p, 0, T_FOLD, 18, 1, 0, -1, 112);
    filt(p, FT_LP24, 70, 12);
    env2(p, 0, 70, 30, 60, 30);
    env1(p, 0, 102, 0, 64);
    mono(p, 56);
    dist(p, DM_TUBE, 40, 40);
}
static void b_moog(SyrPatch *p)
{
    osc(p, 0, T_BASIC, WT_FRAME(4), 1, 0, -1, 110);
    osc(p, 1, T_BASIC, WT_FRAME(6), 1, 0, -2, 70);
    filt(p, FT_LP24, 40, 52);
    env2(p, 0, 62, 10, 50, 42);
    env1(p, 0, 80, 100, 40);
    mono(p, 30);
}
static void b_rubber(SyrPatch *p)
{
    osc(p, 0, T_BASIC, WT_FRAME(6), 1, 0, -1, 106);
    filt(p, FT_LP12, 38, 70);
    env2(p, 0, 54, 0, 46, 52);
    env1(p, 0, 74, 40, 36);
    mono(p, 24);
}
static void b_talk(SyrPatch *p)
{
    osc(p, 0, T_FORMANT, 30, 2, 12, -1, 110);
    lfo(p, 0, LS_TRI, 74, 110, LD_WTA);
    filt(p, FT_BP12, 82, 40);
    env1(p, 0, 80, 120, 30);
    mono(p, 40);
    dist(p, DM_TUBE, 50, 40);
}
static void b_fm(SyrPatch *p)
{
    osc(p, 0, T_MONSTER, 50, 2, 20, -1, 108);
    osc(p, 1, T_BASIC, 0, 1, 0, -2, 80);
    lfo(p, 0, LS_SAW, 74, 90, LD_WTA);
    filt(p, FT_LP24, 78, 30);
    env1(p, 0, 80, 120, 30);
    mono(p, 20);
    dist(p, DM_FOLD, 60, 45);
}
static void b_pluckbass(SyrPatch *p)
{
    osc(p, 0, T_BASIC, WT_FRAME(4), 2, 18, -1, 108);
    filt(p, FT_LP24, 34, 30);
    env2(p, 0, 50, 0, 40, 56);
    env1(p, 0, 70, 0, 50);
}
static void l_super(SyrPatch *p)
{
    osc(p, 0, T_BASIC, WT_FRAME(4), 7, 52, 0, 104);
    S(P_A_BLEND, 100);
    osc(p, 1, T_BASIC, WT_FRAME(4), 3, 30, 1, 44);
    filt(p, FT_LP12, 110, 10);
    env1(p, 2, 90, 112, 58);
    vib(p, 3, 80);
    verb(p, 100, 32);
    dly(p, 100, 40, 22);
}
static void l_square(SyrPatch *p)
{
    osc(p, 0, T_BASIC, WT_FRAME(6), 2, 14, 0, 104);
    osc(p, 1, T_PWM, 90, 1, 0, -1, 50);
    filt(p, FT_LP12, 96, 18);
    env1(p, 0, 84, 108, 46);
    vib(p, 5, 76);
    mono(p, 46);
    dly(p, 96, 38, 18);
}
static void l_whistle(SyrPatch *p)
{
    osc(p, 0, T_BASIC, 0, 1, 0, 1, 108);
    osc(p, 1, T_BASIC, WT_FRAME(2), 1, 0, 2, 20);
    S(P_F_ON, 0);
    env1(p, 30, 80, 118, 58);
    vib(p, 9, 88);
    mono(p, 52);
    verb(p, 104, 40);
    dly(p, 104, 44, 24);
}
static void l_pluggnb(SyrPatch *p)
{
    osc(p, 0, T_BASIC, WT_FRAME(2), 1, 0, 0, 108);
    osc(p, 1, T_BELL, 40, 1, 0, 1, 40);
    filt(p, FT_LP12, 100, 8);
    env1(p, 4, 88, 96, 60);
    vib(p, 6, 84);
    verb(p, 100, 38);
    dly(p, 102, 42, 26);
}
static void l_porta(SyrPatch *p)
{
    osc(p, 0, T_BASIC, WT_FRAME(4), 3, 28, 0, 106);
    filt(p, FT_LP24, 92, 34);
    env2(p, 0, 70, 60, 60, 24);
    env1(p, 0, 80, 116, 50);
    mono(p, 70);
    dist(p, DM_TUBE, 30, 25);
    dly(p, 98, 36, 18);
}
static void l_screamer(SyrPatch *p)
{
    osc(p, 0, T_SYNC, 30, 3, 24, 0, 106);
    lfo(p, 1, LS_SINE, 60, 80, LD_WTA);
    filt(p, FT_LP12, 104, 30);
    env1(p, 0, 80, 116, 44);
    dist(p, DM_HARD, 60, 50);
    mono(p, 40);
    verb(p, 92, 24);
}
static void l_bitpiano(SyrPatch *p)
{
    osc(p, 0, T_8BIT, 20, 1, 0, 0, 104);
    osc(p, 1, T_BITSTEP, 64, 1, 0, 1, 50);
    S(P_F_ON, 0);
    env1(p, 0, 80, 40, 56);
    dly(p, 100, 46, 28);
}
static void d_warm(SyrPatch *p)
{
    osc(p, 0, T_BASIC, WT_FRAME(4), 5, 40, 0, 96);
    osc(p, 1, T_PWM, 50, 3, 30, -1, 70);
    lfo(p, 1, LS_TRI, 24, 60, LD_WTB);
    filt(p, FT_LP24, 74, 16);
    env2(p, 80, 100, 90, 90, 18);
    env1(p, 76, 96, 116, 92);
    verb(p, 112, 56);
}
static void d_glass(SyrPatch *p)
{
    osc(p, 0, T_BELL, 30, 4, 22, 0, 96);
    osc(p, 1, T_BASIC, 0, 1, 0, 1, 40);
    lfo(p, 0, LS_SINE, 18, 90, LD_WTA);
    filt(p, FT_LP12, 104, 10);
    env1(p, 70, 96, 110, 96);
    verb(p, 118, 66);
    dly(p, 110, 50, 24);
}
static void d_drone(SyrPatch *p)
{
    osc(p, 0, T_MONSTER, 20, 4, 36, -1, 96);
    osc(p, 1, T_SWEEP, 40, 3, 28, 0, 70);
    lfo(p, 0, LS_SINE, 8, 110, LD_WTAB);
    lfo(p, 1, LS_TRI, 12, 50, LD_CUT);
    filt(p, FT_LP24, 60, 30);
    env1(p, 90, 100, 120, 100);
    verb(p, 124, 70);
}
static void d_shimmer(SyrPatch *p)
{
    osc(p, 0, T_BASIC, WT_FRAME(3), 6, 44, 1, 92);
    osc(p, 1, T_BELL, 70, 2, 18, 2, 50);
    lfo(p, 0, LS_SINE, 28, 70, LD_WTB);
    filt(p, FT_HP12, 46, 10);
    env1(p, 80, 100, 112, 100);
    verb(p, 126, 80);
    dly(p, 112, 60, 34);
}
static void d_strings(SyrPatch *p)
{
    osc(p, 0, T_BASIC, WT_FRAME(4), 6, 38, 0, 96);
    osc(p, 1, T_BASIC, WT_FRAME(4), 4, 30, -1, 64);
    vib(p, 3, 90);
    filt(p, FT_LP12, 88, 8);
    env1(p, 66, 90, 112, 84);
    verb(p, 114, 58);
}
static void d_vox(SyrPatch *p)
{
    osc(p, 0, T_FORMANT, 64, 5, 26, 0, 98);
    lfo(p, 1, LS_SINE, 20, 90, LD_WTA);
    filt(p, FT_LP12, 96, 12);
    env1(p, 60, 90, 112, 88);
    verb(p, 118, 64);
}
static void k_ep(SyrPatch *p)
{
    osc(p, 0, T_BASIC, 0, 1, 0, 0, 108);
    osc(p, 1, T_BELL, 20, 1, 0, 1, 46);
    S(P_F_ON, 0);
    env1(p, 0, 92, 30, 70);
    lfo(p, 1, LS_SINE, 70, 30, LD_LEVEL);
    verb(p, 96, 34);
}
static void k_organ(SyrPatch *p)
{
    osc(p, 0, T_BASIC, 0, 1, 0, 0, 100);
    osc(p, 1, T_BASIC, 0, 1, 0, 1, 76);
    S(P_B_SEMI, 7);
    lfo(p, 1, LS_SINE, 82, 30, LD_LEVEL);
    S(P_F_ON, 0);
    env1(p, 2, 80, 127, 30);
    verb(p, 94, 32);
}
static void k_lofi(SyrPatch *p)
{
    osc(p, 0, T_BASIC, WT_FRAME(2), 2, 10, 0, 104);
    osc(p, 1, T_BELL, 30, 1, 0, 1, 34);
    filt(p, FT_LP12, 76, 8);
    env1(p, 0, 90, 30, 66);
    lfo(p, 0, LS_SINE, 40, 8, LD_PITCH);
    dist(p, DM_CRUSH, 40, 40);
    verb(p, 96, 40);
}
static void k_clav(SyrPatch *p)
{
    osc(p, 0, T_PWM, 100, 1, 0, 0, 104);
    filt(p, FT_HP12, 40, 20);
    env1(p, 0, 70, 20, 40);
    dist(p, DM_TUBE, 30, 30);
}
static void pl_glass(SyrPatch *p)
{
    osc(p, 0, T_BELL, 80, 2, 12, 0, 104);
    osc(p, 1, T_BASIC, 0, 1, 0, 1, 40);
    filt(p, FT_LP12, 64, 20);
    env2(p, 0, 60, 0, 50, 50);
    env1(p, 0, 74, 0, 60);
    verb(p, 104, 46);
    dly(p, 100, 50, 30);
}
static void pl_harp(SyrPatch *p)
{
    osc(p, 0, T_BASIC, WT_FRAME(3), 1, 0, 0, 106);
    filt(p, FT_LP12, 56, 16);
    env2(p, 0, 64, 0, 58, 48);
    env1(p, 0, 82, 0, 72);
    verb(p, 110, 54);
}
static void pl_mallet(SyrPatch *p)
{
    osc(p, 0, T_BASIC, 0, 1, 0, 1, 106);
    osc(p, 1, T_BELL, 50, 1, 0, 2, 50);
    S(P_F_ON, 0);
    env1(p, 0, 70, 0, 56);
    verb(p, 96, 36);
}
static void pl_kalimba(SyrPatch *p)
{
    osc(p, 0, T_BASIC, 0, 1, 0, 1, 108);
    osc(p, 1, T_BELL, 110, 1, 0, 2, 44);
    S(P_F_ON, 0);
    env1(p, 0, 66, 0, 50);
    dly(p, 98, 40, 24);
    verb(p, 96, 34);
}
static void pl_trap(SyrPatch *p)
{
    osc(p, 0, T_BASIC, WT_FRAME(4), 3, 20, 0, 104);
    osc(p, 1, T_BASIC, WT_FRAME(6), 1, 0, 1, 40);
    filt(p, FT_LP24, 52, 28);
    env2(p, 0, 56, 0, 46, 50);
    env1(p, 0, 68, 0, 50);
    dly(p, 96, 44, 28);
    verb(p, 96, 34);
}
static void pl_marimba(SyrPatch *p)
{
    osc(p, 0, T_BASIC, WT_FRAME(2), 1, 0, 0, 108);
    osc(p, 1, T_BASIC, 0, 1, 0, 2, 40);
    S(P_F_ON, 0);
    env1(p, 0, 62, 0, 46);
    verb(p, 92, 30);
}
static void s_hoover(SyrPatch *p)
{
    osc(p, 0, T_PWM, 30, 7, 60, 0, 100);
    osc(p, 1, T_BASIC, WT_FRAME(4), 4, 40, -1, 70);
    lfo(p, 1, LS_SINE, 40, 70, LD_WTA);
    filt(p, FT_LP12, 100, 20);
    env1(p, 0, 80, 116, 50);
    mono(p, 60);
    dist(p, DM_TUBE, 40, 30);
}
static void s_stab(SyrPatch *p)
{
    osc(p, 0, T_BASIC, WT_FRAME(4), 5, 40, 0, 104);
    osc(p, 1, T_BASIC, WT_FRAME(6), 3, 30, -1, 60);
    filt(p, FT_LP24, 62, 30);
    env2(p, 0, 58, 0, 50, 50);
    env1(p, 0, 70, 0, 50);
    verb(p, 104, 44);
}
static void s_chords(SyrPatch *p)
{
    osc(p, 0, T_BASIC, WT_FRAME(4), 7, 46, 0, 100);
    osc(p, 1, T_SWEEP, 60, 3, 24, 1, 50);
    filt(p, FT_LP12, 84, 18);
    env2(p, 0, 80, 50, 70, 30);
    env1(p, 4, 86, 104, 70);
    verb(p, 110, 50);
    dly(p, 104, 44, 22);
}
static void a_pluck(SyrPatch *p)
{
    osc(p, 0, T_BASIC, WT_FRAME(5), 2, 16, 0, 104);
    filt(p, FT_LP24, 50, 30);
    env2(p, 0, 52, 0, 40, 54);
    env1(p, 0, 64, 0, 44);
    dly(p, 92, 56, 34);
    verb(p, 96, 30);
}
static void a_gate(SyrPatch *p)
{
    osc(p, 0, T_BASIC, WT_FRAME(4), 5, 40, 0, 100);
    lfo(p, 1, LS_SQUARE, 96, 127, LD_LEVEL);
    filt(p, FT_LP12, 90, 20);
    env1(p, 0, 80, 120, 50);
    verb(p, 104, 40);
}
static void a_bits(SyrPatch *p)
{
    osc(p, 0, T_8BIT, 64, 1, 0, 0, 104);
    lfo(p, 1, LS_SH, 100, 90, LD_WTA);
    S(P_F_ON, 0);
    env1(p, 0, 60, 0, 40);
    dly(p, 92, 50, 30);
}
static void f_riser(SyrPatch *p)
{
    osc(p, 0, T_MONSTER, 0, 6, 60, 0, 96);
    lfo(p, 0, LS_RAMP, 4, 127, LD_PITCH);
    lfo(p, 1, LS_RAMP, 4, 127, LD_WTA);
    filt(p, FT_HP12, 40, 30);
    env1(p, 100, 100, 127, 80);
    verb(p, 120, 60);
}
static void f_laser(SyrPatch *p)
{
    osc(p, 0, T_SYNC, 100, 1, 0, 1, 100);
    lfo(p, 0, LS_SAW, 100, 127, LD_PITCH);
    S(P_F_ON, 0);
    env1(p, 0, 60, 0, 50);
    dly(p, 90, 60, 36);
}
static void f_down(SyrPatch *p)
{
    osc(p, 0, T_SWEEP, 127, 5, 50, 0, 96);
    lfo(p, 0, LS_SAW, 6, 127, LD_PITCH);
    lfo(p, 1, LS_SAW, 6, 127, LD_WTA);
    filt(p, FT_LP12, 100, 30);
    env1(p, 0, 110, 0, 90);
    verb(p, 122, 64);
}
static void e_musicbox(SyrPatch *p)
{
    osc(p, 0, T_BELL, 100, 1, 0, 1, 104);
    osc(p, 1, T_BASIC, 0, 1, 0, 2, 50);
    S(P_F_ON, 0);
    env1(p, 0, 80, 0, 70);
    verb(p, 108, 50);
}
static void e_tubular(SyrPatch *p)
{
    osc(p, 0, T_BELL, 40, 1, 0, 0, 104);
    osc(p, 1, T_BELL, 90, 1, 0, 1, 50);
    S(P_B_FINE, 8);
    S(P_F_ON, 0);
    env1(p, 0, 100, 0, 90);
    verb(p, 116, 56);
}
static void e_ice(SyrPatch *p)
{
    osc(p, 0, T_BELL, 120, 3, 14, 1, 100);
    lfo(p, 0, LS_TRI, 30, 40, LD_WTA);
    filt(p, FT_HP12, 50, 10);
    env1(p, 0, 86, 0, 80);
    dly(p, 110, 56, 36);
    verb(p, 118, 60);
}
static void r_synthbrass(SyrPatch *p)
{
    osc(p, 0, T_BASIC, WT_FRAME(4), 4, 30, 0, 104);
    osc(p, 1, T_BASIC, WT_FRAME(4), 2, 14, -1, 70);
    filt(p, FT_LP24, 58, 14);
    env2(p, 30, 76, 60, 60, 40);
    env1(p, 24, 80, 110, 56);
    verb(p, 100, 34);
}
static void r_horns(SyrPatch *p)
{
    osc(p, 0, T_FORMANT, 100, 4, 20, 0, 100);
    osc(p, 1, T_BASIC, WT_FRAME(4), 3, 16, 0, 60);
    filt(p, FT_LP12, 66, 12);
    env2(p, 34, 76, 70, 60, 34);
    env1(p, 30, 80, 110, 58);
    vib(p, 3, 96);
    verb(p, 102, 40);
}

typedef struct {
    const char *name, *cat;
    void (*fn)(SyrPatch *);
} Def;
static const Def k_presets[] = {
    { "Supersaw Glo", "LEAD", p_supersaw },
    { "Rage Siren", "LEAD", p_ragesiren },
    { "Scream Lead", "LEAD", p_scream },
    { "Bit Rage", "LEAD", p_bitrage },
    { "Yoi Screech", "LEAD", p_yoi },
    { "Munni Lead", "LEAD", p_munni },
    { "Rage Lead", "LEAD", p_rage },
    { "Glo Lead", "LEAD", p_glolead },
    { "Hollow Flute", "LEAD", p_flute },
    { "Hyper Lead", "LEAD", p_hyper },
    { "Sync Lead", "LEAD", p_sync },
    { "Digital Lead", "LEAD", p_digilead },
    { "Bitstep Chip", "LEAD", p_chip },
    { "Stadium Saw", "LEAD", l_super },
    { "Square Lead", "LEAD", l_square },
    { "Whistle", "LEAD", l_whistle },
    { "Pluggnb Lead", "LEAD", l_pluggnb },
    { "Porta Saw", "LEAD", l_porta },
    { "Sync Screamer", "LEAD", l_screamer },
    { "Plugg Bell", "BELL", p_pluggbell },
    { "Glo Bell", "BELL", p_globell },
    { "Music Box", "BELL", e_musicbox },
    { "Tubular Bell", "BELL", e_tubular },
    { "Ice Bell", "BELL", e_ice },
    { "Pluggnb Keys", "KEYS", p_pluggkeys },
    { "Dark Keys", "KEYS", p_darkkeys },
    { "Bit Piano", "KEYS", l_bitpiano },
    { "Tine EP", "KEYS", k_ep },
    { "Drawbar Organ", "KEYS", k_organ },
    { "Lofi Keys", "KEYS", k_lofi },
    { "Funk Clav", "KEYS", k_clav },
    { "Laser Pluck", "PLUCK", p_laser },
    { "Pluck Keys", "PLUCK", p_pluck },
    { "Glass Pluck", "PLUCK", pl_glass },
    { "Harp Pluck", "PLUCK", pl_harp },
    { "Mallet", "PLUCK", pl_mallet },
    { "Kalimba", "PLUCK", pl_kalimba },
    { "Trap Pluck", "PLUCK", pl_trap },
    { "Marimba", "PLUCK", pl_marimba },
    { "Festival Drop", "CHORD", p_drop },
    { "Rave Stab", "CHORD", p_ravestab },
    { "Future Chords", "CHORD", p_futurechords },
    { "Rave Chord Stab", "CHORD", s_stab },
    { "Sweep Chords", "CHORD", s_chords },
    { "Draw Me", "SYNTH", p_drawme },
    { "Hoover", "SYNTH", s_hoover },
    { "Crystal Pad", "PAD", p_crystal },
    { "Sad Pad", "PAD", p_sadpad },
    { "Vox Choir", "PAD", p_choir },
    { "Sweep Pad", "PAD", p_sweep },
    { "PWM Strings", "PAD", p_strings },
    { "Warm Analog", "PAD", d_warm },
    { "Glass Pad", "PAD", d_glass },
    { "Dark Drone", "PAD", d_drone },
    { "Shimmer", "PAD", d_shimmer },
    { "Saw Strings", "PAD", d_strings },
    { "Vocal Chop", "VOX", p_vocalchop },
    { "Formant Pad", "VOX", d_vox },
    { "Brass Stab", "BRASS", p_brass },
    { "Synth Brass", "BRASS", r_synthbrass },
    { "Horn Section", "BRASS", r_horns },
    { "Neuro Bass", "BASS", p_neuro },
    { "Hard Growl", "BASS", p_hardgrowl },
    { "Riddim Square", "BASS", p_riddim },
    { "Mega Wobble", "BASS", p_megawobble },
    { "Dubstep Growl", "BASS", p_growl },
    { "Acid Squelch", "BASS", p_acid },
    { "Reese Bass", "BASS", p_reese },
    { "Wobble", "BASS", p_wobble },
    { "Sub Glide", "BASS", p_sub },
    { "Fold Growl", "BASS", p_fold },
    { "808 Glide", "BASS", b_808glide },
    { "808 Hard Clip", "BASS", b_808hard },
    { "808 Fold", "BASS", b_808fold },
    { "Ladder Low", "BASS", b_moog },
    { "Rubber Square", "BASS", b_rubber },
    { "Talk Bass", "BASS", b_talk },
    { "FM Grit", "BASS", b_fm },
    { "Pluck Bass", "BASS", b_pluckbass },
    { "Arp Blip", "ARP", p_blip },
    { "Arp Pluck", "ARP", a_pluck },
    { "Gated Saw", "SEQ", a_gate },
    { "Random Bits", "SEQ", a_bits },
    { "Monster Riser", "FX", f_riser },
    { "Laser Zap", "FX", f_laser },
    { "Downlifter", "FX", f_down },
    { "Init Saw", "INIT", p_init },
};
#define NPRE ((int)(sizeof(k_presets) / sizeof(k_presets[0])))

int syrum_preset_count(void) { return NPRE; }
const char *syrum_preset_category(int i) { return i >= 0 && i < NPRE ? k_presets[i].cat : "USER"; }

void syrum_preset_get(int i, SyrPatch *p)
{
    syrum_patch_defaults(p);
    if (i < 0 || i >= NPRE) return;
    k_presets[i].fn(p);
    snprintf(p->name, sizeof(p->name), "%s", k_presets[i].name);
}
