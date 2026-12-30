/*
 * Versioned C module ABI between the Dreamports launcher and compiled game
 * shared libraries (direct C builds and wasm2c-compiled builds alike).
 *
 * SPDX-License-Identifier: MIT
 */

#ifndef DREAMPORTS_LAUNCHER_MODULE_H
#define DREAMPORTS_LAUNCHER_MODULE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Current ABI version spoken by both this header and compliant game modules. */
#define DP_MODULE_ABI_VERSION 2u

/** Optional entrypoint symbols giving the game's whole state between frames and taking it back (rewind.h). */
#define DP_MODULE_STATE_SYMBOL "dp_module_state"
#define DP_MODULE_STATE_RESTORED_SYMBOL "dp_module_state_restored"

/** Entrypoint symbol exported by every Dreamports game module library. */
#define DP_MODULE_SYMBOL "dp_module_describe"

/** Optional entrypoint symbol for game-decoded asset viewer bundles. */
#define DP_MODULE_ASSETS_SYMBOL "dp_module_assets"

/** Optional entrypoint symbol returning the latest frame's 3D draw list. */
#define DP_MODULE_DRAW_LIST_SYMBOL "dp_module_draw_list"

/** Optional entrypoint symbol setting a dynamic viewport size (e.g. widescreen). */
#define DP_MODULE_SET_VIEW_SYMBOL "dp_module_set_view"

/** Optional entrypoint symbol reporting whether this C port actually handles `dp_extra_set` toggles. */
#define DP_MODULE_EXTRAS_SUPPORT_SYMBOL "dp_module_extras_supported"

/** Optional entrypoint symbol giving what the first player's two controller motors are doing now. */
#define DP_MODULE_RUMBLE_SYMBOL "dp_module_rumble"

#if defined(_WIN32)
#ifdef DP_MODULE_BUILDING
#define DP_MODULE_API __declspec(dllexport)
#else
#define DP_MODULE_API
#endif
#elif defined(__GNUC__) || defined(__clang__)
#define DP_MODULE_API __attribute__((visibility("default")))
#else
#define DP_MODULE_API
#endif

/** How a game copy file is supplied to the module. */
typedef enum dp_copy_kind {
  DP_COPY_CARTRIDGE = 0,
  DP_COPY_DISC = 1
} dp_copy_kind;

/** A known original release matching a copy slot (e.g. a verified SHA-1). */
typedef struct dp_copy_version {
  const char *name;
  const char *sha1;
  const char *title;
  const char *code;
  uint64_t size_bytes;
} dp_copy_version;

/** One copy slot declared by a game module (required main copy or optional extra copy). */
typedef struct dp_copy_slot {
  const char *id;
  const char *label;
  dp_copy_kind kind;
  int required;
  const char *extensions;
  uint64_t max_bytes;
  const dp_copy_version *versions;
  uint32_t version_count;
} dp_copy_slot;

/** A toggleable enhancement offered by a Dreamport module. */
typedef struct dp_extra_desc {
  const char *id;
  const char *name;
  const char *description;
  const char *needs_copy;
  int default_on;
} dp_extra_desc;

/** A static achievement declared in the compiled game module package. */
typedef struct dp_achievement_desc {
  const char *id;
  const char *title;
  const char *description;
  int beaten;
} dp_achievement_desc;

/** Per-frame player input handed to step(). */
typedef struct dp_input {
  uint32_t buttons;
  uint32_t next_buttons;
  int has_next_buttons;
  int16_t left_x;
  int16_t left_y;
  int16_t right_x;
  int16_t right_y;
  uint8_t trigger_l;
  uint8_t trigger_r;
  int32_t touch_x;
  int32_t touch_y;
  int touch_down;
} dp_input;

/** Framebuffer view filled by draw() in RGBA order (R in lowest byte, 0xFF alpha). */
typedef struct dp_frame {
  const uint32_t *pixels;
  int width;
  int height;
  int stride_pixels;
} dp_frame;

/** Static metadata describing the loaded Dreamport game and console. */
typedef struct dp_module_info {
  const char *game_id;
  const char *title;
  const char *console_id;
  const char *console_name;
  const char *build_way;
  int screen_width;
  int screen_height;
  uint32_t frame_ticks;
  uint32_t frame_clock;
  double sound_rate;
  int has_touch;
  int uses_disc;
  const char *const *buttons;
  uint32_t button_count;
  const dp_copy_slot *copies;
  uint32_t copy_count;
  const dp_extra_desc *extras;
  uint32_t extra_count;
  const dp_achievement_desc *achievements;
  uint32_t achievement_count;
} dp_module_info;

/** Optional host callback fired after each atomic save write commits. */
typedef void (*dp_save_notify_fn)(const uint8_t *bytes, uint32_t size, void *userdata);

/** Optional host callback fired whenever the game unlocks an achievement id. */
typedef void (*dp_unlock_notify_fn)(const char *id, void *userdata);

