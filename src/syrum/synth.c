#include "synth.h"
#include "sinetab.h"
#include "tables_data.h"
#include "values.h"
#include <math.h>
#include <string.h>
#include <stdlib.h>

#if defined(__arm__) && defined(ARM9) && !defined(DSFL_SIM)
#include <nds/ndstypes.h>
#pragma GCC target("arm")
#define HOT ITCM_CODE
#else
#define HOT
#endif

void syrum_lock(void);
void syrum_unlock(void);
int syrum_param_ms(int v);

typedef struct {
    int16_t w[SYR_FRAMES][SYR_MIPS][SYR_TL + 1];
    int16_t view[SYR_FRAMES][SYR_TL];
} Mips;

static int s_sr, s_budget, s_budgetMax;
static SyrPatch s_patch;
static Mips (*s_mipBuf)[2];
static Mips *volatile s_mip[2];
static volatile uint32_t s_ver[2];
static int16_t s_spec[2][SYR_FRAMES][2][127];
static int16_t s_morph[2][SYR_MIPS][SYR_TL + 1];
static uint32_t s_morphKey[2][SYR_MIPS];
static const uint8_t k_hmax[SYR_MIPS] = { 127, 63, 31, 15, 7, 3, 1 };

static int32_t s_ugl[2][SYR_MAX_UNI], s_ugr[2][SYR_MAX_UNI], s_udet[2][SYR_MAX_UNI];
static int s_unum[2];
static int s_uniCap = SYR_MAX_UNI;

static int32_t s_gtab[1920];
static int16_t s_tanh[1024];
static uint16_t s_exp2[1200];
static uint32_t s_inc0;
static int32_t s_envInc[128];
static uint16_t s_envCoef[128];
static int32_t s_holdBlocks[128];
static uint32_t s_lfoInc[128];
static uint16_t s_dlyLen[128];

typedef struct {
    uint8_t on, note, vel, rel, sus;
    uint32_t age;
    int32_t pitch, target, gstep;
    uint32_t ph[2][SYR_MAX_UNI];
    int32_t e1, e2, h1;
    uint8_t s1, s2;
    int32_t ampPrev;
    int32_t f[2][4];
} Voice;

static Voice s_v[SYR_VOICES];
static uint32_t s_age, s_rng = 0x2545F491;
static int s_hold, s_lastPitch = 6000;
static uint8_t s_stack[16], s_nstack;
static uint32_t s_lfoPh[2];
static int32_t s_lfoVal[2], s_sh[2];
static int32_t s_riseBlocks;
static int s_wtpos[2], s_cutView;
static int s_meterL, s_meterR;

#define DLY_MAX 24577
static int16_t (*s_dly)[DLY_MAX];
static int s_dlyW;
static int32_t s_dlyLp[2], s_distLp[2], s_crushHold[2], s_crushN[2];

#define NCOMB 4
#define NAP 3
static const int k_comb[NCOMB] = { 1116, 1188, 1277, 1356 };
static const int k_ap[NAP] = { 556, 441, 341 };
static int16_t s_rvBuf[NCOMB][720];
static int16_t s_apBuf[NAP][300];
static int s_combLen[NCOMB], s_apLen[NAP], s_combI[NCOMB], s_apI[NAP];
static int32_t s_combF[NCOMB], s_rvPrev[2], s_rvCur[2], s_rvAcc;
static int s_rvPhase;

static inline uint32_t rnd(void)
{
    s_rng ^= s_rng << 13;
    s_rng ^= s_rng >> 17;
    s_rng ^= s_rng << 5;
    return s_rng;
}
static inline int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
#define P(id) (s_patch.p[id])

static inline int32_t sat(int32_t x)
{
    int32_t v = x;
    if (v > 131071) v = 131071;
    else if (v < -131072) v = -131072;
    return s_tanh[(v + 131072) >> 8];
}

static void build_frame(Mips *m, int osc, int f)
{
    static int32_t acc[SYR_TL];
    const int16_t *re = s_spec[osc][f][0], *im = s_spec[osc][f][1];
    memset(acc, 0, sizeof(acc));
    int lvl = SYR_MIPS - 1;
    static int32_t lv[SYR_MIPS][SYR_TL];
    for (int h = 1; h <= 127; h++) {
        int32_t a = re[h - 1], b = im[h - 1];
        if (a || b) {
            for (int i = 0; i < SYR_TL; i++) {
                int k = (h * i) & 255;
                acc[i] += (a * g_sine256[(k + 64) & 255] + b * g_sine256[k]) >> 14;
            }
        }
        while (lvl >= 0 && h == k_hmax[lvl]) {
            memcpy(lv[lvl], acc, sizeof(acc));
            lvl--;
        }
    }
    int32_t pk = 1;
    for (int i = 0; i < SYR_TL; i++) {
        int32_t a = abs(lv[0][i]);
        if (a > pk) pk = a;
    }
    int32_t g = (int32_t)(((int64_t)30000 << 16) / pk);
    for (int l = 0; l < SYR_MIPS; l++) {
        int16_t *d = m->w[f][l];
        for (int i = 0; i < SYR_TL; i++) d[i] = (int16_t)clampi((int32_t)(((int64_t)lv[l][i] * g) >> 16), -32767, 32767);
        d[SYR_TL] = d[0];
    }

    static int32_t vw[SYR_TL];
    memset(vw, 0, sizeof(vw));
    for (int h = 1; h <= 63; h++) {
        int32_t a = re[h - 1], b = im[h - 1];
        if (!a && !b) continue;
        double x = M_PI * h / 64.0;
        int32_t sg = (int32_t)(sin(x) / x * 32768);
        a = a * sg >> 15;
        b = b * sg >> 15;
        for (int i = 0; i < SYR_TL; i++) {
            int k = (h * i) & 255;
            vw[i] += (a * g_sine256[(k + 64) & 255] + b * g_sine256[k]) >> 14;
        }
    }
    for (int i = 0; i < SYR_TL; i++) m->view[f][i] = (int16_t)clampi((int32_t)(((int64_t)vw[i] * g) >> 16), -32767, 32767);
}

