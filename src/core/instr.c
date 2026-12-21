#include "instr.h"
#include "sinetab.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if defined(__arm__) && defined(ARM9) && !defined(DSFL_SIM)
#if __has_include(<nds/ndstypes.h>)
#include <nds/ndstypes.h>
#endif
#pragma GCC target("arm")
#define HOT
#else
#define HOT
#endif

#define R INSTR_RATE

static const SynthPreset k_syn[] = {
    { "Saw Lead", "SawLead", "Lead", { 0, 0, 2, 72, 100, 92, 30, 25, 0, 40, 105, 26 }, 0 },
    { "Square Lead", "SqLead", "Lead", { 1, 1, 3, 66, 60, 86, 22, 20, 0, 40, 110, 22 }, 0 },
    { "Soft Lead", "SoftLd", "Lead", { 2, 3, 2, 64, 80, 72, 10, 10, 8, 40, 110, 32 }, 0 },
    { "Big Lead", "BigLead", "Lead", { 0, 0, 2, 79, 127, 100, 35, 30, 0, 50, 100, 34 }, 0 },
    { "Glide Lead", "GlideLd", "Lead", { 0, 1, 2, 68, 70, 88, 40, 30, 0, 45, 100, 24 }, 1 },
    { "Warm Pad", "WarmPad", "Pad", { 0, 0, 2, 70, 110, 52, 20, 30, 72, 80, 110, 82 }, 0 },
    { "Glass Pad", "GlassPd", "Pad", { 2, 3, 4, 66, 70, 78, 40, 20, 62, 90, 100, 92 }, 0 },
    { "Dark Pad", "DarkPad", "Pad", { 0, 1, 1, 68, 90, 34, 30, 40, 82, 90, 100, 92 }, 0 },
    { "Air Pad", "AirPad", "Pad", { 0, 4, 2, 64, 30, 70, 25, 30, 85, 90, 110, 95 }, 0 },
    { "Synth Keys", "SynKeys", "Keys", { 1, 2, 3, 64, 70, 60, 20, 60, 0, 58, 40, 42 }, 0 },
    { "Bell Keys", "BellKey", "Keys", { 3, 3, 4, 70, 90, 96, 0, 0, 0, 72, 15, 62 }, 0 },
    { "Organ", "Organ", "Keys", { 1, 3, 3, 64, 90, 82, 0, 0, 0, 0, 127, 12 }, 0 },
    { "Pluck", "Pluck", "Pluck", { 0, 1, 2, 66, 60, 36, 40, 90, 0, 38, 0, 32 }, 0 },
    { "Arp Pluck", "ArpPlck", "Pluck", { 1, 1, 3, 64, 50, 30, 60, 100, 0, 28, 0, 22 }, 0 },
    { "Sub Bass", "SubBass", "Bass", { 3, 2, 1, 64, 30, 60, 0, 0, 0, 40, 120, 20 }, 1 },
    { "Reese Bass", "Reese", "Bass", { 0, 0, 2, 74, 127, 46, 30, 10, 0, 40, 127, 26 }, 1 },
    { "Acid Bass", "Acid", "Bass", { 0, 1, 2, 64, 0, 24, 104, 110, 0, 32, 40, 16 }, 1 },
    { "Synth Brass", "SynBras", "Brass", { 0, 0, 2, 70, 110, 40, 20, 80, 22, 52, 100, 36 }, 0 },
    { "Stab", "Stab", "Brass", { 0, 0, 3, 66, 90, 46, 50, 90, 0, 32, 0, 26 }, 0 },
    { "Hyper Lead", "HyperLd", "Lead", { 0, 0, 2, 82, 120, 104, 18, 20, 0, 50, 110, 30 }, 0 },
    { "Whistle Lead", "Whistle", "Lead", { 3, 2, 3, 65, 25, 110, 0, 0, 10, 50, 120, 30 }, 1 },
    { "Chip Lead", "ChipLd", "Lead", { 1, 1, 3, 64, 35, 127, 0, 0, 0, 40, 115, 14 }, 0 },
    { "Dream Pad", "DreamPd", "Pad", { 2, 0, 3, 68, 70, 60, 15, 20, 90, 90, 110, 100 }, 0 },
    { "Vox Pad", "VoxPad", "Pad", { 0, 1, 2, 66, 100, 58, 70, 10, 70, 80, 105, 85 }, 0 },
    { "Choir Pad", "ChoirPd", "Pad", { 2, 3, 3, 67, 80, 50, 40, 10, 64, 80, 110, 88 }, 0 },
    { "Sweep Pad", "SweepPd", "Pad", { 0, 0, 2, 72, 110, 20, 60, 110, 95, 110, 90, 95 }, 0 },
    { "R&B Keys", "RnBKeys", "Keys", { 2, 3, 3, 64, 70, 66, 0, 30, 0, 70, 50, 52 }, 0 },
    { "Y2K Bell", "Y2KBell", "Keys", { 3, 3, 4, 72, 100, 110, 0, 0, 0, 55, 0, 58 }, 0 },
    { "Mallet", "Mallet", "Keys", { 3, 2, 4, 64, 45, 90, 0, 20, 0, 44, 0, 40 }, 0 },
    { "Trap Pluck", "TrpPlck", "Pluck", { 1, 0, 2, 66, 70, 38, 30, 95, 0, 30, 0, 30 }, 0 },
    { "Harp Pluck", "HrpPlck", "Pluck", { 2, 0, 3, 64, 30, 60, 10, 60, 0, 50, 0, 48 }, 0 },
    { "808 Glide", "808Gld", "Bass", { 3, 2, 2, 64, 35, 100, 0, 0, 0, 60, 127, 30 }, 1 },
    { "Punch 808", "Pnch808", "Bass", { 3, 1, 1, 64, 25, 45, 20, 60, 0, 70, 90, 30 }, 1 },
    { "Growl Bass", "Growl", "Bass", { 0, 1, 1, 70, 110, 40, 75, 60, 0, 50, 110, 22 }, 1 },
    { "Rubber Bass", "Rubber", "Bass", { 1, 3, 1, 64, 60, 30, 85, 100, 0, 40, 40, 18 }, 1 },
    { "Hoover Stab", "Hoover", "Brass", { 0, 0, 1, 80, 127, 60, 30, 60, 4, 50, 90, 34 }, 0 },
    { "Laser Zap", "Laser", "FX", { 1, 0, 4, 64, 50, 127, 110, 127, 0, 20, 0, 16 }, 0 },
    { "Noise Riser", "Riser", "FX", { 4, 0, 2, 64, 100, 40, 40, 100, 78, 110, 127, 60 }, 0 },
};
#define N_SYN ((int)(sizeof(k_syn) / sizeof(k_syn[0])))

