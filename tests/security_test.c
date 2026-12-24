/* Songs from strangers: sound paths must stay inside PSPFL and bad numbers must not reach the mixer. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "engine.h"
#include "project.h"

static int s_bad;
static void path(const char *in, const char *want)
{
    char p[DSFL_PATH_MAX];
    snprintf(p, sizeof(p), "%s", in);
    engine_path_clean(p);
    if (strcmp(p, want)) printf("path %s became '%s', wanted '%s'\n", in, p, want), s_bad++;
}

int main(void)
{
    path("kits/My kit/Kick 1.wav", "kits/My kit/Kick 1.wav");
    path("samples/wait..what...wav", "samples/wait..what...wav");
    path("General MIDI/008 Clavinet", "General MIDI/008 Clavinet");
    path("", "");
    path("ms0:/PSP/GAME/PSPFL/samples/a.wav", "samples/a.wav");
    path("fat:/DSFL/kits/x.wav", "kits/x.wav");
    path("../a.wav", "");
    path("samples/../../a.wav", "");
    path("samples\\..\\..\\a.wav", "");
    path("samples/..", "");
    path("ms0:/MUSIC/a.wav", "");
    path("/etc/passwd", "");
    path("ms0:/PSP/GAME/PSPFL/../../a.wav", "");

    static Project p, q;
    static uint8_t b[PROJECT_MAX_SIZE];
    engine_default_project(&p);
    p.gb.on = 1, p.gb.volSlot = 3;
    GBEdit *e = gb_edit_for(&p.gb, 1, 3, 1);
    e->pts[0].x = NAN, e->pts[0].y = INFINITY, e->pts[0].t = NAN;
    e->pts[1].x = -INFINITY, e->pts[1].y = -NAN, e->pts[1].t = 1e30f;
    snprintf(p.ch[0].samplePath, DSFL_PATH_MAX, "../../secret.wav");
    uint32_t n = project_serialize(&p, b, sizeof(b));
    if (project_deserialize(&q, b, n) != PRJ_OK) puts("song didn't load"), s_bad++;
    e = gb_edit_for(&q.gb, 1, 3, 0);
    for (int i = 0; e && i < e->n; i++)
        if (!(e->pts[i].x >= 0 && e->pts[i].x <= 4 && e->pts[i].y >= 0 && e->pts[i].y <= 1 && e->pts[i].t >= -1 && e->pts[i].t <= 1)) printf("bad curve point %d\n", i), s_bad++;
    if (q.ch[0].samplePath[0]) puts("outside path kept"), s_bad++;
    puts(s_bad ? "FAILED" : "security: ok");
    return s_bad != 0;
}
