#ifndef DSFL_STORAGE_H
#define DSFL_STORAGE_H

int storage_init(void);
int storage_ok(void);
void storage_block(int on);
void storage_changed(void);
unsigned storage_gen(void);
const char *storage_root(void);
void storage_path(char *out, int outLen, const char *sub);
/* Second, read-only folder (Vita: the PSP version's PSPFL inside Adrenaline).
   NULL when there isn't one. */
const char *storage_alt(void);
/* Full path of rel: the main folder if it's there, else the second folder, else the main path. */
void storage_find(char *out, int outLen, const char *rel);
/* Same folder in the second root, or 0 when there is none. */
int storage_alt_path(char *out, int outLen, const char *sub);

#endif
