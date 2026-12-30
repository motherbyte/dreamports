// Exposes a compiled Dreamport game (direct C or wasm2c) across launcher/module.h's versioned ABI. Built only for a
// computer inside a game shared library, never in WebAssembly.

#if defined(__APPLE__)
#define _DARWIN_C_SOURCE 1
#elif !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#define _FILE_OFFSET_BITS 64
#endif

#include "module.h"
#include "host.h"
#include "module-meta.h"

#ifdef KIT_MODULE
#include "host-module.h"
#define STOPPED() kit_module_stopped()
#else
#define STOPPED() 0
#endif

#ifdef KIT_DISC
#include "host-disc.h"
#endif

#include <errno.h>
#include <stdio.h>
#include <string.h>

void dp_start(void);
void dp_step(uint32_t buttons);
void dp_touch(int x, int y, int down);
uint32_t *dp_draw(void);
int dp_width(void);
int dp_height(void);
float *dp_sound_render(int count);
int dp_sound_render_max(void);

#ifdef KIT_MODULE
uint32_t dp_draw_list(void);
uint32_t dp_draw_list_count(void);
const uint8_t *dp_draw_list_bytes(void);
uint32_t dp_draw_list_size(void);
uint32_t dp_rumble(void);
#endif

#if DP_META_IS_GBA
void dp_sound_output(int rate, int raw);
void dp_vblank_keys(uint32_t keys);
#endif

#if DP_META_HAS_EXTRA_SET && !defined(KIT_MODULE)
void dp_extra_set(uint32_t index, int32_t enabled);
#endif

#if DP_META_HAS_VIEW_SET && !defined(KIT_MODULE)
int dp_view_set(int width, int height);
#endif

#ifdef KIT_MODULE
int dp_has_extra_set(void);
int dp_view_set(int width, int height);
#endif

static uint8_t copy_attached_flags[DP_META_COPY_COUNT ? DP_META_COPY_COUNT : 1];
static uint8_t extra_states[DP_META_EXTRA_COUNT ? DP_META_EXTRA_COUNT : 1];
static int extras_initialized;
#ifdef KIT_DISC
static int disc_open;
#endif
static int started;
static dp_module_info resolved_info;
static int info_ready;

static void init_extras(void) {
  if (extras_initialized) return;
#if DP_META_EXTRA_COUNT > 0
  for (uint32_t i = 0; i < (uint32_t)DP_META_EXTRA_COUNT; i++) {
    extra_states[i] = (!dp_meta_extras[i].needs_copy && dp_meta_extras[i].default_on) ? 1u : 0u;
  }
#endif
  extras_initialized = 1;
}

static int find_copy_index(const char *slot_id) {
#if DP_META_COPY_COUNT > 0
  if (!slot_id) return -1;
  for (uint32_t i = 0; i < (uint32_t)DP_META_COPY_COUNT; i++) {
    if (dp_meta_copies[i].id && strcmp(dp_meta_copies[i].id, slot_id) == 0) return (int)i;
  }
#else
  (void)slot_id;
#endif
  return -1;
}

static int find_extra_index(const char *extra_id) {
#if DP_META_EXTRA_COUNT > 0
  if (!extra_id) return -1;
  for (uint32_t i = 0; i < (uint32_t)DP_META_EXTRA_COUNT; i++) {
    if (dp_meta_extras[i].id && strcmp(dp_meta_extras[i].id, extra_id) == 0) return (int)i;
  }
#else
  (void)extra_id;
#endif
  return -1;
}

static int check_readable_file(const char *path, uint64_t max_bytes) {
  FILE *file = fopen(path, "rb");
  if (!file) {
    kit_host_said("Can't read the copy", path, errno);
    return 0;
  }
  long long size = -1;
#if defined(_WIN32)
  if (_fseeki64(file, 0, SEEK_END) == 0) size = _ftelli64(file);
#else
  if (fseeko(file, 0, SEEK_END) == 0) size = (long long)ftello(file);
#endif
  int reason = errno;
  fclose(file);
  if (size <= 0) {
    kit_host_said(size == 0 ? "The copy file is empty" : "Can't tell how big the copy is", path, size == 0 ? 0 : reason);
    return 0;
  }
  if (max_bytes > 0 && (uint64_t)size > max_bytes) {
    kit_host_said("The copy is larger than the slot allows", path, 0);
    return 0;
  }
  return 1;
}

