/* Interface to Vespera's MIT-licensed pure C Smacker decoder in the
 * OpenHellbender PCRecomp branch. See README for source and pin.
 * The two games have different ordinal maps and calling conventions.
 */
#define _GNU_SOURCE
#include "nh_lab.h"
#include <stdint.h>
#ifdef _WIN32
/* MinGW lacks pread. These handles are private to the movie reader while
 * playing. Preserve the original cursor for the game. */
#include <stdio.h>
#include <io.h>
static ssize_t nh_read_at(int fd, void *data, size_t n, off_t position) {
    __int64 prev = _lseeki64(fd, 0, SEEK_CUR);
    if (prev < 0 || _lseeki64(fd, position, SEEK_SET) < 0) return -1;
    int got = _read(fd, data, (unsigned)n);
    if (_lseeki64(fd, prev, SEEK_SET) < 0) return -1;
    return got;
}
#define pread nh_read_at
#endif
static void (*hle_audio_stream_tap)(int, int, int, const int16_t *, int);
#include "smack.c"

static void movie_open(void) {
    /* NHC passes the file handle positioned at the BLB entry (old flag 0x400). */
    if (!(A32(1) & 0x400u) || hle_file_fd(A32(0)) < 0) RET(0, 3);
    MEM32(g_esp + 8) |= SMACKFILEHANDLE;
    smk_Open();
    g_esp += 12;
    fprintf(stderr, "[nh] movie handle %08x\n", g_eax);
}
static void movie_close(void) {
    if (nh_presenter && nh_presenter->closed) nh_presenter->closed(A32(0));
    smk_Close();
    g_esp += 4;
}
static void movie_draw(void) {
    uint32_t handle = A32(0);
    smk_DoFrame();
    g_esp += 4;
    if (nh_presenter && nh_presenter->movie) {
        smk_guest_t *movie = NULL;
        smk_state_t *state = smk_from_guest(handle, &movie);
        if (state) nh_presenter->movie(handle, state->base_off, movie->FrameNum,
            state->frames, state->width, state->height, state->fb);
    }
}
static void movie_wait(void) { smk_Wait(); g_esp += 4; }
static void movie_target(void) { smk_ToBuffer(); g_esp += 28; }
static void movie_next(void) { smk_NextFrame(); g_esp += 4; }
static void movie_sound(void) { RET(1, 1); } /* the decoder uses PCRecomp's mixer */
static void movie_seek(void) {
    /* The incoming frame number is one-based. Decode deltas from the beginning. */
    uint32_t requested = A32(1);
    smk_guest_t *g = NULL;
    smk_state_t *s = smk_from_guest(A32(0), &g);
    if (!s || !requested || requested > s->frames) RET(0, 2);
    memset(s->fb, 0, (size_t)s->width * s->height);
    memset(s->pal6, 0, sizeof s->pal6);
    memset(g->Palette, 0, sizeof g->Palette);
    s->pal_decoded_frame = -1;
    for (uint32_t i = 0; i + 1 < requested; i++) {
        uint32_t size = s->frame_sizes[i] & ~3u;
        uint8_t type = s->frame_types[i], *data = ensure_chunk(s, size);
        if (!size) continue;
        if (!data || !read_exact_at(s->fd, s->frame_offsets[i], data, size)) RET(0, 2);
        size_t pos = type & 1u ? decode_palette_chunk(s, g, data, size) : 0;
        for (unsigned t = 0; t < 7; t++) {
            if (!(type & (2u << t))) continue;
            if (pos + 4 > size) RET(0, 2);
            uint32_t length = rd_u32(data + pos);
            if (length < 4 || length > size - pos) RET(0, 2);
            pos += length;
        }
        if (pos < size) decode_video_chunk(s, data + pos, size - pos);
    }
    g->FrameNum = requested - 1;
    preload_frame_palette(s, g, g->FrameNum);
    s->start_ns = hle_mono_ns() - (uint64_t)g->FrameNum * s->ns_per_frame;
    s->started = 1;
    s->loop_base_frames = 0;
    RET(1, 2);
}
static const win32hle_shim movies[] = {
    { "smackw32.dll#14", movie_open },   { "smackw32.dll#18", movie_close },
    { "smackw32.dll#19", movie_draw },   { "smackw32.dll#21", movie_next },
    { "smackw32.dll#23", movie_target }, { "smackw32.dll#27", movie_seek },
    { "smackw32.dll#32", movie_wait },   { "smackw32.dll#36", movie_sound },
    { NULL, NULL }
};
void nh_register_movies(void) { win32hle_register(movies); }
