/*
 * Standalone unit tests for launcher/viewer.c, launcher/viewer_ui.c, and bounded
 * copy reads in launcher/disc_hash.c. Zero SDL3 dependencies; MIT licensed.
 *
 * SPDX-License-Identifier: MIT
 */

#include "viewer.h"
#include "viewer_ui.h"

#include <dirent.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void fail_msg(const char *msg) {
  fprintf(stderr, "FAIL: %s\n", msg);
  exit(1);
}

#define CHECK(cond, msg) do { if (!(cond)) fail_msg(msg); } while (0)

static void write_bytes_file(const char *path, const uint8_t *data, size_t size) {
  FILE *f = fopen(path, "wb");
  CHECK(f != NULL, "fopen write failed");
  CHECK(fwrite(data, 1u, size, f) == size, "fwrite failed");
  fclose(f);
}

static int count_dir_entries(const char *dir) {
  DIR *d = opendir(dir);
  CHECK(d != NULL, "opendir failed");
  int n = 0;
  struct dirent *e;
  while ((e = readdir(d)) != NULL) {
    if (strcmp(e->d_name, ".") == 0 || strcmp(e->d_name, "..") == 0) continue;
    n++;
  }
  closedir(d);
  return n;
}

static uint32_t checksum_pixels(const uint32_t *px, int w, int h) {
  uint32_t hash = 2166136261u;
  size_t count = (size_t)w * (size_t)h;
  for (size_t i = 0u; i < count; i++) {
    hash ^= px[i];
    hash *= 16777619u;
  }
  return hash;
}

static int has_fact(const dp_viewer_doc *doc, const char *label_sub, const char *val_sub) {
  for (uint32_t i = 0u; i < doc->fact_count; i++) {
    if (strstr(doc->facts[i].label, label_sub) &&
        (!val_sub || strstr(doc->facts[i].value, val_sub))) {
      return 1;
    }
  }
  return 0;
}

static const dp_asset_fact MOD_FACTS[] = {
  { "Port note", "Custom test note" }
};
static uint32_t MOD_PIX[16 * 16];
static const dp_asset_picture MOD_PICS[] = {
  { "Module Banner", MOD_PIX, 16, 16 }
};
static float MOD_SND_L[256];
static dp_asset_sound MOD_SNDS[1];
static dp_asset_bundle MOD_BUNDLE;

static const dp_asset_bundle *test_module_assets(const char *copy_path) {
  (void)copy_path;
  for (int i = 0; i < 16 * 16; i++) MOD_PIX[i] = 0xFF112233u + (uint32_t)i;
  for (int i = 0; i < 256; i++) MOD_SND_L[i] = sinf((float)i * 0.25f) * 0.5f;
  MOD_SNDS[0].title = "Module Chime";
  MOD_SNDS[0].left = MOD_SND_L;
  MOD_SNDS[0].right = MOD_SND_L;
  MOD_SNDS[0].sample_count = 256u;
  MOD_SNDS[0].sample_rate = 22050u;

  MOD_BUNDLE.struct_size = sizeof(MOD_BUNDLE);
  MOD_BUNDLE.facts = MOD_FACTS;
  MOD_BUNDLE.fact_count = 1u;
  MOD_BUNDLE.pictures = MOD_PICS;
  MOD_BUNDLE.picture_count = 1u;
  MOD_BUNDLE.sounds = MOD_SNDS;
  MOD_BUNDLE.sound_count = 1u;
  return &MOD_BUNDLE;
}

static void test_gba_and_sheets(const char *dir) {
  char path[512];
  snprintf(path, sizeof path, "%s/test.gba", dir);

  size_t sz = 0x10000u;
  uint8_t *rom = (uint8_t *)calloc(1u, sz);
  CHECK(rom != NULL, "alloc gba");
  rom[0] = 0x2Eu; rom[1] = 0x00u; rom[2] = 0x00u; rom[3] = 0xEAu;
  memcpy(rom + 0xA0u, "TESTGBA\0\0\0\0\0", 12u);
  memcpy(rom + 0xACu, "ATSE", 4u);
  memcpy(rom + 0xB0u, "01", 2u);
  rom[0xB2u] = 0x96u;
  rom[0xBCu] = 0x02u;
  int sum = 0;
  for (size_t i = 0xA0u; i <= 0xBCu; i++) sum -= rom[i];
  rom[0xBDu] = (uint8_t)((sum - 0x19) & 0xFF);

  /* Place a recognizable BGR555 palette and 4bpp tiles later in ROM. */
  for (int i = 0; i < 16; i++) {
    uint16_t col = (uint16_t)(((i * 2) & 31) | (((31 - i) & 31) << 5) | (((i + 5) & 31) << 10));
    rom[0x2000u + (size_t)i * 2u] = (uint8_t)(col & 0xFFu);
    rom[0x2000u + (size_t)i * 2u + 1u] = (uint8_t)(col >> 8);
  }
  for (size_t i = 0x400u; i < 0x1800u; i++) rom[i] = (uint8_t)((i * 37u) ^ 0x5Au);
  write_bytes_file(path, rom, sz);
  free(rom);

  dp_viewer_doc *doc = (dp_viewer_doc *)calloc(1u, sizeof *doc);
  CHECK(doc != NULL, "alloc doc");
  char err[256] = "";
  int before = count_dir_entries(dir);
  int ok = dp_viewer_load_file(doc, "gba", "Test GBA", "Main GBA", path, "abcd1234", "USA", 0, test_module_assets, err, sizeof err);
  CHECK(ok == 1, "gba load ok");
  CHECK(doc->has_copy == 1, "gba has_copy");
  CHECK(has_fact(doc, "Format", "rom"), "gba format fact");
  CHECK(has_fact(doc, "Internal title", "TESTGBA"), "gba title fact");
  CHECK(has_fact(doc, "Game code", "ATSE"), "gba code fact");
  CHECK(has_fact(doc, "Port note", "Custom test note"), "module fact merged");
  CHECK(doc->picture_count >= 2u, "module banner + tile sheet");
  CHECK(doc->sound_count >= 1u && strcmp(doc->sounds[0].title, "Module Chime") == 0, "module sound merged");

  uint32_t sheet_idx = doc->sheet_pic_index;
  CHECK(doc->pictures[sheet_idx].width == 128 && doc->pictures[sheet_idx].height == 128, "sheet 128x128");
  uint32_t h0 = checksum_pixels(doc->pictures[sheet_idx].pixels, 128, 128);
  CHECK(dp_viewer_update_sheet(doc, 2, 1, 1) == 1, "update sheet 8bpp page 1");
  uint32_t h1 = checksum_pixels(doc->pictures[sheet_idx].pixels, 128, 128);
  CHECK(h0 != h1, "changing palette/bpp/page changes tile sheet pixels");
  int after = count_dir_entries(dir);
  CHECK(before == after, "gba viewer wrote zero files to disk");

  dp_viewer_free(doc);
  free(doc);
}