static void spec_from_draw(int osc, int f)
{
    const int8_t *x = s_patch.user[osc][f];
    int16_t *re = s_spec[osc][f][0], *im = s_spec[osc][f][1];
    memset(re, 0, 127 * 2);
    memset(im, 0, 127 * 2);
    for (int h = 1; h < SYR_DRAW_N / 2; h++) {
        int32_t a = 0, b = 0;
        for (int i = 0; i < SYR_DRAW_N; i++) {
            int k = (2 * h * i) & 255;
            a += x[i] * g_sine256[(k + 64) & 255];
            b += x[i] * g_sine256[k];
        }
        re[h - 1] = (int16_t)(a / 16256);
        im[h - 1] = (int16_t)(b / 16256);
    }
}

static void build_osc(int osc)
{
    int t = P(P_A_TBL + osc * OSC_STRIDE);
    for (int f = 0; f < SYR_FRAMES; f++) {
        if (t == SYR_USER_TABLE) spec_from_draw(osc, f);
        else memcpy(s_spec[osc][f], k_tables[t < STOCK_TABLES ? t : 0][f], sizeof(s_spec[osc][f]));
    }
    Mips *back = (s_mip[osc] == &s_mipBuf[osc][0]) ? &s_mipBuf[osc][1] : &s_mipBuf[osc][0];
    for (int f = 0; f < SYR_FRAMES; f++) build_frame(back, osc, f);
    s_mip[osc] = back;
    s_ver[osc]++;
}

void syrum_user_edit(int osc, int frame)
{
    if (P(P_A_TBL + osc * OSC_STRIDE) != SYR_USER_TABLE) return;
    spec_from_draw(osc, frame);
    build_frame(s_mip[osc], osc, frame);
    s_ver[osc]++;
}

void syrum_user_from_table(int osc)
{
    int16_t tmp[SYR_DRAW_N];
    for (int f = 0; f < SYR_FRAMES; f++) {
        syrum_frame_view(osc, f, tmp, SYR_DRAW_N);
        for (int i = 0; i < SYR_DRAW_N; i++) s_patch.user[osc][f][i] = (int8_t)clampi(tmp[i] / 256, -127, 127);
    }
}

static uint32_t isqrt(uint32_t x)
{
    uint32_t r = 0, b = 1u << 30;
    while (b > x) b >>= 2;
    while (b) {
        if (x >= r + b) {
            x -= r + b;
            r = (r >> 1) + b;
        } else r >>= 1;
        b >>= 2;
    }
    return r;
}

static void unison_layout(int osc)
{
    int b = osc * OSC_STRIDE;
    int n = P(P_A_UNI + b), det = P(P_A_DET + b), blend = P(P_A_BLEND + b), pan = P(P_A_PAN + b), lvl = P(P_A_LVL + b);
    if (n > s_uniCap) n = s_uniCap;
    if (n < 1) n = 1;
    int dc100 = det * det * 6000 / (127 * 127) + det * 1000 / 127;
    int g[SYR_MAX_UNI];
    uint32_t sum = 0;
    for (int u = 0; u < n; u++) {
        int x1024 = n == 1 ? 0 : 2048 * u / (n - 1) - 1024;
        int centre = n == 1 || (n & 1 ? u == n / 2 : (u == n / 2 || u == n / 2 - 1));
        g[u] = centre ? 1024 : blend * 1024 / 127;
        sum += (uint32_t)(g[u] * g[u]);
        s_udet[osc][u] = x1024 * dc100 / 102400;
    }
    uint32_t root = isqrt(sum ? sum : 1);
    int32_t norm = (int32_t)((int64_t)lvl * 430 * 1024 / 127 / (int32_t)root);
    for (int u = 0; u < n; u++) {
        int x1024 = n == 1 ? 0 : 2048 * u / (n - 1) - 1024;
        int p = (pan < -64 ? -64 : pan > 64 ? 64 : pan) * 1024 / 64 + x1024 * 8 / 10;
        if (p > 1024) p = 1024;
        if (p < -1024) p = -1024;
        int idx = (p + 1024) * 128 / 2048;
        int32_t gn = g[u] * norm >> 10;
        s_ugl[osc][u] = (int32_t)((int64_t)k_pan_l[idx] * 46341 >> 15) * gn >> 15;
        s_ugr[osc][u] = (int32_t)((int64_t)k_pan_r[idx] * 46341 >> 15) * gn >> 15;
    }
    s_unum[osc] = n;
}

void syrum_changed(int id)
{
    if (id == P_A_TBL || id == P_B_TBL) build_osc(id == P_B_TBL);
    if (id < 0) {
        build_osc(0);
        build_osc(1);
    }
    syrum_lock();
    unison_layout(0);
    unison_layout(1);
    syrum_unlock();
}

SyrPatch *syrum_patch(void) { return &s_patch; }

