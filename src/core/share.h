#ifndef PSPFL_SHARE_H
#define PSPFL_SHARE_H
#include <stdint.h>

int share_start(int port);
void share_stop(void);
void share_poll(void);
int share_running(void);
int share_busy(void);
unsigned share_files_sent(void);
const char *share_last(void);

#endif