static void test_nes_gb_snes_n64(const char *dir) {
  dp_viewer_doc *doc = (dp_viewer_doc *)calloc(1u, sizeof *doc);
  CHECK(doc != NULL, "alloc doc");
  char path[512];
  char err[256] = "";

  /* NES (iNES + CHR 2bpp) */
  snprintf(path, sizeof path, "%s/test.nes", dir);
  size_t nes_sz = 16u + 32768u + 8192u;
  uint8_t *nes = (uint8_t *)calloc(1u, nes_sz);
  CHECK(nes != NULL, "alloc nes");
  memcpy(nes, "NES\x1a", 4u);
  nes[4] = 2u; nes[5] = 1u; nes[6] = 0x11u; /* Mapper 1, vertical mirroring */
  for (size_t i = 16u + 32768u; i < nes_sz; i++) nes[i] = (uint8_t)(i & 0xFFu);
  write_bytes_file(path, nes, nes_sz);
  free(nes);
  CHECK(dp_viewer_load_file(doc, "nes", "Test NES", "NES Cart", path, NULL, NULL, 0, NULL, err, sizeof err) == 1, "nes load");
  CHECK(has_fact(doc, "PRG-ROM", "32 KiB"), "nes prg");
  CHECK(has_fact(doc, "CHR-ROM", "8 KiB"), "nes chr");
  CHECK(doc->picture_count >= 1u, "nes sheet");
  dp_viewer_free(doc);

  /* Game Boy / CGB */
  snprintf(path, sizeof path, "%s/test.gbc", dir);
  uint8_t *gb = (uint8_t *)calloc(1u, 32768u);
  CHECK(gb != NULL, "alloc gb");
  static const uint8_t nlogo[8] = { 0xCE, 0xED, 0x66, 0x66, 0xCC, 0x0D, 0x00, 0x0B };
  memcpy(gb + 0x104u, nlogo, 8u);
  memcpy(gb + 0x134u, "TESTGBC", 7u);
  gb[0x143u] = 0x80u;
  gb[0x147u] = 0x1Bu; /* MBC5+RAM+BAT */
  gb[0x148u] = 0x01u; /* 64 KiB tag */
  for (size_t i = 0x200u; i < 0x1200u; i++) gb[i] = (uint8_t)(i ^ 0xA5u);
  write_bytes_file(path, gb, 32768u);
  free(gb);
  CHECK(dp_viewer_load_file(doc, "gb", "Test GBC", "GB Cart", path, NULL, NULL, 0, NULL, err, sizeof err) == 1, "gb load");
  CHECK(has_fact(doc, "Internal title", "TESTGBC"), "gb title");
  CHECK(has_fact(doc, "System", "DMG + GBC"), "gb cgb");
  CHECK(doc->picture_count >= 1u, "gb sheet");
  dp_viewer_free(doc);

  /* SNES LoROM + BRR sample block */
  snprintf(path, sizeof path, "%s/test.sfc", dir);
  size_t snes_sz = 0x10000u;
  uint8_t *snes = (uint8_t *)calloc(1u, snes_sz);
  CHECK(snes != NULL, "alloc snes");
  memcpy(snes + 0x7FC0u, "TESTSNES             ", 21u);
  snes[0x7FD5u] = 0x20u; /* LoROM */
  snes[0x7FD7u] = 0x06u; /* 64 KiB */
  snes[0x7FDCu] = 0xAAu; snes[0x7FDDu] = 0x55u;
  snes[0x7FDEu] = 0x55u; snes[0x7FDFu] = 0xAAu; /* complement + checksum == 0xFFFF */
  /* Add a valid BRR sequence of 10x9-byte blocks ending with end bit at 0x8000. */
  for (int b = 0; b < 10; b++) {
    uint8_t *blk = snes + 0x8000u + (size_t)b * 9u;
    blk[0] = (uint8_t)((4u << 4) | (b == 9 ? 0x01u : 0x00u));
    for (int k = 1; k < 9; k++) blk[k] = (uint8_t)(0x25u + b * 11 + k);
  }
  write_bytes_file(path, snes, snes_sz);
  free(snes);
  CHECK(dp_viewer_load_file(doc, "snes", "Test SNES", "SNES Cart", path, NULL, NULL, 0, NULL, err, sizeof err) == 1, "snes load");
  CHECK(has_fact(doc, "Internal title", "TESTSNES"), "snes title");
  CHECK(has_fact(doc, "Mapping", "LoROM"), "snes lorom");
  CHECK(doc->sound_count >= 1u && doc->sounds[0].sample_count >= 128u, "snes brr audio clip decoded");
  dp_viewer_free(doc);

  /* N64 .z64 */
  snprintf(path, sizeof path, "%s/test.z64", dir);
  uint8_t *n64 = (uint8_t *)calloc(1u, 4096u);
  CHECK(n64 != NULL, "alloc n64");
  n64[0] = 0x80u; n64[1] = 0x37u; n64[2] = 0x12u; n64[3] = 0x40u;
  memcpy(n64 + 0x20u, "TESTN64             ", 20u);
  memcpy(n64 + 0x3Bu, "NSME", 4u);
  write_bytes_file(path, n64, 4096u);
  free(n64);
  CHECK(dp_viewer_load_file(doc, "n64", "Test N64", "N64 Cart", path, NULL, NULL, 0, NULL, err, sizeof err) == 1, "n64 load");
  CHECK(has_fact(doc, "Byte order", ".z64 (big-endian)"), "n64 z64");
  CHECK(has_fact(doc, "Internal title", "TESTN64"), "n64 title");
  dp_viewer_free(doc);
  free(doc);
}

static void iso_write_dir_entry(uint8_t *sec, size_t *off, uint32_t lba, uint32_t size, uint8_t flags, const char *name) {
  uint8_t nlen = (uint8_t)strlen(name);
  uint8_t rec_len = (uint8_t)(33u + nlen + ((nlen % 2u == 0u) ? 1u : 0u));
  uint8_t *r = sec + *off;
  r[0] = rec_len;
  r[2] = (uint8_t)(lba & 0xFFu); r[3] = (uint8_t)((lba >> 8) & 0xFFu);
  r[4] = (uint8_t)((lba >> 16) & 0xFFu); r[5] = (uint8_t)(lba >> 24);
  r[10] = (uint8_t)(size & 0xFFu); r[11] = (uint8_t)((size >> 8) & 0xFFu);
  r[12] = (uint8_t)((size >> 16) & 0xFFu); r[13] = (uint8_t)(size >> 24);
  r[25] = flags;
  r[32] = nlen;
  memcpy(r + 33, name, nlen);
  *off += rec_len;
}