static uint8_t s_synAt[N_SYN], s_synPos[N_SYN];
static int s_synMenu;
static int syn_hidden(int i) { return strstr(k_syn[i].name, "808") != NULL; }
static void syn_order(void)
{
    static int done;
    if (done) return;
    static const char *g[] = { "Lead", "Pad", "Keys", "Pluck", "Bass", "Brass", "FX" };
    int n = 0;
    for (int k = 0; k < (int)(sizeof(g) / sizeof(g[0])); k++)
        for (int i = 0; i < N_SYN; i++)
            if (!strcmp(k_syn[i].group, g[k]) && !syn_hidden(i)) s_synAt[n++] = (uint8_t)i;
    for (int i = 0; i < N_SYN && n < N_SYN; i++) {
        int seen = 0;
        for (int j = 0; j < n; j++)
            if (s_synAt[j] == i) seen = 1;
        if (!seen && !syn_hidden(i)) s_synAt[n++] = (uint8_t)i;
    }
    s_synMenu = n;
    for (int i = 0; i < N_SYN && n < N_SYN; i++) {
        int seen = 0;
        for (int j = 0; j < n; j++)
            if (s_synAt[j] == i) seen = 1;
        if (!seen) s_synAt[n++] = (uint8_t)i;
    }
    for (int i = 0; i < N_SYN; i++) s_synPos[s_synAt[i]] = (uint8_t)i;
    done = 1;
}
int instr_synth_menu_count(void)
{
    syn_order();
    return s_synMenu;
}
int instr_synth_at(int pos)
{
    syn_order();
    return s_synAt[(pos < 0 ? 0 : pos) % N_SYN];
}
int instr_synth_pos(int idx)
{
    syn_order();
    return s_synPos[(idx < 0 ? 0 : idx) % N_SYN];
}
const SynthPreset *instr_synth(int i) { return &k_syn[(i < 0 ? 0 : i) % N_SYN]; }

void instr_apply_synth(Channel *c, int i)
{
    const SynthPreset *p = instr_synth(i);
    c->type = CH_SYNTH;
    c->preset = (uint8_t)((i < 0 ? 0 : i) % N_SYN);
    memcpy(c->prm, p->prm, SP_COUNT);
    c->flags = p->mono ? CH_FLAG_MONO : 0;
    c->kit = KIT_NONE;
    c->samplePath[0] = 0;
    snprintf(c->name, sizeof(c->name), "%s", p->chName);
}

const char *instr_wave_name(int w)
{
    static const char *n[5] = { "Saw", "Square", "Tri", "Sine", "Noise" };
    return n[w < 0 ? 0 : w > 4 ? 4 : w];
}

enum {
    RM_PIANO,
    RM_EP,
    RM_NYLON,
    RM_STEEL,
    RM_HARP,
    RM_PIZZ,
    RM_STRINGS,
    RM_BRASS,
    RM_FLUTE,
    RM_CHOIR,
    RM_ORGAN,
    RM_MARIMBA,
    RM_MBOX,
    RM_BELLS,
    RM_BASS,
    RM_VIBES,
    RM_EGTR,
    RM_FBASS,
    RM_SBASS,
    RM_KALIMBA,
    RM_TRUMPET,
    RM_BRIGHTPNO,
    RM_HONKY,
    RM_HARPSI,
    RM_CLAV,
    RM_BANJO,
    RM_SITAR,
    RM_KOTO,
    RM_FRETLESS,
    RM_SLAP,
    RM_GLOCK,
    RM_XYLO,
    RM_CELESTA,
    RM_STEELDRUM,
    RM_TIMPANI,
    RM_VIOLIN,
    RM_CELLO,
    RM_TROMBONE,
    RM_HORN,
    RM_SAX,
    RM_CLARINET,
    RM_OBOE,
    RM_PANFLUTE,
    RM_ACCORD,
    RM_HARMONICA,
    RM_DRAWBAR,
    RM_CHOIROOH,
    RM_COUNT
};

static const RomInfo k_rom[RM_COUNT] = {
    [RM_PIANO] = { "Grand Piano", "Piano", "Keys", 0, 60, 127, 80, 127 },
    [RM_EP] = { "Electric Piano", "E.Piano", "Keys", 0, 60, 127, 80, 120 },
    [RM_NYLON] = { "Nylon Guitar", "Nylon", "Guitar", 0, 60, 127, 85, 115 },
    [RM_STEEL] = { "Steel Guitar", "Steel", "Guitar", 0, 60, 127, 85, 127 },
    [RM_HARP] = { "Harp", "Harp", "Strings", 0, 60, 127, 95, 120 },
    [RM_PIZZ] = { "Pizzicato", "Pizz", "Strings", 0, 60, 127, 70, 120 },
    [RM_STRINGS] = { "Strings", "Strings", "Strings", 40, 60, 127, 90, 110 },
    [RM_BRASS] = { "Brass Section", "Brass", "Winds", 14, 60, 127, 72, 127 },
    [RM_FLUTE] = { "Flute", "Flute", "Winds", 18, 60, 127, 72, 120 },
    [RM_CHOIR] = { "Choir Aahs", "Choir", "Choir", 44, 60, 127, 92, 110 },
    [RM_ORGAN] = { "Church Organ", "Organ", "Keys", 6, 60, 127, 60, 120 },
    [RM_MARIMBA] = { "Marimba", "Marimba", "Mallets", 0, 60, 127, 80, 127 },
    [RM_MBOX] = { "Music Box", "MusicBx", "Mallets", 0, 60, 127, 95, 127 },
    [RM_BELLS] = { "Tubular Bells", "Bells", "Mallets", 0, 60, 127, 105, 127 },
    [RM_BASS] = { "Upright Bass", "UpBass", "Bass", 0, 60, 127, 75, 115 },
    [RM_VIBES] = { "Vibraphone", "Vibes", "Mallets", 0, 60, 127, 90, 127 },
    [RM_EGTR] = { "Clean Guitar", "CleanGt", "Guitar", 0, 60, 127, 80, 127 },
    [RM_FBASS] = { "Finger Bass", "FngBass", "Bass", 0, 60, 127, 60, 115 },
    [RM_SBASS] = { "Synth Bass", "SynBass", "Bass", 0, 60, 127, 50, 127 },
    [RM_KALIMBA] = { "Kalimba", "Kalimba", "Mallets", 0, 60, 127, 80, 127 },
    [RM_TRUMPET] = { "Trumpet", "Trumpet", "Winds", 10, 60, 127, 60, 127 },
    [RM_BRIGHTPNO] = { "Bright Piano", "BrPiano", "Keys", 0, 60, 127, 80, 127 },
    [RM_HONKY] = { "Honky Tonk", "Honky", "Keys", 0, 60, 127, 80, 127 },
    [RM_HARPSI] = { "Harpsichord", "Harpsi", "Keys", 0, 60, 127, 70, 127 },
    [RM_CLAV] = { "Clavinet", "Clav", "Keys", 0, 60, 127, 40, 127 },
    [RM_BANJO] = { "Banjo", "Banjo", "Guitar", 0, 60, 127, 60, 127 },
    [RM_SITAR] = { "Sitar", "Sitar", "Guitar", 0, 60, 127, 90, 127 },
    [RM_KOTO] = { "Koto", "Koto", "Guitar", 0, 60, 127, 85, 127 },
    [RM_FRETLESS] = { "Fretless Bass", "Fretls", "Bass", 0, 60, 127, 60, 110 },
    [RM_SLAP] = { "Slap Bass", "Slap", "Bass", 0, 60, 127, 40, 127 },
    [RM_GLOCK] = { "Glockenspiel", "Glock", "Mallets", 0, 60, 127, 90, 127 },
    [RM_XYLO] = { "Xylophone", "Xylo", "Mallets", 0, 60, 127, 60, 127 },
    [RM_CELESTA] = { "Celesta", "Celesta", "Mallets", 0, 60, 127, 90, 127 },
    [RM_STEELDRUM] = { "Steel Drum", "SteelDr", "Mallets", 0, 60, 127, 75, 127 },
    [RM_TIMPANI] = { "Timpani", "Timpani", "Mallets", 0, 60, 127, 100, 120 },
    [RM_VIOLIN] = { "Violin", "Violin", "Strings", 25, 60, 127, 70, 120 },
    [RM_CELLO] = { "Cello", "Cello", "Strings", 25, 60, 127, 75, 115 },
    [RM_TROMBONE] = { "Trombone", "Tbone", "Winds", 16, 60, 127, 60, 120 },
    [RM_HORN] = { "French Horn", "Horn", "Winds", 24, 60, 127, 70, 110 },
    [RM_SAX] = { "Saxophone", "Sax", "Winds", 12, 60, 127, 60, 127 },
    [RM_CLARINET] = { "Clarinet", "Clarnet", "Winds", 14, 60, 127, 60, 120 },
    [RM_OBOE] = { "Oboe", "Oboe", "Winds", 14, 60, 127, 60, 127 },
    [RM_PANFLUTE] = { "Pan Flute", "PanFlt", "Winds", 18, 60, 127, 70, 120 },
    [RM_ACCORD] = { "Accordion", "Accord", "Keys", 8, 60, 127, 50, 127 },
    [RM_HARMONICA] = { "Harmonica", "Harmnca", "Winds", 10, 60, 127, 55, 127 },
    [RM_DRAWBAR] = { "Drawbar Organ", "Drawbar", "Keys", 0, 60, 127, 30, 127 },
    [RM_CHOIROOH] = { "Choir Oohs", "Oohs", "Choir", 44, 60, 127, 92, 105 },
};

