#include "wav.h"
#include "adpcm.h"
#include "vorbis.h"
#include "mp3.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { K_PCM = 0, K_FLOAT, K_ALAW, K_ULAW, K_IMA, K_MSADPCM, K_VORBIS, K_MP3 };

typedef struct {
    uint16_t format;
    uint16_t channels;
    uint32_t rate;
    uint16_t blockAlign;
    uint16_t bits;
    uint32_t dataOffset;
    uint32_t dataSize;
    uint32_t decim;
    uint32_t spb;
    uint32_t fact;
    int kind;
    int bps;
    int16_t coef[7][2];
    uint32_t vFrames;
} WavInfo;

static uint16_t rd16(const uint8_t *b) { return (uint16_t)(b[0] | (b[1] << 8)); }
static uint32_t rd32(const uint8_t *b) { return (uint32_t)b[0] | ((uint32_t)b[1] << 8) | ((uint32_t)b[2] << 16) | ((uint32_t)b[3] << 24); }

const char *wav_error_str(WavResult r)
{
    switch (r) {
    case WAV_OK: return "OK";
    case WAV_ERR_OPEN: return "Can't open file";
    case WAV_ERR_NOT_WAV: return "Not a WAV file";
    case WAV_ERR_FORMAT: return "Unsupported WAV format";
    case WAV_ERR_EMPTY: return "WAV has no audio";
    case WAV_ERR_TOO_BIG: return "Too big for the memory";
    case WAV_ERR_NOMEM: return "Out of memory";
    case WAV_ERR_READ: return "Read error / corrupt";
    case WAV_ERR_MP3: return "MP3 inside a WAV - convert it to a normal WAV";
    }
    return "Unknown error";
}

static uint8_t s_head[4096];
static long s_headLen;
static int rd_at(FILE *f, long pos, uint8_t *dst, uint32_t n)
{
    if (pos >= 0 && pos + (long)n <= s_headLen) {
        memcpy(dst, s_head + pos, n);
        return 1;
    }
    return fseek(f, pos, SEEK_SET) == 0 && fread(dst, 1, n, f) == n;
}

static const int16_t k_msCoef[7][2] = { { 256, 0 }, { 512, -256 }, { 0, 0 }, { 192, 64 }, { 240, 0 }, { 460, -208 }, { 392, -232 } };
static const int16_t k_msAdapt[16] = { 230, 230, 230, 230, 307, 409, 512, 614, 768, 614, 512, 409, 307, 230, 230, 230 };

#define OGG_MAX (24u * 1024 * 1024) /* compressed size: about 10 min of 320k MP3 */
static uint32_t s_minDecim = 1;
void wav_set_min_decim(int d) { s_minDecim = d < 1 ? 1 : (uint32_t)d; }

static uint8_t *read_range(FILE *f, uint32_t off, uint32_t len)
{
    uint8_t *b = (uint8_t *)malloc(len ? len : 1);
    if (!b) return NULL;
    if (fseek(f, (long)off, SEEK_SET) != 0 || fread(b, 1, len, f) != len) {
        free(b);
        return NULL;
    }
    return b;
}

static int is_vorbis_tag(uint16_t t) { return t == 0x674F || t == 0x6750 || t == 0x6751 || t == 0x676F || t == 0x6770 || t == 0x6771; }