/** Function table returned by dp_module_describe once the ABI handshake succeeds. */
typedef struct dp_module_api {
  uint32_t abi_version;
  uint32_t struct_size;

  const dp_module_info *(*info)(void);

  int (*set_save_path)(const char *path);
  void (*set_save_notify)(dp_save_notify_fn hook, void *userdata);
  void (*set_unlock_notify)(dp_unlock_notify_fn hook, void *userdata);
  uint32_t (*saves_written)(void);
  uint32_t (*saves_failed)(void);

  void (*set_start_point)(const char *words);

  int (*attach_copy)(const char *slot_id, const char *path);
  int (*copy_attached)(const char *slot_id);

  int (*extra_available)(const char *extra_id);
  int (*extra_get)(const char *extra_id);
  int (*extra_set)(const char *extra_id, int enabled);

  void (*sound_set_rate)(int rate, int raw);

  int (*start)(void);
  int (*step)(const dp_input *input);
  int (*draw)(dp_frame *out_frame);
  int (*sound_render)(float *left, float *right, int count);

  int (*stopped)(void);
  const char *(*last_error)(void);
  void (*clear_error)(void);
  void (*shutdown)(void);
} dp_module_api;

/**
 * Handshake entrypoint exported by every game shared library.
 *
 * The module writes its compiled ABI version to *out_module_abi_version when
 * non-NULL. If host_abi_version matches, it writes the module API table to
 * *out_api and returns 1; otherwise it sets *out_api to NULL and returns 0.
 */
DP_MODULE_API int dp_module_describe(
  uint32_t host_abi_version,
  uint32_t *out_module_abi_version,
  const dp_module_api **out_api
);

typedef int (*dp_module_describe_fn)(
  uint32_t host_abi_version,
  uint32_t *out_module_abi_version,
  const dp_module_api **out_api
);

/** Optional key-value metadata row returned by dp_module_assets. */
typedef struct dp_asset_fact {
  const char *label;
  const char *value;
} dp_asset_fact;

/** Optional RGBA picture sheet returned by dp_module_assets (R in lowest byte). */
typedef struct dp_asset_picture {
  const char *title;
  const uint32_t *pixels;
  int width;
  int height;
} dp_asset_picture;

/** Optional decoded sound clip returned by dp_module_assets. */
typedef struct dp_asset_sound {
  const char *title;
  const float *left;
  const float *right;
  uint32_t sample_count;
  uint32_t sample_rate;
} dp_asset_sound;

/** Optional asset bundle returned by a module's dp_module_assets entrypoint. */
typedef struct dp_asset_bundle {
  uint32_t struct_size;
  const dp_asset_fact *facts;
  uint32_t fact_count;
  const dp_asset_picture *pictures;
  uint32_t picture_count;
  const dp_asset_sound *sounds;
  uint32_t sound_count;
  void (*release)(const struct dp_asset_bundle *self);
} dp_asset_bundle;

typedef const dp_asset_bundle *(*dp_module_assets_fn)(const char *main_copy_path);

/** Optional asset-bundle entrypoint exported by modules that supply custom
 *  decoded pictures, facts, or sounds from the player's attached copy.
 */
DP_MODULE_API const dp_asset_bundle *dp_module_assets(const char *main_copy_path);

typedef int (*dp_module_set_view_fn)(int width, int height);
typedef int (*dp_module_extras_supported_fn)(void);
typedef int (*dp_module_rumble_fn)(uint8_t *out_small, uint8_t *out_large);

/** Wire/command format returned by dp_module_draw_list. */
typedef enum dp_draw_list_format {
  DP_DRAW_LIST_NONE = 0,
  DP_DRAW_LIST_PS2_GS = 1,
  DP_DRAW_LIST_GPU_CMDS = 2
} dp_draw_list_format;

/** Optional 3D draw-list view exported for the latest stepped frame. */
typedef struct dp_draw_list_view {
  uint32_t struct_size;
  uint32_t format;
  const uint8_t *bytes;
  uint32_t byte_size;
  uint32_t hash;
  uint32_t count;
  const void *gpu_frame;
  int width;
  int height;
} dp_draw_list_view;

typedef int (*dp_module_draw_list_fn)(dp_draw_list_view *out_view);

/** One part of a game's state: memory the host may copy between frames and write back later. */
typedef struct dp_state_part {
  uint8_t *bytes;
  uint64_t size;
} dp_state_part;

typedef int (*dp_module_state_fn)(dp_state_part *out_parts, int max_parts);
typedef void (*dp_module_state_restored_fn)(void);

/**
 * Optional entrypoints of a module whose whole state the host can copy and put back, which is how the launcher goes
 * back to an earlier moment of a visit. dp_module_state writes up to max_parts parts and returns how many, or 0 when
 * the game has none to give (not started, or built without a module of its own). The parts are valid until the game
 * is next called. To go back, the host asks for the parts again, writes each copy over its part, zeros after a copy
 * shorter than the part is now, then calls dp_module_state_restored with nothing of the game called in between: the
 * game runs on from that moment, even when it had stopped.
 */
DP_MODULE_API int dp_module_state(dp_state_part *out_parts, int max_parts);
DP_MODULE_API void dp_module_state_restored(void);

/**
 * Optional 3D draw-list entrypoint exported by modules whose console emits a
 * GPU draw list. Returns 1 and populates out_view when available, or 0.
 */
DP_MODULE_API int dp_module_draw_list(dp_draw_list_view *out_view);

/**
 * Optional entrypoint exported by a module whose console has controller motors the kit knows. Writes the first
 * player's small motor (0 or 1) and large motor (0 to 255) and returns 1, or returns 0 when the console has none.
 */
DP_MODULE_API int dp_module_rumble(uint8_t *out_small, uint8_t *out_large);

#ifdef __cplusplus
}
#endif

#endif
