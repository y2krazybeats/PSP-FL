/* Runs the share page server for a few seconds so it can be fetched (tests/share_test.sh). */
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include "share.h"
#include "storage.h"
#include "plat.h"
int main(int argc, char **argv)
{
    int secs = argc > 1 ? atoi(argv[1]) : 5;
    storage_init();
    if (share_start(8080) != 0) {
        puts("share_start failed");
        return 1;
    }
    printf("code %s\n", share_code());
    fflush(stdout);
    for (int i = 0; i < secs * 200; i++) {
        share_poll();
        usleep(5000);
    }
    printf("files sent: %u, last: %s\n", share_files_sent(), share_last());
    share_stop();
    return 0;
}