static WavResult find_ogg(FILE *f, WavInfo *wi)
{
    uint8_t b[4096];
    uint32_t look = wi->dataSize < sizeof(b) ? wi->dataSize : (uint32_t)sizeof(b);
    if (!rd_at(f, (long)wi->dataOffset, b, look)) return WAV_ERR_READ;
    for (uint32_t i = 0; i + 4 <= look; i++)
        if (!memcmp(b + i, "OggS", 4)) {
            wi->dataOffset += i;
            wi->dataSize -= i;
            if (wi->dataSize > OGG_MAX) return WAV_ERR_TOO_BIG;
            uint8_t *o = read_range(f, wi->dataOffset, wi->dataSize);
            if (!o) return WAV_ERR_NOMEM;
            int ch = 0;
            uint32_t rate = 0, fr = 0;
            int ok = vorbis_info_mem(o, wi->dataSize, &ch, &rate, &fr);
            free(o);
            if (!ok) return WAV_ERR_FORMAT;
            wi->kind = K_VORBIS;
            wi->channels = (uint16_t)ch;
            wi->rate = rate;
            wi->decim = 1;
            while (wi->rate / wi->decim > 48000) wi->decim *= 2;
            wi->decim *= s_minDecim;
            wi->vFrames = fr / wi->decim;
            return wi->vFrames ? WAV_OK : WAV_ERR_EMPTY;
        }
    return WAV_ERR_FORMAT;
}

/* MP3 data (a .mp3 file, or MP3 stored inside a WAV). */
static WavResult find_mp3(FILE *f, WavInfo *wi)
{
    if (wi->dataSize > OGG_MAX) return WAV_ERR_TOO_BIG;
    uint8_t *o = read_range(f, wi->dataOffset, wi->dataSize);
    if (!o) return WAV_ERR_NOMEM;
    int ch = 0;
    uint32_t rate = 0, fr = 0;
    int ok = mp3_info_mem(o, wi->dataSize, &ch, &rate, &fr);
    free(o);
    if (!ok) return WAV_ERR_FORMAT;
    wi->kind = K_MP3;
    wi->channels = (uint16_t)ch;
    wi->rate = rate;
    wi->decim = 1;
    while (wi->rate / wi->decim > 48000) wi->decim *= 2;
    wi->decim *= s_minDecim;
    wi->vFrames = fr / wi->decim;
    return wi->vFrames ? WAV_OK : WAV_ERR_EMPTY;
}