void syrum_load(const SyrPatch *p)
{
    syrum_lock();
    for (int i = 0; i < SYR_VOICES; i++) s_v[i].on = 0;
    s_nstack = 0;
    syrum_unlock();
    s_patch = *p;
    for (int i = 0; i < NP; i++) s_patch.p[i] = (int8_t)clampi(s_patch.p[i], g_syrParams[i].min, g_syrParams[i].max);
    syrum_changed(-1);
}

int syrum_init(int rate, int big)
{
    if (!s_mipBuf) s_mipBuf = calloc(2, sizeof(*s_mipBuf));
    if (!s_dly) s_dly = calloc(2, sizeof(*s_dly));
    if (!s_mipBuf || !s_dly) {
        free(s_mipBuf);
        free(s_dly);
        s_mipBuf = NULL;
        s_dly = NULL;
        return 0;
    }
    s_sr = rate;
    s_budgetMax = s_budget = big ? 44 : 20;
    for (int i = 0; i < 1920; i++) {
        double f = 20.0 * pow(2.0, i / 192.0);
        if (f > rate * 0.46) f = rate * 0.46;
        s_gtab[i] = (int32_t)(tan(M_PI * f / rate) * 65536.0);
    }
    for (int i = 0; i < 1024; i++) s_tanh[i] = (int16_t)(tanh((i - 512 + 0.5) / 128.0) * 32767.0);
    for (int i = 0; i < 1200; i++) s_exp2[i] = (uint16_t)(pow(2.0, i / 1200.0) * 32768.0 - 0.5);
    s_inc0 = (uint32_t)(8.1757989 * 4294967296.0 / rate * 16.0);
    double bpms = rate / 1000.0 / SYR_BLOCK;
    for (int v = 0; v < 128; v++) {
        double ms = syrum_param_ms(v), blocks = ms * bpms;
        if (blocks < 1) blocks = 1;
        s_envInc[v] = (int32_t)((1 << 24) / blocks);
        s_envCoef[v] = (uint16_t)(exp(-5.0 / blocks) * 65535.0);
        s_holdBlocks[v] = (int32_t)(ms * bpms);
        double hz = 0.05 * pow(1.04832, v);
        s_lfoInc[v] = (uint32_t)(hz * 4294967296.0 * SYR_BLOCK / rate);
        int dl = (int)(20.0 * pow(1.02896, v) * rate / 1000);
        s_dlyLen[v] = (uint16_t)(dl > DLY_MAX - 1 ? DLY_MAX - 1 : dl);
    }
    for (int k = 0; k < NCOMB; k++) {
        s_combLen[k] = k_comb[k] * rate / 2 / 44100;
        if (s_combLen[k] > 720) s_combLen[k] = 720;
    }
    for (int k = 0; k < NAP; k++) {
        s_apLen[k] = k_ap[k] * rate / 2 / 44100;
        if (s_apLen[k] > 300) s_apLen[k] = 300;
    }
    s_mip[0] = &s_mipBuf[0][0];
    s_mip[1] = &s_mipBuf[1][0];
    SyrPatch p;
    syrum_patch_defaults(&p);
    syrum_load(&p);
    return 1;
}

int syrum_rate(void) { return s_sr; }

void syrum_clear_fx(void)
{
    syrum_lock();
    if (s_dly) memset(s_dly, 0, 2 * sizeof(*s_dly));
    memset(s_rvBuf, 0, sizeof(s_rvBuf));
    memset(s_apBuf, 0, sizeof(s_apBuf));
    memset(s_combF, 0, sizeof(s_combF));
    memset(s_dlyLp, 0, sizeof(s_dlyLp));
    memset(s_rvPrev, 0, sizeof(s_rvPrev));
    memset(s_rvCur, 0, sizeof(s_rvCur));
    s_rvAcc = 0;
    syrum_unlock();
}

void syrum_cpu_feedback(int pct)
{
    if (pct > 75 && s_budget > 8) s_budget = s_budget * 3 / 4;
    else if (pct > 60 && s_budget > 8) s_budget -= 3;
    else if (pct < 40 && s_budget < s_budgetMax) s_budget += 2;
    if (s_budget < 8) s_budget = 8;
}
static void enforce_budget(void);

void syrum_overload(void)
{
    s_budget = s_budget * 2 / 3;
    if (s_budget < 8) s_budget = 8;
    enforce_budget();
}

static int cost_at(int cap)
{
    int n = 0;
    if (P(P_A_ON)) n += P(P_A_UNI) < cap ? P(P_A_UNI) : cap;
    if (P(P_B_ON)) n += P(P_B_UNI) < cap ? P(P_B_UNI) : cap;
    if (P(P_F_ON)) n += 2;
    return n ? n : 1;
}
static int overhead(void)
{
    int n = 0;
    if (P(P_RV_MIX)) n += 4;
    if (P(P_DL_MIX)) n += 1;
    if (P(P_D_MIX)) n += 1;
    for (int l = 0; l < 2; l++) {
        int d = P(P_L1_DEST + l * LFO_STRIDE);
        if (!P(P_L1_DEPTH + l * LFO_STRIDE)) continue;
        if (d == LD_WTA || d == LD_WTAB) n += P(P_A_ON) ? 3 : 0;
        if (d == LD_WTB || d == LD_WTAB) n += P(P_B_ON) ? 3 : 0;
    }
    return n;
}
int syrum_budget(void) { return s_budget; }
static int voice_limit(void)
{
    int l = s_budget - overhead();
    return l < 1 ? 1 : l;
}