int instr_rom_count(void) { return RM_COUNT; }
const RomInfo *instr_rom(int i) { return &k_rom[(i < 0 ? 0 : i) % RM_COUNT]; }

void instr_apply_rom(Channel *c, int i)
{
    const RomInfo *r = instr_rom(i);
    c->type = CH_ROMPLER;
    c->preset = (uint8_t)((i < 0 ? 0 : i) % RM_COUNT);
    memset(c->prm, 0, SP_COUNT);
    c->prm[SP_ATK] = r->atk;
    c->prm[SP_DEC] = r->dec;
    c->prm[SP_SUS] = r->sus;
    c->prm[SP_REL] = r->rel;
    c->prm[SP_CUT] = r->cut;
    c->prm[SP_DETUNE] = 64;
    c->prm[SP_OCT2] = 2;
    c->flags = 0;
    c->kit = KIT_NONE;
    c->samplePath[0] = 0;
    snprintf(c->name, sizeof(c->name), "%s", r->chName);
}

static uint32_t s_rng = 0x2545F491u;
static int32_t rnd(void)
{
    s_rng = s_rng * 1664525u + 1013904223u;
    return (int16_t)(s_rng >> 16);
}

static inline int32_t sine(uint32_t ph)
{
    uint32_t i = ph >> 24;
    int32_t a = g_sine256[i], b = g_sine256[(i + 1) & 255];
    return a + (((b - a) * (int32_t)((ph >> 8) & 0xFFFF)) >> 16);
}

static double key_hz(int key) { return 261.6256 * pow(2.0, (key - DSFL_ROOT_KEY) / 12.0); }
static uint32_t hz_inc(double hz) { return (uint32_t)(hz / R * 4294967296.0); }
static uint32_t ms_n(double ms) { return (uint32_t)(ms * R / 1000.0); }

static uint32_t decay16(double t60ms)
{
    double n = t60ms * R / 1000.0;
    if (n < 16) n = 16;
    return (uint32_t)(pow(0.001, 16.0 / n) * 16777216.0);
}

typedef struct {
    double ratio, amp, t60;
} Partial;

static void add_partials(int32_t *acc, uint32_t n, double f0, const Partial *p, int np, double detuneCents, double atkMs)
{
    uint32_t atk = ms_n(atkMs);
    if (atk < 8) atk = 8;
    for (int k = 0; k < np; k++) {
        double f = f0 * p[k].ratio * pow(2.0, detuneCents / 1200.0);
        if (f > R * 0.45) continue;
        uint32_t inc = hz_inc(f), ph = (uint32_t)rnd() << 16;
        uint32_t mul = decay16(p[k].t60);
        int64_t env = (int64_t)(p[k].amp * (1 << 24));
        for (uint32_t i = 0; i < n; i += 16) {
            int32_t e = (int32_t)(env >> 9);
            for (uint32_t j = i; j < i + 16 && j < n; j++) {
                int32_t g = e;
                if (j < atk) g = (int32_t)((int64_t)g * j / atk);
                acc[j] += (sine(ph) * g) >> 15;
                ph += inc;
            }
            env = (env * mul) >> 24;
            if (env < 64) break;
        }
    }
}

static void add_noise_burst(int32_t *acc, uint32_t n, double ms, double amp, int lpQ15)
{
    uint32_t len = ms_n(ms * 4);
    uint32_t mul = decay16(ms);
    int64_t env = (int64_t)(amp * (1 << 24));
    int32_t lp = 0;
    for (uint32_t i = 0; i < len && i < n; i++) {
        lp += ((rnd() - lp) * lpQ15) >> 15;
        acc[i] += (int32_t)((lp * (env >> 9)) >> 15);
        if ((i & 15) == 15) env = (env * mul) >> 24;
    }
}

static void pluck(int32_t *acc, uint32_t n, double f0, double t60ms, double bright, double pickPos, double softness, double amp)
{
    static int32_t line[4096];
    double D = (double)R / f0 - 0.5;
    if (D > 4000) D = 4000;
    if (D < 4) D = 4;
    int Di = (int)D;
    int32_t frac = (int32_t)((D - Di) * 32768);
    uint32_t size = 4096, w = 0;
    memset(line, 0, sizeof(line));
    int32_t lp = 0, sq = (int32_t)((1.0 - softness) * 32767);
    int pp = (int)(Di * pickPos);
    if (pp < 1) pp = 1;
    static int32_t ex[4096];
    for (int i = 0; i < Di; i++) {
        lp += ((rnd() - lp) * (sq < 1200 ? 1200 : sq)) >> 15;
        ex[i] = lp;
    }
    for (int i = Di - 1; i >= pp; i--) ex[i] -= ex[i - pp];
    for (int i = 0; i < Di; i++) line[i] = (int32_t)(ex[i] * amp);
    w = (uint32_t)Di;
    double g = pow(0.001, 1.0 / (f0 * t60ms / 1000.0));
    int32_t gq = (int32_t)(g * 32768), bq = (int32_t)(bright * 32768);
    int32_t prev = 0, dc = 0, dcx = 0;
    for (uint32_t i = 0; i < n; i++) {
        uint32_t r0 = (w + size - (uint32_t)Di) & (size - 1), r1 = (r0 + size - 1) & (size - 1);
        int32_t y = line[r0] + (int32_t)(((int64_t)(line[r1] - line[r0]) * frac) >> 15);
        int32_t avg = (y + prev) >> 1;
        prev = y;
        int32_t f = avg + (int32_t)(((int64_t)(y - avg) * bq) >> 15);
        line[w] = (int32_t)(((int64_t)f * gq) >> 15);
        w = (w + 1) & (size - 1);
        int32_t o = y - dcx + ((dc * 32604) >> 15);
        dcx = y;
        dc = o;
        acc[i] += o;
    }
}

