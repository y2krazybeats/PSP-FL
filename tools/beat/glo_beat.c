/* Builds "Glo Season": an original glo-style trap beat made only from PSP-FL's own sounds.
   F minor (harmonic), 144 BPM, 40 bars. Usage: glo_beat <PSPFL root> <out.dsfl> */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "engine.h"
#include "project.h"
#include "instr.h"
#include "quad.h"
#include "../../src/syrum/synth.h"
#include "../../src/syrum/presets.h"

static Project *P;
#define STEP DSFL_TICKS_PER_STEP
#define BAR DSFL_TICKS_PER_BAR

static void note(int pat, int ch, double st, double len, int key, int vel, int flags)
{
    Note n;
    memset(&n, 0, sizeof(n));
    n.pat = (uint8_t)pat, n.ch = (uint8_t)ch;
    n.start = (uint16_t)(st * STEP + 0.5), n.len = (uint16_t)(len * STEP + 0.5);
    n.key = (uint8_t)key, n.vel = (uint8_t)vel, n.flags = (uint8_t)flags;
    if (engine_note_add(P, &n) < 0) fprintf(stderr, "note add failed p%d c%d\n", pat, ch);
}
/* note at bar b (0-3 inside the 4-bar pattern), step s */
#define N(pat, ch, b, s, len, key, vel) note(pat, ch, (b) * 16 + (s), len, key, vel, 0)
#define SL(pat, ch, b, s, len, key) note(pat, ch, (b) * 16 + (s), len, key, 100, NOTE_SLIDE)

static int sampler(const char *name, const char *file, int kit, int vol, int mix)
{
    int i = P->numChannels++;
    engine_init_channel(&P->ch[i], i);
    Channel *c = &P->ch[i];
    c->type = CH_SAMPLER, c->kit = (uint8_t)kit;
    snprintf(c->name, sizeof(c->name), "%s", name);
    snprintf(c->samplePath, DSFL_PATH_MAX, "kits/Y2KRAZY Young Money/%s", file);
    c->vol = (uint8_t)vol, c->mixTrack = (uint8_t)mix;
    return i;
}

static int rompler(const char *root, const char *folder, const char *name, int vol, int mix)
{
    char bf[512], line[200];
    snprintf(bf, sizeof(bf), "%s/rompler/General MIDI/bank.txt", root);
    FILE *f = fopen(bf, "r");
    int idx = -1, k = 0;
    unsigned v[5] = { 0, 127, 127, 30, 127 };
    while (f && fgets(line, sizeof(line), f)) {
        char fo[64], g[16];
        unsigned t[5];
        if (line[0] == '#' || sscanf(line, "%63[^|]|%15[^|]|%u|%u|%u|%u|%u", fo, g, &t[0], &t[1], &t[2], &t[3], &t[4]) != 7) continue;
        if (!strcmp(fo, folder)) {
            idx = k;
            memcpy(v, t, sizeof(v));
            break;
        }
        k++;
    }
    if (f) fclose(f);
    if (idx < 0) {
        fprintf(stderr, "no instrument %s\n", folder);
        exit(1);
    }
    int i = P->numChannels++;
    engine_init_channel(&P->ch[i], i);
    Channel *c = &P->ch[i];
    instr_apply_rom(c, 0);
    snprintf(c->samplePath, DSFL_PATH_MAX, "General MIDI/%s", folder);
    c->preset = (uint8_t)idx;
    c->prm[SP_ATK] = (uint8_t)v[0], c->prm[SP_DEC] = (uint8_t)v[1], c->prm[SP_SUS] = (uint8_t)v[2];
    c->prm[SP_REL] = (uint8_t)v[3], c->prm[SP_CUT] = (uint8_t)v[4];
    snprintf(c->name, sizeof(c->name), "%s", name);
    c->vol = (uint8_t)vol, c->mixTrack = (uint8_t)mix;
    return i;
}

static int citrus(const char *preset, const char *name, int vol, int mix)
{
    int i = P->numChannels++;
    engine_init_channel(&P->ch[i], i);
    Channel *c = &P->ch[i];
    for (int k = 0; k < instr_synth_menu_count(); k++) {
        int idx = instr_synth_at(k);
        if (!strcmp(instr_synth(idx)->name, preset)) {
            instr_apply_synth(c, idx);
            break;
        }
    }
    snprintf(c->name, sizeof(c->name), "%s", name);
    c->vol = (uint8_t)vol, c->mixTrack = (uint8_t)mix;
    return i;
}

