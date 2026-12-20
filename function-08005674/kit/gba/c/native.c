// A C game on a computer, with no browser: it reads the player's copy and a list of the buttons held at each frame,
// runs the game a frame at a time, and writes every frame it draws, the same words the page would show. The kit's
// test (tools/test/c-kit.mjs) checks that they are the same as WebAssembly's.
//
//   game <copy.gba> <buttons> <frames.out> [<start point> [<sound.out> [<memory.out>]]]
//
// <buttons> holds one line a frame, the frame's KEYINPUT bits as a number (input.js KEY), each frame's V-blank finding
// the next line's held, and <frames.out> gets 240 × 160 words a frame, red in the lowest byte. The save memory is kept beside it, in <frames.out>.sav. <start
// point> is the words the page's address would give the game, such as unlocked=1, which gba_start_point reads, or ""
// for none. With <sound.out>, it also gets each frame's sound as the proof tools hear it (proof.js `heard`): the
// samples a frame's time holds at the console's mix rate, 1097 or 1098, left and right, as 16-bit numbers in its
// 10-bit steps. Built from the game's own module (KIT_MODULE, kit/c/host-module.h), it can also write <memory.out>: the
// console's work memory after each frame, 256 KB from 0x02000000 and 32 KB from 0x03000000, as the proof tools compare
// it, which only a game whose memory is at the console's addresses has. Such a game stops where WebAssembly would stop
// it, and then the program says why and ends.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "gba.h"
#include "host.h"
#include "host-prove.h"
#ifdef KIT_MODULE
#include "host-module.h"
#define STOPPED() kit_module_stopped()
#else
#define STOPPED() 0
#endif

void dp_start(void);
void dp_vblank_keys(uint32_t keys);
uint32_t *dp_draw(void);
void dp_sound_output(int rate, int raw);
int dp_sound_running(void);
float *dp_sound_render(int count);
int dp_sound_render_max(void);
uint8_t *dp_vram(void);
uint16_t *dp_pal(void);
uint16_t *dp_oam(void);
uint16_t *dp_io(void);

#define MIX_RATE 65536

static void fail(const char *what, const char *path) {
  fprintf(stderr, "%s: %s\n", what, path);
  exit(1);
}
// what the host says went wrong (kit/c/host.h), and the program ends
static void stop(void) {
  fprintf(stderr, "%s\n", kit_host_problem());
  exit(1);
}

static long long floor_of(double v) {
  long long n = (long long)v;
  return (double)n > v ? n - 1 : n;
}

static int gba_stopped(void) { return STOPPED(); }

static int gba_prove_open(const char *path, int *is_disc) {
  *is_disc = 0;
  return kit_host_copy(path);
}

// With DP_TIME_CLOCK, "<frame> <file>", the clock's frame's instructions as it timed them, written to the file once
// it's past that frame, for `prove --time` (kit/gba/c/clock.c, tools/lib/time-check.mjs)
#ifdef KIT_MODULE
static char time_file[4096];
static void time_ask(void) {
  const char *asked = getenv("DP_TIME_CLOCK");
  unsigned frame;
  if (!asked || sscanf(asked, "%u %4095[^\n]", &frame, time_file) != 2) return;
  // as many as a frame of the console's time can hold, an instruction a cycle
  kit_module_time_ask(frame, 280896);
}
static void time_write(void) {
  uint32_t words = 0;
  const uint32_t *kept = time_file[0] ? kit_module_time_trace(&words) : NULL;
  if (!kept) return;
  FILE *out = fopen(time_file, "wb");
  if (out) {
    fwrite(kept, 4, words, out);
    fclose(out);
  }
  time_file[0] = 0;
}
#else
static void time_ask(void) {}
static void time_write(void) {}
#endif

static int gba_prove_start(int is_disc) {
  (void)is_disc;
  dp_sound_output(MIX_RATE, 1);
  if (STOPPED()) return 0;
  dp_start();
  if (STOPPED()) return 0;
  // once the game has taken its memory, so the clock's list is above it
  time_ask();
  time_write();
  return !STOPPED();
}

