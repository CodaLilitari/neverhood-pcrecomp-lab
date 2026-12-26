/* SDL compatibility host for the pinned PCRecomp lift. */
#define _GNU_SOURCE
#include "nh_lab.h"
#include "host.h"
#include "win32hle.h"
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <unistd.h>
#include <SDL.h>

void nh_register_movies(void);
void nh_register_streaming(void);
const NhPresenter *nh_presenter;
static unsigned nframes;
static int compose(const uint8_t *source, int pitch, int w, int h, uint32_t *out) {
    const uint8_t *original;
    const uint32_t *palette;
    int dw, dh, stride, depth;
    unsigned seq;
    if (!nh_presenter || !nh_presenter->compose ||
        !hle_dd_frame(&original, &dw, &dh, &stride, &depth, &palette, &seq) ||
        depth != 8 || dw != w || dh != h || !palette) return 0;
    return nh_presenter->compose(source, pitch, w, h, out, palette);
}
static int frame_limit;
static const char *capture;
static int headless;


/* A visible top-level window can already have focus by ShowWindow. The
 * pinned HLE skips the activation notification in that case. NHC uses
 * WM_ACTIVATEAPP to start scheduling the scene manager. */
static void nh_show_window(void) {
    uint32_t window = A32(0), mode = A32(1);
    int had_focus = hle_focus_window() == window;
    for (const win32hle_shim *p = win32hle_user32; p->name; ++p) {
        if (strcmp(p->name, "ShowWindow")) continue;
        p->fn();
        static int active;
        if (!active && mode && hle_focus_window() == window) {
            active = 1;
            if (had_focus) hle_send(window, 0x1c, 1, 0);
        }
        return;
    }
    hle_fatal("ShowWindow is required");
}
static const win32hle_shim activation[] = {{"ShowWindow", nh_show_window}, {NULL, NULL}};

/* Optional deterministic input, addressed to this headless guest only.
 * Each row is frame, event, value A, value B. */
static FILE *script;
static void replay(void) {
    static unsigned when, a, b;
    static char action[16];
    while (script) {
        if (!when) {
            int n = fscanf(script, "%u %15s %u %u", &when, action, &a, &b);
            if (n == EOF) { fclose(script); script = NULL; break; }
            if (n != 4 || !when || when < nframes) hle_fatal("Invalid input script");
        }
        if (when > nframes) break;
        fprintf(stderr, "[nh] frame %u input %s %u %u\n", when, action, a, b);
        if (!strcmp(action, "down")) hle_input_key(1, a, b);
        else if (!strcmp(action, "up")) hle_input_key(0, a, b);
        else if (!strcmp(action, "move")) hle_input_mouse(0x200, a, b);
        else if (!strcmp(action, "press")) hle_input_mouse(0x201, a, b);
        else if (!strcmp(action, "release")) hle_input_mouse(0x202, a, b);
        else hle_fatal("Unknown input event");
        when = 0;
    }
}

static FILE *open_capture(const char *path) {
#ifdef _WIN32
    /* The classic Windows CRT does not accept the C11 'x' mode. */
    int fd = _open(path, _O_CREAT | _O_EXCL | _O_BINARY | _O_WRONLY, _S_IREAD | _S_IWRITE);
    if (fd < 0) return NULL;
    FILE *out = _fdopen(fd, "wb");
    if (!out) _close(fd);
    return out;
#else
    return fopen(path, "wbx");
#endif
}

static void capture_frame(const char *path, const uint8_t *px, int w, int h, int pitch, int bpp) {
    const uint32_t *pal = NULL;
    unsigned seq;
    if (bpp == 8 && (!hle_dd_frame(&px, &w, &h, &pitch, &bpp, &pal, &seq) || !pal)) exit(74);
    if (bpp != 8 && bpp != 32) exit(74);
    FILE *f = open_capture(path);
    if (!f) { perror("frame capture"); exit(74); }
    fprintf(f, "P6\n%d %d\n255\n", w, h);
    uint8_t *line = malloc(3u*(unsigned)w);
    if (!line) exit(71);
    for (int y = 0; y < h; ++y) {
        const uint8_t *row = px + (size_t)y * pitch;
        for (int x = 0; x < w; ++x) {
            if (bpp == 8) {
                uint32_t rgb = pal[row[x]];
                line[3*x] = rgb; line[3*x+1] = rgb>>8; line[3*x+2] = rgb>>16;
            } else {
                line[3*x] = row[4*x+2]; line[3*x+1] = row[4*x+1]; line[3*x+2] = row[4*x];
            }
        }
        if (fwrite(line, 3u, w, f) != (size_t)w) exit(74);
    }
    free(line);
    if (ferror(f) || fclose(f)) exit(74);
}

