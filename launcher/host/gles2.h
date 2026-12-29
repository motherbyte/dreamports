/*
 * OpenGL ES 2.0 / handheld 3D draw-list backend using a dynamic function-pointer
 * proc table (zero direct GL/GLES2 library link requirement).
 *
 * SPDX-License-Identifier: MIT
 */

#ifndef DREAMPORTS_LAUNCHER_HOST_GLES2_H
#define DREAMPORTS_LAUNCHER_HOST_GLES2_H

#include <stddef.h>
#include <stdint.h>
#include "../gpu.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef uint32_t dp_gl_enum;
typedef uint32_t dp_gl_uint;
typedef int32_t dp_gl_int;
typedef int32_t dp_gl_sizei;
typedef uint8_t dp_gl_bool;

#define DP_GL_NO_ERROR 0x0000u
#define DP_GL_COLOR_BUFFER_BIT 0x4000u
#define DP_GL_DEPTH_BUFFER_BIT 0x0100u

#define DP_GL_POINTS 0x0000u
#define DP_GL_LINES 0x0001u
#define DP_GL_TRIANGLES 0x0004u

#define DP_GL_NEVER 0x0200u
#define DP_GL_LESS 0x0201u
#define DP_GL_EQUAL 0x0202u
#define DP_GL_LEQUAL 0x0203u
#define DP_GL_GREATER 0x0204u
#define DP_GL_NOTEQUAL 0x0205u
#define DP_GL_GEQUAL 0x0206u
#define DP_GL_ALWAYS 0x0207u

#define DP_GL_ZERO 0u
#define DP_GL_ONE 1u
#define DP_GL_SRC_ALPHA 0x0302u
#define DP_GL_ONE_MINUS_SRC_ALPHA 0x0303u

#define DP_GL_FUNC_ADD 0x8006u
#define DP_GL_FUNC_REVERSE_SUBTRACT 0x800Bu

#define DP_GL_DEPTH_TEST 0x0B71u
#define DP_GL_BLEND 0x0BE2u
#define DP_GL_SCISSOR_TEST 0x0C11u
#define DP_GL_UNPACK_ALIGNMENT 0x0CF5u

#define DP_GL_TEXTURE_2D 0x0DE1u
#define DP_GL_UNSIGNED_BYTE 0x1401u
#define DP_GL_FLOAT 0x1406u
#define DP_GL_RGBA 0x1908u

#define DP_GL_NEAREST 0x2600u
#define DP_GL_LINEAR 0x2601u
#define DP_GL_TEXTURE_MAG_FILTER 0x2800u
#define DP_GL_TEXTURE_MIN_FILTER 0x2801u
#define DP_GL_TEXTURE_WRAP_S 0x2802u
#define DP_GL_TEXTURE_WRAP_T 0x2803u
#define DP_GL_REPEAT 0x2901u
#define DP_GL_CLAMP_TO_EDGE 0x812Fu

#define DP_GL_TEXTURE0 0x84C0u
#define DP_GL_ARRAY_BUFFER 0x8892u
#define DP_GL_DYNAMIC_DRAW 0x88E8u

#define DP_GL_FRAGMENT_SHADER 0x8B30u
#define DP_GL_VERTEX_SHADER 0x8B31u
#define DP_GL_COMPILE_STATUS 0x8B81u
#define DP_GL_LINK_STATUS 0x8B82u

#define DP_GL_FRAMEBUFFER 0x8D40u
#define DP_GL_RENDERBUFFER 0x8D41u
#define DP_GL_DEPTH_COMPONENT16 0x81A5u
#define DP_GL_COLOR_ATTACHMENT0 0x8CE0u
#define DP_GL_DEPTH_ATTACHMENT 0x8D00u
#define DP_GL_FRAMEBUFFER_COMPLETE 0x8CD5u

