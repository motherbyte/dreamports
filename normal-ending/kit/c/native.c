// A game in C on a console with no kit in C of its own, on a computer, with no browser: it reads the player's copy and a
// list of the buttons held at each frame, runs the game a frame at a time, and writes every frame it draws, the same
// words the page would show. The kit's test (tools/test/c-kit.mjs) checks them.
//
//   game <copy> <buttons> <frames.out> [<start point> [<sound.out> [<lists.out>]]]
//
// <copy> is the player's copy, or, on a console whose games come on discs, their disc: an ISO, a GameCube disc (GCM),
// a BIN, a .cue with its files beside it, a CSO, a ZSO or a CHD.
// <buttons> holds one line a frame, the frame's buttons as a number, a bit each as console.h has them, and on a console
// with a touched screen, where it's touched that frame, its x and y after them, or nothing when it isn't: "1 120 80".
// <frames.out> gets each frame's width and height as two 32-bit numbers, then its width × height words, red in the
// lowest byte. The save memory is kept beside it, in <frames.out>.sav. <start point> is the words the page's address
// would give the game, such as later=500, which kit_start_point reads, or "" for none. With <sound.out>, it also gets
// each frame's sound as the proof tools hear it (proof.js `heard`): the samples a frame's time holds at the console's
// rate, left and right, as 16-bit numbers, 512 for each 1. With <lists.out>, it also gets each frame's draw list
// hash, draw list count, sound list hash and sound list count as four 32-bit little-endian numbers.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "console.h"
#include "host.h"
#include "host-prove.h"
#ifdef KIT_MODULE
#include "host-module.h"
// a game built from its own module stops where WebAssembly would stop it, and the program then says why and ends
#define STOPPED() kit_module_stopped()
#else
#define STOPPED() 0
#endif
#ifdef KIT_DISC
#include "host-disc.h"
#endif

void dp_start(void);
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
uint32_t dp_sound_list(void);
uint32_t dp_sound_list_count(void);
const int16_t *dp_sound_heard(void);
uint32_t dp_sound_heard_count(void);
uint32_t dp_memory_cards_changes(void);
const uint8_t *dp_memory_cards(void);
uint32_t dp_memory_cards_size(void);
uint8_t *dp_console_memory(uint32_t memory, uint32_t address, uint32_t bytes);
#endif

static void fail(const char *what, const char *path) {
  fprintf(stderr, "%s: %s\n", what, path);
  exit(1);
}
// what the host says went wrong (host.h), and the program ends
static void stop(void) {
  fprintf(stderr, "%s\n", kit_host_problem());
  exit(1);
}

// the disc's sectors the game has asked for, from the file, and as the answer to a pause for them (host-disc.h)
#ifdef KIT_DISC
static int sectors(void) { return kit_host_disc_serve(); }
static int answer(void *unused) { return kit_host_disc_answer(unused); }
#else
static int sectors(void) { return 1; }
static int answer(void *unused) { (void)unused; return 1; }
#endif

// little-endian, whatever this computer's order
static void put32(FILE *out, uint32_t v) {
  uint8_t b[4] = { (uint8_t)v, (uint8_t)(v >> 8), (uint8_t)(v >> 16), (uint8_t)(v >> 24) };
  fwrite(b, 1, 4, out);
}
static void put_pixels(FILE *out, const uint32_t *frame, long count) {
  uint8_t chunk[1024 * 4];
  for (long done = 0; done < count;) {
    long now = count - done < 1024 ? count - done : 1024;
    for (long i = 0; i < now; i++) {
      uint32_t v = frame[done + i];
      chunk[i * 4] = (uint8_t)v;
      chunk[i * 4 + 1] = (uint8_t)(v >> 8);
      chunk[i * 4 + 2] = (uint8_t)(v >> 16);
      chunk[i * 4 + 3] = (uint8_t)(v >> 24);
    }
    fwrite(chunk, 4, (size_t)now, out);
    done += now;
  }
}
// JavaScript's Math.floor and Math.round, as proof.js counts and keeps the samples
static long long floor_of(double v) {
  long long n = (long long)v;
  return (double)n > v ? n - 1 : n;
}

