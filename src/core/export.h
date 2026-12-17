#ifndef DSFL_EXPORT_H
#define DSFL_EXPORT_H

#include "engine.h"
#include "mixer.h"

typedef void (*ExportProgress)(int percent, void *user);

int export_wav(const Project *p, const Mixer *live, const char *path, int songMode, ExportProgress cb, void *user, char *err, int errLen);
int export_mp3(const Project *p, const Mixer *live, const char *path, int songMode, int bitrate, ExportProgress cb, void *user, char *err, int errLen);
int export_mp3_bitrate(uint32_t rate, int bitrate);

uint32_t bounce_render(const Project *p, const Mixer *live, int ch, const int *pats, int npats, int16_t **out, uint32_t *segStart,
        ExportProgress cb, void *user, char *err, int errLen);
int bounce_has_part(const Project *p, int ch, int pat);

int wav_write_mono16(const char *path, const int16_t *d, uint32_t frames, uint32_t rate);

#endif