static WavResult parse_header(FILE *f, WavInfo *wi)
{
    uint8_t b[64];
    memset(wi, 0, sizeof(*wi));

    if (fseek(f, 0, SEEK_END) != 0) return WAV_ERR_READ;
    long fileSize = ftell(f);
    if (fileSize < 28) return WAV_ERR_NOT_WAV;
    if (fseek(f, 0, SEEK_SET) != 0) return WAV_ERR_READ;
    s_headLen = (long)fread(s_head, 1, fileSize < (long)sizeof(s_head) ? (size_t)fileSize : sizeof(s_head), f);

    if (!rd_at(f, 0, b, 12)) return WAV_ERR_NOT_WAV;
    if (mp3_looks_like(b, 12)) {
        wi->dataOffset = 0;
        wi->dataSize = (uint32_t)fileSize;
        return find_mp3(f, wi);
    }
    if (!memcmp(b, "OggS", 4)) {
        wi->dataOffset = 0;
        wi->dataSize = (uint32_t)fileSize;
        return find_ogg(f, wi);
    }
    if (fileSize < 44) return WAV_ERR_NOT_WAV;
    if (memcmp(b, "RIFF", 4) != 0 || memcmp(b + 8, "WAVE", 4) != 0) return WAV_ERR_NOT_WAV;

    int haveFmt = 0;
    uint16_t cbSize = 0;
    long pos = 12;
    for (int guard = 0; guard < 256; guard++) {
        if (pos + 8 > fileSize) break;
        if (!rd_at(f, pos, b, 8)) return WAV_ERR_READ;
        uint32_t csize = rd32(b + 4);
        long body = pos + 8;

        if (memcmp(b, "fmt ", 4) == 0) {
            if (csize < 14) return WAV_ERR_FORMAT;
            uint32_t n = csize > 64 ? 64 : csize;
            if (body + (long)n > fileSize) n = (uint32_t)(fileSize - body);
            memset(b, 0, sizeof(b));
            if (!rd_at(f, body, b, n)) return WAV_ERR_READ;
            wi->format = rd16(b);
            wi->channels = rd16(b + 2);
            wi->rate = rd32(b + 4);
            wi->blockAlign = rd16(b + 12);
            wi->bits = n >= 16 ? rd16(b + 14) : 8;
            cbSize = n >= 18 ? rd16(b + 16) : 0;
            if ((wi->format == 0x11 || wi->format == 2) && n >= 20) wi->spb = rd16(b + 18);
            if (wi->format == 2) {
                memcpy(wi->coef, k_msCoef, sizeof(k_msCoef));
                if (n >= 22 && cbSize >= 4) {
                    int nc = rd16(b + 20);
                    for (int i = 0; i < nc && i < 7 && 22 + i * 4 + 4 <= (int)n; i++) {
                        wi->coef[i][0] = (int16_t)rd16(b + 22 + i * 4);
                        wi->coef[i][1] = (int16_t)rd16(b + 24 + i * 4);
                    }
                }
            }
            if (wi->format == 0xFFFE) {
                if (n < 26) return WAV_ERR_FORMAT;
                wi->format = rd16(b + 24);
            }
            haveFmt = 1;
            if (wi->dataOffset) break;
        } else if (memcmp(b, "fact", 4) == 0 && csize >= 4) {
            if (!rd_at(f, body, b, 4)) return WAV_ERR_READ;
            wi->fact = rd32(b);
        } else if (memcmp(b, "data", 4) == 0 && !wi->dataOffset) {
            uint32_t avail = (uint32_t)(fileSize - body);
            wi->dataOffset = (uint32_t)body;
            wi->dataSize = csize < avail ? csize : avail;
            if (haveFmt) break;
        }
        if (csize > (uint32_t)(fileSize - body)) break;
        pos = body + (long)csize + (csize & 1);
    }

    if (!haveFmt || wi->dataOffset == 0) return WAV_ERR_NOT_WAV;
    if (wi->format == 0x55 || wi->format == 0x50) {
        WavResult m = find_mp3(f, wi);
        return m == WAV_ERR_FORMAT ? WAV_ERR_MP3 : m;
    }
    if (is_vorbis_tag(wi->format)) return find_ogg(f, wi);
    if (wi->channels < 1 || wi->channels > 8) return WAV_ERR_FORMAT;
    if (wi->rate < 4000 || wi->rate > 192000) return WAV_ERR_FORMAT;

    if (wi->format == 0x11) {
        if (wi->channels > 2 || wi->bits != 4 || wi->blockAlign < 4 * wi->channels || wi->rate > 48000) return WAV_ERR_FORMAT;
        uint32_t spb = (uint32_t)(wi->blockAlign - 4 * wi->channels) * 2 / wi->channels + 1;
        if (!wi->spb || wi->spb > spb) wi->spb = spb;
        wi->kind = K_IMA;
        wi->decim = 1;
        if (wi->dataSize < 4u * wi->channels) return WAV_ERR_EMPTY;
        return WAV_OK;
    }
    if (wi->format == 2) {
        if (wi->channels > 2 || wi->blockAlign < 7 * wi->channels || wi->blockAlign > 4096 || wi->rate > 48000) return WAV_ERR_FORMAT;
        uint32_t spb = (uint32_t)(wi->blockAlign - 7 * wi->channels) * 2 / wi->channels + 2;
        if (!wi->spb || wi->spb > spb) wi->spb = spb;
        wi->kind = K_MSADPCM;
        wi->decim = 1;
        if (wi->dataSize < 7u * wi->channels) return WAV_ERR_EMPTY;
        return WAV_OK;
    }

    int bps = wi->blockAlign && wi->blockAlign % wi->channels == 0 ? wi->blockAlign / wi->channels : (wi->bits + 7) / 8;
    if (wi->format == 1) {
        if (wi->bits < 4 || wi->bits > 32 || bps < 1 || bps > 4 || bps * 8 < wi->bits) return WAV_ERR_FORMAT;
        wi->kind = K_PCM;
    } else if (wi->format == 3) {
        if (wi->bits != 32 && wi->bits != 64) return WAV_ERR_FORMAT;
        if (bps != wi->bits / 8) bps = wi->bits / 8;
        wi->kind = K_FLOAT;
    } else if (wi->format == 6 || wi->format == 7) {
        if (bps != 1) bps = 1;
        wi->kind = wi->format == 6 ? K_ALAW : K_ULAW;
    } else {
        uint8_t o[4];
        if (rd_at(f, (long)wi->dataOffset, o, 4) && !memcmp(o, "OggS", 4)) return find_ogg(f, wi);
        return WAV_ERR_FORMAT;
    }
    wi->bps = bps;
    wi->blockAlign = (uint16_t)(bps * wi->channels);

    wi->decim = 1;
    while (wi->rate / wi->decim > 48000) wi->decim *= 2;
    wi->decim *= s_minDecim;
    if (wi->dataSize / wi->blockAlign / wi->decim == 0) return WAV_ERR_EMPTY;
    return WAV_OK;
}

