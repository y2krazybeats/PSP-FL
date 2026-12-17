#ifndef PSPFL_WIFI_HTTP_H
#define PSPFL_WIFI_HTTP_H

#include <stdint.h>

#define WIFI_HTTP_PORT 8080

typedef struct {
    int active;
    int fileCount;
    int downloads;
    int busy;
    int progressPct;
    char currentFile[48];
} WifiHttpStatus;

int wifi_http_start(const char *exportsDir, const char *latestFile, uint16_t port);
void wifi_http_stop(void);
void wifi_http_poll(void);
void wifi_http_status(WifiHttpStatus *out);
int wifi_http_count_exports(const char *exportsDir);

#endif
