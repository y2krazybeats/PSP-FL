#ifndef PSPFL_H
#define PSPFL_H
#include <stdint.h>
#include "engine.h"
#include "mixer.h"
#include "gfx.h"
#include "theme.h"
#include "plat.h"

#define PFL_VERSION "1.3"

typedef enum { SC_BROWSER = 0, SC_RACK, SC_ROLL, SC_PLAYLIST, SC_MIXER, SC_COUNT } Screen;

typedef struct {
    uint32_t held, down, up, rep;
    int ax, ay;
    int stickY, stickX;
    int lTap, rTap;
    int L, R;
    int tDown, tUp, tHeld, tx, ty, tsx, tsy, tMoved, tDouble;
} In;

enum { OV_NONE = 0, OV_CHAN, OV_MENU, OV_FILES, OV_KB, OV_SYRUM, OV_HELP, OV_CHORD, OV_GB, OV_SETTINGS, OV_THEME, OV_PATMENU, OV_COLOUR, OV_USB, OV_AUTOTGT, OV_AUTO, OV_CONFIRM, OV_SAVEAS, OV_QUAD, OV_SHARE, OV_CHOP, OV_JAM };
enum { P_NEW = 0, P_OPEN, P_MIDI, P_OPENFILE };
enum { COL_CHANNEL = 0, COL_PATTERN, COL_TRACK };

#define TB_H 22
#define HINT_H 16
#define WIN_X 2
#define WIN_Y (TB_H + 2)
#define WIN_W (GW - 4)
#define WIN_H (GH - HINT_H - 2 - WIN_Y)
#define TITLE_H 15
#define IN_Y (WIN_Y + TITLE_H + 1)
#define IN_B (WIN_Y + WIN_H - 2)
#define PAD 4

#define C_TB_TOP HEXC(0x4A545A)
#define C_TB_BOT HEXC(0x3A4247)
#define C_WINBG HEXC(0x3B454B)
#define C_WINBG2 HEXC(0x353E44)
#define C_LINE HEXC(0x2A3236)
#define C_SHADE HEXC(0x252C30)
#define C_BTN HEXC(0x5A666D)
#define C_BTN_HI HEXC(0x6E7A82)
#define C_BTN_DK HEXC(0x4A555C)
#define C_NAME HEXC(0x66727A)
#define C_LCD HEXC(0x1B2124)
#define C_LCD_TXT HEXC(0xBFD4DE)
#define C_SEL_GREEN HEXC(0x8DD35F)
#define C_FOLDER HEXC(0xC9A75B)
#define C_FOCUS C_ACCENT

typedef struct {
    Project proj;
    Transport tr;
    Screen scr;
    int sel;
    int overlay, ovSel, ovScroll, ovArg;
    char status[72];
    int statusT;
    char projFile[64];
    int dirty;
    unsigned edits;
    uint32_t frame;
    Surf s;

    int rkRow, rkCol, rkScroll, rkPage;
    int prKey, prTick, prLowKey, prScroll, prSnap, prLen, prVel, prZoom;
    int plTrack, plBar, plScroll, plBrush, plTScroll, plZoom;
    int mxSel, mxRow;
    int brSel, brScroll;
    int syPage, sySel;
    int chSel;
    int chord, sndTarget;
    int kbTarget;
    char kbBuf[DSFL_LONG_NAME];
    int kbLen, kbRow, kbCol;
    int fileMode;
    int cpu;
    uint16_t peaks[MIX_TRACKS][2];
    int clipped;
} App;

extern App *G;

