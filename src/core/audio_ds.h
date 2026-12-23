#ifndef DSFL_AUDIO_DS_H
#define DSFL_AUDIO_DS_H

#include <stdint.h>
#include "engine.h"
#include "mixer.h"

#define WAVE_BINS 128

void audio_init(Project *p, Transport *t);
void audio_trigger(int ch, int semis);
void audio_play(void);
void audio_play_ex(int countIn, int fromBar);
void audio_stop(void);
void audio_replace_project(const Project *src);
void audio_update_clipper(void);

int audio_load_wav(int ch, const char *path, char *err, int errLen);
void audio_use_builtin(int ch);
int audio_setup_channel(int ch, char *err, int errLen);
int audio_slicer_make(int ch, int mode);
void audio_slicer_refresh(int ch);
void audio_slicer_off(int ch);
int audio_reverse(int ch);
void audio_channels_shifted(int from);
void audio_load_kit_and_channels(char *msg, int msgLen);

void audio_set_load_progress(void (*cb)(int i, int n, const char *name, void *u), void *u);
int audio_rom_pack_count(void);
const char *audio_rom_pack_name(int i);
int audio_bank_count(void);
void audio_rescan_banks(void);
const char *audio_bank_name(int b);
int audio_bank_size(int b);
const char *audio_bank_inst(int b, int i);
const char *audio_bank_group(int b, int i);
const uint8_t *audio_bank_params(int b, int i);
int audio_bank_of(const char *samplePath, int *inst);
void audio_play_chime(void);
int audio_is_fast(void);
void audio_set_fast(int fast);
void audio_set_buffer(int frames);
int audio_buffer_frames(void);
void audio_set_voices(int n);
void audio_set_synth_voices(int n);
void audio_set_metro_level(int l);
void audio_set_meters(int on);
void audio_set_vibrato(int ch, int cents);
int audio_synth_voices(void);
void audio_set_repeat(int ch, int ticks, int vel);
void audio_hold(int ch, int semis, int vel, int on);
void audio_set_xy(int on, int cut, int res, int thr);
int audio_is_custom(int ch);
const char *audio_label(int ch);
uint32_t audio_frames(int ch);
uint32_t audio_slice_frames(int ch);
/* 1 if the last audio_load_wav had to load at half rate to fit in memory */
int audio_last_half_rate(void);

/* Slyce-X chop editor */
uint32_t audio_chop_len(int ch);
uint32_t audio_chop_rate(int ch);
uint32_t audio_chop_to_play(int ch, uint32_t src);
uint32_t audio_chop_to_src(int ch, uint32_t pos);
void audio_chop_peaks(int ch, uint32_t a, uint32_t b, int cols, int8_t *lo, int8_t *hi);
void audio_chop_play(int ch, uint32_t a, uint32_t b);
uint32_t audio_sample_rate(int ch);
const int8_t *audio_wave(int ch);

int audio_preview_file(const char *path, char *err, int errLen);
void audio_preview_stop(void);
int audio_draw_update(int ch);
void audio_scope_enable(int on);
void audio_scope(int16_t *out, int n);
const int8_t *audio_preview_wave(void);
uint32_t audio_preview_frames(void);
uint32_t audio_preview_rate(void);

uint32_t audio_ram_used(void);
uint32_t audio_ram_budget(void);
uint32_t audio_rate(void);

int audio_bounce(int ch, const char *path, const int *pats, int npats, uint32_t *segStart, void (*cb)(int, void *), void *user, char *err,
        int errLen);
int audio_export_proj(const Project *p, int solo, const char *path, void (*cb)(int, void *), void *user, char *err, int errLen);
int audio_export(const char *path, int songMode, void (*cb)(int, void *), void *user, char *err, int errLen);

int audio_cpu_percent(void);
void audio_cpu_split(int *voices, int *fx, int *master);
void audio_peaks(uint16_t out[MIX_TRACKS][2], int *clipped);
uint8_t audio_trig_count(int ch);
int audio_voices(void);
float audio_gb_pos(int *active);
void audio_gb_prepare(void);
int audio_gb_prepare_insert(const Project *p, int track);
float audio_gb_ins_pos(int track);

#endif