#define TBL 2048
static void build_table(int16_t *t, const double *amp, int nh)
{
    static int32_t tmp[TBL];
    memset(tmp, 0, sizeof(tmp));
    for (int h = 1; h <= nh; h++) {
        if (amp[h] == 0) continue;
        int32_t a = (int32_t)(amp[h] * 8192);
        uint32_t ph = (uint32_t)rnd() << 16, inc = (uint32_t)h << 21;
        for (int i = 0; i < TBL; i++) {
            tmp[i] += (sine(ph) * a) >> 15;
            ph += inc;
        }
    }
    int32_t pk = 1;
    for (int i = 0; i < TBL; i++)
        if (abs(tmp[i]) > pk) pk = abs(tmp[i]);
    for (int i = 0; i < TBL; i++) t[i] = (int16_t)((int64_t)tmp[i] * 30000 / pk);
}

static inline int32_t tbl_read(const int16_t *t, uint32_t ph)
{
    uint32_t i = ph >> 21, f = (ph >> 6) & 0x7FFF;
    int32_t a = t[i], b = t[(i + 1) & (TBL - 1)];
    return a + (((b - a) * (int32_t)f) >> 15);
}

typedef struct {
    int voices;
    double detune, vibRate, vibCents, vibDelayMs;
    double atkMs, swell, breath;
} Ens;

static void ensemble(int32_t *acc, uint32_t n, double f0, const int16_t *ta, const int16_t *tb, const Ens *e)
{
    uint32_t atk = ms_n(e->atkMs);
    if (atk < 16) atk = 16;
    uint32_t vdel = ms_n(e->vibDelayMs);
    for (int v = 0; v < e->voices; v++) {
        double spread = e->voices > 1 ? (v / (double)(e->voices - 1) - 0.5) * 2 : 0;
        double f = f0 * pow(2.0, spread * e->detune / 1200.0);
        uint32_t inc = hz_inc(f), ph = (uint32_t)rnd() << 16;
        uint32_t lfo = (uint32_t)rnd() << 16, linc = hz_inc(e->vibRate * (1 + 0.07 * spread));
        int32_t depth = (int32_t)(e->vibCents * 0.000578 * 65536);
        int32_t gv = 32768 / e->voices;
        uint32_t curInc = inc;
        for (uint32_t i = 0; i < n; i++) {
            if ((i & 31) == 0) {
                int32_t d = i > vdel ? depth : (int32_t)((int64_t)depth * i / (vdel ? vdel : 1));
                int32_t m = (sine(lfo) * d) >> 15;
                curInc = (uint32_t)((int64_t)inc + (((int64_t)inc * m) >> 16));
                lfo += linc * 32;
            }
            int32_t env = i < atk ? (int32_t)((int64_t)32767 * i / atk) : 32767;
            int32_t s = tbl_read(ta, ph);
            if (tb) {
                int32_t b = tbl_read(tb, ph);
                int32_t x = (int32_t)(env * e->swell);
                s += (int32_t)(((int64_t)(b - s) * x) >> 15);
            }
            acc[i] += (int32_t)(((int64_t)s * env >> 15) * gv >> 15);
            ph += curInc;
        }
    }
    if (e->breath > 0) {
        int32_t lp1 = 0, lp2 = 0, a = (int32_t)(e->breath * 32767);
        int32_t c1 = (int32_t)((1.0 - exp(-2 * M_PI * f0 * 3 / R)) * 32768);
        for (uint32_t i = 0; i < n; i++) {
            lp1 += ((rnd() - lp1) * c1) >> 15;
            lp2 += ((lp1 - lp2) * c1) >> 15;
            int32_t env = i < atk ? (int32_t)((int64_t)32767 * i / atk) : 32767;
            acc[i] += (int32_t)((((int64_t)(lp1 - lp2) * a) >> 15) * env >> 15);
        }
    }
}

static void make_loop(int32_t *acc, uint32_t ls, uint32_t le, uint32_t xf)
{
    if (xf > ls) xf = ls;
    if (xf > le - ls) xf = le - ls;
    for (uint32_t i = 0; i < xf; i++) {
        int64_t a = (int64_t)i * 32768 / xf;
        uint32_t dst = le - xf + i, src = ls - xf + i;
        acc[dst] = (int32_t)((acc[dst] * (32768 - a) + acc[src] * a) >> 15);
    }
}

static void fade_out(int32_t *acc, uint32_t n, uint32_t len)
{
    if (len > n) len = n;
    for (uint32_t i = 0; i < len; i++) acc[n - len + i] = (int32_t)((int64_t)acc[n - len + i] * (int64_t)(len - i) / len);
}

static int sustained(int idx)
{
    switch (idx) {
    case RM_STRINGS:
    case RM_BRASS:
    case RM_FLUTE:
    case RM_CHOIR:
    case RM_ORGAN:
    case RM_TRUMPET:
    case RM_VIOLIN:
    case RM_CELLO:
    case RM_TROMBONE:
    case RM_HORN:
    case RM_SAX:
    case RM_CLARINET:
    case RM_OBOE:
    case RM_PANFLUTE:
    case RM_ACCORD:
    case RM_HARMONICA:
    case RM_DRAWBAR:
    case RM_CHOIROOH: return 1;
    default: return 0;
    }
}

static double zone_ms(int idx, int key)
{
    double lo = key < 48 ? 1.0 : key < 66 ? 0.8 : 0.6;
    switch (idx) {
    case RM_PIANO: return 2800 * lo;
    case RM_EP: return 2000 * lo;
    case RM_NYLON:
    case RM_STEEL:
    case RM_HARP: return 2600 * lo;
    case RM_PIZZ: return 700;
    case RM_MARIMBA: return 1200 * lo;
    case RM_MBOX: return 1800;
    case RM_BELLS: return 2800;
    case RM_BASS: return 2400;
    case RM_VIBES: return 2400 * lo;
    case RM_EGTR: return 2400 * lo;
    case RM_FBASS: return 1800;
    case RM_SBASS: return 1200;
    case RM_KALIMBA: return 1400;
    case RM_BRIGHTPNO:
    case RM_HONKY: return 2800 * lo;
    case RM_HARPSI: return 1800 * lo;
    case RM_CLAV: return 900;
    case RM_BANJO: return 1200 * lo;
    case RM_SITAR:
    case RM_KOTO: return 2200 * lo;
    case RM_FRETLESS: return 2200;
    case RM_SLAP: return 1000;
    case RM_GLOCK:
    case RM_CELESTA: return 1600;
    case RM_XYLO: return 700;
    case RM_STEELDRUM: return 1500;
    case RM_TIMPANI: return 2500;
    default: return 2000;
    }
}