static const dp_module_info *launcher_info(void) {
  if (!info_ready) {
    resolved_info = dp_meta_info;
#ifdef KIT_MODULE
    resolved_info.build_way = "module";
#else
    resolved_info.build_way = "direct";
#endif
    info_ready = 1;
  }
  return &resolved_info;
}

static int launcher_set_save_path(const char *path) {
  return path ? kit_host_save_at(path) : 0;
}

static void launcher_set_save_notify(dp_save_notify_fn hook, void *userdata) {
  kit_host_on_save(hook, userdata);
}

static void launcher_set_unlock_notify(dp_unlock_notify_fn hook, void *userdata) {
  kit_host_on_unlock(hook, userdata);
}

static uint32_t launcher_saves_written(void) { return kit_host_saves(); }
static uint32_t launcher_saves_failed(void) { return kit_host_saves_lost(); }

static void launcher_set_start_point(const char *words) {
  kit_host_start_point(words ? words : "");
}

static int launcher_attach_copy(const char *slot_id, const char *path) {
  init_extras();
  int idx = find_copy_index(slot_id);
  if (idx < 0) {
    kit_host_said("Unknown copy slot", slot_id ? slot_id : "", 0);
    return 0;
  }
  if (!path || !path[0]) {
    kit_host_said("A file path is needed for copy slot", slot_id, 0);
    return 0;
  }
  copy_attached_flags[idx] = 0;

  if (idx == 0) {
    int disc = 0;
#ifdef KIT_DISC
    if (disc_open) {
      kit_host_disc_close();
      disc_open = 0;
    }
    if (dp_meta_copies[idx].kind == DP_COPY_DISC) {
      disc = kit_host_disc(path);
      if (disc < 0) return 0;
      disc_open = disc;
    }
#endif
    if (!disc && !kit_host_copy(path)) return 0;
    if (STOPPED()) return 0;
  } else {
    if (!check_readable_file(path, dp_meta_copies[idx].max_bytes)) return 0;
    if (!kit_host_optional_at((uint32_t)idx, path)) return 0;
  }

  copy_attached_flags[idx] = 1u;
  return 1;
}

static int launcher_copy_attached(const char *slot_id) {
  int idx = find_copy_index(slot_id);
  if (idx < 0) return 0;
  return copy_attached_flags[idx] != 0;
}

static int extra_available_at(int idx) {
  const char *needs = dp_meta_extras[idx].needs_copy;
  if (!needs || !needs[0]) return 1;
  int copy_idx = find_copy_index(needs);
  return copy_idx >= 0 && copy_attached_flags[copy_idx] != 0;
}

static int launcher_extra_available(const char *extra_id) {
  init_extras();
  int idx = find_extra_index(extra_id);
  if (idx < 0) return 0;
  return extra_available_at(idx);
}

static int launcher_extra_get(const char *extra_id) {
  init_extras();
  int idx = find_extra_index(extra_id);
  if (idx < 0) return -1;
  return extra_states[idx] ? 1 : 0;
}

static int launcher_extra_set(const char *extra_id, int enabled) {
  init_extras();
  int idx = find_extra_index(extra_id);
  if (idx < 0) {
    kit_host_said("Unknown extra", extra_id ? extra_id : "", 0);
    return 0;
  }
  if (enabled && !extra_available_at(idx)) {
    kit_host_said("Optional copy required for extra", dp_meta_extras[idx].needs_copy, 0);
    return 0;
  }
  int state = enabled ? 1 : 0;
  extra_states[idx] = (uint8_t)state;
#if DP_META_HAS_EXTRA_SET || defined(KIT_MODULE)
  dp_extra_set((uint32_t)idx, state);
  if (STOPPED()) return 0;
#endif
  return 1;
}

static void launcher_sound_set_rate(int rate, int raw) {
#if DP_META_IS_GBA
  dp_sound_output(rate > 0 ? rate : 65536, raw ? 1 : 0);
#else
  (void)rate;
  (void)raw;
#endif
}

static int serve_sectors(void) {
#ifdef KIT_DISC
  return disc_open ? kit_host_disc_serve() : 1;
#else
  return 1;
#endif
}

