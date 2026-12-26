/* The WinMM compatibility layer normally buffers an entire file. This game
 * keeps several hundred MiB of archives open at once. Stream each read. */
#include "win32hle.h"
#include <stdio.h>
#include <string.h>
#include <stdint.h>

#define LIMIT 128
static FILE *handles[LIMIT];

static FILE *current(void) {
    uint32_t idx = A32(0);
    return idx < LIMIT ? handles[idx] : NULL;
}

static void stream_open(void) {
    char path[2048];
    const char *name = ASTR(0);
    uint32_t flags = A32(2);
    if (!name || A32(1) || (flags & 0x1003u)) RET(0, 3);
    if (!hle_host_path(name, path, sizeof path)) {
        if (hle_filetrace()) fprintf(stderr, "[nh] media unavailable %s\n", name);
        RET(0, 3);
    }
    for (unsigned i = 1; i < LIMIT; ++i) {
        if (handles[i]) continue;
        handles[i] = fopen(path, "rb");
        if (hle_filetrace()) fprintf(stderr, "[nh] open %s (%s)\n", name, handles[i] ? "ok" : "failed");
        RET(handles[i] ? i : 0, 3);
    }
    RET(0, 3);
}
static void stream_close(void) {
    FILE *f = current();
    if (!f) RET(5, 2);
    handles[A32(0)] = NULL;
    RET(fclose(f), 2);
}
static void stream_seek(void) {
    FILE *f = current();
    if (!f || A32(2) > 2 || fseek(f, (int32_t)A32(1), (int)A32(2))) RET(UINT32_MAX, 3);
    RET(ftell(f), 3);
}
static void stream_read(void) {
    FILE *f = current();
    if (!f || !A32(1) || A32(2) > INT32_MAX) RET(UINT32_MAX, 3);
    size_t got = fread(APTR(1), 1, A32(2), f);
    RET(ferror(f) ? UINT32_MAX : (uint32_t)got, 3);
}
static const win32hle_shim streaming[] = {
    {"mmioOpenA", stream_open}, {"mmioRead", stream_read},
    {"mmioSeek", stream_seek}, {"mmioClose", stream_close}, {NULL, NULL}
};
void nh_register_streaming(void) { win32hle_register(streaming); }
