/*
 * SDL3's own graphics card in a browser, where there is none to be had (host/sdl3_gpu.h): a game's 3D is then drawn by
 * the processor (gpu.c), to the same picture.
 *
 * SPDX-License-Identifier: MIT
 */

#include "host/sdl3_gpu.h"

#include <stdio.h>

static dp_gpu_backend *none(char *err, size_t err_size) {
  if (err && err_size) snprintf(err, err_size, "A browser has no such graphics card.");
  return NULL;
}
int dp_gpu_sdl3_validate_shaders(char *err, size_t err_size) { (void)none(err, err_size); return 0; }
dp_gpu_backend *dp_gpu_sdl3_create(void *window, char *err, size_t err_size) { (void)window; return none(err, err_size); }
dp_gpu_backend *dp_gpu_sdl3_create_with_device(void *device, char *err, size_t err_size) { (void)device; return none(err, err_size); }
int dp_gpu_sdl3_render_ex(dp_gpu_backend *backend, const dp_gpu_frame *frame, int need_readback, uint32_t *out_rgba,
                          int out_width, int out_height, char *err, size_t err_size) {
  (void)backend; (void)frame; (void)need_readback; (void)out_rgba; (void)out_width; (void)out_height;
  (void)none(err, err_size);
  return 0;
}
void *dp_gpu_sdl3_color_texture(const dp_gpu_backend *backend, int *out_w, int *out_h) {
  (void)backend; (void)out_w; (void)out_h;
  return NULL;
}
int dp_gpu_sdl3_readback(dp_gpu_backend *backend, uint32_t *out_rgba, int out_width, int out_height, char *err, size_t err_size) {
  (void)backend; (void)out_rgba; (void)out_width; (void)out_height;
  (void)none(err, err_size);
  return 0;
}
uint64_t dp_gpu_sdl3_readback_count(const dp_gpu_backend *backend) { (void)backend; return 0u; }
