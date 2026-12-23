#ifndef PFL_PLUGSKIN_H
#define PFL_PLUGSKIN_H
#include "pfl.h"

enum { PK_DARK = 0, PK_BLUE = 1 };

void pk_knob(Surf *s, int cx, int cy, int r, int v, int mn, int mx, int bip, int focus, int st);
void pk_kcell(Surf *s, const Cell *c, int focus, int st, int noval);
void pk_toggle(Surf *s, const Cell *c, int focus, int st);
void pk_select(Surf *s, const Cell *c, int focus, int st);
void pk_tab(Surf *s, const Cell *c, int focus, int st);
void pk_panel(Surf *s, int x, int y, int w, int h, const char *title, int st);
void pk_screen(Surf *s, int x, int y, int w, int h, int st);
void pk_grid(Surf *s, int x, int y, int w, int h, int nx, int ny, Col c);
void pk_poly(Surf *s, const int16_t *ys, int n, int x, int base, Col line, Col fill, int fillA);

#endif