#ifdef KIT_DISC
static int answer_sectors(void *unused) {
  (void)unused;
  return kit_host_disc_answer(NULL);
}
#endif

static int launcher_start(void) {
  init_extras();
  if (DP_META_COPY_COUNT > 0 && dp_meta_copies[0].required && !copy_attached_flags[0]) {
    kit_host_said("Attach the required copy before starting", dp_meta_copies[0].id ? dp_meta_copies[0].id : "main", 0);
    return 0;
  }
#if DP_META_EXTRA_COUNT > 0 && (DP_META_HAS_EXTRA_SET || defined(KIT_MODULE))
  for (uint32_t i = 0; i < (uint32_t)DP_META_EXTRA_COUNT; i++) {
    dp_extra_set(i, extra_states[i] ? 1 : 0);
    if (STOPPED()) return 0;
  }
#endif
  dp_start();
  if (STOPPED() || !serve_sectors()) return 0;
  started = 1;
  return 1;
}

static int launcher_step(const dp_input *input) {
  if (!started) {
    kit_host_said("Game not started before step", "", 0);
    return 0;
  }
  uint32_t buttons = input ? input->buttons : 0u;
#if DP_META_IS_GBA
  if (input && input->has_next_buttons) {
    dp_vblank_keys(input->next_buttons);
    if (STOPPED()) return 0;
  }
#else
  if (input && input->touch_down) dp_touch(input->touch_x, input->touch_y, 1);
  else dp_touch(0, 0, 0);
  if (STOPPED()) return 0;
#endif

#ifdef KIT_DISC
  int went = kit_host_frame(buttons, disc_open ? answer_sectors : NULL, NULL);
#else
  int went = kit_host_frame(buttons, NULL, NULL);
#endif
  if (went < 0 || !serve_sectors() || STOPPED()) return 0;
  return 1;
}

static int launcher_draw(dp_frame *out_frame) {
  if (!out_frame) return 0;
  const uint32_t *pixels = dp_draw();
  if (!pixels || STOPPED()) return 0;
  int width = dp_width();
  int height = dp_height();
  if (STOPPED() || width <= 0 || height <= 0) return 0;
  out_frame->pixels = pixels;
  out_frame->width = width;
  out_frame->height = height;
  out_frame->stride_pixels = width;
  return 1;
}

static int launcher_sound_render(float *left, float *right, int count) {
  if (STOPPED() || count < 0 || (count > 0 && (!left || !right))) return 0;
  if (count == 0) return 1;
  int max = dp_sound_render_max();
  if (STOPPED() || max <= 0) return 0;
  for (int done = 0; done < count;) {
    int now = count - done < max ? count - done : max;
    const float *s = dp_sound_render(now);
    if (!s || STOPPED()) return 0;
    memcpy(left + done, s, (size_t)now * sizeof(float));
    memcpy(right + done, s + max, (size_t)now * sizeof(float));
    done += now;
  }
  return 1;
}

static int launcher_stopped(void) { return STOPPED(); }
static const char *launcher_last_error(void) { return kit_host_problem(); }
static void launcher_clear_error(void) { kit_host_forget(); }

static void launcher_shutdown(void) {
  kit_host_save_flush();
  kit_host_on_save(NULL, NULL);
  kit_host_on_unlock(NULL, NULL);
#ifdef KIT_DISC
  if (disc_open) {
    kit_host_disc_close();
    disc_open = 0;
  }
#endif
#ifdef KIT_MODULE
  kit_module_shutdown();
#endif
  memset(copy_attached_flags, 0, sizeof copy_attached_flags);
  for (uint32_t i = 1u; i < 8u; i++) kit_host_optional_clear(i);
  memset(extra_states, 0, sizeof extra_states);
  extras_initialized = 0;
  started = 0;
  info_ready = 0;
  kit_host_forget();
}