static SDL_atomic_t mixed_frames, nonzero_frames;
static int measure_audio;
static void meter(const int16_t *stereo, int frames, int rate) {
    (void)rate;
    int sounds = 0;
    for (int k=0; k<frames; ++k) sounds += (stereo[2*k] != 0 || stereo[2*k+1] != 0);
    SDL_AtomicAdd(&mixed_frames, frames);
    SDL_AtomicAdd(&nonzero_frames, sounds);
}

static void show_frame(const uint8_t *px, int w, int h, int pitch, int bpp) {
    nframes++;
    if (script) replay();
    if (nframes == 1 || nframes % 50 == 0)
        fprintf(stderr, "[nh] frame %u %dx%d depth=%d\n", nframes, w, h, bpp);
    if (nframes == 5 || nframes == 20) {
        uint32_t index = MEM32(0x4b977c);
        if (index) fprintf(stderr, "[nh] index %u sorted %u\n", MEM16(index+18), MEM16(index+20));
    }
    int last = frame_limit && nframes >= (unsigned)frame_limit;
    if (last && headless && getenv("NH_CAPTURE_SOURCE"))
        capture_frame(getenv("NH_CAPTURE_SOURCE"), px, w, h, pitch, bpp);
    if (headless && nh_presenter && nh_presenter->compose && bpp == 8) {
        static uint32_t *hd;
        static size_t capacity;
        size_t need = (size_t)w * h * 4;
        if (need > capacity) {
            free(hd);
            hd = calloc(need, sizeof *hd);
            if (!hd) exit(71);
            capacity = need;
        }
        if (compose(px, pitch, w, h, hd)) {
            px = (const uint8_t *)hd;
            w *= 2; h *= 2; pitch = w*4; bpp = 32;
        }
    }
    if (last) {
        if (capture && headless) capture_frame(capture, px, w, h, pitch, bpp);
        if (measure_audio) fprintf(stderr, "[nh] mixer stereo frames=%d nonzero=%d\n",
            SDL_AtomicGet(&mixed_frames), SDL_AtomicGet(&nonzero_frames));
        fprintf(stderr, "[nh] stopped after %u presented frames\n", nframes);
        if (nh_presenter && nh_presenter->finish) nh_presenter->finish();
        fflush(NULL);
        _Exit(0);
    }
}

/* PCRecomp represents local memory handles as fixed guest addresses. */
static void nh_local_handle(void) { RET(A32(0), 1); }
static void nh_iconic(void) {
    SDL_Window *w = hle_screen_sdl_window();
    RET((w && (SDL_GetWindowFlags(w) & SDL_WINDOW_MINIMIZED)) ? 1u : 0u, 1);
}
static void nh_terminate_thread(void) {
    /* Host threads share the guest machine. Forcible teardown is unsupported. */
    fprintf(stderr, "[nh] TerminateThread unsupported, returning access denied\n");
    hle_set_last_error(5);
    RET(0, 2);
}
static const win32hle_shim extra[] = {
    { "LocalHandle", nh_local_handle }, { "IsIconic", nh_iconic },
    { "TerminateThread", nh_terminate_thread }, { NULL, NULL }
};

int nh_main(int argc, char **argv, const NhPresenter *presenter) {
    nh_presenter = presenter;
    SDL_SetMainReady();
    if (argc < 3) {
        fprintf(stderr, "Expected game directory and separate user-data directory\n");
        return 64;
    }
    char *root = realpath(argv[1], NULL), *user = realpath(argv[2], NULL);
    if (!root || !user || !strcmp(root, user) || chdir(root)) return 66;
    headless = getenv("NH_HEADLESS") != NULL;
    capture = getenv("NH_CAPTURE");
    if (getenv("NH_FRAMES")) frame_limit = atoi(getenv("NH_FRAMES"));
    if (headless && frame_limit > 0 && getenv("NH_AUDIO_STATS")) {
        measure_audio = 1;
        hle_audio_tap = meter;
    }
    setvbuf(stderr, NULL, _IONBF, 0);
    hle_set_drive('C', root);
    hle_set_overlay(root, user);
    hle_set_command_line("C:\\NHC.EXE");
    hle_set_module_path("NHC.EXE");
    static char reg[2048];
    if (snprintf(reg, sizeof reg, "%s/saves.ini", user) >= (int)sizeof reg) return 64;
    hle_reg_load(reg);
    if (headless && getenv("NH_INPUT")) {
        script = fopen(getenv("NH_INPUT"), "r");
        if (!script) return 66;
    }
    win32hle_register(activation);
    nh_register_streaming();
    recomp_host_init();
    win32hle_register(extra);
    nh_register_movies();
    if (recomp_host_boot("NHC.EXE")) return 2;
    const char *title = presenter ? presenter->title : "The Neverhood / PCRecomp";
    if (hle_screen_open(title, 0, headless)) return 3;
    if (presenter && presenter->compose) hle_screen_compose_hook = compose;
    hle_screen_frame_hook = show_frame;
    return (int)recomp_host_run();
}
