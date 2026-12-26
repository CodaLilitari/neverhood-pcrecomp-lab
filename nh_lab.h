#ifndef NH_LAB_H
#define NH_LAB_H

#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

/* The original framebuffer and audio remain authoritative. A native presenter
 * can use the optional callbacks to render a second, higher-resolution view. */
typedef struct {
    const char *title;
    int (*compose)(const uint8_t *px, int pitch, int w, int h, uint32_t *out,
                   const uint32_t *palette);
    void (*movie)(uint32_t handle, int64_t file_offset, uint32_t frame, uint32_t count,
                  int width, int height, const uint8_t *indices);
    void (*closed)(uint32_t handle);
    void (*finish)(void);
} NhPresenter;
extern const NhPresenter *nh_presenter;
int nh_main(int argc, char **argv, const NhPresenter *presenter);

#ifdef __cplusplus
}
#endif
#endif