static void enforce_budget(void)
{
    int act = 0, lim = voice_limit();
    for (int i = 0; i < SYR_VOICES; i++) act += s_v[i].on;

    int cap = SYR_MAX_UNI;
    while (cap > 3 && act * cost_at(cap) > lim) cap--;
    int need = cost_at(cap);

    while (act > 1 && act * need > lim) {
        Voice *st = NULL;
        for (int pass = 0; pass < 2 && !st; pass++)
            for (int i = 0; i < SYR_VOICES; i++)
                if (s_v[i].on && (pass || s_v[i].rel) && (!st || s_v[i].age < st->age)) st = &s_v[i];
        if (!st) break;
        st->on = 0;
        act--;
    }

    while (cap > 1 && cost_at(cap) > lim) cap--;
    if (cap != s_uniCap) {
        s_uniCap = cap;
        unison_layout(0);
        unison_layout(1);
    }
}

static void start_voice(Voice *v, int note, int vel, int retrig)
{
    int glide = P(P_GLIDE);
    int target = note * 100;
    if (retrig || !v->on) {
        v->pitch = glide ? s_lastPitch : target;
        v->e1 = v->e2 = 0;
        v->s1 = v->s2 = 0;
        v->h1 = 0;
        v->ampPrev = 0;
        memset(v->f, 0, sizeof(v->f));
        for (int o = 0; o < 2; o++) {
            int ph = P(P_A_PHASE + o * OSC_STRIDE);
            for (int u = 0; u < SYR_MAX_UNI; u++) v->ph[o][u] = ph >= 127 ? rnd() : (uint32_t)ph * (0xFFFFFFFFu / 127);
        }
        int act = 0;
        for (int i = 0; i < SYR_VOICES; i++) act += s_v[i].on;
        if (!act) s_riseBlocks = 0;
    }
    v->target = target;
    int blocks = (int)((int64_t)syrum_param_ms(glide) * s_sr / 1000 / SYR_BLOCK);
    v->gstep = blocks > 0 ? abs(target - v->pitch) / blocks + 1 : 1 << 30;
    v->note = (uint8_t)note;
    v->vel = (uint8_t)vel;
    v->rel = 0;
    v->sus = 0;
    v->age = ++s_age;
    v->on = 1;
    s_lastPitch = target;
}

void syrum_note_on(int note, int vel)
{
    if (note < 0 || note > 127) return;
    syrum_lock();
    if (P(P_POLY) <= 1) {
        int i;
        for (i = 0; i < s_nstack && s_stack[i] != note; i++);
        if (i < s_nstack) {
            memmove(&s_stack[i], &s_stack[i + 1], s_nstack - i - 1);
            s_nstack--;
        }
        if (s_nstack < 16) s_stack[s_nstack++] = (uint8_t)note;
        Voice *v = &s_v[0];
        for (int k = 1; k < SYR_VOICES; k++) s_v[k].on = 0;
        int legato = P(P_LEGATO) && v->on && !v->rel;
        start_voice(v, note, vel, !legato);
        syrum_unlock();
        return;
    }
    Voice *v = NULL;
    for (int i = 0; i < SYR_VOICES; i++)
        if (s_v[i].on && s_v[i].note == note) {
            v = &s_v[i];
            break;
        }
    if (!v) {
        int need = cost_at(s_uniCap > 3 ? 3 : s_uniCap), used = 0, act = 0;
        for (int i = 0; i < SYR_VOICES; i++)
            if (s_v[i].on) {
                used += need;
                act++;
            }
        while ((used + need > voice_limit() && act > 0) || act >= P(P_POLY)) {
            Voice *st = NULL;
            for (int pass = 0; pass < 2 && !st; pass++)
                for (int i = 0; i < SYR_VOICES; i++)
                    if (s_v[i].on && (pass || s_v[i].rel) && (!st || s_v[i].age < st->age)) st = &s_v[i];
            if (!st) break;
            st->on = 0;
            used -= need;
            act--;
        }
        for (int i = 0; i < SYR_VOICES && !v; i++)
            if (!s_v[i].on) v = &s_v[i];
        if (!v) v = &s_v[0];
    }
    start_voice(v, note, vel, 1);
    syrum_unlock();
}

static void release_note(int note)
{
    for (int i = 0; i < SYR_VOICES; i++)
        if (s_v[i].on && s_v[i].note == note && !s_v[i].rel) {
            if (s_hold) s_v[i].sus = 1;
            else {
                s_v[i].rel = 1;
                s_v[i].s1 = 4;
                s_v[i].s2 = 4;
            }
        }
}

void syrum_note_off(int note)
{
    syrum_lock();
    if (P(P_POLY) <= 1) {
        int i;
        for (i = 0; i < s_nstack && s_stack[i] != note; i++);
        if (i < s_nstack) {
            memmove(&s_stack[i], &s_stack[i + 1], s_nstack - i - 1);
            s_nstack--;
        }
        Voice *v = &s_v[0];
        if (v->on && v->note == note) {
            if (s_nstack && !s_hold) start_voice(v, s_stack[s_nstack - 1], v->vel, !P(P_LEGATO));
            else release_note(note);
        }
    } else release_note(note);
    syrum_unlock();
}

void syrum_kill(void)
{
    syrum_lock();
    for (int i = 0; i < SYR_VOICES; i++) s_v[i].on = 0;
    s_nstack = 0;
    syrum_unlock();
}

void syrum_all_off(void)
{
    syrum_lock();
    for (int i = 0; i < SYR_VOICES; i++)
        if (s_v[i].on) {
            s_v[i].rel = 1;
            s_v[i].s1 = 4;
            s_v[i].s2 = 4;
            s_v[i].sus = 0;
        }
    s_nstack = 0;
    syrum_unlock();
}