static int c_stopped(void) { return STOPPED(); }

static int c_prove_open(const char *path, int *is_disc) {
  int disc = 0;
#ifdef KIT_DISC
  disc = kit_host_disc(path);
  if (disc < 0) return 0;
#endif
  *is_disc = disc;
  if (!disc && !kit_host_copy(path)) return 0;
  return 1;
}

static int c_prove_start(int is_disc) {
  (void)is_disc;
  dp_start();
  if (STOPPED() || !sectors()) return 0;
  return 1;
}

static int c_prove_step(uint32_t buttons, uint32_t next_buttons, int has_next, int touch_x, int touch_y, int touch_down, int is_disc) {
  (void)next_buttons;
  (void)has_next;
  if (touch_down) dp_touch(touch_x, touch_y, 1);
  else dp_touch(0, 0, 0);
  if (STOPPED()) return 0;
  int went = kit_host_frame(buttons, is_disc ? answer : NULL, NULL);
  if (went < 0 || !sectors() || STOPPED()) return 0;
  return 1;
}

static const uint32_t *c_prove_draw(int *width, int *height) {
  const uint32_t *frame = dp_draw();
  if (STOPPED()) return NULL;
  *width = dp_width();
  *height = dp_height();
  return frame;
}

static int c_prove_sound(int count, int16_t *out) {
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

#ifdef KIT_MODULE
static void c_prove_draw_list_meta(uint32_t *hash, uint32_t *count) {
  *hash = dp_draw_list();
  *count = dp_draw_list_count();
}
static const uint8_t *c_prove_draw_list_bytes(uint32_t *size) {
  *size = dp_draw_list_size();
  return dp_draw_list_bytes();
}
static const int16_t *c_prove_sound_list_info(uint32_t *hash, uint32_t *count, uint32_t *pairs) {
  *hash = dp_sound_list();
  *count = dp_sound_list_count();
  *pairs = dp_sound_heard_count();
  return dp_sound_heard();
}
static const uint8_t *c_prove_memory_cards_bytes(uint32_t *size) {
  *size = dp_memory_cards_size();
  return dp_memory_cards();
}
static const uint8_t *c_prove_memory(uint32_t memory, uint32_t address, uint32_t bytes) {
  return dp_console_memory(memory, address, bytes);
}
#endif

int main(int argc, char **argv) {
  if (argc >= 2 && strcmp(argv[1], "--prove") == 0) {
    kit_prove_ops ops = {
      .mix_size = 1,
      .has_video_state = 0,
#ifdef KIT_MODULE
      .has_draw_list = kit_module_has_draw_list(),
      .has_sound_list = kit_module_has_sound_list(),
      .has_memory_cards = kit_module_has_memory_cards(),
      .draw_list_meta = c_prove_draw_list_meta,
      .draw_list_bytes = c_prove_draw_list_bytes,
      .sound_list_info = c_prove_sound_list_info,
      .memory_cards_changes = dp_memory_cards_changes,
      .memory_cards_bytes = c_prove_memory_cards_bytes,
      .console_memory = c_prove_memory,
#else
      .has_draw_list = 0,
      .has_sound_list = 0,
      .has_memory_cards = 0,
#endif
      .open_copy = c_prove_open,
      .start = c_prove_start,
      .step = c_prove_step,
      .draw = c_prove_draw,
      .sound = c_prove_sound,
      .stopped = c_stopped,
    };
    return kit_host_prove(argc - 2, argv + 2, &ops);
  }
  if (argc < 4 || argc > 7) {
    fprintf(stderr, "Usage: %s <copy> <buttons> <frames.out> [<start point> [<sound.out> [<lists.out>]]]\n", argv[0]);
    return 2;
  }
  char save[4096];
  if (snprintf(save, sizeof save, "%s.sav", argv[3]) >= (int)sizeof save || !kit_host_save_at(save)) fail("The path is too long", argv[3]);
  // a disc, on a console whose games come on one, is read as the game asks for it, and anything else is a copy read whole
  int disc = 0;
#ifdef KIT_DISC
  disc = kit_host_disc(argv[1]);
  if (disc < 0) stop();
#endif
  if (!disc && !kit_host_copy(argv[1])) stop();

  FILE *buttons = fopen(argv[2], "r"), *out = fopen(argv[3], "wb");
  if (!buttons) fail("Can't read the buttons", argv[2]);
  if (!out) fail("Can't write the frames", argv[3]);
  kit_host_start_point(argc >= 5 ? argv[4] : "");
  FILE *heard = argc >= 6 ? fopen(argv[5], "wb") : NULL;
  if (argc >= 6 && !heard) fail("Can't write the sound", argv[5]);
  FILE *lists = argc == 7 ? fopen(argv[6], "wb") : NULL;
  if (argc == 7 && !lists) fail("Can't write the lists", argv[6]);
  dp_start();
  if (STOPPED()) stop();
  // what the game asked of its disc as it started, before its first frame, as the page gives it (kit/c/game.js)
  if (!sectors()) stop();
  // the samples a frame holds, as proof.js counts them
  const double step = CONSOLE_SOUND_RATE * ((double)CONSOLE_FRAME_TICKS / CONSOLE_CLOCK);
  long long played = 0;
  unsigned long held;
  long long again = 0;
  char line[256];
  while (fgets(line, sizeof line, buttons)) {
    int x = 0, y = 0, said = sscanf(line, "%lu %d %d", &held, &x, &y);
    if (said < 1) continue;
    // where the touched screen is touched, or that it isn't, said before each frame as the page says it (kit/c/game.js)
    if (said == 3) dp_touch(x, y, 1);
    else dp_touch(0, 0, 0);
    // a game paused partway through its frame has what it waited for at once here: the same frame goes on (host.h)
    // or, with a disc, once its sectors have been read from the file
    int went = kit_host_frame((uint32_t)held, disc ? answer : NULL, NULL);
    if (went < 0 || !sectors() || STOPPED()) stop();
    again += went;
    if (lists) {
#ifdef KIT_MODULE
      uint32_t dl = dp_draw_list(), dlc = dp_draw_list_count(), sl = dp_sound_list(), slc = dp_sound_list_count();
      if (STOPPED()) stop();
      put32(lists, dl);
      put32(lists, dlc);
      put32(lists, sl);
      put32(lists, slc);
#else
      for (int i = 0; i < 4; i++) put32(lists, 0);
#endif
    }
    if (heard) {
      int count = (int)(floor_of((double)(played + 1) * step) - floor_of((double)played * step)), max = dp_sound_render_max();
      played++;
      for (int done = 0; done < count;) {
        int now = count - done < max ? count - done : max;
        const float *s = dp_sound_render(now);
        if (STOPPED()) stop();
        for (int i = 0; i < now; i++) {
          for (int side = 0; side < 2; side++) {
            int n = (int)floor_of((double)s[side * max + i] * 512 + 0.5);
            uint8_t b[2] = { (uint8_t)(n & 0xFF), (uint8_t)((n >> 8) & 0xFF) };
            fwrite(b, 1, 2, heard);
          }
        }
        done += now;
      }
    }
    const uint32_t *frame = dp_draw();
    if (STOPPED()) stop();
    int width = dp_width(), height = dp_height();
    put32(out, (uint32_t)width);
    put32(out, (uint32_t)height);
    put_pixels(out, frame, (long)width * height);
  }
  fclose(buttons);
  fclose(out);
  if (heard) fclose(heard);
  if (lists) fclose(lists);
  // what the tests read: how often a frame went on after a pause, and how often the save memory was kept
  printf("%lld frames went on after a pause, the save was kept %lu times\n", again, (unsigned long)kit_host_saves());
  // a save that couldn't be kept is said, as nothing a frame shows would say it
  if (kit_host_problem()) stop();
  return 0;
}
