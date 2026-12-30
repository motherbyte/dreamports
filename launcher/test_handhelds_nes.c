/*
 * Desktop end-to-end tests for PS Vita, PSP, and Nintendo 3DS per-game NES builds:
 * exercises a small NES C program on the NES kit, iNES copy SHA-1 checks and setup
 * words, neutral button mapping, 256x240 scaling on all three hosts, 48 kHz NES sound
 * resampled to each device's rate, battery saves, and the menu chord.
 *
 * SPDX-License-Identifier: MIT
 */

#include "nes.h"
#include "host.h"
#include "disc_hash.h"
#include "handhelds/handheld_core.h"
#include "handhelds/mock_sdk/dp_mock_handheld.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <direct.h>
#define test_mkdir(p) _mkdir(p)
#else
#include <sys/stat.h>
#define test_mkdir(p) mkdir((p), 0755)
#endif

int dp_handheld_main_vita(const dp_module_info *info, void (*extra_set)(uint32_t, int32_t));
int dp_handheld_main_psp(const dp_module_info *info, void (*extra_set)(uint32_t, int32_t));
int dp_handheld_main_3ds(const dp_module_info *info, void (*extra_set)(uint32_t, int32_t));

/* ---------------- Test NES C game: backdrop colours, battery save and a steady 440 Hz pulse ---------------- */

enum {
  COL_DEFAULT = 0x12,
  COL_A = 0x2A,
  COL_B = 0x16,
  COL_SELECT = 0x2C,
  COL_START = 0x30,
  COL_UP = 0x11,
  COL_DOWN = 0x13,
  COL_LEFT = 0x21,
  COL_RIGHT = 0x24
};

/* The kit's palette values for those indices (kit/nes/c/ppu.c, COLOURS). */
#define COLOUR_DEFAULT 0x74E4u
#define COLOUR_A 0x2769u
#define COLOUR_B 0x00BBu
#define COLOUR_SELECT 0x6FA0u
#define COLOUR_START 0x7FFFu
#define COLOUR_UP 0x75C0u
#define COLOUR_DOWN 0x7810u
#define COLOUR_LEFT 0x7EE7u
#define COLOUR_RIGHT 0x7DFEu

static int g_game_frames;
static uint32_t g_last_buttons;

static void set_address(uint16_t address) {
  nes_write(0x2006, (uint8_t)(address >> 8));
  nes_write(0x2006, (uint8_t)address);
}

static void set_backdrop(uint8_t colour) {
  set_address(0x3F00);
  nes_write(0x2007, colour);
}

static void setup_hardware(void) {
  nes_write(0x2000, 0);
  nes_write(0x2001, 0);
  nes_write(0x4015, 0x01);  /* pulse 1 */
  nes_write(0x4000, 0xBF);  /* duty 2, halt, constant volume 15 */
  nes_write(0x4001, 0x08);  /* sweep off */
  nes_write(0x4002, 253);   /* 1789773 / (16 * (253 + 1)) = 440 Hz */
  nes_write(0x4003, 0);
}

void game_start(void) {
  g_game_frames = 0;
  g_last_buttons = 0;
}

void game_step(uint32_t buttons) {
  g_last_buttons = buttons;
  g_game_frames++;
  if (g_game_frames == 1) setup_hardware();

  uint8_t colour = COL_DEFAULT;
  if (buttons & BUTTON_A) colour = COL_A;
  else if (buttons & BUTTON_B) colour = COL_B;
  else if (buttons & BUTTON_SELECT) colour = COL_SELECT;
  else if (buttons & BUTTON_START) colour = COL_START;
  else if (buttons & BUTTON_UP) colour = COL_UP;
  else if (buttons & BUTTON_DOWN) colour = COL_DOWN;
  else if (buttons & BUTTON_LEFT) colour = COL_LEFT;
  else if (buttons & BUTTON_RIGHT) colour = COL_RIGHT;
  set_backdrop(colour);

  if (g_game_frames == 2) {
    nes_wram[0] = 1;
    nes_wram[1] = 0x42;
    nes_wram_write();
  }
  if (g_game_frames == 4) {
    nes_wram[0] = 0x77;
    nes_wram_write();
  }
}

