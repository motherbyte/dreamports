// Interactive binary runner for `npm run dp -- prove --computer` (tools/lib/native-prove.mjs): drives the game a
// frame at a time over stdin and stdout, returning each frame's 15-bit picture hash (and pixels when asked), sound
// samples, draw and sound lists, hardware state, saves, and hashed or raw stretches of console memory. Built only for
// a computer, never included in a game or WebAssembly.

#ifndef DREAMPORTS_HOST_PROVE_H
#define DREAMPORTS_HOST_PROVE_H

#include <stdint.h>

#define KIT_PROVE_STATE_BYTES (0x58u + 0x400u + 0x400u + 0x18000u)

typedef struct {
  int mix_size;
  int has_draw_list;
  int has_sound_list;
  int has_memory_cards;
  int has_video_state;
  int (*open_copy)(const char *copy_path, int *is_disc);
  int (*start)(int is_disc);
  int (*step)(uint32_t buttons, uint32_t next_buttons, int has_next, int touch_x, int touch_y, int touch_down, int is_disc);
  const uint32_t *(*draw)(int *width, int *height);
  int (*sound)(int count, int16_t *out_interleaved);
  int (*video_state)(uint8_t out[KIT_PROVE_STATE_BYTES]);
  void (*draw_list_meta)(uint32_t *hash, uint32_t *count);
  const uint8_t *(*draw_list_bytes)(uint32_t *size);
  const int16_t *(*sound_list_info)(uint32_t *hash, uint32_t *count, uint32_t *pairs);
  uint32_t (*memory_cards_changes)(void);
  const uint8_t *(*memory_cards_bytes)(uint32_t *size);
  const uint8_t *(*console_memory)(uint32_t memory, uint32_t address, uint32_t bytes);
  int (*stopped)(void);
} kit_prove_ops;

/** Runs the `--prove` protocol loop on `argv` (`<copy> <start-point> <save-path>`). */
int kit_host_prove(int argc, char **argv, const kit_prove_ops *ops);

#endif
