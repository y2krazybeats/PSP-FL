#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "engine.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: " __VA_ARGS__); printf("\n"); fails++; } } while (0)

static Project P;

static int count_steps(const Pattern *pt, int ch)
{
    int n = 0;
    for (int s = 0; s < DSFL_MAX_STEPS; s++)
        if (pt->steps[ch][s].on) n++;
    return n;
}

static int count_notes(const Project *p, int pat, int ch)
{
    int n = 0;
    for (int i = 0; i < p->noteCount; i++)
        if (p->notes[i].pat == pat && p->notes[i].ch == ch) n++;
    return n;
}

int main(void)
{
    /* 1. Split pattern with 3 active channels (steps + piano roll notes) */
    engine_default_project(&P);
    P.numChannels = 4;
    snprintf(P.ch[0].name, DSFL_LONG_NAME, "Kick");
    snprintf(P.ch[1].name, DSFL_LONG_NAME, "Snare");
    snprintf(P.ch[2].name, DSFL_LONG_NAME, "808");
    snprintf(P.ch[3].name, DSFL_LONG_NAME, "Unused");
    snprintf(P.pat[0].name, DSFL_LONG_NAME, "Drums");
    P.pat[0].lenSteps = 32;
    engine_pattern_clear(&P, 0);

    P.pat[0].steps[0][0].on = 1;
    P.pat[0].steps[0][8].on = 1;
    P.pat[0].steps[1][4].on = 1;
    P.pat[0].steps[1][12].on = 1;

    Note nt;
    memset(&nt, 0, sizeof(nt));
    nt.pat = 0; nt.ch = 2; nt.key = 48; nt.vel = 110; nt.start = 0; nt.len = 48;
    engine_note_add(&P, &nt);
    nt.start = 96; nt.key = 50;
    engine_note_add(&P, &nt);
    engine_rebuild_cache(&P);

    /* Place 2 clips of pat 0 on track 0 (bars 0 and 2), and an obstacle on track 1 bar 0 */
    for (int i = 0; i < DSFL_MAX_CLIPS; i++) P.clips[i].used = 0;
    engine_clip_add(&P, 0, 0, 0);
    engine_clip_add(&P, 0, 2, 0);
    P.pat[5].steps[0][0].on = 1;
    engine_clip_add(&P, 1, 0, 5);
    engine_rebuild_cache(&P);

    int needed = 0;
    int res = engine_pattern_split(&P, 0, 0, 0, &needed);
    CHECK(res == 3, "expected 3 split patterns, got %d", res);

    CHECK(strcmp(P.pat[0].name, "Drums - Kick") == 0, "pat0 name '%s'", P.pat[0].name);
    CHECK(strcmp(P.pat[1].name, "Drums - Snare") == 0, "pat1 name '%s'", P.pat[1].name);
    CHECK(strcmp(P.pat[2].name, "Drums - 808") == 0, "pat2 name '%s'", P.pat[2].name);

    CHECK(P.pat[0].lenSteps == 32 && P.pat[1].lenSteps == 32 && P.pat[2].lenSteps == 32, "preserved lenSteps");
    CHECK(count_steps(&P.pat[0], 0) == 2 && count_steps(&P.pat[0], 1) == 0 && count_notes(&P, 0, 2) == 0, "pat0 only Kick");
    CHECK(count_steps(&P.pat[1], 1) == 2 && count_steps(&P.pat[1], 0) == 0 && count_notes(&P, 1, 2) == 0, "pat1 only Snare");
    CHECK(count_steps(&P.pat[2], 0) == 0 && count_steps(&P.pat[2], 1) == 0 && count_notes(&P, 2, 2) == 2, "pat2 only 808 notes");
    CHECK(P.notesIn[0][2] == 0 && P.notesIn[2][2] == 2, "notesIn cache updated");

    /* Verify auto-placed playlist clips skipped blocked track 1 -> placed on tracks 2 and 3 */
    int c1a = engine_clip_at(&P, 2, 0), c1b = engine_clip_at(&P, 2, 2);
    int c2a = engine_clip_at(&P, 3, 0), c2b = engine_clip_at(&P, 3, 2);
    CHECK(c1a >= 0 && P.clips[c1a].pat == 1 && c1b >= 0 && P.clips[c1b].pat == 1, "Snare clips placed on track 2");
    CHECK(c2a >= 0 && P.clips[c2a].pat == 2 && c2b >= 0 && P.clips[c2b].pat == 2, "808 clips placed on track 3");
    int obs = engine_clip_at(&P, 1, 0);
    CHECK(obs >= 0 && P.clips[obs].pat == 5, "obstacle on track 1 untouched");

    /* 2. Single-channel pattern returns -1 without modifying */
    res = engine_pattern_split(&P, 0, 0, 0, &needed);
    CHECK(res == -1, "single channel should return -1, got %d", res);
    CHECK(strcmp(P.pat[0].name, "Drums - Kick") == 0, "single channel name unchanged");

    /* 3. Empty pattern returns 0 */
    res = engine_pattern_split(&P, 6, 0, 0, &needed);
    CHECK(res == 0, "empty pattern should return 0, got %d", res);

    /* 4. Unplaced pattern stacks clips vertically from (placeTrack, placeBar) + long name truncation */
    engine_default_project(&P);
    P.numChannels = 2;
    snprintf(P.ch[0].name, DSFL_LONG_NAME, "Kick");
    snprintf(P.ch[1].name, DSFL_LONG_NAME, "OpenHat");
    snprintf(P.pat[0].name, DSFL_LONG_NAME, "VeryLongPatternName123");
    engine_pattern_clear(&P, 0);
    for (int i = 0; i < DSFL_MAX_CLIPS; i++) P.clips[i].used = 0;
    P.pat[0].steps[0][0].on = 1;
    P.pat[0].steps[1][2].on = 1;
    engine_rebuild_cache(&P);
    res = engine_pattern_split(&P, 0, 2, 4, &needed);
    CHECK(res == 2, "long name split returned %d", res);
    CHECK(strstr(P.pat[0].name, " - Kick") != NULL, "pat0 kept channel suffix: '%s'", P.pat[0].name);
    CHECK(strstr(P.pat[1].name, " - OpenHat") != NULL, "pat1 kept channel suffix: '%s'", P.pat[1].name);
    CHECK(strlen(P.pat[0].name) < DSFL_LONG_NAME && strlen(P.pat[1].name) < DSFL_LONG_NAME, "fits in DSFL_LONG_NAME");
    int u0 = engine_clip_at(&P, 2, 4), u1 = engine_clip_at(&P, 3, 4);
    CHECK(u0 >= 0 && P.clips[u0].pat == 0 && u1 >= 0 && P.clips[u1].pat == 1, "unplaced pattern stacked on tracks 2 & 3 at bar 4");

    /* 5. Not enough empty patterns returns -2 and leaves source intact */
    engine_default_project(&P);
    P.numChannels = 3;
    engine_pattern_clear(&P, 0);
    P.pat[0].steps[0][0].on = 1;
    P.pat[0].steps[1][1].on = 1;
    P.pat[0].steps[2][2].on = 1;
    for (int pt = 1; pt < DSFL_PATTERNS - 1; pt++) P.pat[pt].steps[0][0].on = 1;
    /* Only 1 empty pattern left (pat 31), need 2 */
    engine_rebuild_cache(&P);
    needed = 0;
    res = engine_pattern_split(&P, 0, 0, 0, &needed);
    CHECK(res == -2 && needed == 2, "expected -2 (needed=2), got %d (needed=%d)", res, needed);
    CHECK(count_steps(&P.pat[0], 0) == 1 && count_steps(&P.pat[0], 1) == 1 && count_steps(&P.pat[0], 2) == 1, "source untouched on failure");

    printf(fails ? "%d FAILED\n" : "split_test OK\n", fails);
    return fails != 0;
}