static void test_iso_tim_vag(const char *dir) {
  char path[512];
  snprintf(path, sizeof path, "%s/test_ps1.iso", dir);

  /* 32 sectors * 2048 = 64 KiB ISO-9660 image */
  uint32_t total_secs = 32u;
  uint8_t *iso = (uint8_t *)calloc(total_secs, 2048u);
  CHECK(iso != NULL, "alloc iso");

  /* Sector 16: PVD */
  uint8_t *pvd = iso + 16u * 2048u;
  pvd[0] = 1u;
  memcpy(pvd + 1, "CD001", 5u);
  pvd[6] = 1u;
  memcpy(pvd + 8, "PLAYSTATION                     ", 32u);
  memcpy(pvd + 40, "TEST_PS1_DISC                   ", 32u);
  pvd[80] = (uint8_t)total_secs;
  /* Root directory record at offset 156: LBA=18, size=2048 */
  uint8_t *root_rec = pvd + 156u;
  root_rec[0] = 34u;
  root_rec[2] = 18u;
  root_rec[10] = 0x00u; root_rec[11] = 0x08u; /* 2048 bytes */
  root_rec[25] = 0x02u;

  /* Sector 18: Root directory entries for SYSTEM.CNF;1 (LBA 20), PIC.TIM;1 (LBA 21), SND.VAG;1 (LBA 22) */
  const char *cnf = "BOOT = cdrom:\\SLUS_999.01;1\r\nTCB = 4\r\n";
  uint32_t cnf_len = (uint32_t)strlen(cnf);
  memcpy(iso + 20u * 2048u, cnf, cnf_len);

  /* Sector 21: 4bpp PS1 TIM (16x16 with CLUT) */
  uint8_t *tim = iso + 21u * 2048u;
  uint32_t tim_len = 8u + 12u + 32u + 12u + 128u;
  tim[0] = 0x10u; /* TIM magic 0x00000010 */
  tim[4] = 0x08u; /* 4bpp + CLUT */
  /* CLUT block header (12 bytes): total size 44 */
  tim[8] = 44u;
  tim[16] = 16u; /* 16 colors */
  tim[18] = 1u;  /* 1 line */
  /* Entry 1 = bright red (0x001F), entry 2 = bright green (0x03E0) */
  tim[20 + 2] = 0x1Fu; tim[20 + 3] = 0x00u;
  tim[20 + 4] = 0xE0u; tim[20 + 5] = 0x03u;
  /* Pixel block header (12 bytes at +52): total size 140 */
  uint8_t *pblk = tim + 52u;
  pblk[0] = 140u;
  pblk[8] = 4u; /* w_words=4 -> 16 px wide at 4bpp */
  pblk[10] = 16u; /* h=16 */
  for (int i = 0; i < 128; i++) pblk[12 + i] = 0x21u;

  /* Sector 22: PS1 VAGp SPU-ADPCM */
  uint8_t *vag = iso + 22u * 2048u;
  uint32_t vag_len = 48u + 32u;
  memcpy(vag, "VAGp", 4u);
  vag[15] = 32u; /* data size BE = 32 */
  vag[18] = 0xACu; vag[19] = 0x44u; /* sample rate BE = 44100 Hz */
  memcpy(vag + 32u, "TESTVAG", 7u);
  vag[48] = 0x10u; /* filter 1, shift 0 */
  vag[49] = 0x00u;
  for (int i = 2; i < 16; i++) vag[48 + i] = (uint8_t)(0x12u + i);
  vag[64] = 0x10u;
  vag[65] = 0x01u; /* end flag */
  for (int i = 2; i < 16; i++) vag[64 + i] = (uint8_t)(0x21u + i);

  size_t off = 0u;
  iso_write_dir_entry(iso + 18u * 2048u, &off, 20u, cnf_len, 0x00u, "SYSTEM.CNF;1");
  iso_write_dir_entry(iso + 18u * 2048u, &off, 21u, tim_len, 0x00u, "PIC.TIM;1");
  iso_write_dir_entry(iso + 18u * 2048u, &off, 22u, vag_len, 0x00u, "SND.VAG;1");
  write_bytes_file(path, iso, (size_t)total_secs * 2048u);
  free(iso);

  dp_viewer_doc *doc = (dp_viewer_doc *)calloc(1u, sizeof *doc);
  CHECK(doc != NULL, "alloc doc");
  char err[256] = "";
  int before = count_dir_entries(dir);
  int ok = dp_viewer_load_file(doc, "ps1", "Test PS1", "PS1 Disc", path, NULL, NULL, 1, NULL, err, sizeof err);
  CHECK(ok == 1, "ps1 iso load");
  CHECK(has_fact(doc, "Volume ID", "TEST_PS1_DISC"), "iso vol id");
  CHECK(has_fact(doc, "Disc sectors", "32 sectors"), "iso sectors");
  CHECK(has_fact(doc, "Boot ID", "SLUS_999.01"), "iso boot id");
  CHECK(doc->picture_count >= 1u, "tim picture decoded");
  CHECK(doc->pictures[0].width == 16 && doc->pictures[0].height == 16, "tim 16x16");
  CHECK((doc->pictures[0].pixels[0] & 0x00FFFFFFu) == 0x000000FFu ||
        (doc->pictures[0].pixels[0] & 0x000000FFu) > 200u, "tim pixel 0 red channel bright");
  CHECK(doc->sound_count >= 1u && doc->sounds[0].sample_rate == 44100u && doc->sounds[0].sample_count >= 56u, "vag decoded");
  int nonzero = 0;
  for (uint32_t i = 0u; i < doc->sounds[0].sample_count; i++) {
    if (fabsf(doc->sounds[0].left[i]) > 0.0001f) nonzero = 1;
  }
  CHECK(nonzero == 1, "vag audio has non-zero samples");
  int after = count_dir_entries(dir);
  CHECK(before == after, "iso viewer wrote zero files to disk");

  /* Test dp_viewer_mix_preview resampling and end-of-clip signaling. */
  double phase = 0.0;
  float l[512], r[512];
  CHECK(dp_viewer_mix_preview(&doc->sounds[0], &phase, 48000.0, l, r, 32) == 1, "mix preview active");
  CHECK(phase > 20.0 && phase < 35.0, "mix preview advances phase at 44100/48000");
  while (dp_viewer_mix_preview(&doc->sounds[0], &phase, 48000.0, l, r, 64) == 1) {}
  CHECK(dp_viewer_mix_preview(&doc->sounds[0], &phase, 48000.0, l, r, 32) == 0, "mix preview ends cleanly");

  dp_viewer_free(doc);
  free(doc);
}

/* A finger on a phone's viewer pulls what it landed on: the parts at `y` 170, or what is shown of the picked one at 300,
   whichever part it is. */
