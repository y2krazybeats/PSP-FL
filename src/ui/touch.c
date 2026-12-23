#include <string.h>
#include "pfl.h"
#include "app.h"
#include "audio_ds.h"

#define TB_PAT_X 22
#define TB_PLAY_X 100
#define TB_PATSEL_X 248
#define TB_PATSEL_W 76
#define TB_VIEW_X 328

static int in_box(int x, int y, int bx, int by, int bw, int bh) { return x >= bx && x < bx + bw && y >= by && y < by + bh; }

int cells_hit(const Cell *c, int n, int x, int y)
{
    for (int i = 0; i < n; i++) {
        int top = c[i].kind == CK_KNOB ? c[i].y - 4 : c[i].y, h = c[i].kind == CK_KNOB ? c[i].h + 4 : c[i].h;
        if (in_box(x, y, c[i].x, top, c[i].w, h)) return i;
    }
    return -1;
}

static int toolbar(App *a, In *in)
{
    if (!in->tDown) return 1;
    int x = in->tx;
    if (x < 22) {
        a->overlay = a->overlay == OV_MENU ? OV_NONE : OV_MENU;
        a->ovSel = 0;
        return 1;
    }
    if (a->overlay && a->overlay != OV_MENU) return 1;
    a->overlay = OV_NONE;
    if (in_box(x, 3, TB_PAT_X, 3, 32, 16) || in_box(x, 3, TB_PAT_X + 34, 3, 40, 16)) {
        int song = x >= TB_PAT_X + 34;
        if (a->proj.songMode != song) {
            a->proj.songMode = (uint8_t)song;
            audio_stop();
            app_status(a, song ? "SONG: plays the playlist" : "PAT: loops the pattern you're on");
        }
        return 1;
    }
    if (in_box(x, 3, TB_PLAY_X, 3, 22, 16)) {
        act_play_toggle(a);
        return 1;
    }
    if (in_box(x, 3, TB_PLAY_X + 24, 3, 22, 16)) {
        if (a->tr.playing) act_play_toggle(a);
        return 1;
    }
    if (in_box(x, 3, TB_PATSEL_X, 3, TB_PATSEL_W, 16)) {
        act_set_pattern(a, (a->proj.curPat + 1) % DSFL_PATTERNS);
        return 1;
    }
    for (int i = 0; i < SC_COUNT; i++)
        if (in_box(x, 3, TB_VIEW_X + i * 21, 3, 20, 16)) {
            act_set_screen(a, (Screen)i);
            return 1;
        }
    return 1;
}

int touch_handle(App *a, In *in)
{
    if (in->tsy < TB_H && (in->tDown || in->tHeld)) return toolbar(a, in);
    if (in->tsy >= GH - HINT_H) return 1;
    switch (a->overlay) {
    case OV_NONE: break;
    case OV_MENU: return menu_touch(a, in);
    case OV_FILES: return files_touch(a, in);
    case OV_KB: return kb_touch(a, in);
    case OV_HELP: return help_touch(a, in);
    case OV_CHAN: return chan_touch(a, in);
    case OV_QUAD: return quad_touch(a, in);
    case OV_CHOP: return chop_touch(a, in);
    case OV_SYRUM: return syr_touch(a, in);
    case OV_CONFIRM: return confirm_touch(a, in);
    case OV_SAVEAS: return saveas_touch(a, in);
    case OV_JAM: return jam_touch(a, in);
    default: return 0;
    }
    switch (a->scr) {
    case SC_RACK: rack_touch(a, in); break;
    case SC_ROLL: roll_touch(a, in); break;
    case SC_PLAYLIST: pl_touch(a, in); break;
    case SC_BROWSER: br_touch(a, in); break;
    case SC_MIXER: mix_touch(a, in); break;
    default: break;
    }
    return 1;
}