static uint32_t out_frames(const WavInfo *wi)
{
    if (wi->kind == K_VORBIS || wi->kind == K_MP3) return wi->vFrames;
    if (wi->kind == K_IMA || wi->kind == K_MSADPCM) {
        uint32_t hdr = (wi->kind == K_IMA ? 4u : 7u) * wi->channels, extra = wi->kind == K_IMA ? 1 : 2;
        uint32_t full = wi->dataSize / wi->blockAlign, rest = wi->dataSize % wi->blockAlign;
        uint32_t n = full * wi->spb;
        if (rest >= hdr) n += extra + (rest - hdr) * 2 / wi->channels;
        if (wi->fact && wi->fact < n) n = wi->fact;
        return n;
    }
    return wi->dataSize / wi->blockAlign / wi->decim;
}

static int16_t ms_nib(int32_t *s1, int32_t *s2, int32_t *delta, const int16_t *cf, int nib)
{
    int32_t pred = (*s1 * cf[0] + *s2 * cf[1]) / 256;
    int32_t sn = nib & 8 ? nib - 16 : nib;
    pred += sn * *delta;
    if (pred > 32767) pred = 32767;
    if (pred < -32768) pred = -32768;
    *s2 = *s1;
    *s1 = pred;
    *delta = (int32_t)((int64_t)*delta * k_msAdapt[nib] / 256);
    if (*delta > (1 << 20)) *delta = 1 << 20;
    if (*delta < 16) *delta = 16;
    return (int16_t)pred;
}