static void render_zone(int idx, int key, int32_t *acc, uint32_t n, uint32_t *ls, uint32_t *le)
{
    double f0 = key_hz(key);
    *ls = *le = 0;
    switch (idx) {
    case RM_PIANO: {
        Partial p[24];
        int np = 0;
        memset(p, 0, sizeof(p));
        double B = 0.00012 * pow(2.0, (key - 60) / 24.0);
        double T1 = 4200 * pow(2.0, -(key - 48) / 22.0);
        double bright = key < 60 ? 0.85 : 1.0;
        for (int h = 1; h <= 22 && f0 * h < 9000; h++) {
            p[np].ratio = h * sqrt(1 + B * h * h);
            p[np].amp = pow(h, -0.95) * (h == 1 ? 1.0 : bright) * (1.0 - 0.5 * (h % 7 == 0));
            p[np].t60 = T1 / (1 + 0.38 * (h - 1));
            np++;
        }
        add_partials(acc, n, f0, p, np, 0, 2);
        for (int k = 0; k < np && k < 8; k++) p[k].amp *= 0.55;
        add_partials(acc, n, f0, p, np < 8 ? np : 8, 1.4, 2);
        add_noise_burst(acc, n, 8, 0.10, 9000);
        break;
    }
    case RM_EP: {
        uint32_t pc = 0, pm = 0, inc = hz_inc(f0), tine = 0, tinc = hz_inc(f0 * 14 < R * 0.45 ? f0 * 14 : f0 * 4);
        double T = 3000 * pow(2.0, -(key - 48) / 24.0);
        uint32_t aMul = decay16(T), iMul = decay16(380), tMul = decay16(60);
        int64_t aE = 1 << 24, iE = 1 << 24, tE = 1 << 24;
        int32_t idx0 = (int32_t)((key < 60 ? 2.4 : 1.6) * 256);
        int32_t ia = 0, aa = 0, ta = 0;
        for (uint32_t i = 0; i < n; i++) {
            if ((i & 15) == 0) {
                aa = (int32_t)(aE >> 9);
                ia = (int32_t)((iE >> 9) * idx0 >> 15) + 70;
                ta = (int32_t)(tE >> 9);
                aE = (aE * aMul) >> 24;
                iE = (iE * iMul) >> 24;
                tE = (tE * tMul) >> 24;
            }
            int32_t mod = sine(pm);
            uint32_t off = (uint32_t)((int64_t)mod * ia * 81);
            int32_t s = sine(pc + off);
            int32_t t = sine(tine);
            acc[i] += ((s * aa) >> 15) + ((((t * ta) >> 15) * 7000) >> 15);
            pc += inc;
            pm += inc;
            tine += tinc;
        }
        break;
    }
    case RM_NYLON: pluck(acc, n, f0, 2600 * pow(2.0, -(key - 48) / 30.0), 0.18, 0.18, 0.55, 0.9); break;
    case RM_STEEL: pluck(acc, n, f0, 3200 * pow(2.0, -(key - 48) / 30.0), 0.62, 0.12, 0.25, 0.8); break;
    case RM_HARP: pluck(acc, n, f0, 3400 * pow(2.0, -(key - 48) / 30.0), 0.35, 0.45, 0.70, 1.0); break;
    case RM_BASS: pluck(acc, n, f0, 2400, 0.10, 0.30, 0.60, 1.1); break;
    case RM_PIZZ: {
        pluck(acc, n, f0, 520, 0.30, 0.22, 0.45, 0.9);
        Partial body[2] = { { 1.0, 0.18, 260 }, { 2.0, 0.08, 160 } };
        add_partials(acc, n, f0, body, 2, 0, 3);
        break;
    }
    case RM_MARIMBA: {
        double T = 1100 * pow(2.0, -(key - 48) / 24.0);
        Partial p[3] = { { 1.0, 1.0, T }, { 3.93, 0.28, T * 0.22 }, { 9.2, 0.10, T * 0.08 } };
        add_partials(acc, n, f0, p, 3, 0, 1);
        add_noise_burst(acc, n, 3, 0.08, 6000);
        break;
    }
    case RM_MBOX: {
        Partial p[4] = { { 1.0, 1.0, 2000 }, { 2.0, 0.18, 900 }, { 5.4, 0.12, 300 }, { 8.9, 0.05, 150 } };
        add_partials(acc, n, f0, p, 4, 0, 1);
        break;
    }
    case RM_VIBES: {
        double T = 2600 * pow(2.0, -(key - 60) / 30.0);
        Partial p[3] = { { 1.0, 1.0, T }, { 3.98, 0.22, T * 0.3 }, { 9.0, 0.06, T * 0.1 } };
        add_partials(acc, n, f0, p, 3, 0, 1);
        uint32_t ph = 0, inc = hz_inc(5.0);
        for (uint32_t i = 0; i < n; i++, ph += inc) acc[i] = (int32_t)(((int64_t)acc[i] * (26000 + (sine(ph) >> 3) * 2)) >> 15);
        break;
    }
    case RM_EGTR: pluck(acc, n, f0, 2800 * pow(2.0, -(key - 48) / 30.0), 0.55, 0.30, 0.40, 0.9); break;
    case RM_FBASS: pluck(acc, n, f0, 1800, 0.22, 0.20, 0.50, 1.1); break;
    case RM_SBASS: {
        Partial p[16];
        int np = 0;
        for (int h = 1; h <= 16 && f0 * h < 9000; h++) {
            p[np].ratio = h;
            p[np].amp = 1.0 / h;
            p[np].t60 = 1100.0 / (1 + 0.6 * (h - 1));
            np++;
        }
        add_partials(acc, n, f0, p, np, 0, 1);
        break;
    }
    case RM_KALIMBA: {
        Partial p[3] = { { 1.0, 1.0, 1200 }, { 5.6, 0.18, 120 }, { 8.9, 0.08, 60 } };
        add_partials(acc, n, f0, p, 3, 0, 1);
        add_noise_burst(acc, n, 2, 0.06, 10000);
        break;
    }
    case RM_BELLS: {
        Partial p[9] = { { 0.50, 0.35, 4500 }, { 1.0, 1.0, 3800 }, { 1.19, 0.45, 3000 }, { 1.71, 0.35, 2200 }, { 2.0, 0.35, 1900 },
            { 2.74, 0.28, 1300 }, { 3.0, 0.22, 1100 }, { 3.76, 0.18, 800 }, { 4.07, 0.12, 650 } };
        add_partials(acc, n, f0, p, 9, 0, 1);
        add_noise_burst(acc, n, 2, 0.05, 12000);
        break;
    }
    case RM_BRIGHTPNO:
    case RM_HONKY: {
        Partial p[24];
        int np = 0;
        memset(p, 0, sizeof(p));
        double B = 0.00012 * pow(2.0, (key - 60) / 24.0);
        double T1 = 3800 * pow(2.0, -(key - 48) / 22.0);
        for (int h = 1; h <= 22 && f0 * h < 10000; h++) {
            p[np].ratio = h * sqrt(1 + B * h * h);
            p[np].amp = pow(h, idx == RM_BRIGHTPNO ? -0.7 : -0.9);
            p[np].t60 = T1 / (1 + 0.30 * (h - 1));
            np++;
        }
        add_partials(acc, n, f0, p, np, 0, 2);
        for (int k = 0; k < np && k < 10; k++) p[k].amp *= 0.8;
        add_partials(acc, n, f0, p, np < 10 ? np : 10, idx == RM_HONKY ? 14.0 : 1.6, 2);
        add_noise_burst(acc, n, 8, 0.14, 11000);
        break;
    }
    case RM_HARPSI: pluck(acc, n, f0, 1800 * pow(2.0, -(key - 48) / 30.0), 0.85, 0.06, 0.05, 0.8); break;
    case RM_CLAV: pluck(acc, n, f0, 700, 0.90, 0.08, 0.10, 0.8); break;
    case RM_BANJO:
        pluck(acc, n, f0, 1000 * pow(2.0, -(key - 48) / 30.0), 0.80, 0.10, 0.10, 0.8);
        add_noise_burst(acc, n, 4, 0.10, 12000);
        break;
    case RM_SITAR: {
        pluck(acc, n, f0, 2400 * pow(2.0, -(key - 48) / 30.0), 0.92, 0.04, 0.05, 0.8);
        Partial drone[2] = { { 2.0, 0.10, 1500 }, { 3.0, 0.06, 1200 } };
        add_partials(acc, n, f0, drone, 2, 6, 20);
        break;
    }
    case RM_KOTO: pluck(acc, n, f0, 2200 * pow(2.0, -(key - 48) / 30.0), 0.50, 0.25, 0.30, 0.9); break;
    case RM_FRETLESS: pluck(acc, n, f0, 2200, 0.12, 0.35, 0.75, 1.1); break;
    case RM_SLAP:
        pluck(acc, n, f0, 900, 0.75, 0.10, 0.15, 1.0);
        add_noise_burst(acc, n, 6, 0.25, 9000);
        break;
    case RM_GLOCK: {
        Partial p[3] = { { 1.0, 1.0, 1500 }, { 2.76, 0.4, 600 }, { 5.4, 0.2, 250 } };
        add_partials(acc, n, f0, p, 3, 0, 1);
        break;
    }
    case RM_XYLO: {
        Partial p[3] = { { 1.0, 1.0, 500 }, { 3.0, 0.4, 200 }, { 6.0, 0.15, 90 } };
        add_partials(acc, n, f0, p, 3, 0, 1);
        add_noise_burst(acc, n, 3, 0.12, 9000);
        break;
    }
    case RM_CELESTA: {
        Partial p[4] = { { 1.0, 1.0, 1400 }, { 2.0, 0.25, 700 }, { 3.0, 0.08, 300 }, { 4.1, 0.05, 200 } };
        add_partials(acc, n, f0, p, 4, 0, 1);
        break;
    }
    case RM_STEELDRUM: {
        Partial p[4] = { { 1.0, 1.0, 1300 }, { 2.0, 0.55, 900 }, { 3.0, 0.25, 600 }, { 4.02, 0.12, 400 } };
        add_partials(acc, n, f0, p, 4, 3, 2);
        break;
    }
    case RM_TIMPANI: {
        Partial p[4] = { { 1.0, 1.0, 2200 }, { 1.5, 0.5, 1500 }, { 1.99, 0.3, 1100 }, { 2.44, 0.18, 800 } };
        add_partials(acc, n, f0, p, 4, 0, 4);
        add_noise_burst(acc, n, 25, 0.25, 3000);
        break;
    }
    default: {
        static int16_t ta[TBL], tb[TBL];
        double amp[65] = { 0 }, ampb[65] = { 0 };
        int nh = 0;
        Ens e = { 1, 0, 5.2, 0, 300, 60, 0, 0 };
        double base = f0;
        if (idx == RM_ORGAN) base = f0 / 2;
        for (int h = 1; h <= 64 && base * h < 12500; h++) nh = h;
        for (int h = 1; h <= nh; h++) {
            double fh = base * h;
            switch (idx) {
            case RM_STRINGS: amp[h] = (1.0 / h) / (1 + pow(fh / 3200, 2)) * (1 + 0.6 * exp(-pow((fh - 900) / 350, 2))); break;
            case RM_BRASS:
            case RM_TRUMPET:
                amp[h] = pow(h, -2.0);
                ampb[h] = pow(h, -0.7) / (1 + pow(fh / 5000, 2));
                break;
            case RM_FLUTE: {
                static const double fl[6] = { 0, 1, 0.32, 0.12, 0.05, 0.02 };
                amp[h] = h <= 5 ? fl[h] : 0;
                break;
            }
            case RM_CHOIR: {
                double v = 1.0 * exp(-pow((fh - 720) / 130, 2)) + 0.7 * exp(-pow((fh - 1150) / 140, 2)) +
                           0.28 * exp(-pow((fh - 2600) / 200, 2));
                amp[h] = pow(h, -0.4) * (0.08 + v);
                break;
            }
            case RM_ORGAN: amp[h] = h == 1 ? 0.6 : h == 2 ? 1.0 : h == 4 ? 0.7 : h == 6 ? 0.45 : h == 8 ? 0.5 : h == 16 ? 0.25 : 0; break;
            case RM_DRAWBAR: amp[h] = h == 1 ? 0.8 : h == 2 ? 1.0 : h == 3 ? 0.6 : h == 4 ? 0.8 : h == 6 ? 0.4 : h == 8 ? 0.6 : 0; break;
            case RM_VIOLIN: amp[h] = (1.0 / h) / (1 + pow(fh / 4500, 2)) * (1 + 0.8 * exp(-pow((fh - 2800) / 600, 2))); break;
            case RM_CELLO: amp[h] = (1.0 / h) / (1 + pow(fh / 2500, 2)) * (1 + 0.7 * exp(-pow((fh - 600) / 250, 2))); break;
            case RM_TROMBONE:
                amp[h] = pow(h, -1.6) / (1 + pow(fh / 2000, 2));
                ampb[h] = pow(h, -0.9) / (1 + pow(fh / 3000, 2));
                break;
            case RM_HORN:
                amp[h] = pow(h, -2.2) / (1 + pow(fh / 1400, 2));
                ampb[h] = pow(h, -1.4) / (1 + pow(fh / 1800, 2));
                break;
            case RM_SAX: amp[h] = pow(h, -0.9) * (1 + 1.2 * exp(-pow((fh - 1500) / 500, 2))) / (1 + pow(fh / 5000, 2)); break;
            case RM_CLARINET: amp[h] = (h & 1) ? pow(h, -1.0) / (1 + pow(fh / 3500, 2)) : 0.05 / h; break;
            case RM_OBOE:
                amp[h] = (h < 3 ? 0.5 : 1.0) * pow(h, -0.8) * (1 + exp(-pow((fh - 1400) / 300, 2))) / (1 + pow(fh / 5000, 2));
                break;
            case RM_PANFLUTE: amp[h] = h == 1 ? 1.0 : h == 2 ? 0.15 : h == 3 ? 0.08 : 0; break;
            case RM_ACCORD:
            case RM_HARMONICA: amp[h] = pow(h, -0.7) * (1 + 0.8 * exp(-pow((fh - 2000) / 600, 2))) / (1 + pow(fh / 6000, 2)); break;
            case RM_CHOIROOH: {
                double v = 1.0 * exp(-pow((fh - 350) / 110, 2)) + 0.5 * exp(-pow((fh - 800) / 130, 2)) +
                           0.15 * exp(-pow((fh - 2400) / 220, 2));
                amp[h] = pow(h, -0.5) * (0.06 + v);
                break;
            }
            }
        }
        build_table(ta, amp, nh);
        int swellT = idx == RM_BRASS || idx == RM_TRUMPET || idx == RM_TROMBONE || idx == RM_HORN;
        if (swellT) build_table(tb, ampb, nh);
        switch (idx) {
        case RM_STRINGS: e = (Ens){ 5, 14, 5.4, 9, 250, 140, 0, 0 }; break;
        case RM_BRASS: e = (Ens){ 3, 8, 5.0, 6, 350, 45, 0.85, 0.02 }; break;
        case RM_FLUTE: e = (Ens){ 1, 0, 5.0, 14, 280, 55, 0, 0.10 }; break;
        case RM_CHOIR: e = (Ens){ 6, 18, 5.2, 11, 200, 160, 0, 0.03 }; break;
        case RM_ORGAN: e = (Ens){ 2, 3, 6.5, 0, 0, 8, 0, 0 }; break;
        case RM_TRUMPET: e = (Ens){ 1, 0, 5.2, 8, 300, 35, 0.9, 0.015 }; break;
        case RM_VIOLIN: e = (Ens){ 1, 0, 5.6, 16, 220, 80, 0, 0.01 }; break;
        case RM_CELLO: e = (Ens){ 1, 0, 5.0, 13, 260, 100, 0, 0.01 }; break;
        case RM_TROMBONE: e = (Ens){ 1, 0, 5.0, 6, 320, 60, 0.85, 0.02 }; break;
        case RM_HORN: e = (Ens){ 2, 4, 5.0, 5, 350, 90, 0.7, 0.01 }; break;
        case RM_SAX: e = (Ens){ 1, 0, 5.3, 14, 260, 40, 0, 0.06 }; break;
        case RM_CLARINET: e = (Ens){ 1, 0, 5.0, 6, 350, 50, 0, 0.03 }; break;
        case RM_OBOE: e = (Ens){ 1, 0, 5.4, 10, 300, 45, 0, 0.03 }; break;
        case RM_PANFLUTE: e = (Ens){ 1, 0, 5.0, 12, 250, 50, 0, 0.18 }; break;
        case RM_ACCORD: e = (Ens){ 3, 12, 5.5, 0, 0, 30, 0, 0.01 }; break;
        case RM_HARMONICA: e = (Ens){ 2, 6, 5.8, 10, 250, 40, 0, 0.05 }; break;
        case RM_DRAWBAR: e = (Ens){ 2, 2, 6.5, 0, 0, 5, 0, 0 }; break;
        case RM_CHOIROOH: e = (Ens){ 6, 16, 5.2, 10, 200, 170, 0, 0.02 }; break;
        }
        ensemble(acc, n, base, ta, swellT ? tb : NULL, &e);
        *ls = n / 2;
        *le = n;
        make_loop(acc, *ls, *le, n / 6);
        break;
    }
    }
    if (!sustained(idx)) fade_out(acc, n, ms_n(80));
}