static int quad(const char *preset, const char *name, int vol, int mix)
{
    int i = P->numChannels++;
    engine_init_channel(&P->ch[i], i);
    Channel *c = &P->ch[i];
    c->type = CH_QUAD, c->kit = KIT_NONE;
    for (int k = 0; k < quad_preset_count(); k++)
        if (!strcmp(quad_preset_name(k), preset)) quad_apply_preset(c, k);
    snprintf(c->name, sizeof(c->name), "%s", name);
    c->vol = (uint8_t)vol, c->mixTrack = (uint8_t)mix;
    return i;
}

static int syrum(const char *preset, const char *name, int vol, int mix)
{
    int i = P->numChannels++;
    engine_init_channel(&P->ch[i], i);
    Channel *c = &P->ch[i];
    c->type = CH_SYRUM, c->kit = KIT_NONE;
    SyrPatch sp;
    for (int k = 0; k < syrum_preset_count(); k++) {
        syrum_preset_get(k, &sp);
        if (!strcmp(sp.name, preset)) break;
    }
    memset(P->syrum, 0, sizeof(P->syrum));
    memcpy(P->syrum, &sp, sizeof(sp));
    snprintf(c->name, sizeof(c->name), "%s", name);
    c->vol = (uint8_t)vol, c->mixTrack = (uint8_t)mix;
    return i;
}

static int pat(const char *name, int bars, int color)
{
    static int n;
    int i = n++;
    engine_init_pattern(&P->pat[i], i);
    snprintf(P->pat[i].name, sizeof(P->pat[i].name), "%s", name);
    P->pat[i].lenSteps = (uint8_t)(bars * 16);
    P->pat[i].color = (uint8_t)color;
    return i;
}

static void clips(int track, int pt, int from, int to)
{
    int bars = P->pat[pt].lenSteps / 16;
    for (int b = from; b < to; b += bars) engine_clip_add(P, track, b, pt);
}

/* F harmonic minor: Fm | Db | Bbm | C */
static const int k_root808[4] = { 65, 61, 70, 72 };
static const int k_brass[4][4] = { { 53, 65, 68, 72 }, { 49, 65, 68, 73 }, { 46, 65, 70, 73 }, { 48, 64, 67, 72 } };
static const int k_str[4][3] = { { 53, 56, 60 }, { 49, 53, 56 }, { 46, 49, 53 }, { 48, 52, 55 } };
static const int k_bell[4][4] = { { 77, 84, 80, 84 }, { 77, 85, 80, 85 }, { 77, 82, 85, 82 }, { 76, 84, 79, 84 } };