/** Dynamic OpenGL ES 2.0 entrypoint table (populated via SDL_GL_GetProcAddress or mock). */
typedef struct dp_gles2_procs {
  dp_gl_uint (*glCreateShader)(dp_gl_enum type);
  void (*glShaderSource)(dp_gl_uint shader, dp_gl_sizei count, const char *const *string, const dp_gl_int *length);
  void (*glCompileShader)(dp_gl_uint shader);
  void (*glGetShaderiv)(dp_gl_uint shader, dp_gl_enum pname, dp_gl_int *params);
  void (*glGetShaderInfoLog)(dp_gl_uint shader, dp_gl_sizei max_length, dp_gl_sizei *length, char *info_log);
  void (*glDeleteShader)(dp_gl_uint shader);

  dp_gl_uint (*glCreateProgram)(void);
  void (*glAttachShader)(dp_gl_uint program, dp_gl_uint shader);
  void (*glLinkProgram)(dp_gl_uint program);
  void (*glGetProgramiv)(dp_gl_uint program, dp_gl_enum pname, dp_gl_int *params);
  void (*glGetProgramInfoLog)(dp_gl_uint program, dp_gl_sizei max_length, dp_gl_sizei *length, char *info_log);
  void (*glUseProgram)(dp_gl_uint program);
  void (*glDeleteProgram)(dp_gl_uint program);

  dp_gl_int (*glGetUniformLocation)(dp_gl_uint program, const char *name);
  dp_gl_int (*glGetAttribLocation)(dp_gl_uint program, const char *name);
  void (*glUniform1i)(dp_gl_int location, dp_gl_int v0);
  void (*glUniform4f)(dp_gl_int location, float v0, float v1, float v2, float v3);

  void (*glGenBuffers)(dp_gl_sizei n, dp_gl_uint *buffers);
  void (*glBindBuffer)(dp_gl_enum target, dp_gl_uint buffer);
  void (*glBufferData)(dp_gl_enum target, ptrdiff_t size, const void *data, dp_gl_enum usage);
  void (*glDeleteBuffers)(dp_gl_sizei n, const dp_gl_uint *buffers);

  void (*glEnableVertexAttribArray)(dp_gl_uint index);
  void (*glDisableVertexAttribArray)(dp_gl_uint index);
  void (*glVertexAttribPointer)(dp_gl_uint index, dp_gl_int size, dp_gl_enum type,
                                dp_gl_bool normalized, dp_gl_sizei stride, const void *pointer);

  void (*glGenTextures)(dp_gl_sizei n, dp_gl_uint *textures);
  void (*glBindTexture)(dp_gl_enum target, dp_gl_uint texture);
  void (*glActiveTexture)(dp_gl_enum texture);
  void (*glTexImage2D)(dp_gl_enum target, dp_gl_int level, dp_gl_int internalformat,
                       dp_gl_sizei width, dp_gl_sizei height, dp_gl_int border,
                       dp_gl_enum format, dp_gl_enum type, const void *data);
  void (*glTexParameteri)(dp_gl_enum target, dp_gl_enum pname, dp_gl_int param);
  void (*glPixelStorei)(dp_gl_enum pname, dp_gl_int param);
  void (*glDeleteTextures)(dp_gl_sizei n, const dp_gl_uint *textures);

  void (*glGenFramebuffers)(dp_gl_sizei n, dp_gl_uint *framebuffers);
  void (*glBindFramebuffer)(dp_gl_enum target, dp_gl_uint framebuffer);
  void (*glFramebufferTexture2D)(dp_gl_enum target, dp_gl_enum attachment, dp_gl_enum textarget,
                                 dp_gl_uint texture, dp_gl_int level);
  dp_gl_enum (*glCheckFramebufferStatus)(dp_gl_enum target);
  void (*glDeleteFramebuffers)(dp_gl_sizei n, const dp_gl_uint *framebuffers);

  void (*glGenRenderbuffers)(dp_gl_sizei n, dp_gl_uint *renderbuffers);
  void (*glBindRenderbuffer)(dp_gl_enum target, dp_gl_uint renderbuffer);
  void (*glRenderbufferStorage)(dp_gl_enum target, dp_gl_enum internalformat,
                                dp_gl_sizei width, dp_gl_sizei height);
  void (*glFramebufferRenderbuffer)(dp_gl_enum target, dp_gl_enum attachment,
                                    dp_gl_enum renderbuffertarget, dp_gl_uint renderbuffer);
  void (*glDeleteRenderbuffers)(dp_gl_sizei n, const dp_gl_uint *renderbuffers);

  void (*glViewport)(dp_gl_int x, dp_gl_int y, dp_gl_sizei width, dp_gl_sizei height);
  void (*glEnable)(dp_gl_enum cap);
  void (*glDisable)(dp_gl_enum cap);
  void (*glScissor)(dp_gl_int x, dp_gl_int y, dp_gl_sizei width, dp_gl_sizei height);
  void (*glDepthFunc)(dp_gl_enum func);
  void (*glDepthMask)(dp_gl_bool flag);
  void (*glBlendFuncSeparate)(dp_gl_enum src_rgb, dp_gl_enum dst_rgb,
                              dp_gl_enum src_alpha, dp_gl_enum dst_alpha);
  void (*glBlendEquationSeparate)(dp_gl_enum mode_rgb, dp_gl_enum mode_alpha);
  void (*glClearColor)(float red, float green, float blue, float alpha);
  void (*glClearDepthf)(float depth);
  void (*glClear)(dp_gl_enum mask);
  void (*glDrawArrays)(dp_gl_enum mode, dp_gl_int first, dp_gl_sizei count);
  void (*glReadPixels)(dp_gl_int x, dp_gl_int y, dp_gl_sizei width, dp_gl_sizei height,
                       dp_gl_enum format, dp_gl_enum type, void *data);
  dp_gl_enum (*glGetError)(void);
} dp_gles2_procs;

/** Resolves all `dp_gles2_procs` entrypoints via a loader callback such as `SDL_GL_GetProcAddress`. */
int dp_gles2_load_procs(dp_gles2_procs *out, void *(*get_proc)(const char *name));

/** Exposes embedded `#version 100` GLSL ES vertex and fragment shader sources for inspection/testing. */
void dp_gpu_gles2_shader_sources(const char **out_vs, const char **out_fs);

/** Creates an OpenGL ES 2.0 3D draw-list backend using the supplied GL proc table. */
dp_gpu_backend *dp_gpu_gles2_create(const dp_gles2_procs *procs, char *err, size_t err_size);

/**
 * Renders one 3D `dp_gpu_frame` into the offscreen GLES2 FBO.
 * When `need_readback == 0`, skips `glReadPixels` and vertical row flipping, leaving the
 * rendered texture ready on GPU for direct presentation (`dp_gpu_gles2_color_texture`).
 */
int dp_gpu_gles2_render_ex(
  dp_gpu_backend *backend,
  const dp_gpu_frame *frame,
  int need_readback,
  uint32_t *out_rgba,
  int out_width,
  int out_height,
  char *err,
  size_t err_size
);

/** Returns the rendered GLES2 color attachment texture ID (or 0 if not ready). */
dp_gl_uint dp_gpu_gles2_color_texture(const dp_gpu_backend *backend, int *out_w, int *out_h);

/** Performs an on-demand top-down RGBA8 readback from the last rendered GLES2 FBO. */
int dp_gpu_gles2_readback(
  dp_gpu_backend *backend,
  uint32_t *out_rgba,
  int out_width,
  int out_height,
  char *err,
  size_t err_size
);

#ifdef __cplusplus
}
#endif

#endif
