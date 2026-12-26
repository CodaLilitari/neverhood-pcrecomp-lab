/* Inspect the import boundary without jumping into the game's startup. */
#include "host.h"
#include <stdio.h>
int main(int argc, char **argv) {
    if (argc != 2) return 64;
    recomp_host_init();
    int result = recomp_host_boot(argv[1]);
    printf("entry=%08x boot=%d\n", recomp_host_entry(), result);
    return result;
}
