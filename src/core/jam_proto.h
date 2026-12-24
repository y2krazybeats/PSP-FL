#ifndef PSPFL_JAM_PROTO_H
#define PSPFL_JAM_PROTO_H
/* Online jam protocol, shared by PSP-FL and the room server.
   Frame: u16 length (type + body), u8 type, body. Everything is little endian. */
#include <stdint.h>
#include <string.h>

#define JAM_VERSION 2
#define JAM_PORT 7777
#define JAM_SLOTS 4
#define JAM_NAME 12
#define JAM_CODE 6
#define JAM_TOKEN 8
#define JAM_MAX_MSG 20000
#define JAM_VAL_MAX (JAM_MAX_MSG - 64) /* one piece of a song; with its header it always fits a message both ways */
#define JAM_BLOB_MAX (8u * 1024 * 1024)
#define JAM_BLOB_CHUNK 1400

/* PSP -> server */
enum { JC_HELLO = 1, JC_SET, JC_READY, JC_PRES, JC_PLAY, JC_PING, JC_OFFER, JC_BDATA, JC_WANT, JC_LEAVE, JC_CHECK, JC_LOCK, JC_KICK };
/* server -> PSP */
enum { JS_WELCOME = 65, JS_ERR, JS_SNAP, JS_LIVE, JS_SET, JS_ACK, JS_MEMBERS, JS_PRES, JS_PLAY, JS_PONG, JS_NEED, JS_BLOB, JS_CHECK };
enum { JE_VERSION = 1, JE_NOROOM, JE_FULL, JE_BUSY, JE_BAD, JE_LOCKED, JE_KICKED };
/* flags of each player in JS_MEMBERS; JM_LOCKED is the room's, the same for all */
enum { JM_USED = 1, JM_ONLINE = 2, JM_HOST = 4, JM_LOCKED = 8 };
enum { JH_CREATE = 0, JH_JOIN, JH_RESUME };
#define JSET_CREATE 1

/* A song is split into small pieces ("keys") that sync on their own. */
enum {
    JK_SONG = 0,
    JK_CHAN = 1,
    JK_PATM = JK_CHAN + 16,
    JK_TRK = JK_PATM + 32,
    JK_MIX = JK_TRK + 16,
    JK_GB = JK_MIX + 17,
    JK_SYR,
    JK_STEP,
    JK_NOTE = JK_STEP + 32 * 16,
    JK_N = JK_NOTE + 32 * 16
};

static inline void jp16(uint8_t *b, uint32_t v) { b[0] = (uint8_t)v, b[1] = (uint8_t)(v >> 8); }
static inline void jp32(uint8_t *b, uint32_t v) { jp16(b, v), jp16(b + 2, v >> 16); }
static inline uint32_t jg16(const uint8_t *b) { return b[0] | ((uint32_t)b[1] << 8); }
static inline uint32_t jg32(const uint8_t *b) { return jg16(b) | (jg16(b + 2) << 16); }

/* 64-bit id of a sound file (FNV-1a); call with JAM_HASH0 first and chain the blocks. */
#define JAM_HASH0 0xCBF29CE484222325ull
static inline uint64_t jam_hash64(uint64_t h, const uint8_t *d, uint32_t n)
{
    for (uint32_t i = 0; i < n; i++) h = (h ^ d[i]) * 0x100000001B3ull;
    return h;
}
#endif