void syrum_set_hold(int on)
{
    syrum_lock();
    s_hold = on;
    if (!on)
        for (int i = 0; i < SYR_VOICES; i++)
            if (s_v[i].on && s_v[i].sus) {
                s_v[i].sus = 0;
                s_v[i].rel = 1;
                s_v[i].s1 = 4;
                s_v[i].s2 = 4;
            }
    syrum_unlock();
}

int syrum_held(int note)
{
    for (int i = 0; i < SYR_VOICES; i++)
        if (s_v[i].on && !s_v[i].rel && s_v[i].note == note) return 1;
    return 0;
}

static int32_t env_step(int32_t lv, uint8_t *st, int32_t *hold, int a, int h, int d, int s, int r)
{
    int32_t S = (int32_t)s * ((1 << 24) / 127);
    switch (*st) {
    case 0:
        lv += s_envInc[a];
        if (lv >= (1 << 24)) {
            lv = 1 << 24;
            *st = 1;
            *hold = 0;
        }
        break;
    case 1:
        if (++*hold > s_holdBlocks[h]) *st = 2;
        break;
    case 2:
        lv = S + (int32_t)(((int64_t)(lv - S) * s_envCoef[d]) >> 16);
        if (abs(lv - S) < (1 << 12)) {
            lv = S;
            *st = 3;
        }
        break;
    case 3: lv = S; break;
    case 4:
        lv = (int32_t)(((int64_t)lv * s_envCoef[r]) >> 16);
        if (lv < (1 << 11)) {
            lv = 0;
            *st = 5;
        }
        break;
    }
    return lv;
}

static int32_t lfo_shape(int sh, uint32_t ph, int i)
{
    switch (sh) {
    case LS_SINE: return g_sine256[ph >> 24];
    case LS_TRI: {
        int32_t t = (int32_t)(ph >> 15);
        return t < 65536 ? t - 32768 : 98303 - t;
    }
    case LS_SAW: return 32767 - (int32_t)(ph >> 16);
    case LS_SQUARE: return ph < 0x80000000u ? 32767 : -32767;
    case LS_RAMP: return (int32_t)(ph >> 16) - 32768;
    default: return s_sh[i];
    }
}

static inline uint32_t cents_inc(int32_t c)
{
    if (c < 0) c = 0;
    if (c > 13000) c = 13000;
    int oct = c / 1200, rem = c - oct * 1200;
    uint64_t v = ((uint64_t)s_inc0 * s_exp2[rem]) >> 15;
    return (uint32_t)((v << oct) >> 4);
}

static inline int mip_level(uint32_t inc)
{
    for (int l = 0; l < SYR_MIPS - 1; l++)
        if ((uint64_t)inc * k_hmax[l] < 1932735283ull) return l;
    return SYR_MIPS - 1;
}

static const int16_t *morph_table(int osc, int lvl)
{
    uint32_t key = (uint32_t)s_wtpos[osc] | (s_ver[osc] << 12);
    int16_t *d = s_morph[osc][lvl];
    if (s_morphKey[osc][lvl] != key + 1) {
        Mips *m = s_mip[osc];
        int pos = s_wtpos[osc], f = pos >> 8, fr = pos & 255;
        if (f >= SYR_FRAMES - 1) {
            f = SYR_FRAMES - 1;
            fr = 0;
        }
        const int16_t *a = m->w[f][lvl];
        if (!fr) memcpy(d, a, (SYR_TL + 1) * 2);
        else {
            const int16_t *b = m->w[f + 1][lvl];
            for (int i = 0; i <= SYR_TL; i++) d[i] = (int16_t)(a[i] + (((b[i] - a[i]) * fr) >> 8));
        }
        s_morphKey[osc][lvl] = key + 1;
    }
    return d;
}

static HOT void osc_run(
        int32_t *L, int32_t *R, const int16_t *t, uint32_t *ph, const uint32_t *inc, const int32_t *gl, const int32_t *gr, int nu)
{
    for (int u = 0; u < nu; u++) {
        uint32_t p = ph[u], d = inc[u];
        int32_t a = gl[u], b = gr[u];
        for (int i = 0; i < SYR_BLOCK; i++) {
            int idx = p >> 24, fr = (p >> 16) & 255;
            int32_t s0 = t[idx], s = s0 + (((t[idx + 1] - s0) * fr) >> 8);
            L[i] += s * a;
            R[i] += s * b;
            p += d;
        }
        ph[u] = p;
    }
}

#define SVF_CORE                                                                                                                           \
    int32_t v0 = x[i], v3 = v0 - ic2;                                                                                                      \
    int32_t v1 = (int32_t)(((int64_t)a1 * ic1 + (int64_t)a2 * v3) >> 15);                                                                  \
    int32_t v2 = ic2 + (int32_t)(((int64_t)a2 * ic1 + (int64_t)a3 * v3) >> 15);                                                            \
    ic1 = 2 * v1 - ic1;                                                                                                                    \
    ic2 = 2 * v2 - ic2;