static uint32_t load_msadpcm(FILE *f, const WavInfo *wi, int16_t *dst, uint32_t frames)
{
    static uint8_t blk[4096];
    uint32_t written = 0, left = wi->dataSize;
    int ch = wi->channels;
    while (written < frames && left >= 7u * ch) {
        uint32_t want = left < wi->blockAlign ? left : wi->blockAlign;
        if (fread(blk, 1, want, f) != want) break;
        left -= want;
        int32_t s1[2] = { 0, 0 }, s2[2] = { 0, 0 }, dl[2] = { 16, 16 };
        const int16_t *cf[2] = { k_msCoef[0], k_msCoef[0] };
        for (int c = 0; c < ch; c++) {
            int pi = blk[c] > 6 ? 6 : blk[c];
            cf[c] = wi->coef[pi];
            dl[c] = (int16_t)rd16(blk + ch + 2 * c);
            s1[c] = (int16_t)rd16(blk + 3 * ch + 2 * c);
            s2[c] = (int16_t)rd16(blk + 5 * ch + 2 * c);
        }
        uint32_t inBlock = 0;
        if (written < frames) dst[written++] = (int16_t)(ch > 1 ? (s2[0] + s2[1]) / 2 : s2[0]);
        if (written < frames) dst[written++] = (int16_t)(ch > 1 ? (s1[0] + s1[1]) / 2 : s1[0]);
        inBlock = 2;
        const uint8_t *q = blk + 7 * ch;
        uint32_t bytes = want - 7u * ch;
        if (ch == 1) {
            for (uint32_t i = 0; i < bytes && written < frames && inBlock < wi->spb; i++) {
                dst[written++] = ms_nib(&s1[0], &s2[0], &dl[0], cf[0], q[i] >> 4), inBlock++;
                if (written < frames && inBlock < wi->spb) dst[written++] = ms_nib(&s1[0], &s2[0], &dl[0], cf[0], q[i] & 15), inBlock++;
            }
        } else {
            for (uint32_t i = 0; i < bytes && written < frames && inBlock < wi->spb; i++, inBlock++) {
                int32_t l = ms_nib(&s1[0], &s2[0], &dl[0], cf[0], q[i] >> 4);
                int32_t r = ms_nib(&s1[1], &s2[1], &dl[1], cf[1], q[i] & 15);
                dst[written++] = (int16_t)((l + r) / 2);
            }
        }
    }
    return written;
}

static uint32_t load_adpcm(FILE *f, const WavInfo *wi, int16_t *dst, uint32_t frames)
{
    static uint8_t blk[4096];
    if (wi->blockAlign > sizeof(blk)) return 0;
    uint32_t written = 0, left = wi->dataSize;
    int ch = wi->channels;
    static int16_t tmp[2][8192];
    while (written < frames && left >= 4u * ch) {
        uint32_t want = left < wi->blockAlign ? left : wi->blockAlign;
        if (fread(blk, 1, want, f) != want) break;
        left -= want;
        ImaState st[2];
        uint32_t n[2] = { 0, 0 };
        for (int c = 0; c < ch; c++) {
            st[c].pred = (int16_t)rd16(blk + 4 * c);
            st[c].idx = blk[4 * c + 2] > 88 ? 88 : blk[4 * c + 2];
            tmp[c][n[c]++] = (int16_t)st[c].pred;
        }
        const uint8_t *q = blk + 4 * ch;
        uint32_t bytes = want - 4u * ch;
        if (ch == 1) {
            for (uint32_t i = 0; i < bytes; i++) {
                if (n[0] < wi->spb && n[0] < 8192) tmp[0][n[0]++] = ima_decode(&st[0], q[i] & 15);
                if (n[0] < wi->spb && n[0] < 8192) tmp[0][n[0]++] = ima_decode(&st[0], q[i] >> 4);
            }
        } else {
            for (uint32_t off = 0; off + 8 <= bytes; off += 8)
                for (int c = 0; c < 2; c++)
                    for (int k = 0; k < 4; k++) {
                        uint8_t by = q[off + c * 4 + k];
                        if (n[c] < wi->spb && n[c] < 8192) tmp[c][n[c]++] = ima_decode(&st[c], by & 15);
                        if (n[c] < wi->spb && n[c] < 8192) tmp[c][n[c]++] = ima_decode(&st[c], by >> 4);
                    }
        }
        uint32_t m = ch > 1 ? (n[0] < n[1] ? n[0] : n[1]) : n[0];
        for (uint32_t i = 0; i < m && written < frames; i++) dst[written++] = ch > 1 ? (int16_t)((tmp[0][i] + tmp[1][i]) / 2) : tmp[0][i];
    }
    return written;
}

static uint32_t out_bytes(uint32_t frames) { return (frames * 2u + 3u) & ~3u; }

WavResult wav_probe(const char *path, uint32_t *outBytes, uint32_t *outRate)
{
    FILE *f = fopen(path, "rb");
    if (!f) return WAV_ERR_OPEN;
    WavInfo wi;
    WavResult r = parse_header(f, &wi);
    fclose(f);
    if (r != WAV_OK) return r;
    if (outBytes) *outBytes = out_bytes(out_frames(&wi));
    if (outRate) *outRate = wi.rate / wi.decim;
    return WAV_OK;
}