static int pull(dp_viewer_ui *ui, const dp_viewer_doc *doc, int y, int dx, int dy) {
  return dp_viewer_ui_pull(ui, doc, 1, 190, y, 0, 0) && dp_viewer_ui_pull(ui, doc, 0, 190, y, dx, dy);
}

static void test_finger(const dp_viewer_doc *from) {
  dp_viewer_doc *doc = (dp_viewer_doc *)malloc(sizeof *doc);
  dp_viewer_ui *ui = (dp_viewer_ui *)malloc(sizeof *ui);
  CHECK(doc != NULL && ui != NULL, "alloc a viewer for a finger");
  *doc = *from; /* its pictures and sounds, never freed here */
  dp_viewer_sound beep = doc->sounds[0];
  while (doc->sound_count < 12u) doc->sounds[doc->sound_count++] = beep;
  dp_frame f;
  dp_viewer_ui_init(ui, doc);
  dp_viewer_ui_set_viewport(ui, 384, 480);
  dp_viewer_ui_render(ui, doc, &f);
  CHECK(!dp_viewer_ui_pull(ui, doc, 1, 190, 60, 0, 0) && !dp_viewer_ui_pull(ui, doc, 0, 190, 60, 0, 200), "the title isn't a list");

  /* four parts, two of them seen: a finger moves them by whole ones of 34 pixels, and keeps what is left over */
  CHECK(ui->part_idx == 0 && ui->part_scroll == 0, "the first part is picked");
  CHECK(pull(ui, doc, 170, 0, 30) && ui->part_scroll == 0, "not a whole part yet");
  CHECK(dp_viewer_ui_pull(ui, doc, 0, 190, 170, 0, 4) && ui->part_scroll == 1, "then one");
  dp_viewer_ui_render(ui, doc, &f);
  CHECK(ui->part_scroll == 1 && ui->part_idx == 0, "which stays so, with the picked one out of sight");
  CHECK(!dp_viewer_ui_pull(ui, doc, 0, 190, 170, 0, 500) && ui->part_scroll == 2, "up to the last");
  CHECK(!pull(ui, doc, 170, 0, 40) && ui->part_scroll == 2, "and no further");
  CHECK(!dp_viewer_ui_pull(ui, doc, 0, 190, 170, 0, 30), "the same finger still going on");
  CHECK(dp_viewer_ui_pull(ui, doc, 0, 190, 170, 0, -34) && ui->part_scroll == 1, "its way back starts at once");
  CHECK(dp_viewer_ui_step_input(ui, doc, DP_UI_NEXT_PART, 0, 0, 0, 0) == DP_VIEWER_ACT_NONE && ui->part_idx == 1, "a key picks the next part");
  (void)dp_viewer_ui_step_input(ui, doc, DP_UI_PREV_PART, 0, 0, 0, 0);
  CHECK(ui->part_idx == 0 && ui->part_scroll == 0, "and brings the picked one back in sight");

  /* the facts, a whole one at a time, each as high as its words */
  CHECK(pull(ui, doc, 300, 0, 10) && ui->fact_scroll == 0 && ui->part_scroll == 0, "not a whole fact yet");
  CHECK(dp_viewer_ui_pull(ui, doc, 0, 190, 300, 0, 90) && ui->fact_scroll >= 1, "then some");
  CHECK(!dp_viewer_ui_pull(ui, doc, 0, 190, 300, 0, 9000), "up to the last");
  int most = ui->fact_scroll;
  dp_viewer_ui_render(ui, doc, &f);
  CHECK(ui->fact_scroll == most && most > 1 && most < (int)doc->fact_count, "that fills the panel");
  CHECK(!pull(ui, doc, 300, 0, -9000) && ui->fact_scroll == 0, "and back to the first");

  /* a picture, both ways, as far as its edges */
  (void)dp_viewer_ui_step_input(ui, doc, DP_UI_NEXT_PART, 0, 0, 0, 0);
  (void)dp_viewer_ui_step_input(ui, doc, DP_UI_NEXT_PART, 0, 0, 0, 0);
  ui->zoom = 4;
  dp_viewer_ui_render(ui, doc, &f);
  CHECK(ui->part_idx == 2 && ui->pic_scroll_x == 0 && ui->pic_scroll_y == 0, "on a picture larger than its place");
  CHECK(pull(ui, doc, 330, 13, 21) && ui->pic_scroll_x == 13 && ui->pic_scroll_y == 21, "which goes as the finger does");
  CHECK(pull(ui, doc, 330, 9000, 9000), "up to its far corner");
  const int far_x = ui->pic_scroll_x, far_y = ui->pic_scroll_y;
  dp_viewer_ui_render(ui, doc, &f);
  CHECK(far_x > 13 && far_y > 21 && ui->pic_scroll_x == far_x && ui->pic_scroll_y == far_y, "where it is drawn");
  CHECK(!pull(ui, doc, 330, 5, 5) && ui->pic_scroll_x == far_x && ui->pic_scroll_y == far_y, "and no further");

  /* and the sounds, with the one that plays still picked */
  (void)dp_viewer_ui_step_input(ui, doc, DP_UI_NEXT_PART, 0, 0, 0, 0);
  dp_viewer_ui_render(ui, doc, &f);
  CHECK(ui->part_idx == 3 && ui->sound_scroll == 0, "on the sounds");
  CHECK(!pull(ui, doc, 330, 0, 9000) && ui->sound_scroll > 0 && ui->sound_idx == 0, "they go up to the last, the first still picked");
  most = ui->sound_scroll;
  dp_viewer_ui_render(ui, doc, &f);
  CHECK(ui->sound_scroll == most, "and stay there");
  (void)dp_viewer_ui_step_input(ui, doc, DP_UI_DOWN, 0, 0, 0, 0);
  CHECK(ui->sound_idx == 1 && ui->sound_scroll <= 1, "until a key goes on from it");
  free(ui);
  free(doc);
}

