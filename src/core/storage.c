#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include "storage.h"
#include "plat.h"

static char s_root[96];
static int s_ok;

static int s_blocked;
static unsigned s_gen;
void storage_changed(void) { s_gen++; }
unsigned storage_gen(void) { return s_gen; }
void storage_block(int on) { s_blocked = on; }
int storage_ok(void) { return s_ok && !s_blocked; }
const char *storage_root(void) { return s_root; }
void storage_path(char *out, int outLen, const char *sub) { snprintf(out, outLen, "%s/%s", s_root, sub); }

static int is_dir(const char *p)
{
    struct stat st;
    return stat(p, &st) == 0 && S_ISDIR(st.st_mode);
}

static char s_alt[96];
const char *storage_alt(void) { return s_alt[0] ? s_alt : NULL; }
int storage_alt_path(char *out, int outLen, const char *sub)
{
    if (!s_alt[0]) return 0;
    snprintf(out, outLen, "%s/%s", s_alt, sub);
    return 1;
}
void storage_find(char *out, int outLen, const char *rel)
{
    struct stat st;
    storage_path(out, outLen, rel);
    if (stat(out, &st) == 0 || !s_alt[0]) return;
    char alt[320];
    snprintf(alt, sizeof(alt), "%s/%s", s_alt, rel);
    if (stat(alt, &st) == 0) snprintf(out, outLen, "%s", alt);
}

int storage_init(void)
{
    snprintf(s_root, sizeof(s_root), "%s", plat_root());
    if (!is_dir(s_root)) mkdir(s_root, 0777);
    s_ok = is_dir(s_root);
    if (!s_ok) return 0;
    const char *alt = plat_alt_root();
    s_alt[0] = 0;
    if (alt && is_dir(alt) && strcmp(alt, s_root)) snprintf(s_alt, sizeof(s_alt), "%s", alt);
    static const char *subs[] = { "samples", "kit", "projects", "exports", "rompler", "bounces", "kits", "midi", "syrum", "templates", "wavetables" };
    char p[160];
    for (unsigned i = 0; i < sizeof(subs) / sizeof(subs[0]); i++) {
        storage_path(p, sizeof(p), subs[i]);
        if (!is_dir(p)) mkdir(p, 0777);
    }
    return 1;
}
