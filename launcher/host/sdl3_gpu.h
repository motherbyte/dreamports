/*
 * SDL3 GPU API 3D draw-list backend (Vulkan SPIR-V and Metal MSL), isolated
 * inside launcher/host/ so launcher core stays backend-agnostic.
 *
 * SPDX-License-Identifier: MIT
 */

#ifndef DREAMPORTS_LAUNCHER_HOST_SDL3_GPU_H
#define DREAMPORTS_LAUNCHER_HOST_SDL3_GPU_H

#include <stddef.h>
#include <stdint.h>
#include "../gpu.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Validates the embedded SPIR-V binaries (header magic, version, bound, word
 * alignment, entrypoints, execution modes) and Metal MSL shader sources.
 */
int dp_gpu_sdl3_validate_shaders(char *err, size_t err_size);

/**
 * Creates an SDL3 GPU API 3D backend (`Vulkan` / `Metal` / `D3D12`), optionally
 * associating an `SDL_Window *` if non-NULL. Returns NULL with a message in
 * `err` when no compatible SDL3 GPU driver or shader format is available.
 */
dp_gpu_backend *dp_gpu_sdl3_create(void *sdl_window_opt, char *err, size_t err_size);

/**
 * Creates an SDL3 GPU API 3D backend that borrows an existing `SDL_GPUDevice *`
 * (for example from `SDL_GetGPURendererDevice`), allowing zero-readback GPU texture
 * sharing with the host 2D renderer. The caller retains ownership of `sdl_gpu_device`.
 */
dp_gpu_backend *dp_gpu_sdl3_create_with_device(void *sdl_gpu_device, char *err, size_t err_size);

/**
 * Renders one 3D `dp_gpu_frame` with optional CPU readback control:
 * - `need_readback != 0`: exact synchronous GPU-to-CPU download into `out_rgba`.
 * - `need_readback == 0 && out_rgba == NULL`: zero-readback GPU render to color target.
 * - `need_readback == 0 && out_rgba != NULL`: pipelined double-buffered async download.
 */
int dp_gpu_sdl3_render_ex(
  dp_gpu_backend *backend,
  const dp_gpu_frame *frame,
  int need_readback,
  uint32_t *out_rgba,
  int out_width,
  int out_height,
  char *err,
  size_t err_size
);

/** Returns the rendered offscreen `SDL_GPUTexture *` color target (or NULL if not ready). */
void *dp_gpu_sdl3_color_texture(const dp_gpu_backend *backend, int *out_w, int *out_h);

/** Performs an on-demand synchronous RGBA8 readback of the last rendered color target. */
int dp_gpu_sdl3_readback(
  dp_gpu_backend *backend,
  uint32_t *out_rgba,
  int out_width,
  int out_height,
  char *err,
  size_t err_size
);

/** Returns total GPU-to-CPU readbacks performed by this SDL3 GPU backend instance. */
uint64_t dp_gpu_sdl3_readback_count(const dp_gpu_backend *backend);

#ifdef __cplusplus
}
#endif

#endif