static int gba_prove_step(uint32_t buttons, uint32_t next_buttons, int has_next, int touch_x, int touch_y, int touch_down, int is_disc) {
  (void)touch_x;
  (void)touch_y;
  (void)touch_down;
  (void)is_disc;
  if (has_next) {
    dp_vblank_keys(next_buttons);
    if (STOPPED()) return 0;
  }
  kit_host_frame(buttons, NULL, NULL);
  if (!STOPPED()) time_write();
  return !STOPPED();
}

static const uint32_t *gba_prove_draw(int *width, int *height) {
  *width = SCREEN_W;
  *height = SCREEN_H;
  return dp_draw();
}

static int gba_prove_sound(int count, int16_t *out) {
  if (!dp_sound_running()) return 0;
  int max = dp_sound_render_max();
  if (STOPPED() || max <= 0) return STOPPED() ? -1 : 0;
  for (int done = 0; done < count;) {
    int now = count - done < max ? count - done : max;
    const float *s = dp_sound_render(now);
    if (!s || STOPPED()) return -1;
    for (int i = 0; i < now; i++) {
      for (int side = 0; side < 2; side++) {
        out[(done + i) * 2 + side] = (int16_t)floor_of((double)s[side * max + i] * 512.0 + 0.5);
      }
    }
    done += now;
  }
  return count;
}

static int gba_prove_video_state(uint8_t out[KIT_PROVE_STATE_BYTES]) {
  const uint16_t *io = dp_io(), *pal = dp_pal(), *oam = dp_oam();
  const uint8_t *vram = dp_vram();
  if (!io || !pal || !oam || !vram || STOPPED()) return 0;
  for (int i = 0; i < 0x58 / 2; i++) {
    out[i * 2] = (uint8_t)(io[i] & 0xFFu);
    out[i * 2 + 1] = (uint8_t)(io[i] >> 8);
  }
  for (int i = 0; i < 512; i++) {
    out[0x58 + i * 2] = (uint8_t)(pal[i] & 0xFFu);
    out[0x58 + i * 2 + 1] = (uint8_t)(pal[i] >> 8);
    out[0x458 + i * 2] = (uint8_t)(oam[i] & 0xFFu);
    out[0x458 + i * 2 + 1] = (uint8_t)(oam[i] >> 8);
  }
  memcpy(out + 0x858, vram, 0x18000u);
  return 1;
}

#ifdef KIT_MODULE
static const uint8_t *gba_prove_memory(uint32_t memory, uint32_t address, uint32_t bytes) {
  (void)memory;
  return kit_module_memory(address, bytes);
}
#endif