static const char *TEST_BTNS[] = { "A", "B", "SELECT", "START", "UP", "DOWN", "LEFT", "RIGHT" };

static char g_good_sha1[41];

static dp_copy_version TEST_VERSIONS[1] = {{
  "usa", g_good_sha1, "Test NES (USA)", "", 0ULL
}};

static const dp_copy_slot TEST_SLOTS[1] = {{
  "main", NULL, DP_COPY_CARTRIDGE, 1, ".nes", 8u * 1024u * 1024u, TEST_VERSIONS, 1u
}};

static const dp_module_info TEST_INFO = {
  "test-hh-nes", "Test Handheld NES", "nes", "NES", "direct",
  256, 240, 89342u, 5369318u, 48000.0, 0, 0,
  TEST_BTNS, 8u,
  TEST_SLOTS, 1u,
  NULL, 0u,
  NULL, 0u
};

/* Host keys, as the mock SDK defines them (with the same numbers as the real SDKs). */
#define PAD_CROSS 0x00004000u
#define PAD_CIRCLE 0x00002000u
#define PAD_SQUARE 0x00008000u
#define PAD_TRIANGLE 0x00001000u
#define PAD_SELECT 0x00000001u
#define PAD_START 0x00000008u
#define PAD_UP 0x00000010u
#define PAD_RIGHT 0x00000020u
#define PAD_DOWN 0x00000040u
#define PAD_LEFT 0x00000080u
#define PAD_L 0x00000100u
#define PAD_R 0x00000200u

#define CTR_A (1u << 0)
#define CTR_B (1u << 1)
#define CTR_SELECT (1u << 2)
#define CTR_START (1u << 3)
#define CTR_DRIGHT (1u << 4)
#define CTR_DLEFT (1u << 5)
#define CTR_DUP (1u << 6)
#define CTR_DDOWN (1u << 7)
#define CTR_R (1u << 8)
#define CTR_L (1u << 9)
#define CTR_X (1u << 10)
#define CTR_Y (1u << 11)

static void write_bytes_file(const char *path, const uint8_t *data, size_t len) {
  FILE *f = fopen(path, "wb");
  assert(f != NULL);
  assert(fwrite(data, 1u, len, f) == len);
  fclose(f);
}

static uint32_t rgba_of(uint16_t c) {
  uint32_t r = c & 31u, g = (c >> 5) & 31u, b = (c >> 10) & 31u;
  return 0xFF000000u | ((b << 3 | b >> 2) << 16) | ((g << 3 | g >> 2) << 8) | (r << 3 | r >> 2);
}

typedef enum { RUN_VITA, RUN_PSP, RUN_3DS } run_target;

static void run_host(run_target target, const char *dir, uint32_t held, int frames, uint8_t lx, uint8_t ly,
                     int16_t cdx, int16_t cdy) {
  dp_mock_hh_reset(frames);
  dp_mock_hh_state *mk = dp_mock_hh_get();
  mk->data_dir_override = dir;
  mk->seq_len = frames;
  for (int i = 0; i < frames; i++) {
    mk->held_buttons_sequence[i] = held;
    mk->lx_sequence[i] = lx;
    mk->ly_sequence[i] = ly;
    mk->circle_dx_sequence[i] = cdx;
    mk->circle_dy_sequence[i] = cdy;
  }
  int rc;
  if (target == RUN_VITA) rc = dp_handheld_main_vita(&TEST_INFO, NULL);
  else if (target == RUN_PSP) rc = dp_handheld_main_psp(&TEST_INFO, NULL);
  else rc = dp_handheld_main_3ds(&TEST_INFO, NULL);
  assert(rc == 0);
}