int main(int argc, char **argv)
{
    if (argc < 3) {
        fprintf(stderr, "usage: glo_beat <PSPFL root> <out.dsfl>\n");
        return 1;
    }
    const char *root = argv[1];
    P = calloc(1, sizeof(Project));
    engine_default_project(P);
    P->numChannels = 0;
    P->bpm = 144;
    P->swing = 0;
    P->songMode = 1;
    snprintf(P->name, sizeof(P->name), "Glo Season");

    /* ---------- channels ---------- */
    int KICK = sampler("Kick", "01 Kick - Hollygrove Boom Kick.wav", KIT_KICK, 90, 1);
    int B808 = sampler("808", "02 808 - Hollygrove Thunder 808.wav", KIT_808, 96, 2);
    P->ch[B808].flags |= CH_FLAG_MONO;
    int SNR = sampler("Snare", "03 Snare - Wheezy Pop Snare.wav", KIT_SNARE, 96, 3);
    int CLP = sampler("Clap", "04 Clap - Weezy Mode Clap.wav", KIT_CLAP, 78, 3);
    int HAT = sampler("Hat", "05 Hat - Rollin Tic Hi-Hat.wav", KIT_HAT, 70, 4);
    int OHT = sampler("OpenHat", "06 OpenHat - Weezy Tic Open Hat.wav", KIT_NONE, 52, 4);
    int PRC = sampler("Perc", "07 Perc - BOM Rimshot Perc.wav", KIT_PERC, 62, 5);
    int CRS = sampler("Crash", "08 Crash - Akachi.wav", KIT_NONE, 58, 5);
    int BRS = rompler(root, "062 Brass Section", "Brass", 60, 6);
    int STR = rompler(root, "049 String Ensemble 1", "Strings", 62, 7);
    int LEAD = syrum("Glo Lead", "GloLead", 92, 8);
    int BELL = quad("Trap Bell", "Bell", 80, 9);
    int GLK = rompler(root, "010 Glockenspiel", "Glock", 56, 9);
    int STAB = citrus("Synth Brass", "Stab", 58, 10);
    int ORCH = rompler(root, "056 Orchestra Hit", "OrchHit", 58, 11);

    static const char *mixn[12] = { "Master", "Kick", "808", "Snare", "Hats", "Perc", "Brass", "Strings", "Lead", "Bells", "Stab", "Orch" };
    for (int m = 1; m < 12; m++) snprintf(P->mix[m].name, DSFL_NAME_MAX, "%s", mixn[m]);
    for (int m = 1; m <= DSFL_MIX_INSERTS; m++) P->mix[m].send = 0, P->mix[m].rev = 0;
    P->mix[7].rev = 35, P->mix[8].rev = 28, P->mix[9].rev = 40, P->mix[6].rev = 18, P->mix[11].rev = 25;
    P->mix[8].send = 14, P->mix[9].send = 10;
    P->mix[0].vol = 62;
    P->clipThresh = 92;
    P->mix[2].duckSrc = 1, P->mix[2].duckAmt = 30, P->mix[2].duckRel = 40;

    /* ---------- patterns (4 bars each unless noted) ---------- */
    int pBrass = pat("Brass", 4, 0), pStr = pat("Strings", 4, 1), pLeadA = pat("Lead A", 4, 2), pLeadB = pat("Lead B", 4, 2);
    int pBell = pat("Bell", 4, 3), pGlk = pat("Glock", 4, 3), pStab = pat("Stab", 4, 4), pOrch = pat("Orch Hit", 4, 5);
    int p808 = pat("808", 4, 6), pKick = pat("Kick", 4, 7), pSnr = pat("Snare", 4, 8), pClp = pat("Clap", 4, 8);
    int pHat = pat("Hats", 4, 9), pHatB = pat("Hats B", 4, 9), pOht = pat("Open Hat", 4, 10), pPrc = pat("Perc", 4, 11);
    int pCrs = pat("Crash", 1, 12), pSnrB = pat("Snare Fill", 4, 8);

    for (int b = 0; b < 4; b++) {
        /* brass: anthemic sustained hits, the last bar builds */
        static const double rh[2][5][2] = { { { 0, 6 }, { 6, 4 }, { 10, 6 }, { -1, 0 }, { -1, 0 } },
            { { 0, 3 }, { 3, 3 }, { 6, 3 }, { 9, 3 }, { 12, 4 } } };
        const double(*r)[2] = rh[b == 3];
        for (int h = 0; h < 5 && r[h][0] >= 0; h++)
            for (int v = 0; v < 4; v++) N(pBrass, BRS, b, r[h][0], r[h][1] - 0.25, k_brass[b][v], v ? (h ? 96 : 112) : 88);
        /* strings: whole-bar chords */
        for (int v = 0; v < 3; v++) N(pStr, STR, b, 0, 16, k_str[b][v], 84);
        /* bell: 8th-note chord-tone figure, accents on the beat */
        for (int s = 0; s < 8; s++) N(pBell, BELL, b, s * 2, 1.8, k_bell[b][s & 3], s % 2 ? 72 : 104);
        /* stab: off-beat chord stabs */
        for (int s = 2; s < 16; s += 4)
            for (int v = 1; v < 4; v++) N(pStab, STAB, b, s, 0.9, k_brass[b][v] - 12, 92);
        /* orchestra hit on the one and the "and of 3" */
        N(pOrch, ORCH, b, 0, 4, k_brass[b][0] + 12, 110);
        N(pOrch, ORCH, b, 10, 3, k_brass[b][0] + 12, 92);
    }

    /* lead melody (Glo Lead), F harmonic minor */
    static const double lead[][4] = { /* bar, step, len, key */
        { 0, 0, 3, 72 }, { 0, 3, 3, 68 }, { 0, 6, 2, 72 }, { 0, 8, 4, 77 }, { 0, 12, 2, 76 }, { 0, 14, 2, 77 },
        { 1, 0, 6, 80 }, { 1, 6, 2, 79 }, { 1, 8, 4, 77 }, { 1, 12, 4, 73 },
        { 2, 0, 3, 77 }, { 2, 3, 3, 73 }, { 2, 6, 2, 77 }, { 2, 8, 4, 82 }, { 2, 12, 2, 80 }, { 2, 14, 2, 79 },
        { 3, 0, 4, 79 }, { 3, 4, 4, 76 }, { 3, 8, 2, 72 }, { 3, 10, 2, 76 }, { 3, 12, 2, 79 }, { 3, 14, 2, 82 } };
    static const double leadEnd[][4] = { { 3, 0, 6, 79 }, { 3, 6, 2, 80 }, { 3, 8, 4, 79 }, { 3, 12, 4, 76 } };
    for (size_t i = 0; i < sizeof(lead) / sizeof(lead[0]); i++) {
        int b = (int)lead[i][0];
        N(pLeadA, LEAD, b, lead[i][1], lead[i][2] - 0.2, (int)lead[i][3], 100);
        N(pGlk, GLK, b, lead[i][1], lead[i][2] - 0.2, (int)lead[i][3] + 12, 84);
        if (b < 3) N(pLeadB, LEAD, b, lead[i][1], lead[i][2] - 0.2, (int)lead[i][3], 100);
    }
    for (size_t i = 0; i < sizeof(leadEnd) / sizeof(leadEnd[0]); i++)
        N(pLeadB, LEAD, 3, leadEnd[i][1], leadEnd[i][2] - 0.2, (int)leadEnd[i][3], 104);

    /* 808 with glides, kick locked to every 808 attack */
    {
        int b;
        b = 0;
        N(p808, B808, b, 0, 6.5, 65, 118), N(p808, B808, b, 7, 9, 65, 110);
        SL(p808, B808, b, 10, 1.5, 77), SL(p808, B808, b, 13, 1.5, 65);
        b = 1;
        N(p808, B808, b, 0, 6, 61, 118), N(p808, B808, b, 6, 10, 61, 108);
        SL(p808, B808, b, 12, 3, 68);
        b = 2;
        N(p808, B808, b, 0, 7, 70, 118), N(p808, B808, b, 7, 9, 70, 108);
        SL(p808, B808, b, 11, 1.5, 73), SL(p808, B808, b, 14, 1.5, 70);
        b = 3;
        N(p808, B808, b, 0, 4, 72, 118), N(p808, B808, b, 4, 4, 72, 104), N(p808, B808, b, 8, 4, 60, 112);
        N(p808, B808, b, 12, 2, 72, 104), N(p808, B808, b, 14, 2, 72, 112);
        static const int ks[4][6] = { { 0, 7, -1 }, { 0, 6, -1 }, { 0, 7, -1 }, { 0, 4, 8, 12, 14, -1 } };
        for (b = 0; b < 4; b++)
            for (int k = 0; k < 6 && ks[b][k] >= 0; k++) N(pKick, KICK, b, ks[b][k], 1, 60, k ? 104 : 120);
    }
    /* snare + clap on beat 3 (half time); fill pattern adds a roll into the next section */
    for (int b = 0; b < 4; b++) {
        N(pSnr, SNR, b, 8, 2, 60, 118), N(pSnrB, SNR, b, 8, 2, 60, 118);
        N(pClp, CLP, b, 8, 2, 60, 100);
    }
    for (int r = 0; r < 6; r++) note(pSnrB, SNR, 3 * 16 + 12 + r * (4.0 / 6), 0.6, 60 + r, 60 + r * 10, 0);
    /* hats: 8ths with 16th pickups, triplet and 32nd rolls that rise in pitch */
    for (int v = 0; v < 2; v++) {
        int pt = v ? pHatB : pHat;
        for (int b = 0; b < 4; b++) {
            for (int s = 0; s < 16; s += 2) {
                int rollAt = (b == 1 || b == 3) ? 12 : (b == 2 && !v) ? 14 : (v && b == 0) ? 4 : 99;
                if (s >= rollAt && s < rollAt + 4) continue;
                N(pt, HAT, b, s, 1, 60, s % 4 ? 78 : 100);
                if ((b == 0 && s == 6) || (v && s == 10)) N(pt, HAT, b, s + 1, 1, 60, 70);
            }
            if (b == 1 || (v && b == 3)) /* 1/16 triplets across beat 4 */
                for (int k = 0; k < 6; k++) note(pt, HAT, b * 16 + 12 + k * (4.0 / 6), 0.5, 60 + k, 70 + k * 6, 0);
            if (!v && b == 3) /* 1/32 roll */
                for (int k = 0; k < 8; k++) note(pt, HAT, b * 16 + 12 + k * 0.5, 0.4, 60 + (k > 3 ? 3 : 0) + (k > 5 ? 2 : 0), 64 + k * 7, 0);
            if (!v && b == 2)
                for (int k = 0; k < 4; k++) note(pt, HAT, b * 16 + 14 + k * 0.5, 0.4, 62, 70 + k * 8, 0);
            if (v && b == 0)
                for (int k = 0; k < 6; k++) note(pt, HAT, 4 + k * (4.0 / 6), 0.5, 60, 66 + k * 5, 0);
        }
    }
    for (int b = 0; b < 4; b++) {
        if (b & 1) N(pOht, OHT, b, 14, 2, 60, 86);
        N(pOht, OHT, b, 6, 2, 60, 64);
        if (!(b & 1)) N(pPrc, PRC, b, 3, 1, 60, 84), N(pPrc, PRC, b, 11, 1, 60, 70);
        else N(pPrc, PRC, b, 13, 1, 62, 74);
    }
    N(pCrs, CRS, 0, 0, 16, 60, 110);

    /* ---------- arrangement: intro 4 | hook 8 | verse 16 | hook 8 | outro 4 = 40 bars ---------- */
    static const char *tn[15] = { "Brass", "Strings", "Lead", "Bell", "Glock", "Stab", "Orch Hit", "808", "Kick", "Snare", "Clap",
        "Hats", "Open Hat", "Perc", "Crash" };
    for (int t = 0; t < 15; t++) snprintf(P->trackName[t], sizeof(P->trackName[t]), "%s", tn[t]), P->trackColor[t] = (uint8_t)t;
    clips(0, pBrass, 0, 40);
    clips(1, pStr, 0, 12), clips(1, pStr, 28, 40);
    clips(2, pLeadA, 4, 8), clips(2, pLeadB, 8, 12), clips(2, pLeadA, 28, 32), clips(2, pLeadB, 32, 36);
    clips(3, pBell, 0, 40);
    clips(4, pGlk, 28, 36);
    clips(5, pStab, 12, 28);
    clips(6, pOrch, 28, 36);
    clips(7, p808, 4, 36);
    clips(8, pKick, 4, 36);
    clips(9, pSnr, 4, 8), clips(9, pSnrB, 8, 12), clips(9, pSnr, 12, 24), clips(9, pSnrB, 24, 28), clips(9, pSnr, 28, 32), clips(9, pSnrB, 32, 36);
    clips(10, pClp, 4, 36);
    clips(11, pHat, 4, 12), clips(11, pHatB, 12, 28), clips(11, pHat, 28, 36);
    clips(12, pOht, 4, 36);
    clips(13, pPrc, 12, 36);
    engine_clip_add(P, 14, 4, pCrs), engine_clip_add(P, 14, 12, pCrs), engine_clip_add(P, 14, 28, pCrs), engine_clip_add(P, 14, 36, pCrs);
    /* Gross Beef: tape-style half speed on the last bar of the verse, into the second hook */
    P->gb.lane[27] = 37;
    P->curPat = (uint8_t)pLeadA;
    if (getenv("GLO_SOLO")) P->ch[atoi(getenv("GLO_SOLO"))].solo = 1;
    engine_rebuild_cache(P);

    ProjectResult r = project_save(P, argv[2]);
    printf("saved %s (%d channels, %d notes, %d bars) result %d\n", argv[2], P->numChannels, P->noteCount, engine_song_bars(P), (int)r);
    (void)LEAD;
    return 0;
}