static void test_viewer_ux_polish(const dp_viewer_doc *from) {
  dp_viewer_doc *doc = (dp_viewer_doc *)malloc(sizeof *doc);
  dp_viewer_ui *ui = (dp_viewer_ui *)malloc(sizeof *ui);
  CHECK(doc != NULL && ui != NULL, "alloc ux polish viewer");
  *doc = *from;
  dp_viewer_sound beep = doc->sounds[0];
  while (doc->sound_count < 8u) doc->sounds[doc->sound_count++] = beep;

  dp_frame f;
  dp_viewer_ui_init(ui, doc);
  CHECK(ui->keyed == 0, "init defaults keyed to 0");
  CHECK(ui->focus_pane == DP_VIEWER_PANE_DETAIL_CONTENT, "init focuses detail content");
  CHECK(dp_viewer_ui_take_sound(ui) == -1, "init has no pending sound");

  /* set_keyed toggles focus ring visibly */
  dp_viewer_ui_set_viewport(ui, 960, 640);
  dp_viewer_ui_render(ui, doc, &f);
  uint32_t h_unkeyed = checksum_pixels(f.pixels, f.width, f.height);
  dp_viewer_ui_set_keyed(ui, 1);
  dp_viewer_ui_render(ui, doc, &f);
  uint32_t h_keyed = checksum_pixels(f.pixels, f.width, f.height);
  CHECK(h_unkeyed != h_keyed, "set_keyed(1) renders focus ring");

  /* Split-pane focus cycling on Facts: DETAIL_CONTENT -> BACK -> PARTS -> DETAIL_CONTENT */
  CHECK(dp_viewer_ui_step_input(ui, doc, DP_UI_NEXT_PANE, -1, -1, 0, 0) == DP_VIEWER_ACT_NONE, "tab to back");
  CHECK(ui->focus_pane == DP_VIEWER_PANE_BACK, "focused BACK pane");
  CHECK(dp_viewer_ui_take_sound(ui) == DP_UI_SND_MOVE, "pane cycle emits MOVE");
  CHECK(dp_viewer_ui_step_input(ui, doc, DP_UI_ACTIVATE, -1, -1, 0, 0) == DP_VIEWER_ACT_BACK, "activate BACK returns BACK");
  CHECK(dp_viewer_ui_take_sound(ui) == DP_UI_SND_CLOSE, "activate BACK emits CLOSE");

  CHECK(dp_viewer_ui_step_input(ui, doc, DP_UI_NEXT_PANE, -1, -1, 0, 0) == DP_VIEWER_ACT_NONE, "tab to parts");
  CHECK(ui->focus_pane == DP_VIEWER_PANE_PARTS, "focused PARTS pane");
  CHECK(dp_viewer_ui_step_input(ui, doc, DP_UI_UP, -1, -1, 0, 0) == DP_VIEWER_ACT_NONE, "up at part 0");
  CHECK(dp_viewer_ui_take_sound(ui) == DP_UI_SND_EDGE, "up at part 0 emits EDGE");

  /* Navigate Parts with End / Home / Down to built-in sheet (part 2) */
  CHECK(dp_viewer_ui_step_input(ui, doc, DP_UI_END, -1, -1, 0, 0) == DP_VIEWER_ACT_NONE, "parts end");
  CHECK(ui->part_idx == (int)doc->part_count - 1, "parts end jumps to last");
  CHECK(dp_viewer_ui_step_input(ui, doc, DP_UI_HOME, -1, -1, 0, 0) == DP_VIEWER_ACT_NONE, "parts home");
  CHECK(ui->part_idx == 0, "parts home jumps to 0");
  (void)dp_viewer_ui_step_input(ui, doc, DP_UI_DOWN, -1, -1, 0, 0);
  (void)dp_viewer_ui_step_input(ui, doc, DP_UI_DOWN, -1, -1, 0, 0);
  CHECK(ui->part_idx == 2, "moved to built-in tile sheet in Parts pane");

  /* Controller reachability across all 5 tile sheet toolbar controls (Zoom, Palette, BPP, Prev, Next) */
  CHECK(dp_viewer_ui_step_input(ui, doc, DP_UI_NEXT_PANE, -1, -1, 0, 0) == DP_VIEWER_ACT_NONE, "tab from PARTS to TOOLBAR on picture");
  CHECK(ui->focus_pane == DP_VIEWER_PANE_DETAIL_TOOLBAR, "focused DETAIL_TOOLBAR");
  CHECK(ui->toolbar_focus == DP_VIEWER_TB_ZOOM, "starts on ZOOM");
  dp_viewer_ui_set_input_mode(ui, DP_UI_INPUT_PAD);
  dp_viewer_ui_render(ui, doc, &f);

  int z0 = ui->zoom;
  CHECK(dp_viewer_ui_step_input(ui, doc, DP_UI_ACTIVATE, -1, -1, 0, 0) == DP_VIEWER_ACT_NONE, "activate zoom");
  CHECK(ui->zoom != z0, "zoom changed via toolbar activate");
  CHECK(dp_viewer_ui_take_sound(ui) == DP_UI_SND_TICK, "zoom emits TICK");

  int pal0 = ui->palette_idx;
  (void)dp_viewer_ui_step_input(ui, doc, DP_UI_RIGHT, -1, -1, 0, 0);
  CHECK(ui->toolbar_focus == DP_VIEWER_TB_PALETTE, "moved to PALETTE");
  CHECK(dp_viewer_ui_step_input(ui, doc, DP_UI_ACTIVATE, -1, -1, 0, 0) == DP_VIEWER_ACT_UPDATE_SHEET, "activate palette updates sheet");
  CHECK(ui->palette_idx != pal0, "palette cycled via toolbar");

  int bpp0 = ui->bpp_mode;
  (void)dp_viewer_ui_step_input(ui, doc, DP_UI_RIGHT, -1, -1, 0, 0);
  CHECK(ui->toolbar_focus == DP_VIEWER_TB_BPP, "moved to BPP");
  CHECK(dp_viewer_ui_step_input(ui, doc, DP_UI_ACTIVATE, -1, -1, 0, 0) == DP_VIEWER_ACT_UPDATE_SHEET, "activate BPP updates sheet");
  CHECK(ui->bpp_mode != bpp0, "BPP toggled via toolbar");

  uint32_t pg0 = ui->offset_page;
  (void)dp_viewer_ui_step_input(ui, doc, DP_UI_RIGHT, -1, -1, 0, 0);
  CHECK(ui->toolbar_focus == DP_VIEWER_TB_PAGE_PREV, "moved to PAGE_PREV");
  CHECK(dp_viewer_ui_step_input(ui, doc, DP_UI_ACTIVATE, -1, -1, 0, 0) == DP_VIEWER_ACT_UPDATE_SHEET, "activate PAGE_PREV updates sheet");
  (void)dp_viewer_ui_step_input(ui, doc, DP_UI_RIGHT, -1, -1, 0, 0);
  CHECK(ui->toolbar_focus == DP_VIEWER_TB_PAGE_NEXT, "moved to PAGE_NEXT");
  CHECK(dp_viewer_ui_step_input(ui, doc, DP_UI_ACTIVATE, -1, -1, 0, 0) == DP_VIEWER_ACT_UPDATE_SHEET, "activate PAGE_NEXT returns to pg0");
  CHECK(ui->offset_page == pg0, "prev then next wraps cleanly back to pg0");

  /* Mouse click-drag panning on zoomed picture canvas */
  dp_viewer_ui_set_input_mode(ui, DP_UI_INPUT_KEYS);
  ui->zoom = 4;
  ui->pic_scroll_x = 0;
  ui->pic_scroll_y = 0;
  ui->focus_pane = DP_VIEWER_PANE_DETAIL_CONTENT;
  dp_viewer_ui_set_viewport(ui, 640, 400);
  dp_viewer_ui_render(ui, doc, &f);
  dp_viewer_ui_set_mouse_down(ui, 1);
  (void)dp_viewer_ui_step_input(ui, doc, 0u, 360, 260, 0, 0);
  CHECK(ui->pic_dragging == 1, "mouse down inside canvas starts picture drag");
  (void)dp_viewer_ui_step_input(ui, doc, 0u, 320, 230, 0, 0);
  CHECK(ui->pic_scroll_x == 40 && ui->pic_scroll_y == 30, "mouse drag pans picture 1:1");
  dp_viewer_ui_set_mouse_down(ui, 0);
  CHECK(ui->pic_dragging == 0, "mouse up stops picture drag");

  /* Smooth scroll glides on Full motion */
  dp_viewer_ui_begin_open(ui, NULL, 640, 400, DP_MOTION_FULL);
  dp_viewer_ui_tick(ui, 1000u);
  ui->pic_scroll_x = 0;
  ui->pic_scroll_y = 0;
  dp_viewer_ui_render(ui, doc, &f);
  (void)dp_viewer_ui_step_input(ui, doc, DP_UI_DOWN, -1, -1, 0, 0);
  CHECK(ui->pic_scroll_y == 24 && ui->pic_vis_y < 1.0, "smooth scroll defers visual pan");
  dp_viewer_ui_tick(ui, 40u);
  CHECK(ui->pic_vis_y > 1.0 && ui->pic_vis_y < 24.0, "smooth scroll glides halfway");
  dp_viewer_ui_tick(ui, 600u);
  CHECK(ui->pic_vis_y == 24.0, "smooth scroll settles at target");

  /* Mouse wheel routed to Parts rail when hovering rail on phone stacked layout */
  dp_viewer_ui_set_viewport(ui, 384, 480);
  ui->part_idx = 0;
  ui->part_scroll = 0;
  ui->fact_scroll = 0;
  dp_viewer_ui_render(ui, doc, &f);
  (void)dp_viewer_ui_step_input(ui, doc, 0u, 190, 170, 0, -1);
  CHECK(ui->part_scroll == 1 && ui->fact_scroll == 0, "wheel over Parts rail scrolls parts without touching facts");

  /* Playback progress + narrow det_w < 340 hides waveform + drag hover scrim + wrapped note */
  ui->part_idx = 3;
  ui->lists_free = 0;
  dp_viewer_ui_set_viewport(ui, 960, 640);
  dp_viewer_ui_set_playback(ui, 0, 0.0f, 1.5f);
  dp_viewer_ui_render(ui, doc, &f);
  uint32_t h_play0 = checksum_pixels(f.pixels, f.width, f.height);
  dp_viewer_ui_set_playback(ui, 0, 0.6f, 1.5f);
  dp_viewer_ui_render(ui, doc, &f);
  uint32_t h_play6 = checksum_pixels(f.pixels, f.width, f.height);
  CHECK(h_play0 != h_play6, "playback phase animates waveform playhead and elapsed time");

  dp_viewer_ui_set_drag_hover(ui, 1);
  dp_viewer_ui_render(ui, doc, &f);
  uint32_t h_drag = checksum_pixels(f.pixels, f.width, f.height);
  CHECK(h_drag != h_play6, "drag_hover renders drop scrim and dashed border");
  dp_viewer_ui_set_drag_hover(ui, 0);

  dp_viewer_ui_set_note(ui, "This is a long informational note that should wrap cleanly across multiple lines without clipping.", 0);
  dp_viewer_ui_set_viewport(ui, 340, 480);
  dp_viewer_ui_set_input_mode(ui, DP_UI_INPUT_TOUCH);
  dp_viewer_ui_render(ui, doc, &f);
  CHECK(f.width == 340 && f.height == 480, "narrow touch layout with wrapped note and hidden waveform renders cleanly");

  /* Closing guard blocks input during close transition */
  dp_viewer_ui_set_playback(ui, -1, 0.0f, 0.0f);
  CHECK(dp_viewer_ui_is_animating(ui) == 0, "idle viewer reports is_animating == 0");
  dp_viewer_ui_begin_close(ui, DP_MOTION_FULL);
  CHECK(dp_viewer_ui_is_animating(ui) == 1, "closing viewer reports is_animating == 1");
  CHECK(dp_viewer_ui_step_input(ui, doc, DP_UI_BACK, -1, -1, 0, 0) == DP_VIEWER_ACT_NONE, "closing guard ignores BACK");
  CHECK(dp_viewer_ui_step_input(ui, doc, DP_UI_ACTIVATE, -1, -1, 0, 0) == DP_VIEWER_ACT_NONE, "closing guard ignores ACTIVATE");
  dp_viewer_ui_tick(ui, 1000u);
  CHECK(dp_viewer_ui_close_done(ui) == 1, "close animation finishes cleanly");

  /* Waveform click/drag seeking and passive-hover focus preservation on Sounds */
  dp_viewer_ui_init(ui, doc);
  dp_viewer_ui_set_viewport(ui, 960, 640);
  ui->part_idx = 3;
  ui->sound_idx = 0;
  dp_viewer_ui_render(ui, doc, &f);
  /* Passive mouse hover over row 1 must NOT overwrite ui->sound_idx */
  (void)dp_viewer_ui_step_input(ui, doc, 0u, 450, 290, 0, 0);
  (void)dp_viewer_ui_step_input(ui, doc, 0u, 460, 295, 0, 0);
  CHECK(ui->sound_idx == 0, "passive mouse hover over sounds does not overwrite keyboard sound_idx");
  /* Click inside row 0 waveform box (right side of row 0, left of Play button) triggers DP_VIEWER_ACT_SEEK */
  /* At 960x640: col_x=24, col_w=912, rail_w=244, det_x=290, det_w=644, sx=306, sw=612, pbx=826, wx=736..814, wy=239..261 */
  int seek_act = dp_viewer_ui_step_input(ui, doc, 0u, 775, 250, 1, 0);
  CHECK(seek_act == DP_VIEWER_ACT_SEEK, "clicking waveform triggers DP_VIEWER_ACT_SEEK");
  CHECK(ui->seek_phase > 0.3f && ui->seek_phase < 0.7f, "waveform click seek_phase is near middle");
  /* Dragging waveform updates seek_phase smoothly */
  dp_viewer_ui_set_mouse_down(ui, 1);
  (void)dp_viewer_ui_step_input(ui, doc, 0u, 745, 250, 0, 0);
  CHECK(ui->wave_dragging == 1, "mouse down on waveform starts scrubbing drag");
  int drag_act = dp_viewer_ui_step_input(ui, doc, 0u, 805, 250, 0, 0);
  CHECK(drag_act == DP_VIEWER_ACT_SEEK && ui->seek_phase > 0.85f, "waveform drag seeks near end");
  dp_viewer_ui_set_mouse_down(ui, 0);
  CHECK(ui->wave_dragging == 0, "mouse up ends waveform drag");

  /* Copy-free module assets (has_copy == 0, part_count > 0) show split-pane viewer with inline Choose copy */
  dp_viewer_doc *cf_doc = (dp_viewer_doc *)calloc(1u, sizeof *cf_doc);
  CHECK(cf_doc != NULL, "alloc copy-free doc");
  char cf_err[256] = "";
  CHECK(dp_viewer_load_file(cf_doc, "nes", "Copy-Free NES", "NES Cart", NULL, NULL, NULL, 0, test_module_assets, cf_err, sizeof cf_err) == 1,
        "load copy-free module assets");
  CHECK(cf_doc->has_copy == 0 && cf_doc->part_count >= 2u, "copy-free doc has module parts");
  dp_viewer_ui_init(ui, cf_doc);
  dp_viewer_ui_set_viewport(ui, 960, 640);
  dp_viewer_ui_render(ui, cf_doc, &f);
  CHECK(dp_viewer_ui_step_input(ui, cf_doc, DP_UI_NEXT_PART, -1, -1, 0, 0) == DP_VIEWER_ACT_NONE && ui->part_idx == 1,
        "copy-free viewer switches between module parts");
  /* Tab cycles through DP_VIEWER_PANE_PICK and Activate opens file picker */
  int reached_pick = 0;
  for (int i = 0; i < 6; i++) {
    (void)dp_viewer_ui_step_input(ui, cf_doc, DP_UI_NEXT_PANE, -1, -1, 0, 0);
    if (ui->focus_pane == DP_VIEWER_PANE_PICK) {
      reached_pick = 1;
      break;
    }
  }
  CHECK(reached_pick == 1, "copy-free viewer reaches inline Choose copy focus pane");
  CHECK(dp_viewer_ui_step_input(ui, cf_doc, DP_UI_ACTIVATE, -1, -1, 0, 0) == DP_VIEWER_ACT_PICK_FILE,
        "activating inline Choose copy returns DP_VIEWER_ACT_PICK_FILE");
  dp_viewer_free(cf_doc);
  free(cf_doc);

  /* Sounds Preview Volume slider (click, drag, speaker mute toggle, keyboard step) */
  dp_viewer_ui_init(ui, doc);
  CHECK(dp_viewer_ui_volume(ui) == 100 && ui->preview_volume_pct == 100, "preview volume defaults to 100");
  dp_viewer_ui_set_viewport(ui, 960, 640);
  ui->part_idx = 3; /* Sounds */
  dp_viewer_ui_render(ui, doc, &f);
  /* Sounds header right: det_x=290, det_w=644, pad_x=16 -> vol_x=808, vol_w=110, vol_y=167..199, track_x=828..882 */
  int vol_act = dp_viewer_ui_step_input(ui, doc, 0u, 855, 180, 1, 0);
  CHECK(vol_act == DP_VIEWER_ACT_VOLUME, "clicking volume slider emits DP_VIEWER_ACT_VOLUME");
  CHECK(dp_viewer_ui_volume(ui) >= 40 && dp_viewer_ui_volume(ui) <= 60, "mid-track click sets ~50% volume");
  /* Clicking speaker icon mutes to 0% and restores previous non-zero volume */
  int prev_vol = dp_viewer_ui_volume(ui);
  CHECK(dp_viewer_ui_step_input(ui, doc, 0u, 814, 180, 1, 0) == DP_VIEWER_ACT_VOLUME && dp_viewer_ui_volume(ui) == 0,
        "speaker click mutes preview volume to 0");
  CHECK(dp_viewer_ui_step_input(ui, doc, 0u, 814, 180, 1, 0) == DP_VIEWER_ACT_VOLUME && dp_viewer_ui_volume(ui) == prev_vol,
        "speaker click restores previous preview volume");
  /* Page prev/next steps preview volume by 5% */
  dp_viewer_ui_set_volume(ui, 75);
  CHECK(dp_viewer_ui_step_input(ui, doc, DP_UI_PAGE_PREV, -1, -1, 0, 0) == DP_VIEWER_ACT_VOLUME && dp_viewer_ui_volume(ui) == 70,
        "PAGE_PREV decreases sounds preview volume by 5%");
  CHECK(dp_viewer_ui_step_input(ui, doc, DP_UI_PAGE_NEXT, -1, -1, 0, 0) == DP_VIEWER_ACT_VOLUME && dp_viewer_ui_volume(ui) == 75,
        "PAGE_NEXT increases sounds preview volume by 5%");

  /* Built-in tile-sheet 24px telemetry strip: 16-color palette swatches + hex ROM offset */
  ui->part_idx = 2; /* Built-in sheet */
  dp_viewer_ui_render(ui, doc, &f);
  uint32_t h_telem0 = checksum_pixels(f.pixels, f.width, f.height);
  uint32_t custom_pal[16];
  for (int i = 0; i < 16; i++) custom_pal[i] = 0xFF000000u | ((uint32_t)(i * 15) << 16) | ((uint32_t)(255 - i * 15) << 8) | 0x40u;
  dp_viewer_ui_set_sheet_meta(ui, custom_pal, 16, 0x00004000u);
  dp_viewer_ui_render(ui, doc, &f);
  uint32_t h_telem1 = checksum_pixels(f.pixels, f.width, f.height);
  CHECK(h_telem0 != h_telem1, "set_sheet_meta updates 16-color palette swatches and hex offset strip");

  /* Hidden-until-'/' live Search filter: stays hidden until DP_UI_SEARCH, filters live, Esc clears then closes */
  dp_viewer_ui_init(ui, doc);
  dp_viewer_ui_set_viewport(ui, 960, 640);
  CHECK(dp_viewer_ui_wants_text_input(ui) == 0 && ui->search_active == 0, "search starts hidden");
  dp_viewer_ui_render(ui, doc, &f);
  uint32_t h_nosearch = checksum_pixels(f.pixels, f.width, f.height);
  CHECK(dp_viewer_ui_step_input(ui, doc, DP_UI_SEARCH, -1, -1, 0, 0) == DP_VIEWER_ACT_NONE, "DP_UI_SEARCH opens search");
  CHECK(dp_viewer_ui_wants_text_input(ui) == 1 && ui->search_active == 1, "search bar active and wants text input");
  dp_viewer_ui_text_input(ui, "Chime", 0);
  CHECK(strcmp(ui->search_query, "Chime") == 0, "search query updated");
  dp_viewer_ui_render(ui, doc, &f);
  uint32_t h_search = checksum_pixels(f.pixels, f.width, f.height);
  CHECK(h_search != h_nosearch, "search bar renders visibly and filters parts");
  CHECK(ui->part_idx == 3, "searching 'Chime' snaps part_idx to matching Sounds part");
  /* First Back clears non-empty query without closing search or exiting viewer */
  CHECK(dp_viewer_ui_step_input(ui, doc, DP_UI_BACK, -1, -1, 0, 0) == DP_VIEWER_ACT_NONE, "first Back clears query");
  CHECK(ui->search_active == 1 && ui->search_query[0] == '\0', "query cleared while search remains open");
  /* Second Back closes search without exiting viewer */
  CHECK(dp_viewer_ui_step_input(ui, doc, DP_UI_BACK, -1, -1, 0, 0) == DP_VIEWER_ACT_NONE, "second Back closes search");
  CHECK(ui->search_active == 0 && dp_viewer_ui_wants_text_input(ui) == 0, "search closed cleanly");
  /* Third Back exits viewer normally */
  CHECK(dp_viewer_ui_step_input(ui, doc, DP_UI_BACK, -1, -1, 0, 0) == DP_VIEWER_ACT_BACK, "third Back exits viewer");

  dp_viewer_ui_free(ui);
  free(ui);
  free(doc);
}

