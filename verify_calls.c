/* Replay oracle.py's cases against the compiled PCRecomp dispatch. */
#include "win32hle.h"
#include <inttypes.h>
#include <stdio.h>
#include <string.h>

int main(int argc, char **argv) {
    if (argc != 2) return 64;
    FILE *f = fopen(argv[1], "r");
    if (!f) return 66;
    mach_enter();
    uint8_t *obj = hle_alloc(64);
    uint32_t *table = hle_alloc(65535u * 12u);
    if (!obj || !table) return 71;
    uint32_t self = hle_va(obj), base = hle_va(table);
    uint32_t n = 0, sorted = 0, key, rate, period, observed, count = 0, clocks = 0;
    char tag[16];
    memcpy(obj, &base, 4);
    while (fscanf(f, "%15s", tag) == 1) {
        g_ecx = self;
        if (strcmp(tag, "table") == 0) {
            if (fscanf(f, "%" SCNu32 "%" SCNu32, &n, &sorted) != 2 ||
                n > 65535 || sorted > n) return 65;
            memcpy(obj + 18, &n, 2);
            memcpy(obj + 20, &sorted, 2);
            for (uint32_t i = 0; i < n; i++)
                if (fscanf(f, "%" SCNu32, table + i * 3) != 1) return 65;
        } else if (strcmp(tag, "lookup") == 0) {
            int idx;
            if (fscanf(f, "%" SCNu32 "%d", &key, &idx) != 2) return 65;
            uint32_t want = idx == -1 ? 0 : base + 12u * (unsigned)idx;
            uint32_t got = hle_call_guest(0x493a60, 1, &key);
            if (got != want) {
                fprintf(stderr, "lookup case %u: %08x returned %08x, expected %08x\n",
                        count, key, got, want);
                return 1;
            }
            count++;
        } else if (strcmp(tag, "rate") == 0) {
            if (fscanf(f, "%" SCNu32 "%" SCNu32 "%" SCNu32, &rate, &period, &observed)
                != 3 || !rate || rate > 1000) return 65;
            hle_call_guest(0x451160, 1, &rate);
            if (memcmp(obj + 32, &period, 4) || hle_call_guest(0x451180, 0, NULL) != observed) {
                fprintf(stderr, "clock discrepancy at rate %u\n", rate);
                return 1;
            }
            clocks++;
        } else return 65;
    }
    if (ferror(f) || clocks != 1000 || !count) return 65;
    fclose(f);
    hle_free(table);
    hle_free(obj);
    mach_leave();
    printf("PASS compiled PCRecomp: %u lookups, %u clock round trips\n", count, clocks);
    return 0;
}