int instr_rom_render(int idx, MixZone *z, int maxZones, uint32_t *bytes)
{
    static const uint8_t roots[RM_COUNT][6] = {
        [RM_PIANO] = { 36, 48, 60, 72, 84 },
        [RM_EP] = { 36, 48, 60, 72, 84 },
        [RM_NYLON] = { 40, 52, 64, 76 },
        [RM_STEEL] = { 40, 52, 64, 76 },
        [RM_HARP] = { 36, 48, 60, 72, 84 },
        [RM_PIZZ] = { 43, 55, 67, 79 },
        [RM_STRINGS] = { 36, 48, 60, 72, 84 },
        [RM_BRASS] = { 40, 52, 64, 76 },
        [RM_FLUTE] = { 60, 72, 84 },
        [RM_CHOIR] = { 48, 60, 72 },
        [RM_ORGAN] = { 36, 48, 60, 72, 84 },
        [RM_MARIMBA] = { 48, 60, 72, 84 },
        [RM_MBOX] = { 60, 72, 84, 96 },
        [RM_BELLS] = { 48, 60, 72, 84 },
        [RM_BASS] = { 24, 36, 48 },
        [RM_VIBES] = { 48, 60, 72, 84 },
        [RM_EGTR] = { 40, 52, 64, 76 },
        [RM_FBASS] = { 24, 36, 48 },
        [RM_SBASS] = { 24, 36, 48 },
        [RM_KALIMBA] = { 60, 72, 84 },
        [RM_TRUMPET] = { 52, 64, 76 },
        [RM_BRIGHTPNO] = { 36, 48, 60, 72, 84 },
        [RM_HONKY] = { 36, 48, 60, 72, 84 },
        [RM_HARPSI] = { 36, 48, 60, 72, 84 },
        [RM_CLAV] = { 36, 48, 60, 72 },
        [RM_BANJO] = { 48, 60, 72 },
        [RM_SITAR] = { 48, 60, 72 },
        [RM_KOTO] = { 48, 60, 72, 84 },
        [RM_FRETLESS] = { 24, 36, 48 },
        [RM_SLAP] = { 24, 36, 48 },
        [RM_GLOCK] = { 72, 84, 96 },
        [RM_XYLO] = { 60, 72, 84, 96 },
        [RM_CELESTA] = { 60, 72, 84, 96 },
        [RM_STEELDRUM] = { 48, 60, 72, 84 },
        [RM_TIMPANI] = { 36, 48 },
        [RM_VIOLIN] = { 55, 67, 79, 91 },
        [RM_CELLO] = { 36, 48, 60 },
        [RM_TROMBONE] = { 40, 52, 64 },
        [RM_HORN] = { 41, 53, 65, 77 },
        [RM_SAX] = { 48, 60, 72 },
        [RM_CLARINET] = { 50, 62, 74, 86 },
        [RM_OBOE] = { 58, 70, 82 },
        [RM_PANFLUTE] = { 60, 72, 84 },
        [RM_ACCORD] = { 48, 60, 72 },
        [RM_HARMONICA] = { 60, 72, 84 },
        [RM_DRAWBAR] = { 36, 48, 60, 72, 84 },
        [RM_CHOIROOH] = { 48, 60, 72 },
    };
    idx = (idx < 0 ? 0 : idx) % RM_COUNT;
    int nz = 0;
    while (nz < 6 && roots[idx][nz]) nz++;
    if (nz > maxZones) nz = maxZones;
    *bytes = 0;
    for (int k = 0; k < nz; k++) {
        int key = roots[idx][k];
        uint32_t n = ms_n(zone_ms(idx, key));
        int32_t *acc = (int32_t *)calloc(n, sizeof(int32_t));
        int16_t *d = (int16_t *)malloc(n * sizeof(int16_t) + 4);
        if (!acc || !d) {
            free(acc);
            free(d);
            for (int j = 0; j < k; j++) {
                free((void *)z[j].data);
                z[j].data = NULL;
            }
            *bytes = 0;
            return 0;
        }
        uint32_t ls, le;
        s_rng = 0x2545F491u + (uint32_t)(idx * 977 + key);
        render_zone(idx, key, acc, n, &ls, &le);
        int32_t pk = 1;
        for (uint32_t i = 0; i < n; i++)
            if (abs(acc[i]) > pk) pk = abs(acc[i]);
        for (uint32_t i = 0; i < n; i++) d[i] = (int16_t)((int64_t)acc[i] * 26000 / pk);
        free(acc);
        MixZone *q = &z[k];
        memset(q, 0, sizeof(*q));
        q->data = d;
        q->frames = n;
        q->rate = R;
        q->root = (uint8_t)key;
        q->loopStart = ls;
        q->loopEnd = le;
        q->lo = (uint8_t)(k == 0 ? 0 : (roots[idx][k - 1] + key) / 2 + 1);
        q->hi = (uint8_t)(k == nz - 1 ? 127 : (key + roots[idx][k + 1]) / 2);
        *bytes += n * 2;
    }
    return nz;
}

