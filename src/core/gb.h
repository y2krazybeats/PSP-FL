#ifndef PSPFL_GB_H
#define PSPFL_GB_H
#include <stdint.h>

enum { GBM_CURVE = 0, GBM_HOLD = 2, GBM_STAIRS = 3, GBM_PULSE = 5, GBM_WAVE = 6, GBM_CURVE2 = 7, GBM_SMOOTH = 10 };
#define GB_SLOTS 40
#define GB_EDIT_PTS 48
#define GB_EDITS 8
#define GB_LANE_BARS 255

typedef struct {
    float x, y, t;
    uint8_t mode;
} GBPoint;

typedef struct {
    const char *name;
    int n;
    const GBPoint *pts;
} GBSlot;

typedef struct {
    uint8_t used, kind, idx, n;
    char name[16];
    GBPoint pts[GB_EDIT_PTS];
} GBEdit;

/* Gross Beef settings for one mixer insert. Same first five bytes as GrossBeat, so the editor can use either. */
typedef struct {
    uint8_t on, mix, timeSlot, volSlot, smooth;
} GBSet;

typedef struct {
    uint8_t on, mix, timeSlot, volSlot, smooth;
    uint8_t lane[GB_LANE_BARS];
    GBEdit edit[GB_EDITS];
} GrossBeat;

extern float g_gbTension;
void gb_defaults(GrossBeat *g);
int gb_slot_get(const GrossBeat *g, int kind, int idx, GBSlot *out);
const char *gb_slot_name(const GrossBeat *g, int kind, int idx);
const char *gb_factory_name(int kind, int idx);
float gb_eval(const GBSlot *s, float beat);
float gb_curve(float u, float t);
int gb_stairs_n(float t);
float gb_pulses(float t);
GBEdit *gb_edit_for(GrossBeat *g, int kind, int idx, int create);
int gb_lane_active(const GrossBeat *g);
#endif
