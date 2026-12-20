// Interactive binary runner for `npm run dp -- prove --computer` (host-prove.h).

#include "host-prove.h"
#include "host.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if defined(_WIN32)
#include <fcntl.h>
#include <io.h>
#endif

typedef struct {
  uint8_t *bytes;
  uint32_t size;
  uint32_t cap;
  int dirty;
} save_capture;

static void on_save(const uint8_t *bytes, uint32_t size, void *with) {
  save_capture *cap = (save_capture *)with;
  if (size > cap->cap) {
    uint8_t *grown = (uint8_t *)realloc(cap->bytes, size ? size : 1);
    if (!grown) return;
    cap->bytes = grown;
    cap->cap = size;
  }
  if (size) memcpy(cap->bytes, bytes, size);
  cap->size = size;
  cap->dirty = 1;
}

static int read_exact(void *to, size_t n) { return n == 0 || fread(to, 1, n, stdin) == n; }
static int read_u8(uint8_t *v) { return read_exact(v, 1); }
static int read_u32(uint32_t *v) {
  uint8_t b[4];
  if (!read_exact(b, 4)) return 0;
  *v = (uint32_t)b[0] | ((uint32_t)b[1] << 8) | ((uint32_t)b[2] << 16) | ((uint32_t)b[3] << 24);
  return 1;
}
static int read_i32(int32_t *v) {
  uint32_t u;
  if (!read_u32(&u)) return 0;
  memcpy(v, &u, sizeof u);
  return 1;
}

static void write_u8(uint8_t v) { fwrite(&v, 1, 1, stdout); }
static void write_u32(uint32_t v) {
  uint8_t b[4] = { (uint8_t)v, (uint8_t)(v >> 8), (uint8_t)(v >> 16), (uint8_t)(v >> 24) };
  fwrite(b, 1, 4, stdout);
}
static void write_text(uint8_t tag, const char *text) {
  const char *msg = text && text[0] ? text : "The game stopped.";
  uint32_t len = (uint32_t)strlen(msg);
  write_u8(tag);
  write_u32(len);
  fwrite(msg, 1, len, stdout);
  fflush(stdout);
}

typedef struct {
  uint32_t memory;
  uint32_t address;
  uint32_t bytes;
} mem_stretch;