uint32_t instr_render_chime(int16_t **out)
{
    uint32_t n = ms_n(1800);
    int32_t *acc = (int32_t *)calloc(n, sizeof(int32_t));
    int16_t *d = (int16_t *)malloc(n * 2 + 4);
    if (!acc || !d) {
        free(acc);
        free(d);
        *out = NULL;
        return 0;
    }
    static const int keys[5] = { 60, 67, 71, 74, 79 };
    for (int k = 0; k < 5; k++) {
        uint32_t at = ms_n(110.0 * k);
        Partial p[3] = { { 1.0, 1.0, 1500 }, { 2.0, 0.22, 700 }, { 3.01, 0.08, 300 } };
        add_partials(acc + at, n - at, key_hz(keys[k]), p, 3, 0, 4);
    }
    Partial pad[2] = { { 1.0, 0.5, 2600 }, { 1.5, 0.35, 2400 } };
    add_partials(acc, n, key_hz(48), pad, 2, 0, 160);
    fade_out(acc, n, ms_n(400));
    int32_t pk = 1;
    for (uint32_t i = 0; i < n; i++)
        if (abs(acc[i]) > pk) pk = abs(acc[i]);
    for (uint32_t i = 0; i < n; i++) d[i] = (int16_t)((int64_t)acc[i] * 22000 / pk);
    free(acc);
    *out = d;
    return n;
}

