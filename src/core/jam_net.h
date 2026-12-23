#ifndef PSPFL_JAM_NET_H
#define PSPFL_JAM_NET_H
#include "jam.h"
/* The jam's line to the room server: one TCP connection, never waits. */
int jnet_open(const char *ip, int port, uint32_t nowMs);
/* 1 = up, 0 = still connecting, -1 = lost */
int jnet_poll(Jam *j, uint32_t nowMs);
void jnet_close(void);
#endif