static void test_corrupt_and_ui(const char *dir) {
  char bad_path[512];
  snprintf(bad_path, sizeof bad_path, "%s/empty.gba", dir);
  uint8_t empty = 0u;
  write_bytes_file(bad_path, &empty, 0u);

  dp_viewer_doc *doc = (dp_viewer_doc *)calloc(1u, sizeof *doc);
  dp_viewer_ui *ui = (dp_viewer_ui *)malloc(sizeof *ui);
  CHECK(doc != NULL && ui != NULL, "alloc corrupt/ui");
  char err[256] = "";
  CHECK(dp_viewer_load_file(doc, "gba", "Empty Test", "Main GBA", bad_path, NULL, NULL, 0, NULL, err, sizeof err) == 0, "empty file fails cleanly");
  CHECK(dp_viewer_load_file(doc, "gba", "Missing Test", "Main GBA", NULL, NULL, NULL, 0, NULL, err, sizeof err) == 1, "missing copy handled cleanly");
  CHECK(doc->has_copy == 0, "has_copy 0");

  /* UI missing copy state + Light vs Dark */
  dp_viewer_ui_init(ui, doc);
  dp_viewer_ui_set_theme(ui, DP_THEME_LIGHT, DP_THEME_MODE_LIGHT);
  dp_frame f_light;
  dp_viewer_ui_render(ui, doc, &f_light);
  CHECK(f_light.width == DP_VIEWER_UI_WIDTH && f_light.height == DP_VIEWER_UI_HEIGHT, "ui 640x400");
  uint32_t bg_light = f_light.pixels[0];
  dp_viewer_ui_set_theme(ui, DP_THEME_DARK, DP_THEME_MODE_DARK);
  dp_frame f_dark;
  dp_viewer_ui_render(ui, doc, &f_dark);
  CHECK(bg_light != f_dark.pixels[0], "light vs dark background differs");
  CHECK(dp_viewer_ui_step_input(ui, doc, DP_UI_ACTIVATE, 0, 0, 0, 0) == DP_VIEWER_ACT_PICK_FILE, "activate opens picker when missing");
  CHECK(dp_viewer_ui_step_input(ui, doc, DP_UI_THEME, 0, 0, 0, 0) == DP_VIEWER_ACT_THEME, "theme action");
  CHECK(dp_viewer_ui_step_input(ui, doc, DP_UI_BACK, 0, 0, 0, 0) == DP_VIEWER_ACT_BACK, "back action");
  dp_viewer_free(doc);

  /* UI with full loaded GBA ROM + module assets (facts + banner + tile sheet + sounds) */
  char gba_path[512];
  snprintf(gba_path, sizeof gba_path, "%s/test.gba", dir);
  CHECK(dp_viewer_load_file(doc, "gba", "Loaded Test", "Main GBA", gba_path, NULL, NULL, 0, test_module_assets, err, sizeof err) == 1, "load gba with module assets");
  CHECK(doc->has_copy == 1 && doc->picture_count == 2u && doc->sound_count >= 1u, "loaded banner + sheet + sounds");
  dp_viewer_ui_init(ui, doc);
  CHECK(doc->part_count == 4u, "facts + banner + sheet + sounds parts");
  CHECK(dp_viewer_ui_step_input(ui, doc, DP_UI_NEXT_PART, 0, 0, 0, 0) == DP_VIEWER_ACT_NONE, "next part to module banner");
  CHECK(ui->part_idx == 1, "on banner picture part");
  CHECK(dp_viewer_ui_step_input(ui, doc, DP_UI_ZOOM, 0, 0, 0, 0) == DP_VIEWER_ACT_NONE, "zoom cycle");
  CHECK(ui->zoom == 4, "zoom updated to 4x");
  CHECK(dp_viewer_ui_step_input(ui, doc, DP_UI_NEXT_PART, 0, 0, 0, 0) == DP_VIEWER_ACT_NONE, "next part to built-in sheet");
  CHECK(ui->part_idx == 2, "on sheet picture part");
  CHECK(dp_viewer_ui_step_input(ui, doc, DP_UI_PAGE_NEXT, 0, 0, 0, 0) == DP_VIEWER_ACT_UPDATE_SHEET, "page next triggers sheet update");
  CHECK(dp_viewer_ui_step_input(ui, doc, DP_UI_NEXT_PART, 0, 0, 0, 0) == DP_VIEWER_ACT_NONE, "next part to sounds");
  CHECK(ui->part_idx == 3, "on sound part");
  CHECK(dp_viewer_ui_step_input(ui, doc, DP_UI_PLAY, 0, 0, 0, 0) == DP_VIEWER_ACT_TOGGLE_PLAY, "play toggles audio");
  CHECK(dp_viewer_ui_step_input(ui, doc, DP_UI_ACTIVATE, 0, 0, 0, 0) == DP_VIEWER_ACT_TOGGLE_PLAY, "activate toggles audio");
  CHECK(dp_viewer_ui_step_input(ui, doc, DP_UI_SECONDARY, 0, 0, 0, 0) == DP_VIEWER_ACT_STOP_AUDIO, "secondary stops audio");

  test_finger(doc);
  test_viewer_ux_polish(doc);

  dp_viewer_free(doc);
  free(ui);
  free(doc);
}

int main(int argc, char **argv) {
  CHECK(argc >= 2 && argv[1] && argv[1][0], "need temp dir argument");
  const char *dir = argv[1];
  test_gba_and_sheets(dir);
  test_nes_gb_snes_n64(dir);
  test_iso_tim_vag(dir);
  test_corrupt_and_ui(dir);
  printf("viewer tests passed\n");
  return 0;
}
