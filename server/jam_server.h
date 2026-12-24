#ifndef JAM_SERVER_H
#define JAM_SERVER_H
/* Room server for PSP-FL online jams. No sockets in here (see main.c), so the tests can run it too. */
#include <stddef.h>
#include <stdint.h>

#define JS_MAXC 256
#define JS_ROOMS 128

void js_init(uint32_t (*rnd)(void));
void js_reset(void);
int js_open(uint32_t now);
void js_close(int c, uint32_t now);
/* 0 = drop this connection */
int js_data(int c, const uint8_t *d, uint32_t n, uint32_t now);
void js_tick(uint32_t now);
const uint8_t *js_out(int c, uint32_t *n);
void js_sent(int c, uint32_t n);
int js_dead(int c);
int js_overdue(int c, uint32_t now);
/* who a connection comes from, for the limits per address */
void js_set_ip(int c, uint32_t ip);
void js_stats(int *rooms, int *players, uint32_t *bytes);
#endif