static HOT void svf(int32_t *x, int32_t *st, int32_t a1, int32_t a2, int32_t a3, int32_t k, int type, int n)
{
    int32_t ic1 = st[0], ic2 = st[1], jc1 = st[2], jc2 = st[3];
    switch (type) {
    case FT_LP12:
        for (int i = 0; i < n; i++) { SVF_CORE x[i] = v2; }
        break;
    case FT_BP12:
        for (int i = 0; i < n; i++) { SVF_CORE x[i] = v1; }
        break;
    case FT_HP12:
        for (int i = 0; i < n; i++) { SVF_CORE x[i] = v0 - (int32_t)(((int64_t)k * v1) >> 16) - v2; }
        break;
    case FT_NOTCH:
        for (int i = 0; i < n; i++) { SVF_CORE x[i] = v0 - (int32_t)(((int64_t)k * v1) >> 16); }
        break;
    default:
        for (int i = 0; i < n; i++) {
            SVF_CORE
            int32_t w3 = v2 - jc2;
            int32_t w1 = (int32_t)(((int64_t)a1 * jc1 + (int64_t)a2 * w3) >> 15);
            int32_t w2 = jc2 + (int32_t)(((int64_t)a2 * jc1 + (int64_t)a3 * w3) >> 15);
            jc1 = 2 * w1 - jc1;
            jc2 = 2 * w2 - jc2;
            x[i] = w2;
        }
        break;
    }
    const int32_t LIM = 1 << 22;
    st[0] = clampi(ic1, -LIM, LIM);
    st[1] = clampi(ic2, -LIM, LIM);
    st[2] = clampi(jc1, -LIM, LIM);
    st[3] = clampi(jc2, -LIM, LIM);
}

static void render_block(int32_t *mL, int32_t *mR)
{
    memset(mL, 0, SYR_BLOCK * 4);
    memset(mR, 0, SYR_BLOCK * 4);
    enforce_budget();

    int act = 0;
    for (int i = 0; i < SYR_VOICES; i++) act += s_v[i].on;
    if (act) s_riseBlocks++;
    int32_t wtMod[2] = { 0, 0 }, cutMod = 0, pitchMod = 0, lvlMod = 32768;
    for (int l = 0; l < 2; l++) {
        int b = l * LFO_STRIDE;
        uint32_t old = s_lfoPh[l];
        s_lfoPh[l] += s_lfoInc[P(P_L1_RATE + b)];
        if (s_lfoPh[l] < old) s_sh[l] = (int32_t)(rnd() & 0xFFFF) - 32768;
        int32_t v = lfo_shape(P(P_L1_SHAPE + b), s_lfoPh[l], l);
        s_lfoVal[l] = v;
        int depth = P(P_L1_DEPTH + b);
        int rise = s_holdBlocks[P(P_L1_RISE + b)];
        if (rise > 0 && s_riseBlocks < rise) depth = depth * s_riseBlocks / rise;
        int32_t m = v * depth / 127;
        switch (P(P_L1_DEST + b)) {
        case LD_WTA: wtMod[0] += m * 1792 >> 15; break;
        case LD_WTB: wtMod[1] += m * 1792 >> 15; break;
        case LD_WTAB:
            wtMod[0] += m * 1792 >> 15;
            wtMod[1] += m * 1792 >> 15;
            break;
        case LD_CUT: cutMod += m * 768 >> 15; break;
        case LD_PITCH: pitchMod += m * 1200 >> 15; break;
        case LD_LEVEL: lvlMod -= (int32_t)((int64_t)(32768 - v) * depth / 254); break;
        }
    }
    for (int o = 0; o < 2; o++) s_wtpos[o] = clampi(P(P_A_WT + o * OSC_STRIDE) * 1792 / 127 + wtMod[o], 0, 1792);

    int ftype = P(P_F_TYPE), fon = P(P_F_ON), fmix = P(P_F_MIX), drv = P(P_F_DRIVE), fat = P(P_F_FAT);
    int32_t kres = (int32_t)(131072 - (int64_t)P(P_F_RES) * 127140 / 127);
    int velo = P(P_VELO);

    static int32_t vL[SYR_BLOCK], vR[SYR_BLOCK], dL[SYR_BLOCK], dR[SYR_BLOCK];
    for (int vi = 0; vi < SYR_VOICES; vi++) {
        Voice *v = &s_v[vi];
        if (!v->on) continue;

        if (v->pitch != v->target) {
            int d = v->target - v->pitch;
            if (abs(d) <= v->gstep) v->pitch = v->target;
            else v->pitch += d > 0 ? v->gstep : -v->gstep;
        }

        v->e1 = env_step(v->e1, &v->s1, &v->h1, P(P_E1_A), P(P_E1_H), P(P_E1_D), P(P_E1_S), P(P_E1_R));
        int32_t dummy = 0;
        v->e2 = env_step(v->e2, &v->s2, &dummy, P(P_E2_A), 0, P(P_E2_D), P(P_E2_S), P(P_E2_R));
        if (v->s2 == 1) v->s2 = 2;
        if (v->s1 == 5) {
            v->on = 0;
            continue;
        }

        memset(vL, 0, sizeof(vL));
        memset(vR, 0, sizeof(vR));
        for (int o = 0; o < 2; o++) {
            int b = o * OSC_STRIDE;
            if (!P(P_A_ON + b)) continue;
            int32_t c = v->pitch + pitchMod + P(P_A_OCT + b) * 1200 + P(P_A_SEMI + b) * 100 + P(P_A_FINE + b);
            uint32_t inc[SYR_MAX_UNI];
            int n = s_unum[o];
            for (int u = 0; u < n; u++) inc[u] = cents_inc(c + s_udet[o][u]);
            const int16_t *t = morph_table(o, mip_level(inc[n - 1] > inc[0] ? inc[n - 1] : inc[0]));
            osc_run(vL, vR, t, v->ph[o], inc, s_ugl[o], s_ugr[o], n);
        }
        for (int i = 0; i < SYR_BLOCK; i++) {
            vL[i] >>= 10;
            vR[i] >>= 10;
        }

        if (fon) {
            int cut = P(P_F_CUT) * 1920 / 127 + cutMod;
            cut += (int32_t)(((int64_t)P(P_E2_AMT) * 1152 * (v->e2 >> 8)) >> 22);
            if (P(P_F_KEY)) cut += (v->note - 60) * 16;
            cut = clampi(cut, 0, 1919);
            if (vi == 0 || v->age == s_age) s_cutView = cut;
            int32_t g = s_gtab[cut];
            int32_t den = 65536 + (int32_t)(((int64_t)g * (g + kres)) >> 16);
            int32_t a1 = (int32_t)(((int64_t)65536 << 15) / den);
            int32_t a2 = (int32_t)(((int64_t)g * a1) >> 16);
            int32_t a3 = (int32_t)(((int64_t)g * a2) >> 16);
            if (fmix < 127) {
                memcpy(dL, vL, sizeof(vL));
                memcpy(dR, vR, sizeof(vR));
            }
            if (drv) {
                int32_t gq = 256 + drv * 14;
                for (int i = 0; i < SYR_BLOCK; i++) {
                    vL[i] = sat(vL[i] * gq >> 8);
                    vR[i] = sat(vR[i] * gq >> 8);
                }
            }
            svf(vL, v->f[0], a1, a2, a3, kres, ftype, SYR_BLOCK);
            svf(vR, v->f[1], a1, a2, a3, kres, ftype, SYR_BLOCK);
            if (fat)
                for (int i = 0; i < SYR_BLOCK; i++) {
                    vL[i] += (sat(vL[i] * 3) - vL[i]) * fat / 127;
                    vR[i] += (sat(vR[i] * 3) - vR[i]) * fat / 127;
                }
            if (fmix < 127)
                for (int i = 0; i < SYR_BLOCK; i++) {
                    vL[i] = dL[i] + (vL[i] - dL[i]) * fmix / 127;
                    vR[i] = dR[i] + (vR[i] - dR[i]) * fmix / 127;
                }
        }

        int32_t vg = 32768 - (int32_t)((int64_t)velo * (127 - v->vel) * 32768 / (127 * 127));
        int32_t amp = (int32_t)(((int64_t)(v->e1 >> 9) * vg >> 15) * lvlMod >> 15);
        int32_t a0 = v->ampPrev, da = (amp - a0) / SYR_BLOCK;
        for (int i = 0; i < SYR_BLOCK; i++) {
            int32_t a = a0 + da * i;
            mL[i] += (int32_t)(((int64_t)vL[i] * a) >> 15);
            mR[i] += (int32_t)(((int64_t)vR[i] * a) >> 15);
        }
        v->ampPrev = amp;
    }
}