static uint32_t vita_centre(const dp_mock_hh_state *mk) {
  assert(mk->last_fb_w == 960 && mk->last_fb_h == 544 && mk->last_fb_pitch == 960);
  return mk->last_fb_rgba[(544 / 2) * 960 + (960 / 2)];
}

static uint32_t psp_centre(const dp_mock_hh_state *mk) {
  assert(mk->last_fb_w == 480 && mk->last_fb_h == 272 && mk->last_fb_pitch == 512);
  return mk->last_fb_rgba[(272 / 2) * 512 + (480 / 2)];
}

static uint32_t ctr_centre(const dp_mock_hh_state *mk) {
  size_t off = (200u * 240u + (239u - 120u)) * 3u;
  uint8_t b = mk->top_bgr8[off + 0u], g = mk->top_bgr8[off + 1u], r = mk->top_bgr8[off + 2u];
  return 0xFF000000u | ((uint32_t)r) | ((uint32_t)g << 8) | ((uint32_t)b << 16);
}

static void check_3ds_pixel(const dp_mock_hh_state *mk, int x, int y, uint32_t rgba) {
  size_t off = ((size_t)x * 240u + (size_t)(239 - y)) * 3u;
  uint8_t b = (uint8_t)((rgba >> 16) & 0xFFu);
  uint8_t g = (uint8_t)((rgba >> 8) & 0xFFu);
  uint8_t r = (uint8_t)(rgba & 0xFFu);
  assert(mk->top_bgr8[off] == b && mk->top_bgr8[off + 1u] == g && mk->top_bgr8[off + 2u] == r);
}

static void check_scaled_frame(run_target target, const dp_mock_hh_state *mk, uint32_t colour) {
  if (target == RUN_VITA) {
    /* 3x integer fit is capped at 2x by 544 height: 512x480 centred at (224,32). */
    assert(mk->last_fb_rgba[32 * 960 + 224] == colour);
    assert(mk->last_fb_rgba[32 * 960 + 223] == 0xFF000000u);
    assert(mk->last_fb_rgba[511 * 960 + 735] == colour);
    assert(mk->last_fb_rgba[511 * 960 + 736] == 0xFF000000u);
  } else if (target == RUN_PSP) {
    /* Integer 1x is 256x240 centred at (112,16) in 480x272. */
    assert(mk->last_fb_rgba[16 * 512 + 112] == colour);
    assert(mk->last_fb_rgba[16 * 512 + 111] == 0xFF000000u);
    assert(mk->last_fb_rgba[255 * 512 + 367] == colour);
    assert(mk->last_fb_rgba[255 * 512 + 368] == 0xFF000000u);
  } else {
    /* 256x240 is centred at x=72 on the 400x240 top screen. */
    check_3ds_pixel(mk, 72, 0, colour);
    check_3ds_pixel(mk, 71, 0, 0xFF000000u);
    check_3ds_pixel(mk, 327, 239, colour);
    check_3ds_pixel(mk, 328, 239, 0xFF000000u);
  }
}

static void check_audio(const dp_mock_hh_state *mk, int expected_rate) {
  assert(abs(mk->audio_rate - expected_rate) <= 2);
  double expected = (double)mk->audio_rate * 60.0 * 89342.0 / 5369318.0;
  assert((double)mk->audio_frames >= expected * 0.9 && (double)mk->audio_frames <= expected * 1.05);
  const int16_t *a = mk->audio_samples;
  size_t n = mk->audio_frames;
  int peak = 0;
  for (size_t i = 0; i < n * 2u; i++) {
    int v = a[i] < 0 ? -a[i] : a[i];
    if (v > peak) peak = v;
  }
  assert(peak > 1500);
  size_t lo = n / 4u, hi = n * 3u / 4u;
  double mean = 0.0;
  for (size_t i = lo; i < hi; i++) mean += a[i * 2u];
  mean /= (double)(hi - lo);
  int crossings = 0, last = 0;
  int thresh = peak / 10;
  for (size_t i = lo; i < hi; i++) {
    int v = (int)a[i * 2u] - (int)mean;
    int sign = v > thresh ? 1 : v < -thresh ? -1 : 0;
    if (sign && last && sign != last) crossings++;
    if (sign) last = sign;
  }
  double hz = (double)crossings * 0.5 * (double)mk->audio_rate / (double)(hi - lo);
  assert(hz > 400.0 && hz < 480.0);
}

