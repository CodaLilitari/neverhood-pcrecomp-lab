#include "nh_lab.h"
#include <stdio.h>
#include <string.h>

int main(int argc, char **argv) {
    if (argc != 3) {
        int help = argc == 2 && !strcmp(argv[1], "--help");
        fprintf(help ? stdout : stderr, "nh_lab GAME_DIRECTORY USER_DIRECTORY\n"
                "PCRecomp baseline with the original game presentation.\n");
        return help ? 0 : 64;
    }
    return nh_main(argc, argv, 0);
}
