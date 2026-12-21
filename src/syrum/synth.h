#ifndef SYRUM_SYNTH_H
#define SYRUM_SYNTH_H

#include <stdint.h>

#define SYR_FRAMES 8
#define SYR_DRAW_N 128
#define SYR_TL 256
#define SYR_MIPS 7
#define SYR_MAX_UNI 7
#define SYR_VOICES 8
#define SYR_USER_TABLE 10
#define SYR_TABLES 11
#define SYR_BLOCK 32

enum {
    P_A_ON,
    P_A_TBL,
    P_A_WT,
    P_A_UNI,
    P_A_DET,
    P_A_BLEND,
    P_A_OCT,
    P_A_SEMI,
    P_A_FINE,
    P_A_PAN,
    P_A_LVL,
    P_A_PHASE,
    P_B_ON,
    P_B_TBL,
    P_B_WT,
    P_B_UNI,
    P_B_DET,
    P_B_BLEND,
    P_B_OCT,
    P_B_SEMI,
    P_B_FINE,
    P_B_PAN,
    P_B_LVL,
    P_B_PHASE,
    P_F_ON,
    P_F_TYPE,
    P_F_CUT,
    P_F_RES,
    P_F_DRIVE,
    P_F_FAT,
    P_F_MIX,
    P_F_KEY,
    P_E1_A,
    P_E1_H,
    P_E1_D,
    P_E1_S,
    P_E1_R,
    P_E2_A,
    P_E2_D,
    P_E2_S,
    P_E2_R,
    P_E2_AMT,
    P_L1_SHAPE,
    P_L1_RATE,
    P_L1_DEPTH,
    P_L1_DEST,
    P_L1_RISE,
    P_L2_SHAPE,
    P_L2_RATE,
    P_L2_DEPTH,
    P_L2_DEST,
    P_L2_RISE,
    P_D_MODE,
    P_D_DRIVE,
    P_D_TONE,
    P_D_MIX,
    P_DL_TIME,
    P_DL_FDBK,
    P_DL_TONE,
    P_DL_MIX,
    P_RV_SIZE,
    P_RV_DAMP,
    P_RV_WIDTH,
    P_RV_MIX,
    P_POLY,
    P_GLIDE,
    P_VELO,
    P_MASTER,
    P_LEGATO,
    NP
};
#define OSC_STRIDE (P_B_ON - P_A_ON)
#define LFO_STRIDE (P_L2_SHAPE - P_L1_SHAPE)

enum { FT_LP12, FT_LP24, FT_HP12, FT_BP12, FT_NOTCH, NFTYPES };
enum { LS_SINE, LS_TRI, LS_SAW, LS_SQUARE, LS_SH, LS_RAMP, NLSHAPES };
enum { LD_OFF, LD_WTA, LD_WTB, LD_WTAB, LD_CUT, LD_PITCH, LD_LEVEL, NLDEST };
enum { DM_TUBE, DM_HARD, DM_FOLD, DM_CRUSH, NDMODES };

typedef struct {
    char name[16];
    int8_t p[NP];
    int8_t user[2][SYR_FRAMES][SYR_DRAW_N];
} SyrPatch;

typedef struct {
    const char *label;
    int8_t min, max, def;
    uint8_t fmt;
} SyrParamInfo;
enum {
    PF_NUM,
    PF_PCT,
    PF_BIP,
    PF_MS,
    PF_HZ,
    PF_CUT,
    PF_OCT,
    PF_SEMI,
    PF_CENT,
    PF_LIST,
    PF_ONOFF,
    PF_PAN,
    PF_DB,
    PF_PHASE,
    PF_RATE,
    PF_DTIME
};

extern const SyrParamInfo g_syrParams[NP];
const char *syrum_param_list(int id, int v);
void syrum_param_format(int id, int v, char *out, int n);
void syrum_patch_defaults(SyrPatch *p);

int syrum_init(int rate, int big);
int syrum_rate(void);
void syrum_clear_fx(void);
void syrum_cpu_feedback(int pct);
void syrum_overload(void);
int syrum_budget(void);
SyrPatch *syrum_patch(void);
void syrum_changed(int id);
void syrum_load(const SyrPatch *p);
void syrum_user_edit(int osc, int frame);
void syrum_user_from_table(int osc);
void syrum_note_on(int note, int vel);
void syrum_note_off(int note);
void syrum_all_off(void);
void syrum_kill(void);
void syrum_set_hold(int on);
void syrum_render(int16_t *out, int frames);
void syrum_poll(void);

const char *syrum_table_name(int t);
const int16_t *syrum_stock_spectrum(int t, int frame, int part);
void syrum_frame_view(int osc, int frame, int16_t *out, int n);
void syrum_morph_view(int osc, int16_t *out, int n);
int syrum_wt_pos(int osc);
uint32_t syrum_table_version(int osc);
int syrum_lfo_value(int i);
uint32_t syrum_lfo_phase(int i);
int syrum_env_view(int which, int *stage);
void syrum_meter(int *l, int *r);
int syrum_voices(void);
int syrum_held(int note);
int syrum_cutoff_view(void);
#endif