static void fx_dist(int32_t *L, int32_t *R)
{
    int mix = P(P_D_MIX);
    if (!mix) return;
    int mode = P(P_D_MODE), drive = P(P_D_DRIVE);
    int32_t gq = 256 + drive * drive * 3 / 5;
    int32_t tone = 1500 + P(P_D_TONE) * 31000 / 127;
    int bits = 15 - drive / 11, hold = 1 + drive / 20;
    for (int c = 0; c < 2; c++) {
        int32_t *x = c ? R : L;
        for (int i = 0; i < SYR_BLOCK; i++) {
            int32_t d = x[i], v = (int32_t)(((int64_t)d * gq) >> 8), w;
            switch (mode) {
            case DM_HARD: w = clampi(v, -26000, 26000); break;
            case DM_FOLD: w = g_sine256[(v >> 9) & 255] * 7 / 8; break;
            case DM_CRUSH:
                if (++s_crushN[c] >= hold) s_crushN[c] = 0;
                if (!s_crushN[c]) s_crushHold[c] = (clampi(d, -32767, 32767) >> (15 - bits)) * (1 << (15 - bits));
                w = s_crushHold[c];
                break;
            default: w = sat(v) * 7 / 8; break;
            }
            s_distLp[c] += (int32_t)(((int64_t)(w - s_distLp[c]) * tone) >> 15);
            x[i] = d + (s_distLp[c] - d) * mix / 127;
        }
    }
}

static void fx_delay(int32_t *L, int32_t *R)
{
    int mix = P(P_DL_MIX);
    if (!mix) return;
    int len = s_dlyLen[P(P_DL_TIME)];
    int32_t fb = P(P_DL_FDBK) * 30000 / 127;
    int32_t tone = 3000 + P(P_DL_TONE) * 29000 / 127;
    for (int i = 0; i < SYR_BLOCK; i++) {
        int r = s_dlyW - len;
        if (r < 0) r += DLY_MAX;
        int32_t oL = s_dly[0][r], oR = s_dly[1][r];
        s_dlyLp[0] += (int32_t)(((int64_t)(oL - s_dlyLp[0]) * tone) >> 15);
        s_dlyLp[1] += (int32_t)(((int64_t)(oR - s_dlyLp[1]) * tone) >> 15);
        int32_t in = (L[i] + R[i]) >> 1;
        s_dly[0][s_dlyW] = (int16_t)clampi(in + (s_dlyLp[1] * fb >> 15), -32767, 32767);
        s_dly[1][s_dlyW] = (int16_t)clampi(s_dlyLp[0] * fb >> 15, -32767, 32767);
        if (++s_dlyW >= DLY_MAX) s_dlyW = 0;
        L[i] += oL * mix / 127;
        R[i] += oR * mix / 127;
    }
}

static inline int32_t allpass(int k, int32_t in)
{
    int16_t *b = s_apBuf[k];
    int j = s_apI[k];
    int32_t bo = b[j];
    b[j] = (int16_t)clampi(in + (bo >> 1), -32767, 32767);
    if (++j >= s_apLen[k]) j = 0;
    s_apI[k] = j;
    return bo - in;
}