static const dp_module_api module_api = {
  .abi_version = DP_MODULE_ABI_VERSION,
  .struct_size = (uint32_t)sizeof(dp_module_api),
  .info = launcher_info,
  .set_save_path = launcher_set_save_path,
  .set_save_notify = launcher_set_save_notify,
  .set_unlock_notify = launcher_set_unlock_notify,
  .saves_written = launcher_saves_written,
  .saves_failed = launcher_saves_failed,
  .set_start_point = launcher_set_start_point,
  .attach_copy = launcher_attach_copy,
  .copy_attached = launcher_copy_attached,
  .extra_available = launcher_extra_available,
  .extra_get = launcher_extra_get,
  .extra_set = launcher_extra_set,
  .sound_set_rate = launcher_sound_set_rate,
  .start = launcher_start,
  .step = launcher_step,
  .draw = launcher_draw,
  .sound_render = launcher_sound_render,
  .stopped = launcher_stopped,
  .last_error = launcher_last_error,
  .clear_error = launcher_clear_error,
  .shutdown = launcher_shutdown,
};

DP_MODULE_API int dp_module_describe(
  uint32_t host_abi_version,
  uint32_t *out_module_abi_version,
  const dp_module_api **out_api
) {
  if (out_module_abi_version) *out_module_abi_version = DP_MODULE_ABI_VERSION;
  if (host_abi_version != DP_MODULE_ABI_VERSION) {
    if (out_api) *out_api = NULL;
    return 0;
  }
  if (!out_api) return 0;
  *out_api = &module_api;
  return 1;
}

DP_MODULE_API int dp_module_set_view(int width, int height) {
#if DP_META_HAS_VIEW_SET || defined(KIT_MODULE)
  return dp_view_set(width, height) ? 1 : 0;
#else
  (void)width;
  (void)height;
  return 0;
#endif
}

DP_MODULE_API int dp_module_extras_supported(void) {
#ifdef KIT_MODULE
  return dp_has_extra_set() ? 1 : 0;
#elif DP_META_HAS_EXTRA_SET
  return 1;
#else
  return 0;
#endif
}

DP_MODULE_API int dp_module_state(dp_state_part *out_parts, int max_parts) {
#ifdef KIT_MODULE
  if (!started || !out_parts) return 0;
  kit_module_part parts[4];
  int count = kit_module_state(parts, max_parts < 4 ? max_parts : 4);
  for (int i = 0; i < count; i++) {
    out_parts[i].bytes = parts[i].bytes;
    out_parts[i].size = parts[i].size;
  }
  return count;
#else
  (void)out_parts;
  (void)max_parts;
  return 0;
#endif
}

DP_MODULE_API void dp_module_state_restored(void) {
#ifdef KIT_MODULE
  kit_module_state_back();
  kit_host_forget();
#endif
}

DP_MODULE_API int dp_module_rumble(uint8_t *out_small, uint8_t *out_large) {
#ifdef KIT_MODULE
  if (STOPPED() || !kit_module_has_rumble()) {
    if (out_small) *out_small = 0u;
    if (out_large) *out_large = 0u;
    return 0;
  }
  uint32_t motors = dp_rumble();
  if (STOPPED()) {
    if (out_small) *out_small = 0u;
    if (out_large) *out_large = 0u;
    return 0;
  }
  if (out_small) *out_small = (uint8_t)(motors & 1u);
  if (out_large) *out_large = (uint8_t)((motors >> 8) & 0xFFu);
  return 1;
#else
  if (out_small) *out_small = 0u;
  if (out_large) *out_large = 0u;
  return 0;
#endif
}

DP_MODULE_API int dp_module_draw_list(dp_draw_list_view *out_view) {
  if (!out_view) return 0;
  memset(out_view, 0, sizeof *out_view);
#ifdef KIT_MODULE
  if (!started || STOPPED() || !kit_module_has_draw_list()) return 0;
  const char *cid = dp_meta_info.console_id;
  if (!cid || strcmp(cid, "ps2") != 0) return 0;
  uint32_t size = dp_draw_list_size();
  if (STOPPED() || size == 0u || size == 0xFFFFFFFFu) return 0;
  const uint8_t *bytes = dp_draw_list_bytes();
  if (!bytes || STOPPED()) return 0;
  int width = dp_width();
  int height = dp_height();
  if (STOPPED() || width <= 0 || height <= 0) return 0;
  out_view->struct_size = (uint32_t)sizeof(*out_view);
  out_view->format = DP_DRAW_LIST_PS2_GS;
  out_view->bytes = bytes;
  out_view->byte_size = size;
  out_view->hash = dp_draw_list();
  out_view->count = dp_draw_list_count();
  out_view->gpu_frame = NULL;
  out_view->width = width;
  out_view->height = height;
  return 1;
#else
  return 0;
#endif
}