int kit_host_prove(int argc, char **argv, const kit_prove_ops *ops) {
#if defined(_WIN32)
  _setmode(_fileno(stdin), _O_BINARY);
  _setmode(_fileno(stdout), _O_BINARY);
#endif
  if (argc != 3) {
    fprintf(stderr, "Usage: --prove <copy> <start point> <save path>\n");
    return 2;
  }

  save_capture cap = { NULL, 0, 0, 0 };
  kit_host_on_save(on_save, &cap);
  if (!kit_host_save_at(argv[2])) {
    write_text('E', kit_host_problem());
    free(cap.bytes);
    return 0;
  }

  int is_disc = 0;
  if (!ops->open_copy(argv[0], &is_disc)) {
    write_text('E', kit_host_problem());
    free(cap.bytes);
    return 0;
  }
  kit_host_start_point(argv[1]);
  if (!ops->start(is_disc) || ops->stopped()) {
    write_text('E', kit_host_problem());
    free(cap.bytes);
    return 0;
  }

  uint32_t card_changes = ops->has_memory_cards && ops->memory_cards_changes ? ops->memory_cards_changes() : 0;
  write_u8('R');
  write_u8((uint8_t)(ops->has_draw_list ? 1 : 0));
  write_u8((uint8_t)(ops->has_sound_list ? 1 : 0));
  write_u8((uint8_t)(ops->has_video_state ? 1 : 0));
  write_u32(cap.dirty ? cap.size : 0u);
  if (cap.dirty && cap.size) fwrite(cap.bytes, 1, cap.size, stdout);
  fflush(stdout);

  uint16_t *last_pixels = NULL;
  uint32_t pixels_cap = 0;
  int last_width = 0, last_height = 0;
  int16_t *sound_buf = NULL;
  uint32_t sound_cap = 0;
  mem_stretch *stretches = NULL;
  uint32_t stretches_cap = 0, stretch_count = 0;
  uint8_t state_buf[KIT_PROVE_STATE_BYTES];

  uint8_t cmd;
  while (read_u8(&cmd)) {
    if (cmd == 'Q') break;
    if (cmd == 'S') {
      uint32_t buttons = 0, next_buttons = 0, sound_samples = 0, mem_count = 0;
      int32_t touch_x = 0, touch_y = 0;
      uint8_t has_next = 0, touch_down = 0, want_pixels = 0, want_sound = 0;
      if (!read_u32(&buttons) || !read_u32(&next_buttons) || !read_u8(&has_next)
          || !read_i32(&touch_x) || !read_i32(&touch_y) || !read_u8(&touch_down)
          || !read_u8(&want_pixels) || !read_u8(&want_sound) || !read_u32(&sound_samples)
          || !read_u32(&mem_count)) break;
      if (mem_count > stretches_cap) {
        mem_stretch *grown = (mem_stretch *)realloc(stretches, mem_count * sizeof *stretches);
        if (!grown) break;
        stretches = grown;
        stretches_cap = mem_count;
      }
      stretch_count = mem_count;
      int bad_read = 0;
      for (uint32_t i = 0; i < mem_count; i++) {
        if (!read_u32(&stretches[i].memory) || !read_u32(&stretches[i].address) || !read_u32(&stretches[i].bytes)) {
          bad_read = 1;
          break;
        }
      }
      if (bad_read) break;

      cap.dirty = 0;
      if (!ops->step(buttons, next_buttons, (int)has_next, (int)touch_x, (int)touch_y, (int)touch_down, is_disc) || ops->stopped()) {
        write_text('X', kit_host_problem());
        break;
      }

      int sound_pairs = 0;
      if (want_sound && sound_samples > 0) {
        if (sound_samples > sound_cap) {
          int16_t *grown = (int16_t *)realloc(sound_buf, (size_t)sound_samples * 2 * sizeof(int16_t));
          if (!grown) break;
          sound_buf = grown;
          sound_cap = sound_samples;
        }
        sound_pairs = ops->sound((int)sound_samples, sound_buf);
        if (sound_pairs < 0 || ops->stopped()) {
          write_text('X', kit_host_problem());
          break;
        }
      }

      int width = 0, height = 0;
      const uint32_t *frame = ops->draw(&width, &height);
      if (!frame || ops->stopped()) {
        write_text('X', kit_host_problem());
        break;
      }

      uint32_t total = width > 0 && height > 0 ? (uint32_t)width * (uint32_t)height : 0u;
      if (total > pixels_cap) {
        uint16_t *grown = (uint16_t *)realloc(last_pixels, (size_t)total * sizeof(uint16_t));
        if (!grown) break;
        last_pixels = grown;
        pixels_cap = total;
      }
      last_width = width;
      last_height = height;

      uint32_t pic_hash = 0x811C9DC5u;
      for (uint32_t i = 0; i < total; i++) {
        uint32_t px = frame[i];
        uint16_t c = (uint16_t)(((px & 0xFFu) >> 3) | (((px >> 8) & 0xFFu) >> 3 << 5) | (((px >> 16) & 0xFFu) >> 3 << 10));
        last_pixels[i] = c;
        pic_hash = (pic_hash ^ c) * 0x01000193u;
      }
      if (ops->mix_size) {
        pic_hash = ((pic_hash ^ (uint32_t)width) * 0x01000193u ^ (uint32_t)height) * 0x01000193u;
      }

      uint32_t dl_hash = 0, dl_count = 0;
      if (ops->has_draw_list && ops->draw_list_meta) {
        ops->draw_list_meta(&dl_hash, &dl_count);
        if (ops->stopped()) {
          write_text('X', kit_host_problem());
          break;
        }
      }

      uint32_t sl_hash = 0, sl_count = 0, sl_pairs = 0;
      const int16_t *sl_samples = NULL;
      if (ops->has_sound_list && ops->sound_list_info) {
        sl_samples = ops->sound_list_info(&sl_hash, &sl_count, &sl_pairs);
        if (ops->stopped()) {
          write_text('X', kit_host_problem());
          break;
        }
      }

      uint8_t mem_ok = 1;
      uint32_t mem_hash = 0x811C9DC5u, mem_bad = 0;
      for (uint32_t i = 0; i < mem_count; i++) {
        const uint8_t *chunk = ops->console_memory ? ops->console_memory(stretches[i].memory, stretches[i].address, stretches[i].bytes) : NULL;
        if (!chunk) {
          mem_ok = 0;
          mem_bad = i;
          break;
        }
        for (uint32_t j = 0; j < stretches[i].bytes; j++) mem_hash = (mem_hash ^ chunk[j]) * 0x01000193u;
      }

      const uint8_t *save_out = NULL;
      uint32_t save_len = 0;
      if (ops->has_memory_cards && ops->memory_cards_changes && ops->memory_cards_bytes) {
        uint32_t changes = ops->memory_cards_changes();
        if (changes != card_changes) {
          card_changes = changes;
          save_out = ops->memory_cards_bytes(&save_len);
        }
      } else if (cap.dirty) {
        save_out = cap.bytes;
        save_len = cap.size;
      }

      write_u8('F');
      write_u32((uint32_t)width);
      write_u32((uint32_t)height);
      write_u32(pic_hash);
      write_u32(dl_hash);
      write_u32(dl_count);
      write_u32(sl_hash);
      write_u32(sl_count);
      write_u32(sl_pairs);
      if (sl_pairs && sl_samples) {
        for (uint32_t i = 0; i < sl_pairs * 2u; i++) {
          uint16_t s = (uint16_t)sl_samples[i];
          uint8_t b[2] = { (uint8_t)s, (uint8_t)(s >> 8) };
          fwrite(b, 1, 2, stdout);
        }
      }
      write_u8(mem_ok);
      write_u32(mem_hash);
      write_u32(mem_bad);
      write_u32((uint32_t)sound_pairs);
      if (sound_pairs > 0) {
        for (int i = 0; i < sound_pairs * 2; i++) {
          uint16_t s = (uint16_t)sound_buf[i];
          uint8_t b[2] = { (uint8_t)s, (uint8_t)(s >> 8) };
          fwrite(b, 1, 2, stdout);
        }
      }
      write_u32(save_len);
      if (save_len && save_out) fwrite(save_out, 1, save_len, stdout);
      if (want_pixels && total) {
        for (uint32_t i = 0; i < total; i++) {
          uint16_t c = last_pixels[i];
          uint8_t b[2] = { (uint8_t)c, (uint8_t)(c >> 8) };
          fwrite(b, 1, 2, stdout);
        }
      }
      fflush(stdout);
    } else if (cmd == 'P') {
      uint32_t total = last_width > 0 && last_height > 0 ? (uint32_t)last_width * (uint32_t)last_height : 0u;
      write_u8('P');
      write_u32((uint32_t)last_width);
      write_u32((uint32_t)last_height);
      for (uint32_t i = 0; i < total; i++) {
        uint16_t c = last_pixels[i];
        uint8_t b[2] = { (uint8_t)c, (uint8_t)(c >> 8) };
        fwrite(b, 1, 2, stdout);
      }
      fflush(stdout);
    } else if (cmd == 'V') {
      int ok = ops->has_video_state && ops->video_state && ops->video_state(state_buf);
      write_u8('V');
      write_u32(ok ? (uint32_t)KIT_PROVE_STATE_BYTES : 0u);
      if (ok) fwrite(state_buf, 1, KIT_PROVE_STATE_BYTES, stdout);
      fflush(stdout);
    } else if (cmd == 'D') {
      uint32_t size = 0xFFFFFFFFu;
      const uint8_t *bytes = ops->has_draw_list && ops->draw_list_bytes ? ops->draw_list_bytes(&size) : NULL;
      if (!bytes) size = 0xFFFFFFFFu;
      write_u8('D');
      write_u32(size);
      if (size != 0xFFFFFFFFu && size) fwrite(bytes, 1, size, stdout);
      fflush(stdout);
    } else if (cmd == 'M') {
      uint32_t total = 0;
      for (uint32_t i = 0; i < stretch_count; i++) total += stretches[i].bytes;
      write_u8('M');
      write_u32(total);
      for (uint32_t i = 0; i < stretch_count; i++) {
        const uint8_t *chunk = ops->console_memory ? ops->console_memory(stretches[i].memory, stretches[i].address, stretches[i].bytes) : NULL;
        if (chunk) fwrite(chunk, 1, stretches[i].bytes, stdout);
        else for (uint32_t j = 0; j < stretches[i].bytes; j++) write_u8(0);
      }
      fflush(stdout);
    } else {
      break;
    }
  }

  if (kit_host_problem()) write_text('W', kit_host_problem());
  free(last_pixels);
  free(sound_buf);
  free(stretches);
  free(cap.bytes);
  return 0;
}