static int32_t alaw(uint8_t v)
{
    v ^= 0x55;
    int t = (v & 0x0F) << 4, seg = (v & 0x70) >> 4;
    t = seg == 0 ? t + 8 : seg == 1 ? t + 0x108 : (t + 0x108) << (seg - 1);
    return (v & 0x80) ? t : -t;
}

static int32_t ulaw(uint8_t v)
{
    v = (uint8_t)~v;
    int t = ((v & 0x0F) << 3) + 0x84;
    t <<= (v & 0x70) >> 4;
    return (v & 0x80) ? 0x84 - t : t - 0x84;
}

static int32_t decode_one(const uint8_t *p, const WavInfo *wi)
{
    switch (wi->kind) {
    case K_FLOAT: {
        double x;
        if (wi->bps == 8) {
            union {
                uint64_t u;
                double d;
            } v;
            v.u = (uint64_t)rd32(p) | ((uint64_t)rd32(p + 4) << 32);
            x = v.d;
        } else {
            union {
                uint32_t u;
                float f;
            } v;
            v.u = rd32(p);
            x = v.f;
        }
        if (!(x == x)) x = 0.0;
        if (x > 1.0) x = 1.0;
        if (x < -1.0) x = -1.0;
        return (int32_t)(x * 32767.0);
    }
    case K_ALAW: return alaw(p[0]);
    case K_ULAW: return ulaw(p[0]);
    default: break;
    }
    switch (wi->bps) {
    case 1: return ((int32_t)p[0] - 128) * 256;
    case 2: return (int16_t)rd16(p);
    case 3: return (int16_t)(p[1] | (p[2] << 8));
    default: return (int16_t)rd16(p + 2);
    }
}

