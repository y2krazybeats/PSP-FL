#ifndef PSPFL_SHARE_H
#define PSPFL_SHARE_H
#include <stdint.h>

#define SHARE_CODE 4
int share_start(int port);
const char *share_code(void);
void share_stop(void);
void share_poll(void);
int share_running(void);
int share_busy(void);
unsigned share_files_sent(void);
const char *share_last(void);

#endif