int main(int argc, char **argv) {
  if (argc >= 2 && strcmp(argv[1], "--prove") == 0) {
    kit_prove_ops ops = {
      .mix_size = 0,
      .has_draw_list = 0,
      .has_sound_list = 0,
      .has_memory_cards = 0,
#ifdef KIT_MODULE
      .has_video_state = kit_module_has_video_state(),
      .console_memory = gba_prove_memory,
#else
      .has_video_state = 1,
      .console_memory = NULL,
#endif
      .open_copy = gba_prove_open,
      .start = gba_prove_start,
      .step = gba_prove_step,
      .draw = gba_prove_draw,
      .sound = gba_prove_sound,
      .video_state = gba_prove_video_state,
      .stopped = gba_stopped,
    };
    return kit_host_prove(argc - 2, argv + 2, &ops);
  }
  if (argc < 4 || argc > 7) {
    fprintf(stderr, "Usage: %s <copy.gba> <buttons> <frames.out> [<start point> [<sound.out> [<memory.out>]]]\n", argv[0]);
    return 2;
  }
#ifndef KIT_MODULE
  if (argc == 7) fail("Only a game built from its module keeps its memory at the console's addresses", argv[6]);
#endif
  char save[4096];
  if (snprintf(save, sizeof save, "%s.sav", argv[3]) >= (int)sizeof save || !kit_host_save_at(save)) fail("The path is too long", argv[3]);
  if (!kit_host_copy(argv[1])) stop();

  FILE *buttons = fopen(argv[2], "r"), *out = fopen(argv[3], "wb");
  if (!buttons) fail("Can't read the buttons", argv[2]);
  if (!out) fail("Can't write the frames", argv[3]);
  kit_host_start_point(argc >= 5 ? argv[4] : "");
  FILE *heard = argc >= 6 && argv[5][0] ? fopen(argv[5], "wb") : NULL;
  if (argc >= 6 && argv[5][0] && !heard) fail("Can't write the sound", argv[5]);
  FILE *kept = argc == 7 ? fopen(argv[6], "wb") : NULL;
  if (argc == 7 && !kept) fail("Can't write the memory", argv[6]);
  dp_sound_output(MIX_RATE, 1);
  dp_start();
  if (STOPPED()) stop();
  unsigned long keys, next;
  // the samples a frame holds, as proof.js counts them: a frame is 280896 / 256 = 1097.25 of them
  long long played = 0, again = 0;
  // each frame's V-blank finds the next frame's buttons held, as the proof tools give them (gba_vblank_keys)
  int more = fscanf(buttons, "%lu", &keys) == 1;
  while (more) {
    more = fscanf(buttons, "%lu", &next) == 1;
    if (more) dp_vblank_keys((uint32_t)next);
    // the frame, called again while the game is paused partway through it (kit/c/host.h)
    again += kit_host_frame((uint32_t)keys, NULL, NULL);
    if (STOPPED()) stop();
    keys = next;
    if (heard) {
      int count = (int)((played + 1) * 109725 / 100 - played * 109725 / 100), max = dp_sound_render_max();
      played++;
      const float *s = dp_sound_render(count);
      if (STOPPED()) stop();
      for (int i = 0; i < count; i++) {
        float v[2] = { s[i] * 512, s[max + i] * 512 };
        for (int k = 0; k < 2; k++) {
          int n = (int)(v[k] < 0 ? v[k] - 0.5f : v[k] + 0.5f);
          uint8_t b[2] = { (uint8_t)(n & 0xFF), (uint8_t)((n >> 8) & 0xFF) };
          fwrite(b, 1, 2, heard);
        }
      }
    }
    const uint32_t *frame = dp_draw();
    if (STOPPED()) stop();
    // little-endian words, whatever this computer's order
    static uint8_t words[SCREEN_W * SCREEN_H * 4];
    for (int i = 0; i < SCREEN_W * SCREEN_H; i++) {
      words[i * 4] = frame[i] & 0xFF; words[i * 4 + 1] = frame[i] >> 8 & 0xFF;
      words[i * 4 + 2] = frame[i] >> 16 & 0xFF; words[i * 4 + 3] = frame[i] >> 24;
    }
    fwrite(words, 1, sizeof words, out);
#ifdef KIT_MODULE
    if (kept) {
      const uint8_t *slow = kit_module_memory(0x02000000, 0x40000), *fast = kit_module_memory(0x03000000, 0x8000);
      if (!slow || !fast) fail("The game keeps no work memory at the console's addresses", argv[6]);
      fwrite(slow, 1, 0x40000, kept);
      fwrite(fast, 1, 0x8000, kept);
    }
#endif
  }
  fclose(buttons);
  fclose(out);
  if (heard) fclose(heard);
  if (kept) fclose(kept);
  // what the tests read: how often a frame went on after a pause, and how often the save memory was kept
  printf("%lld frames went on after a pause, the save was kept %lu times\n", again, (unsigned long)kit_host_saves());
  // a save that couldn't be kept is said, as nothing a frame shows would say it
  if (kit_host_problem()) stop();
  return 0;
}