void app_status(App *a, const char *msg);
void act_play_toggle(App *a);
void act_backup(App *a);
void act_set_screen(App *a, Screen s);
void act_set_pattern(App *a, int pat);
void act_select_channel(App *a, int ch);
int act_add_channel(App *a, int type, int which);
int act_load_sample(App *a, int ch, const char *path);
int act_apply_bank(App *a, int ch, int bank, int inst, int addNew);
int act_apply_synth(App *a, int ch, int menuPos, int addNew);
int act_load_kit(App *a, const char *dir);
void act_new_project(App *a);
void act_save(App *a, int asNew);
void act_open(App *a, const char *file);
void act_export(App *a, int song);
void act_audio_clip(App *a, const char *path);
void act_wavetable(App *a, const char *path, int osc);
void song_guard(App *a, int what, const char *file);
void confirm_draw(App *a, Surf *s);
void confirm_input(App *a, In *in);
void saveas_open(App *a);
void saveas_draw(App *a, Surf *s);
void saveas_input(App *a, In *in);
void act_new_from(App *a, int which, const char *tmpl);
void act_save_template(App *a, const char *name);
void act_collect(App *a, const char *name);
void autosave_tick(App *a);
int save_copy(App *a, const char *name);
void jam_open(App *a);
void jam_draw(App *a, Surf *s);
void jam_input(App *a, In *in);
int jam_touch(App *a, In *in);
void jam_typed(App *a, int what, const char *text);
void jam_ui_tick(App *a);
int jam_on(void);
/* 1 (and a message) when something can't be done during a jam */
int jam_blocks(App *a, const char *what);
int jam_friend_on(int ch, Col *c);
void hist_remote(int key, const uint8_t *d, uint32_t n, const char *local);
void hist_moved(int from, int to);
void share_open(App *a);
void share_tick(App *a);
void share_draw(App *a, Surf *s);
void share_input(App *a, In *in);
int touch_handle(App *a, In *in);
void rack_touch(App *a, In *in);
void roll_touch(App *a, In *in);
void pl_touch(App *a, In *in);
void br_touch(App *a, In *in);
void mix_touch(App *a, In *in);
int menu_touch(App *a, In *in);
int files_touch(App *a, In *in);
int kb_touch(App *a, In *in);
int help_touch(App *a, In *in);
int chan_touch(App *a, In *in);
int quad_touch(App *a, In *in);
int syr_touch(App *a, In *in);
int confirm_touch(App *a, In *in);
int saveas_touch(App *a, In *in);
void quad_open(App *a);
void quad_draw(App *a, Surf *s);
void quad_input(App *a, In *in);
void act_project_changed(App *a, const char *msg);
void act_channel_delete(App *a, int ch);
void act_channel_dup(App *a, int ch);
void act_channel_clear(App *a, int ch);
void hist_push(App *a);
void hist_undo(App *a, int redo);
void ui_frame_present(App *a);

void ui_text(Surf *s, const FFont *f, int x, int y, int maxw, const char *t, Col c);
void ui_text_c(Surf *s, const FFont *f, int x, int w, int y, const char *t, Col c);
void ui_ink(const FFont *f, const char *t, int *l, int *r);
int ui_key_badge_w(void);
void ui_key_badge(Surf *s, int x, int y, int w, const char *t);
void ui_text_r(Surf *s, const FFont *f, int xr, int y, int maxw, const char *t, Col c);
void ui_text_box(Surf *s, const FFont *f, int x, int y, int w, int h, const char *t, Col c, int align);
const char *ui_fit(const FFont *f, const char *t, int maxw);
int ui_tw(const FFont *f, const char *t);
void ui_window(Surf *s, int x, int y, int w, int h, const char *title, const char *right);
void ui_dialog(Surf *s, int x, int y, int w, int h, const char *title);
void ui_btn(Surf *s, int x, int y, int w, int h, const char *label, int on, int focus);
void ui_led(Surf *s, int cx, int cy, int on, Col c);
void ui_mknob(Surf *s, int cx, int cy, int r, int v, int mn, int mx, int bip, int focus);
void ui_lcd(Surf *s, int x, int y, int w, int h, const char *t, Col c);
void ui_btn_glyph(Surf *s, int x, int y, int b);
void ui_hints(Surf *s, const char *const *items, int n);
void ui_hint_bg(Surf *s);
#define HINT_PAD 8
void ui_scroll(Surf *s, int x, int y, int h, int first, int vis, int total);
void ui_fruit(Surf *s, int x, int y);
void ui_fruit_s(Surf *s, int x, int y);
void ui_wave16(Surf *s, int x, int y, int w, int h, const int8_t *wave, Col c);
void ui_icon(Surf *s, int x, int y, int icon, Col c);
void ui_focus(Surf *s, int x, int y, int w, int h);
void ui_shadow(Surf *s, int x, int y, int w, int h, int a16);
int ui_knob_delta(const In *in, int mn, int mx);
int ui_keep_visible(int sel, int scroll, int vis, int total);
const char *key_name(int key, char *buf);
int key_black(int key);
enum { IC_FOLDER, IC_WAVE, IC_PIANO, IC_SYNTH, IC_KIT, IC_PLAYLIST, IC_ROLL, IC_RACK, IC_MIXER, IC_BROWSER, IC_STAR, IC_SONG, IC_N };
enum { AL_L = 0, AL_C, AL_R };