static void fx_reverb(int32_t *L, int32_t *R)
{
    int mix = P(P_RV_MIX);
    if (!mix) return;
    int32_t fb = 23000 + P(P_RV_SIZE) * 8800 / 127;
    int32_t damp = P(P_RV_DAMP) * 13000 / 127, und = 32768 - damp;
    int width = P(P_RV_WIDTH);
    for (int i = 0; i < SYR_BLOCK; i++) {
        s_rvAcc += (L[i] + R[i]) * 3 >> 7;
        if (s_rvPhase ^= 1) {
            int32_t in = s_rvAcc >> 1, acc = 0;
            s_rvAcc = 0;
            for (int k = 0; k < NCOMB; k++) {
                int16_t *b = s_rvBuf[k];
                int j = s_combI[k];
                int32_t o = b[j];
                s_combF[k] = (o * und + s_combF[k] * damp) >> 15;
                b[j] = (int16_t)clampi(in + (s_combF[k] * fb >> 15), -32767, 32767);
                if (++j >= s_combLen[k]) j = 0;
                s_combI[k] = j;
                acc += o;
            }
            acc = allpass(0, acc);
            s_rvPrev[0] = s_rvCur[0];
            s_rvPrev[1] = s_rvCur[1];
            s_rvCur[0] = allpass(1, acc);
            s_rvCur[1] = allpass(2, acc);
        }
        int32_t ol = s_rvPhase ? s_rvCur[0] : (s_rvPrev[0] + s_rvCur[0]) >> 1;
        int32_t or_ = s_rvPhase ? s_rvCur[1] : (s_rvPrev[1] + s_rvCur[1]) >> 1;
        int32_t wl = ol * (64 + width / 2) / 127 + or_ * (63 - width / 2) / 127;
        int32_t wr = or_ * (64 + width / 2) / 127 + ol * (63 - width / 2) / 127;
        L[i] += wl * mix / 127;
        R[i] += wr * mix / 127;
    }
}

void syrum_render(int16_t *out, int frames)
{
    static int32_t L[SYR_BLOCK], R[SYR_BLOCK];
    static int pos = SYR_BLOCK;
    int pkL = 0, pkR = 0;
    int32_t master = P(P_MASTER) * 32768 / 127;
    for (int n = 0; n < frames; n++) {
        if (pos >= SYR_BLOCK) {
            render_block(L, R);
            fx_dist(L, R);
            fx_delay(L, R);
            fx_reverb(L, R);
            for (int i = 0; i < SYR_BLOCK; i++) {
                L[i] = sat((int32_t)(((int64_t)L[i] * master) >> 15) * 5 / 4);
                R[i] = sat((int32_t)(((int64_t)R[i] * master) >> 15) * 5 / 4);
            }
            pos = 0;
        }
        int32_t l = L[pos], r = R[pos++];
        out[2 * n] = (int16_t)l;
        out[2 * n + 1] = (int16_t)r;
        if (abs(l) > pkL) pkL = abs(l);
        if (abs(r) > pkR) pkR = abs(r);
    }
    s_meterL = pkL > s_meterL ? pkL : s_meterL - (s_meterL >> 3);
    s_meterR = pkR > s_meterR ? pkR : s_meterR - (s_meterR >> 3);
}

void syrum_poll(void) {}

void syrum_frame_view(int osc, int frame, int16_t *out, int n)
{
    const int16_t *t = s_mip[osc]->view[clampi(frame, 0, SYR_FRAMES - 1)];
    for (int i = 0; i < n; i++) out[i] = t[i * SYR_TL / n];
}

void syrum_morph_view(int osc, int16_t *out, int n)
{
    int pos = s_wtpos[osc], f = pos >> 8, fr = pos & 255;
    if (f >= SYR_FRAMES - 1) {
        f = SYR_FRAMES - 1;
        fr = 0;
    }
    const int16_t *a = s_mip[osc]->view[f], *b = s_mip[osc]->view[f < SYR_FRAMES - 1 ? f + 1 : f];
    for (int i = 0; i < n; i++) {
        int k = i * SYR_TL / n;
        out[i] = (int16_t)(a[k] + (((b[k] - a[k]) * fr) >> 8));
    }
}

int syrum_wt_pos(int osc) { return s_wtpos[osc]; }
uint32_t syrum_table_version(int osc) { return s_ver[osc]; }
int syrum_lfo_value(int i) { return s_lfoVal[i]; }
uint32_t syrum_lfo_phase(int i) { return s_lfoPh[i]; }
int syrum_cutoff_view(void) { return s_cutView; }
void syrum_meter(int *l, int *r)
{
    *l = s_meterL;
    *r = s_meterR;
}

int syrum_env_view(int which, int *stage)
{
    Voice *best = NULL;
    for (int i = 0; i < SYR_VOICES; i++)
        if (s_v[i].on && (!best || s_v[i].age > best->age)) best = &s_v[i];
    if (!best) {
        *stage = 5;
        return 0;
    }
    *stage = which ? best->s2 : best->s1;
    return (which ? best->e2 : best->e1) >> 12;
}

int syrum_voices(void)
{
    int n = 0;
    for (int i = 0; i < SYR_VOICES; i++) n += s_v[i].on;
    return n;
}

const int16_t *syrum_stock_spectrum(int t, int frame, int part)
{
    if (t < 0 || t >= STOCK_TABLES) t = 0;
    if (frame < 0 || frame >= SYR_FRAMES) frame = 0;
    return k_tables[t][frame][part ? 1 : 0];
}