WavResult wav_load(const char *path, uint32_t maxBytes, WavSample *out)
{
    memset(out, 0, sizeof(*out));
    FILE *f = fopen(path, "rb");
    if (!f) return WAV_ERR_OPEN;

    WavInfo wi;
    WavResult r = parse_header(f, &wi);
    if (r != WAV_OK) {
        fclose(f);
        return r;
    }

    uint32_t frames = out_frames(&wi);
    uint32_t bytes = out_bytes(frames);
    if (bytes > maxBytes) {
        fclose(f);
        return WAV_ERR_TOO_BIG;
    }

    int16_t *dst = (int16_t *)malloc(bytes);
    if (!dst) {
        fclose(f);
        return WAV_ERR_NOMEM;
    }
    memset(dst, 0, bytes);

    if (fseek(f, (long)wi.dataOffset, SEEK_SET) != 0) {
        free(dst);
        fclose(f);
        return WAV_ERR_READ;
    }
    if (wi.kind == K_VORBIS || wi.kind == K_MP3) {
        uint8_t *o = read_range(f, wi.dataOffset, wi.dataSize);
        fclose(f);
        uint32_t w = !o ? 0 : wi.kind == K_MP3 ? mp3_decode_mono(o, wi.dataSize, dst, frames, wi.decim) : vorbis_decode_mono(o, wi.dataSize, dst, frames, wi.decim);
        free(o);
        if (!w) {
            free(dst);
            return o ? WAV_ERR_EMPTY : WAV_ERR_NOMEM;
        }
        out->data = dst;
        out->bytes = out_bytes(w);
        out->frames = w;
        out->rate = wi.rate / wi.decim;
        return WAV_OK;
    }
    if (wi.kind == K_IMA || wi.kind == K_MSADPCM) {
        uint32_t w = wi.kind == K_IMA ? load_adpcm(f, &wi, dst, frames) : load_msadpcm(f, &wi, dst, frames);
        fclose(f);
        if (!w) {
            free(dst);
            return WAV_ERR_EMPTY;
        }
        out->data = dst;
        out->bytes = out_bytes(w);
        out->frames = w;
        out->rate = wi.rate;
        return WAV_OK;
    }

    if (wi.kind == K_PCM && wi.bps == 2 && wi.decim == 1 && (wi.channels == 1 || wi.channels == 2)) {
        uint32_t written = 0;
        if (wi.channels == 1) written = (uint32_t)(fread(dst, 2, frames, f));
        else {
            enum { SB = 65536 };
            static int16_t sb[SB / 2];
            while (written < frames) {
                uint32_t want = (frames - written) * 2 < SB / 2 ? (frames - written) * 2 : SB / 2;
                size_t got = fread(sb, 2, want, f) / 2;
                if (!got) break;
                for (size_t i = 0; i < got; i++) dst[written + i] = (int16_t)(((int32_t)sb[2 * i] + sb[2 * i + 1]) / 2);
                written += (uint32_t)got;
            }
        }
        fclose(f);
        if (written == 0) {
            free(dst);
            return WAV_ERR_EMPTY;
        }
        out->data = dst;
        out->bytes = out_bytes(written);
        out->frames = written;
        out->rate = wi.rate;
        return WAV_OK;
    }

    enum { BUF = 65536 };
    static uint8_t buf[BUF];
    uint32_t groupBytes = (uint32_t)wi.blockAlign * wi.decim;
    uint32_t perRead = (BUF / groupBytes) * groupBytes;
    if (perRead == 0) {
        free(dst);
        fclose(f);
        return WAV_ERR_FORMAT;
    }

    uint32_t written = 0;
    uint32_t remaining = frames * groupBytes;
    int32_t div = (int32_t)(wi.channels * wi.decim);
    int bps = wi.bps;

    while (remaining > 0 && written < frames) {
        uint32_t want = remaining < perRead ? remaining : perRead;
        size_t got = fread(buf, 1, want, f);
        got -= got % groupBytes;
        if (got == 0) break;
        for (size_t off = 0; off < got; off += groupBytes) {
            int32_t acc = 0;
            const uint8_t *g = buf + off;
            for (uint32_t d = 0; d < wi.decim; d++)
                for (int c = 0; c < wi.channels; c++) acc += decode_one(g + d * wi.blockAlign + c * bps, &wi);
            acc /= div;
            if (acc > 32767) acc = 32767;
            if (acc < -32768) acc = -32768;
            dst[written++] = (int16_t)acc;
        }
        remaining -= (uint32_t)got;
    }
    fclose(f);

    if (written == 0) {
        free(dst);
        return WAV_ERR_EMPTY;
    }
    out->data = dst;
    out->bytes = out_bytes(written);
    out->frames = written;
    out->rate = wi.rate / wi.decim;
    return WAV_OK;
}

uint32_t wav_cycle_len(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    uint8_t b[12];
    uint32_t out = 0;
    if (fread(b, 1, 12, f) == 12 && !memcmp(b, "RIFF", 4) && !memcmp(b + 8, "WAVE", 4)) {
        for (int guard = 0; guard < 64; guard++) {
            if (fread(b, 1, 8, f) != 8) break;
            uint32_t n = rd32(b + 4);
            if (!memcmp(b, "clm ", 4)) {
                char t[40];
                size_t k = fread(t, 1, n < sizeof(t) - 1 ? n : sizeof(t) - 1, f);
                t[k] = 0;
                if (k > 3 && t[0] == '<' && t[1] == '!' && t[2] == '>') out = (uint32_t)atoi(t + 3);
                break;
            }
            if (!memcmp(b, "data", 4)) break;
            if (fseek(f, (long)(n + (n & 1)), SEEK_CUR) != 0) break;
        }
    }
    fclose(f);
    return out >= 16 && out <= 65536 ? out : 0;
}