static void check_save_file(const char *dir) {
  char path[1024];
  snprintf(path, sizeof path, "%s/test-hh-nes.sav", dir);
  FILE *f = fopen(path, "rb");
  assert(f != NULL);
  uint8_t bytes[4] = { 0 };
  assert(fread(bytes, 1u, 4u, f) == 4u);
  fclose(f);
  assert(bytes[0] == 0x77u && bytes[1] == 0x42u && bytes[2] == 0xFFu);
}

int main(int argc, char **argv) {
  assert(argc >= 2);
  const char *work_dir = argv[1];
  test_mkdir(work_dir);

  /* A synthetic iNES copy: 16-byte header with battery, 1 PRG bank and 1 CHR bank, then its data. */
  enum { ROM_SIZE = 16 + 0x4000 + 0x2000 };
  uint8_t *rom = (uint8_t *)calloc(1u, ROM_SIZE);
  assert(rom != NULL);
  rom[0] = 'N'; rom[1] = 'E'; rom[2] = 'S'; rom[3] = 0x1A;
  rom[4] = 1;
  rom[5] = 1;
  rom[6] = 0x02;  /* horizontal mirroring, battery-backed work memory */
  for (size_t i = 16; i < ROM_SIZE; i++) rom[i] = (uint8_t)((i * 7u + 3u) & 0xFFu);

  char dir_empty[512], dir_bad[512], dir_vita[512], dir_psp[512], dir_3ds[512];
  snprintf(dir_empty, sizeof dir_empty, "%s/empty", work_dir);
  snprintf(dir_bad, sizeof dir_bad, "%s/bad", work_dir);
  snprintf(dir_vita, sizeof dir_vita, "%s/vita", work_dir);
  snprintf(dir_psp, sizeof dir_psp, "%s/psp", work_dir);
  snprintf(dir_3ds, sizeof dir_3ds, "%s/3ds", work_dir);
  test_mkdir(dir_empty);
  test_mkdir(dir_bad);
  test_mkdir(dir_vita);
  test_mkdir(dir_psp);
  test_mkdir(dir_3ds);

  char rom_path[1024];
  snprintf(rom_path, sizeof rom_path, "%s/test-hh-nes.nes", dir_vita);
  write_bytes_file(rom_path, rom, ROM_SIZE);
  dp_hash_result hr;
  char herr[128];
  assert(dp_hash_file_image(rom_path, 0, 8u * 1024u * 1024u, &hr, herr, sizeof herr) == 1);
  snprintf(g_good_sha1, sizeof g_good_sha1, "%s", hr.sha1);

  char psp_rom[1024], ctr_rom[1024], bad_rom[1024], wrong_ext[1024];
  snprintf(psp_rom, sizeof psp_rom, "%s/rom.nes", dir_psp);
  snprintf(ctr_rom, sizeof ctr_rom, "%s/game.nes", dir_3ds);
  snprintf(bad_rom, sizeof bad_rom, "%s/test-hh-nes.nes", dir_bad);
  snprintf(wrong_ext, sizeof wrong_ext, "%s/test-hh-nes.gba", dir_empty);
  write_bytes_file(psp_rom, rom, ROM_SIZE);
  write_bytes_file(ctr_rom, rom, ROM_SIZE);
  write_bytes_file(wrong_ext, rom, ROM_SIZE);
  rom[20] ^= 0xFFu;
  write_bytes_file(bad_rom, rom, ROM_SIZE);
  rom[20] ^= 0xFFu;

  /* 1. Missing copy renders the setup screen with NES/.nes words, ignoring a .gba file. */
  dp_handheld_config mcfg;
  memset(&mcfg, 0, sizeof mcfg);
  mcfg.info = &TEST_INFO;
  mcfg.target = DP_HH_VITA;
  mcfg.data_dir = dir_empty;
  mcfg.display_folder = "ux0:data/dreamports/test-hh-nes";
  mcfg.audio_rate = 48000;
  dp_handheld_state *empty_hh = dp_handheld_create(&mcfg);
  assert(empty_hh != NULL);
  assert(dp_handheld_get_phase(empty_hh) == DP_HH_PHASE_SETUP);
  assert(strstr(dp_handheld_status_text(empty_hh), ".nes") != NULL);
  assert(strstr(dp_handheld_status_text(empty_hh), ".gba") == NULL);
  int uw = 0, uh = 0;
  const uint32_t *uimg = dp_handheld_video_rgba(empty_hh, &uw, &uh);
  assert(uimg != NULL && uw == 240 && uh == 160);
  uint32_t first = uimg[0];
  int varied = 0;
  for (int i = 1; i < uw * uh; i++) if (uimg[i] != first) { varied = 1; break; }
  assert(varied);
  dp_handheld_destroy(empty_hh);

  /* 2. Bad SHA-1 refuses the copy cleanly. */
  mcfg.data_dir = dir_bad;
  dp_handheld_state *bad_hh = dp_handheld_create(&mcfg);
  assert(bad_hh != NULL);
  assert(dp_handheld_get_phase(bad_hh) == DP_HH_PHASE_SETUP);
  assert(strstr(dp_handheld_status_text(bad_hh), "SHA-1") != NULL);
  dp_handheld_destroy(bad_hh);

  /* 3. PS Vita host: 60 frames, A held -> green, 3x integer 256x240 fit, save, resampled sound at 48 kHz. */
  run_host(RUN_VITA, dir_vita, PAD_CROSS, 60, 128, 128, 0, 0);
  dp_mock_hh_state *mk = dp_mock_hh_get();
  assert(mk->frames_rendered == 60);
  assert(vita_centre(mk) == rgba_of(COLOUR_A));
  check_scaled_frame(RUN_VITA, mk, rgba_of(COLOUR_A));
  check_audio(mk, 48000);
  check_save_file(dir_vita);

  /* 4. PSP host: B held -> red, integer 1x 256x240 centred in 480x272, sound resampled to 44.1 kHz. */
  run_host(RUN_PSP, dir_psp, PAD_CIRCLE, 60, 128, 128, 0, 0);
  mk = dp_mock_hh_get();
  assert(mk->frames_rendered == 60);
  assert(mk->psp_clock_mhz == 333);
  assert(psp_centre(mk) == rgba_of(COLOUR_B));
  check_scaled_frame(RUN_PSP, mk, rgba_of(COLOUR_B));
  check_audio(mk, 44100);
  check_save_file(dir_psp);

  /* 5. Nintendo 3DS host: Start held -> white, 256x240 top screen, sound resampled to 32,768 Hz. */
  run_host(RUN_3DS, dir_3ds, CTR_START, 60, 128, 128, 0, 0);
  mk = dp_mock_hh_get();
  assert(mk->frames_rendered == 60);
  assert(ctr_centre(mk) == rgba_of(COLOUR_START));
  check_scaled_frame(RUN_3DS, mk, rgba_of(COLOUR_START));
  check_audio(mk, 32768);
  check_save_file(dir_3ds);

  /* 6. Neutral button mapping on every host: buttons, shoulders ignored, d-pad/stick, and the menu chord. */
  struct { run_target target; uint32_t held; uint16_t colour; } cases[] = {
    { RUN_VITA, PAD_CROSS, COLOUR_A }, { RUN_VITA, PAD_TRIANGLE, COLOUR_A },
    { RUN_VITA, PAD_CIRCLE, COLOUR_B }, { RUN_VITA, PAD_SQUARE, COLOUR_B },
    { RUN_VITA, PAD_SELECT, COLOUR_SELECT }, { RUN_VITA, PAD_START, COLOUR_START },
    { RUN_VITA, PAD_UP, COLOUR_UP }, { RUN_VITA, PAD_DOWN, COLOUR_DOWN },
    { RUN_VITA, PAD_LEFT, COLOUR_LEFT }, { RUN_VITA, PAD_RIGHT, COLOUR_RIGHT },
    { RUN_VITA, PAD_L | PAD_R, COLOUR_DEFAULT },
    { RUN_PSP, PAD_SQUARE, COLOUR_B }, { RUN_PSP, PAD_CROSS, COLOUR_A },
    { RUN_PSP, PAD_L | PAD_R, COLOUR_DEFAULT },
    { RUN_3DS, CTR_A, COLOUR_A }, { RUN_3DS, CTR_X, COLOUR_A },
    { RUN_3DS, CTR_B, COLOUR_B }, { RUN_3DS, CTR_Y, COLOUR_B },
    { RUN_3DS, CTR_SELECT, COLOUR_SELECT }, { RUN_3DS, CTR_DUP, COLOUR_UP },
    { RUN_3DS, CTR_L | CTR_R, COLOUR_DEFAULT },
  };
  for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
    const char *dir = cases[i].target == RUN_VITA ? dir_vita : cases[i].target == RUN_PSP ? dir_psp : dir_3ds;
    run_host(cases[i].target, dir, cases[i].held, 6, 128, 128, 0, 0);
    mk = dp_mock_hh_get();
    uint32_t got = cases[i].target == RUN_VITA ? vita_centre(mk)
      : cases[i].target == RUN_PSP ? psp_centre(mk) : ctr_centre(mk);
    assert(got == rgba_of(cases[i].colour));
  }
  /* Analog sticks act as the d-pad. */
  run_host(RUN_VITA, dir_vita, 0, 6, 200, 128, 0, 0);
  assert(vita_centre(dp_mock_hh_get()) == rgba_of(COLOUR_RIGHT));
  run_host(RUN_PSP, dir_psp, 0, 6, 128, 40, 0, 0);
  assert(psp_centre(dp_mock_hh_get()) == rgba_of(COLOUR_UP));
  run_host(RUN_3DS, dir_3ds, 0, 6, 128, 128, -80, 0);
  assert(ctr_centre(dp_mock_hh_get()) == rgba_of(COLOUR_LEFT));

  /* 7. Menu chord pauses a running game, then resumes it. */
  mcfg.data_dir = dir_vita;
  dp_handheld_state *chord_hh = dp_handheld_create(&mcfg);
  assert(chord_hh != NULL);
  assert(dp_handheld_get_phase(chord_hh) == DP_HH_PHASE_PLAY);
  dp_handheld_input hin;
  memset(&hin, 0, sizeof hin);
  assert(dp_handheld_step(chord_hh, &hin) == 1);
  hin.menu_chord = 1;
  assert(dp_handheld_step(chord_hh, &hin) == 1);
  assert(dp_handheld_get_phase(chord_hh) == DP_HH_PHASE_PAUSE);
  hin.menu_chord = 0;
  assert(dp_handheld_step(chord_hh, &hin) == 1);
  hin.menu_chord = 1;
  assert(dp_handheld_step(chord_hh, &hin) == 1);
  assert(dp_handheld_get_phase(chord_hh) == DP_HH_PHASE_PLAY);
  dp_handheld_destroy(chord_hh);

  dp_mock_hh_reset(0);
  free(rom);
  printf("handheld NES tests passed\n");
  return 0;
}