enum { CK_KNOB = 0, CK_BTN, CK_WIDE };
typedef struct {
    uint8_t kind;
    int16_t x, y, w, h;
    int id;
    const char *label;
    char val[28];
    int v, mn, mx, bip, on;
} Cell;
void cells_draw(Surf *s, const Cell *c, int n, int sel);
int cells_nav(const Cell *c, int n, int sel, const In *in);
int cells_hit(const Cell *c, int n, int x, int y);

void audit_frame(void);
void audit_obj(int x, int y, int w, int h, const char *what);
void audit_overlay(int x, int y, int w, int h);
void audit_shot(const char *name);
void audit_line(int x, int y, int w, int h, const char *what);
void audit_border(int x, int y, int w, int h, int round, const char *what);
void audit_panel(int x, int y, int w, int h, const char *what);
void audit_inside(int x, int y, int w, int h, int px, int py, int pw, int ph, int centreV, const char *what);

void rack_draw(App *a, Surf *s);
void rack_input(App *a, In *in);
void roll_draw(App *a, Surf *s);
void roll_input(App *a, In *in);
void pl_draw(App *a, Surf *s);
void pl_input(App *a, In *in);
void mix_draw(App *a, Surf *s);
void mix_input(App *a, In *in);
void br_draw(App *a, Surf *s);
void br_input(App *a, In *in);
void br_enter(App *a);
void br_prepare(void);

void chan_draw(App *a, Surf *s);
void chan_input(App *a, In *in);
int chan_focus_slice(App *a);
void chan_mark_custom(int ch);
void chop_open(App *a);
void chop_draw(App *a, Surf *s);
void chop_input(App *a, In *in);
int chop_touch(App *a, In *in);
void menu_draw(App *a, Surf *s);
void settings_open(App *a);
void settings_draw(App *a, Surf *s);
void settings_input(App *a, In *in);
void menu_input(App *a, In *in);
void files_draw(App *a, Surf *s);
void files_input(App *a, In *in);
void kb_open(App *a, int target, const char *init);
void kb_draw(App *a, Surf *s);
void kb_input(App *a, In *in);
void syr_draw(App *a, Surf *s);
void syr_input(App *a, In *in);
void help_draw(App *a, Surf *s);
void help_input(App *a, In *in);
void roll_enter(App *a);
int roll_sel_count(App *a);
void roll_sel_clear(App *a);
int pl_sel_count(App *a);
void gb_open(App *a);
void gb_open_track(App *a, int trk);
void gb_draw(App *a, Surf *s);
void gb_input(App *a, In *in);
int gb_zone(void);
void chord_draw(App *a, Surf *s);
void chord_input(App *a, In *in);
int chord_count(void);
int chord_notes(int i, int8_t *iv);
const char *chord_name(int i);

enum { KB_PROJECT = 0, KB_CHANNEL, KB_PATTERN, KB_TRACK, KB_TEMPLATE, KB_COLLECT, KB_JAMCODE, KB_JAMNAME, KB_JAMSERVER };

typedef struct { uint32_t handleUs, drawUs, presentUs; int fps10, audioPct, valid; } UiPerf;
const UiPerf *ui_perf(void);

typedef struct { int buf, light, voices, cpu, fps30, saver, perf, dead, knobDpad, theme, noteCopyHold, autosave, touch; } Settings;
void autotgt_open(App *a);
void autotgt_draw(App *a, Surf *s);
void autotgt_input(App *a, In *in);
void auto_edit(App *a, int i);
void auto_draw(App *a, Surf *s);
void auto_input(App *a, In *in);
void usb_open(App *a);
void usb_draw(App *a, Surf *s);
void usb_input(App *a, In *in);
void browser_usb_begin(void);
int browser_usb_end(void);
void patmenu_open(App *a);
void patmenu_draw(App *a, Surf *s);
void patmenu_input(App *a, In *in);
void colour_open(App *a, int target, int idx);
void colour_draw(App *a, Surf *s);
void colour_input(App *a, In *in);
void theme_open(App *a);
void ui_present(const uint16_t *px);
void theme_draw(App *a, Surf *s);
void theme_input(App *a, In *in);
int theme_zone(void);

#define KNOB_HINT (g_set.knobDpad ? "\x12+\x18\x19""turn" : "\x06""up/down")
extern Settings g_set;
void settings_load(void);
void settings_save(void);
void settings_apply(int what);
int set_buffer_frames(void);

#endif