int8_t *instr_draw_wave(Channel *c) { return (int8_t *)c->slice; }

void instr_draw_shape(Channel *c, int shape)
{
    int8_t *w = instr_draw_wave(c);
    static uint32_t rng = 0x1234567;
    if (shape == 4) {
        int8_t t[DRAW_N];
        for (int i = 0; i < DRAW_N; i++) t[i] = (int8_t)((w[(i + DRAW_N - 1) % DRAW_N] + 2 * w[i] + w[(i + 1) % DRAW_N]) / 4);
        memcpy(w, t, DRAW_N);
        return;
    }
    for (int i = 0; i < DRAW_N; i++) {
        int v;
        switch (shape) {
        case 0: v = (int)(sin(2 * M_PI * i / DRAW_N) * 120); break;
        case 1: v = 120 - i * 240 / (DRAW_N - 1); break;
        case 2: v = i < DRAW_N / 2 ? 100 : -100; break;
        case 3: v = i < DRAW_N / 2 ? -120 + i * 480 / DRAW_N : 360 - i * 480 / DRAW_N; break;
        default:
            rng = rng * 1664525u + 1013904223u;
            v = (int)((rng >> 24) & 255) - 128;
            break;
        }
        w[i] = (int8_t)(v > 127 ? 127 : v < -127 ? -127 : v);
    }
}

void instr_apply_draw(Channel *c)
{
    c->type = CH_DRAW;
    c->preset = 0;
    c->nSlices = 0;
    c->samplePath[0] = 0;
    c->kit = KIT_NONE;
    c->flags = 0;
    memset(c->prm, 0, SP_COUNT);
    c->prm[SP_CUT] = 127;
    c->prm[SP_ATK] = 0;
    c->prm[SP_DEC] = 60;
    c->prm[SP_SUS] = 110;
    c->prm[SP_REL] = 25;
    c->prm[SP_DETUNE] = 64;
    c->prm[SP_OCT2] = 2;
    snprintf(c->name, sizeof(c->name), "Draw");
    instr_draw_shape(c, 1);
}

int instr_draw_render(const int8_t *wave, MixZone *z, int maxZones, uint32_t *bytes)
{
    enum { L = 256, H = DRAW_N / 2 };
    static int32_t re[H + 1], im[H + 1];
    for (int h = 1; h <= H; h++) {
        int64_t r = 0, q = 0;
        for (int i = 0; i < DRAW_N; i++) {
            uint32_t ph = (uint32_t)(h * i) * (0x100000000ull / DRAW_N);
            r += (int64_t)wave[i] * sine(ph + 0x40000000u);
            q += (int64_t)wave[i] * sine(ph);
        }
        re[h] = (int32_t)(r >> 12);
        im[h] = (int32_t)(q >> 12);
    }
    int nz = 0;
    *bytes = 0;
    for (int root = 24; root <= 108 && nz < maxZones; root += 12, nz++) {
        int nh = (int)(15000.0 / key_hz(root + 6));
        if (nh > H) nh = H;
        if (nh < 1) nh = 1;
        int16_t *d = (int16_t *)malloc(L * 2 + 4);
        if (!d) {
            for (int k = 0; k < nz; k++) free((void *)z[k].data);
            *bytes = 0;
            return 0;
        }
        static int32_t tmp[L];
        memset(tmp, 0, sizeof(tmp));
        for (int h = 1; h <= nh; h++) {
            int32_t ar = re[h] >> 3, ai = im[h] >> 3;
            if (!ar && !ai) continue;
            for (int i = 0; i < L; i++) {
                uint32_t ph = (uint32_t)h * (uint32_t)i << 24;
                tmp[i] += (sine(ph + 0x40000000u) * ar + sine(ph) * ai) >> 15;
            }
        }
        int32_t pk = 1;
        for (int i = 0; i < L; i++)
            if (abs(tmp[i]) > pk) pk = abs(tmp[i]);
        for (int i = 0; i < L; i++) d[i] = (int16_t)((int64_t)tmp[i] * 20000 / pk);
        MixZone *q = &z[nz];
        memset(q, 0, sizeof(*q));
        q->data = d;
        q->frames = L;
        q->loopStart = 0;
        q->loopEnd = L;
        q->rate = (uint32_t)(key_hz(root) * L + 0.5);
        q->root = (uint8_t)root;
        q->lo = (uint8_t)(root == 24 ? 0 : root - 6);
        q->hi = (uint8_t)(root + 12 > 108 ? 127 : root + 5);
        *bytes += L * 2;
    }
    return nz;
}
