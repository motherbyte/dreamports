/*
 * Shared pure-C11 handheld host core for PS Vita, PSP, and Nintendo 3DS
 * per-game builds starting with the Game Boy Advance and NES C kits.
 * Zero SDK headers; allocates state on the heap for bounded stack frames.
 *
 * SPDX-License-Identifier: MIT
 */

#if !defined(_WIN32) && !defined(__APPLE__)
#define _POSIX_C_SOURCE 200809L
#endif

#include "handheld_core.h"

#include "disc_hash.h"
#include "host.h"
#include "kit.h"
#include "theme.h"

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#if defined(_WIN32)
#include <direct.h>
#define hh_mkdir(p) _mkdir(p)
#else
#define hh_mkdir(p) mkdir((p), 0755)
#endif

/* Kit entry points shared across direct-C builds. */
void dp_start(void);
uint32_t *dp_draw(void);
float *dp_sound_render(int count);
int dp_sound_render_max(void);
#if DP_HH_CONSOLE_GBA
void dp_vblank_keys(uint32_t keys);
void dp_sound_output(int rate, int raw);
int dp_sound_running(void);
#endif

#define HH_UI_W 240
#define HH_UI_H 160
#define HH_3DS_BOT_W 320
#define HH_3DS_BOT_H 240
#define HH_AUDIO_FIFO_CAP 4096
#define HH_RESAMPLE_CAP 4096
#define HH_MAX_EXTRAS 16u
#define HH_DIR_MAX 512
#define HH_PATH_MAX 1024

struct dp_handheld_state {
  dp_handheld_config cfg;
  const dp_module_info *info;
  dp_handheld_phase phase;
  int integer_scale;
  int started;
  int should_exit;

  char data_dir[HH_DIR_MAX];
  char fallback_dir[HH_DIR_MAX];
  char display_folder[HH_DIR_MAX];
  char save_path[HH_PATH_MAX];
  char ach_path[HH_PATH_MAX];
  char copy_path[HH_PATH_MAX];
  char bad_copy_name[128];
  char status_msg[256];
  char version_label[96];

  uint8_t extra_avail[HH_MAX_EXTRAS];
  uint8_t extra_on[HH_MAX_EXTRAS];
  uint32_t extra_count;
  char start_point_buf[512];

  dp_achievements_store ach;
  uint32_t ach_earned;
  uint32_t ach_total;

  int pause_focus;
  int prev_menu_chord;
  int prev_up;
  int prev_down;
  int prev_left;
  int prev_right;
  int prev_accept;
  int prev_back;
  int prev_touch_down;

  long long frame_no;
  const uint32_t *last_game_rgba;
  int game_w;
  int game_h;

  int16_t audio_fifo[HH_AUDIO_FIFO_CAP * 2];
  int audio_rd;
  int audio_wr;
  int audio_count;
  int16_t audio_last_l;
  int16_t audio_last_r;

#if !DP_HH_CONSOLE_GBA
  /* Plain kits render sound at their own rate; linear interpolation carries it to the device's rate. */
  float resample_l[HH_RESAMPLE_CAP];
  float resample_r[HH_RESAMPLE_CAP];
  int resample_len;
  int resample_idx;
  int resample_rem;
  long long resample_out_done;
#endif

  uint32_t ui_rgba[HH_UI_W * HH_UI_H];
  uint32_t bottom_rgba[HH_3DS_BOT_W * HH_3DS_BOT_H];
  char scan_cand[HH_PATH_MAX];
};

/* Compact 5x7 ASCII bitmap font (32..126). */
static const uint8_t HH_FONT5X7[95][5] = {
  {0x00,0x00,0x00,0x00,0x00}, {0x00,0x00,0x5F,0x00,0x00}, {0x00,0x07,0x00,0x07,0x00}, {0x14,0x7F,0x14,0x7F,0x14},
  {0x24,0x2A,0x7F,0x2A,0x12}, {0x23,0x13,0x08,0x64,0x62}, {0x36,0x49,0x55,0x22,0x50}, {0x00,0x05,0x03,0x00,0x00},
  {0x00,0x1C,0x22,0x41,0x00}, {0x00,0x41,0x22,0x1C,0x00}, {0x14,0x08,0x3E,0x08,0x14}, {0x08,0x08,0x3E,0x08,0x08},
  {0x00,0x50,0x30,0x00,0x00}, {0x08,0x08,0x08,0x08,0x08}, {0x00,0x60,0x60,0x00,0x00}, {0x20,0x10,0x08,0x04,0x02},
  {0x3E,0x51,0x49,0x45,0x3E}, {0x00,0x42,0x7F,0x40,0x00}, {0x42,0x61,0x51,0x49,0x46}, {0x21,0x41,0x45,0x4B,0x31},
  {0x18,0x14,0x12,0x7F,0x10}, {0x27,0x45,0x45,0x45,0x39}, {0x3C,0x4A,0x49,0x49,0x30}, {0x01,0x71,0x09,0x05,0x03},
  {0x36,0x49,0x49,0x49,0x36}, {0x06,0x49,0x49,0x29,0x1E}, {0x00,0x36,0x36,0x00,0x00}, {0x00,0x56,0x36,0x00,0x00},
  {0x08,0x14,0x22,0x41,0x00}, {0x14,0x14,0x14,0x14,0x14}, {0x00,0x41,0x22,0x14,0x08}, {0x02,0x01,0x51,0x09,0x06},
  {0x32,0x49,0x79,0x41,0x3E}, {0x7E,0x11,0x11,0x11,0x7E}, {0x7F,0x49,0x49,0x49,0x36}, {0x3E,0x41,0x41,0x41,0x22},
  {0x7F,0x41,0x41,0x22,0x1C}, {0x7F,0x49,0x49,0x49,0x41}, {0x7F,0x09,0x09,0x09,0x01}, {0x3E,0x41,0x49,0x49,0x7A},
  {0x7F,0x08,0x08,0x08,0x7F}, {0x00,0x41,0x7F,0x41,0x00}, {0x20,0x40,0x41,0x3F,0x01}, {0x7F,0x08,0x14,0x22,0x41},
  {0x7F,0x40,0x40,0x40,0x40}, {0x7F,0x02,0x0C,0x02,0x7F}, {0x7F,0x04,0x08,0x10,0x7F}, {0x3E,0x41,0x41,0x41,0x3E},
  {0x7F,0x09,0x09,0x09,0x06}, {0x3E,0x41,0x51,0x21,0x5E}, {0x7F,0x09,0x19,0x29,0x46}, {0x46,0x49,0x49,0x49,0x31},
  {0x01,0x01,0x7F,0x01,0x01}, {0x3F,0x40,0x40,0x40,0x3F}, {0x1F,0x20,0x40,0x20,0x1F}, {0x3F,0x40,0x38,0x40,0x3F},
  {0x63,0x14,0x08,0x14,0x63}, {0x07,0x08,0x70,0x08,0x07}, {0x61,0x51,0x49,0x45,0x43}, {0x00,0x7F,0x41,0x41,0x00},
  {0x02,0x04,0x08,0x10,0x20}, {0x00,0x41,0x41,0x7F,0x00}, {0x04,0x02,0x01,0x02,0x04}, {0x40,0x40,0x40,0x40,0x40},
  {0x00,0x01,0x02,0x04,0x00}, {0x20,0x54,0x54,0x54,0x78}, {0x7F,0x48,0x44,0x44,0x38}, {0x38,0x44,0x44,0x44,0x20},
  {0x38,0x44,0x44,0x48,0x7F}, {0x38,0x54,0x54,0x54,0x18}, {0x08,0x7E,0x09,0x01,0x02}, {0x0C,0x52,0x52,0x52,0x3E},
  {0x7F,0x08,0x04,0x04,0x78}, {0x00,0x44,0x7D,0x40,0x00}, {0x20,0x40,0x44,0x3D,0x00}, {0x7F,0x10,0x28,0x44,0x00},
  {0x00,0x41,0x7F,0x40,0x00}, {0x7C,0x04,0x18,0x04,0x78}, {0x7C,0x08,0x04,0x04,0x78}, {0x38,0x44,0x44,0x44,0x38},
  {0x7C,0x14,0x14,0x14,0x08}, {0x08,0x14,0x14,0x18,0x7C}, {0x7C,0x08,0x04,0x04,0x08}, {0x48,0x54,0x54,0x54,0x20},
  {0x04,0x3F,0x44,0x40,0x20}, {0x3C,0x40,0x40,0x20,0x7C}, {0x1C,0x20,0x40,0x20,0x1C}, {0x3C,0x40,0x30,0x40,0x3C},
  {0x44,0x28,0x10,0x28,0x44}, {0x0C,0x50,0x50,0x50,0x3C}, {0x44,0x64,0x54,0x4C,0x44}, {0x00,0x08,0x36,0x41,0x00},
  {0x00,0x00,0x7F,0x00,0x00}, {0x00,0x41,0x36,0x08,0x00}, {0x10,0x08,0x08,0x10,0x08}
};

static void fill_rect(uint32_t *px, int w, int h, int x, int y, int rw, int rh, uint32_t col) {
  int x0 = x < 0 ? 0 : x;
  int y0 = y < 0 ? 0 : y;
  int x1 = x + rw > w ? w : x + rw;
  int y1 = y + rh > h ? h : y + rh;
  for (int yy = y0; yy < y1; yy++) {
    uint32_t *row = px + (size_t)yy * (size_t)w;
    for (int xx = x0; xx < x1; xx++) row[xx] = col;
  }
}

static void stroke_rect(uint32_t *px, int w, int h, int x, int y, int rw, int rh, uint32_t col) {
  fill_rect(px, w, h, x, y, rw, 1, col);
  fill_rect(px, w, h, x, y + rh - 1, rw, 1, col);
  fill_rect(px, w, h, x, y, 1, rh, col);
  fill_rect(px, w, h, x + rw - 1, y, 1, rh, col);
}

static void draw_text_clipped(uint32_t *px, int w, int h, int x, int y, const char *s, uint32_t col, int max_chars) {
  if (!s) return;
  for (int i = 0; s[i] && i < max_chars; i++) {
    unsigned char ch = (unsigned char)s[i];
    if (ch < 32u || ch > 126u) ch = '?';
    const uint8_t *cols = HH_FONT5X7[ch - 32u];
    int gx = x + i * 6;
    for (int c = 0; c < 5; c++) {
      int xx = gx + c;
      if (xx < 0 || xx >= w) continue;
      uint8_t bits = cols[c];
      for (int r = 0; r < 7; r++) {
        if ((bits & (1u << r)) == 0u) continue;
        int yy = y + r;
        if (yy >= 0 && yy < h) px[yy * w + xx] = col;
      }
    }
  }
}

static int ci_ends_with(const char *name, const char *ext) {
  size_t nlen = strlen(name);
  size_t elen = strlen(ext);
  if (nlen < elen || elen == 0u) return 0;
  const char *tail = name + nlen - elen;
  for (size_t i = 0; i < elen; i++) {
    if (tolower((unsigned char)tail[i]) != tolower((unsigned char)ext[i])) return 0;
  }
  return 1;
}

static void first_slot_ext(const char *exts_csv, char *out, size_t out_sz) {
  if (out_sz == 0u) return;
  const char *p = exts_csv;
  while (p && (*p == ',' || *p == ';' || *p == ' ')) p++;
  if (!p || !*p) {
    snprintf(out, out_sz, ".%s", DP_HH_STR(DP_HH_EXT));
    return;
  }
  size_t len = 0u;
  while (*p && *p != ',' && *p != ';' && *p != ' ') {
    if (len + 1u < out_sz) out[len++] = *p;
    p++;
  }
  out[len] = '\0';
  if (len == 0u) snprintf(out, out_sz, ".%s", DP_HH_STR(DP_HH_EXT));
}

static void primary_extension(const dp_handheld_state *hh, char *out, size_t out_sz) {
  const char *exts = (hh && hh->info && hh->info->copy_count > 0u && hh->info->copies)
    ? hh->info->copies[0].extensions : NULL;
  first_slot_ext(exts, out, out_sz);
}

static int matches_slot_ext(const char *name, const char *exts_csv, const char *fallback_ext) {
  if (!exts_csv || !exts_csv[0]) return ci_ends_with(name, fallback_ext);
  const char *p = exts_csv;
  while (*p) {
    while (*p == ',' || *p == ';' || *p == ' ') p++;
    if (!*p) break;
    char tok[32];
    size_t tlen = 0u;
    while (*p && *p != ',' && *p != ';' && *p != ' ') {
      if (tlen + 1u < sizeof tok) tok[tlen++] = *p;
      p++;
    }
    tok[tlen] = '\0';
    if (tlen > 0u && ci_ends_with(name, tok)) return 1;
  }
  return 0;
}

static const char *console_label(const dp_handheld_state *hh) {
  if (hh && hh->info && hh->info->console_name && hh->info->console_name[0]) return hh->info->console_name;
  return "Dreamports";
}

static uint32_t console_buttons(const dp_handheld_state *hh, uint32_t neutral) {
#if DP_HH_CONSOLE_GBA
  uint32_t g = 0u;
  if (neutral & DP_HH_BTN_A) g |= 0x001u;
  if (neutral & DP_HH_BTN_B) g |= 0x002u;
  if (neutral & DP_HH_BTN_SELECT) g |= 0x004u;
  if (neutral & DP_HH_BTN_START) g |= 0x008u;
  if (neutral & DP_HH_BTN_RIGHT) g |= 0x010u;
  if (neutral & DP_HH_BTN_LEFT) g |= 0x020u;
  if (neutral & DP_HH_BTN_UP) g |= 0x040u;
  if (neutral & DP_HH_BTN_DOWN) g |= 0x080u;
  if (neutral & DP_HH_BTN_R) g |= 0x100u;
  if (neutral & DP_HH_BTN_L) g |= 0x200u;
  return g;
#else
  /* Plain kits take a bit per button in the console's own order (kit/consoles.js, info->buttons). */
  static const struct { uint32_t neutral; const char *name; } map[] = {
    { DP_HH_BTN_A, "A" }, { DP_HH_BTN_B, "B" }, { DP_HH_BTN_L, "L" }, { DP_HH_BTN_R, "R" },
    { DP_HH_BTN_SELECT, "SELECT" }, { DP_HH_BTN_START, "START" },
    { DP_HH_BTN_UP, "UP" }, { DP_HH_BTN_DOWN, "DOWN" }, { DP_HH_BTN_LEFT, "LEFT" }, { DP_HH_BTN_RIGHT, "RIGHT" }
  };
  uint32_t out = 0u;
  const dp_module_info *info = hh ? hh->info : NULL;
  if (!info || !info->buttons) return 0u;
  for (uint32_t i = 0u; i < info->button_count && i < 32u; i++) {
    const char *name = info->buttons[i];
    if (!name) continue;
    for (size_t k = 0; k < sizeof map / sizeof map[0]; k++) {
      if (strcmp(name, map[k].name) == 0 && (neutral & map[k].neutral)) out |= 1u << i;
    }
  }
  return out;
#endif
}

static void ensure_dir_tree(const char *dir) {
  if (!dir || !dir[0]) return;
  char buf[HH_PATH_MAX];
  snprintf(buf, sizeof buf, "%s", dir);
  size_t len = strlen(buf);
  while (len > 1u && (buf[len - 1u] == '/' || buf[len - 1u] == '\\')) buf[--len] = '\0';
  for (size_t i = 1u; i < len; i++) {
    if (buf[i] == '/' || buf[i] == '\\') {
      if (i > 0u && buf[i - 1u] == ':') continue; /* Preserve ux0: / ms0: / sdmc: drive prefix */
      char saved = buf[i];
      buf[i] = '\0';
      (void)hh_mkdir(buf);
      buf[i] = saved;
    }
  }
  (void)hh_mkdir(buf);
}

static int verify_copy_against_slot(
  dp_handheld_state *hh,
  const char *path,
  const dp_copy_slot *slot,
  char *out_ver,
  size_t ver_sz
) {
  dp_hash_result hres;
  char herr[160];
  if (!dp_hash_file_image(path, slot->kind == DP_COPY_DISC ? 1 : 0, slot->max_bytes, &hres, herr, sizeof herr)) {
    const char *leaf = strrchr(path, '/');
    snprintf(hh->bad_copy_name, sizeof hh->bad_copy_name, "%.127s", leaf ? leaf + 1 : path);
    snprintf(hh->status_msg, sizeof hh->status_msg, "%.240s", herr);
    return 0;
  }
  for (uint32_t v = 0u; v < slot->version_count; v++) {
    const dp_copy_version *ver = &slot->versions[v];
    if (ver->sha1 && strcmp(ver->sha1, hres.sha1) == 0) {
      if (out_ver && ver_sz > 0u) {
        const char *lbl = (ver->title && ver->title[0]) ? ver->title : (ver->name ? ver->name : "Verified");
        snprintf(out_ver, ver_sz, "%s", lbl);
      }
      return 1;
    }
  }
  const char *leaf = strrchr(path, '/');
  snprintf(hh->bad_copy_name, sizeof hh->bad_copy_name, "%.127s", leaf ? leaf + 1 : path);
  snprintf(hh->status_msg, sizeof hh->status_msg, "SHA-1 %.8s did not match expected copy", hres.sha1);
  return 0;
}

static int scan_dir_for_slot(
  dp_handheld_state *hh,
  const char *dir,
  const dp_copy_slot *slot,
  char *out_path,
  size_t path_sz,
  char *out_ver,
  size_t ver_sz
) {
  if (!dir || !dir[0] || !slot) return 0;
  const char *gid = (hh->info && hh->info->game_id) ? hh->info->game_id : "game";
  char ext[32];
  first_slot_ext(slot->extensions, ext, sizeof ext);
  char direct_names[3][160];
  snprintf(direct_names[0], sizeof direct_names[0], "%.120s%s", gid, ext);
  snprintf(direct_names[1], sizeof direct_names[1], "rom%s", ext);
  snprintf(direct_names[2], sizeof direct_names[2], "game%s", ext);

  for (int i = 0; i < 3; i++) {
    snprintf(hh->scan_cand, sizeof hh->scan_cand, "%s/%s", dir, direct_names[i]);
    FILE *probe = fopen(hh->scan_cand, "rb");
    if (!probe) continue;
    fclose(probe);
    if (verify_copy_against_slot(hh, hh->scan_cand, slot, out_ver, ver_sz)) {
      snprintf(out_path, path_sz, "%s", hh->scan_cand);
      return 1;
    }
  }

  DIR *d = opendir(dir);
  if (!d) return 0;
  struct dirent *ent = NULL;
  while ((ent = readdir(d)) != NULL) {
    if (ent->d_name[0] == '.') continue;
    if (!matches_slot_ext(ent->d_name, slot->extensions, ext)) continue;
    snprintf(hh->scan_cand, sizeof hh->scan_cand, "%s/%s", dir, ent->d_name);
    if (verify_copy_against_slot(hh, hh->scan_cand, slot, out_ver, ver_sz)) {
      snprintf(out_path, path_sz, "%s", hh->scan_cand);
      closedir(d);
      return 1;
    }
  }
  closedir(d);
  return 0;
}

static void on_kit_unlock(const char *id, void *userdata) {
  dp_handheld_state *hh = (dp_handheld_state *)userdata;
  if (!hh || !hh->info || !hh->info->achievements || hh->info->achievement_count == 0u) return;
  char err[160];
  int64_t ts = dp_achievements_now_ms();
  int res = dp_achievements_record(
    &hh->ach,
    hh->info->game_id ? hh->info->game_id : "game",
    id,
    ts,
    hh->info->achievements,
    hh->info->achievement_count,
    err,
    sizeof err
  );
  if (res > 0) {
    hh->ach_earned = dp_achievements_count_earned(
      &hh->ach, hh->info->game_id ? hh->info->game_id : "game",
      hh->info->achievements, hh->info->achievement_count
    );
  }
}

static void apply_extras_and_start_point(dp_handheld_state *hh) {
  hh->start_point_buf[0] = '\0';
  size_t pos = 0u;
  for (uint32_t i = 0u; i < hh->extra_count; i++) {
    if (hh->cfg.has_extra_set && hh->cfg.extra_set_fn) {
      hh->cfg.extra_set_fn(i, hh->extra_on[i] ? 1 : 0);
    }
    if (hh->extra_on[i] && hh->info->extras && hh->info->extras[i].id) {
      int n = snprintf(
        hh->start_point_buf + pos,
        sizeof hh->start_point_buf - pos,
        "%s%s=1",
        pos > 0u ? "&" : "",
        hh->info->extras[i].id
      );
      if (n > 0 && pos + (size_t)n < sizeof hh->start_point_buf) pos += (size_t)n;
    }
  }
  kit_host_start_point(hh->start_point_buf);
}

static int try_locate_and_start(dp_handheld_state *hh) {
  if (!hh || !hh->info) return 0;
  hh->bad_copy_name[0] = '\0';
  hh->status_msg[0] = '\0';

  if (hh->info->copy_count == 0u || !hh->info->copies || !hh->info->copies[0].required) {
    snprintf(hh->status_msg, sizeof hh->status_msg, "Game requires no copy.");
    return 0;
  }

  const dp_copy_slot *main_slot = &hh->info->copies[0];
  int found = scan_dir_for_slot(
    hh, hh->data_dir, main_slot,
    hh->copy_path, sizeof hh->copy_path,
    hh->version_label, sizeof hh->version_label
  );
  if (!found && hh->fallback_dir[0]) {
    found = scan_dir_for_slot(
      hh, hh->fallback_dir, main_slot,
      hh->copy_path, sizeof hh->copy_path,
      hh->version_label, sizeof hh->version_label
    );
  }
  if (!found) {
    if (!hh->status_msg[0]) {
      if (main_slot->label && main_slot->label[0]) {
        snprintf(hh->status_msg, sizeof hh->status_msg, "Waiting for %s", main_slot->label);
      } else {
        char ext[32];
        primary_extension(hh, ext, sizeof ext);
        snprintf(hh->status_msg, sizeof hh->status_msg, "Waiting for %s file", ext);
      }
    }
    return 0;
  }

  /* Check optional slots so optional extras unlock cleanly when companion copies are present. */
  uint32_t ec = hh->info->extra_count < HH_MAX_EXTRAS ? hh->info->extra_count : HH_MAX_EXTRAS;
  hh->extra_count = ec;
  for (uint32_t i = 0u; i < ec; i++) {
    const dp_extra_desc *ex = &hh->info->extras[i];
    if (!ex->needs_copy || !ex->needs_copy[0]) {
      hh->extra_avail[i] = 1u;
      hh->extra_on[i] = ex->default_on ? 1u : 0u;
      continue;
    }
    const dp_copy_slot *opt = NULL;
    for (uint32_t s = 1u; s < hh->info->copy_count; s++) {
      if (hh->info->copies[s].id && strcmp(hh->info->copies[s].id, ex->needs_copy) == 0) {
        opt = &hh->info->copies[s];
        break;
      }
    }
    char opt_path[HH_PATH_MAX], opt_ver[64];
    hh->extra_avail[i] = (opt && scan_dir_for_slot(hh, hh->data_dir, opt, opt_path, sizeof opt_path, opt_ver, sizeof opt_ver)) ? 1u : 0u;
    hh->extra_on[i] = (hh->extra_avail[i] && ex->default_on) ? 1u : 0u;
  }

  ensure_dir_tree(hh->data_dir);
  int rate = hh->cfg.audio_rate > 0 ? hh->cfg.audio_rate : 48000;
#if DP_HH_CONSOLE_GBA
  dp_sound_output(rate, 0);
#else
  (void)rate;
  hh->resample_len = 0;
  hh->resample_idx = 0;
  hh->resample_rem = 0;
  hh->resample_out_done = 0;
#endif
  if (!kit_host_save_at(hh->save_path)) {
    snprintf(hh->status_msg, sizeof hh->status_msg, "%.240s", kit_host_problem() ? kit_host_problem() : "Save path error");
    return 0;
  }
  if (!kit_host_copy(hh->copy_path)) {
    snprintf(hh->status_msg, sizeof hh->status_msg, "%.240s", kit_host_problem() ? kit_host_problem() : "Failed reading copy");
    return 0;
  }
  kit_host_on_unlock(on_kit_unlock, hh);
  apply_extras_and_start_point(hh);
  dp_start();

  hh->started = 1;
  hh->phase = DP_HH_PHASE_PLAY;
  hh->last_game_rgba = dp_draw();
  hh->frame_no = 0;
  snprintf(hh->status_msg, sizeof hh->status_msg, "Playing %.80s", hh->version_label[0] ? hh->version_label : "verified copy");
  return 1;
}

static void render_setup_ui(dp_handheld_state *hh) {
  const dp_theme_palette *pal = dp_theme_palette_for(DP_THEME_MODE_DARK);
  fill_rect(hh->ui_rgba, HH_UI_W, HH_UI_H, 0, 0, HH_UI_W, HH_UI_H, pal->page);

  char heading[64];
  const char *title = (hh->info && hh->info->title && hh->info->title[0]) ? hh->info->title : NULL;
  if (!title) {
    snprintf(heading, sizeof heading, "Dreamports %.48s", console_label(hh));
    title = heading;
  }
  fill_rect(hh->ui_rgba, HH_UI_W, HH_UI_H, 8, 8, HH_UI_W - 16, 22, pal->card);
  stroke_rect(hh->ui_rgba, HH_UI_W, HH_UI_H, 8, 8, HH_UI_W - 16, 22, pal->line);
  draw_text_clipped(hh->ui_rgba, HH_UI_W, HH_UI_H, 14, 15, title, pal->ink, 36);

  fill_rect(hh->ui_rgba, HH_UI_W, HH_UI_H, 8, 36, HH_UI_W - 16, 94, pal->card);
  stroke_rect(hh->ui_rgba, HH_UI_W, HH_UI_H, 8, 36, HH_UI_W - 16, 94,
              hh->bad_copy_name[0] ? pal->err : pal->focus);

  draw_text_clipped(hh->ui_rgba, HH_UI_W, HH_UI_H, 14, 44,
                    hh->bad_copy_name[0] ? "Copy check failed:" : "Copy required (bring your own)",
                    hh->bad_copy_name[0] ? pal->err : pal->sky, 36);

  char ext[32];
  primary_extension(hh, ext, sizeof ext);
  if (hh->bad_copy_name[0]) {
    draw_text_clipped(hh->ui_rgba, HH_UI_W, HH_UI_H, 14, 58, hh->bad_copy_name, pal->ink, 36);
    draw_text_clipped(hh->ui_rgba, HH_UI_W, HH_UI_H, 14, 70, hh->status_msg, pal->warn, 36);
  } else {
    char hint[96];
    snprintf(hint, sizeof hint, "Place your legal %s file in:", ext);
    draw_text_clipped(hh->ui_rgba, HH_UI_W, HH_UI_H, 14, 58, hint, pal->ink, 36);
    draw_text_clipped(hh->ui_rgba, HH_UI_W, HH_UI_H, 14, 70, hh->display_folder, pal->ok, 36);
  }

  const char *gid = (hh->info && hh->info->game_id) ? hh->info->game_id : "game";
  char fname[96];
  snprintf(fname, sizeof fname, "Name: %.30s%s", gid, ext);
  draw_text_clipped(hh->ui_rgba, HH_UI_W, HH_UI_H, 14, 88, fname, pal->dim, 36);
  draw_text_clipped(hh->ui_rgba, HH_UI_W, HH_UI_H, 14, 102, "No game files are bundled here.", pal->dim, 36);

  fill_rect(hh->ui_rgba, HH_UI_W, HH_UI_H, 8, 136, HH_UI_W - 16, 16, pal->chip);
  draw_text_clipped(hh->ui_rgba, HH_UI_W, HH_UI_H, 14, 140, "A/Cross: Retry scan   B/Circle: Exit", pal->on_chip, 36);
}

static void render_pause_ui(dp_handheld_state *hh) {
  const dp_theme_palette *pal = dp_theme_palette_for(DP_THEME_MODE_DARK);
  fill_rect(hh->ui_rgba, HH_UI_W, HH_UI_H, 0, 0, HH_UI_W, HH_UI_H, pal->page);

  fill_rect(hh->ui_rgba, HH_UI_W, HH_UI_H, 8, 6, HH_UI_W - 16, 20, pal->card);
  stroke_rect(hh->ui_rgba, HH_UI_W, HH_UI_H, 8, 6, HH_UI_W - 16, 20, pal->line);
  draw_text_clipped(hh->ui_rgba, HH_UI_W, HH_UI_H, 14, 12,
                    (hh->info && hh->info->title) ? hh->info->title : "Paused", pal->ink, 35);

  int total_rows = 4 + (int)hh->extra_count;
  int visible = 5;
  int scroll = hh->pause_focus >= visible ? hh->pause_focus - (visible - 1) : 0;
  for (int slot = 0; slot < visible; slot++) {
    int row = scroll + slot;
    if (row >= total_rows) break;
    int y = 32 + slot * 21;
    int foc = (row == hh->pause_focus);
    fill_rect(hh->ui_rgba, HH_UI_W, HH_UI_H, 8, y, HH_UI_W - 16, 18, foc ? pal->hover : pal->card);
    stroke_rect(hh->ui_rgba, HH_UI_W, HH_UI_H, 8, y, HH_UI_W - 16, 18, foc ? pal->focus : pal->line);

    char lbl[48];
    uint32_t col = pal->ink;
    if (row == 0) {
      snprintf(lbl, sizeof lbl, "Resume game");
      col = pal->ok;
    } else if (row == 1) {
      snprintf(lbl, sizeof lbl, "Screen: %s", hh->integer_scale ? "Integer pixels" : "Fit screen");
    } else if (row >= 2 && row < 2 + (int)hh->extra_count) {
      uint32_t ei = (uint32_t)(row - 2);
      const char *ename = (hh->info->extras && hh->info->extras[ei].name) ? hh->info->extras[ei].name : "Extra";
      if (!hh->extra_avail[ei]) {
        snprintf(lbl, sizeof lbl, "%.22s: Missing copy", ename);
        col = pal->dim;
      } else {
        snprintf(lbl, sizeof lbl, "%.24s: %s", ename, hh->extra_on[ei] ? "ON" : "OFF");
        col = hh->extra_on[ei] ? pal->ok : pal->ink;
      }
    } else if (row == 2 + (int)hh->extra_count) {
      snprintf(lbl, sizeof lbl, "Trophies: %u / %u", (unsigned)hh->ach_earned, (unsigned)hh->ach_total);
      col = pal->sky;
    } else {
      snprintf(lbl, sizeof lbl, "Save and exit");
      col = pal->warn;
    }
    draw_text_clipped(hh->ui_rgba, HH_UI_W, HH_UI_H, 14, y + 6, lbl, col, 35);
  }

  draw_text_clipped(hh->ui_rgba, HH_UI_W, HH_UI_H, 10, 146, "A: Select/Toggle   B: Resume game", pal->dim, 37);
}

static int16_t clamp_s16_sample(float v) {
  if (!isfinite(v)) return 0;
  float scaled = v * 32767.0f;
  if (scaled >= 32767.0f) return 32767;
  if (scaled <= -32768.0f) return -32768;
  return (int16_t)(scaled >= 0.0f ? (scaled + 0.5f) : (scaled - 0.5f));
}

static void clear_handheld_audio(dp_handheld_state *hh) {
  if (!hh) return;
  hh->audio_rd = 0;
  hh->audio_wr = 0;
  hh->audio_count = 0;
  hh->audio_last_l = 0;
  hh->audio_last_r = 0;
}

static void mix_frame_audio(dp_handheld_state *hh) {
  int rate = hh->cfg.audio_rate > 0 ? hh->cfg.audio_rate : 48000;
  uint32_t ft = (hh->info && hh->info->frame_ticks) ? hh->info->frame_ticks : 1u;
  uint32_t fc = (hh->info && hh->info->frame_clock) ? hh->info->frame_clock : 60u;
#if DP_HH_CONSOLE_GBA
  double spf = (double)rate * ((double)ft / (double)fc);
  long long prev_tot = (long long)floor((double)hh->frame_no * spf);
  long long next_tot = (long long)floor((double)(hh->frame_no + 1) * spf);
  int count = (int)(next_tot - prev_tot);
  if (count <= 0) return;

  /* Trim excess cleanly to half capacity once on overrun instead of dropping single samples continuously. */
  if (hh->audio_count + count > HH_AUDIO_FIFO_CAP) {
    int target = HH_AUDIO_FIFO_CAP / 2;
    if (target + count > HH_AUDIO_FIFO_CAP) target = HH_AUDIO_FIFO_CAP - count;
    if (target < 0) target = 0;
    if (hh->audio_count > target) {
      int drop = hh->audio_count - target;
      hh->audio_rd = (hh->audio_rd + drop) % HH_AUDIO_FIFO_CAP;
      hh->audio_count -= drop;
    }
  }

  int max = dp_sound_render_max();
  int running = dp_sound_running();
  for (int done = 0; done < count;) {
    int now = count - done;
    if (max > 0 && now > max) now = max;
    if (now > 512) now = 512;
    const float *s = running ? dp_sound_render(now) : NULL;
    for (int i = 0; i < now; i++) {
      int16_t sl = (s && max > 0) ? clamp_s16_sample(s[i]) : 0;
      int16_t sr = (s && max > 0) ? clamp_s16_sample(s[max + i]) : 0;
      if (hh->audio_count >= HH_AUDIO_FIFO_CAP) {
        hh->audio_rd = (hh->audio_rd + 1) % HH_AUDIO_FIFO_CAP;
        hh->audio_count--;
      }
      int pos = hh->audio_wr * 2;
      hh->audio_fifo[pos] = sl;
      hh->audio_fifo[pos + 1] = sr;
      hh->audio_wr = (hh->audio_wr + 1) % HH_AUDIO_FIFO_CAP;
      hh->audio_count++;
    }
    done += now;
  }
#else
  /* Plain kits mix at the console's own rate; resample to the device's rate, its place kept in whole numbers so it never drifts. */
  int source_rate = DP_HH_SOUND_RATE;
  uint64_t src_num = (uint64_t)source_rate * (uint64_t)ft;
  uint64_t out_num = (uint64_t)rate * (uint64_t)ft;
  uint64_t den = (uint64_t)fc;
  long long prev_src = (long long)(((uint64_t)hh->frame_no * src_num) / den);
  long long next_src = (long long)(((uint64_t)(hh->frame_no + 1) * src_num) / den);
  int src_count = (int)(next_src - prev_src);

  int max = dp_sound_render_max();
  if (max > 0) {
    int need = src_count;
    while (need > 0 && hh->resample_len < HH_RESAMPLE_CAP) {
      int now = need < max ? need : max;
      if (now > HH_RESAMPLE_CAP - hh->resample_len) now = HH_RESAMPLE_CAP - hh->resample_len;
      if (now <= 0) break;
      const float *s = dp_sound_render(now);
      if (!s) break;
      for (int i = 0; i < now; i++) {
        hh->resample_l[hh->resample_len + i] = s[i];
        hh->resample_r[hh->resample_len + i] = s[max + i];
      }
      hh->resample_len += now;
      need -= now;
    }
  }

  long long target = (long long)(((uint64_t)(hh->frame_no + 1) * out_num) / den);
  int want = target > hh->resample_out_done ? (int)(target - hh->resample_out_done) : 0;
  if (hh->audio_count + want > HH_AUDIO_FIFO_CAP) {
    int room = HH_AUDIO_FIFO_CAP / 2;
    if (room + want > HH_AUDIO_FIFO_CAP) room = HH_AUDIO_FIFO_CAP - want;
    if (room < 0) room = 0;
    if (hh->audio_count > room) {
      int drop = hh->audio_count - room;
      hh->audio_rd = (hh->audio_rd + drop) % HH_AUDIO_FIFO_CAP;
      hh->audio_count -= drop;
    }
  }

  int step_whole = source_rate / rate, step_rem = source_rate % rate;
  float inv_rate = 1.0f / (float)rate;
  while (hh->resample_out_done < target) {
    int idx = hh->resample_idx, rem = hh->resample_rem;
    if (idx >= hh->resample_len) break;
    if (rem != 0 && idx + 1 >= hh->resample_len) break;
    float frac = rem ? (float)rem * inv_rate : 0.0f;
    float l0 = hh->resample_l[idx], r0 = hh->resample_r[idx];
    float l1 = rem ? hh->resample_l[idx + 1] : l0;
    float r1 = rem ? hh->resample_r[idx + 1] : r0;
    int16_t sl = clamp_s16_sample(l0 + (l1 - l0) * frac);
    int16_t sr = clamp_s16_sample(r0 + (r1 - r0) * frac);
    if (hh->audio_count >= HH_AUDIO_FIFO_CAP) {
      hh->audio_rd = (hh->audio_rd + 1) % HH_AUDIO_FIFO_CAP;
      hh->audio_count--;
    }
    int pos = hh->audio_wr * 2;
    hh->audio_fifo[pos] = sl;
    hh->audio_fifo[pos + 1] = sr;
    hh->audio_wr = (hh->audio_wr + 1) % HH_AUDIO_FIFO_CAP;
    hh->audio_count++;
    hh->resample_idx += step_whole;
    hh->resample_rem += step_rem;
    if (hh->resample_rem >= rate) {
      hh->resample_rem -= rate;
      hh->resample_idx++;
    }
    hh->resample_out_done++;
  }

  int drop = hh->resample_idx;
  if (drop > hh->resample_len) drop = hh->resample_len;
  if (drop > 0) {
    int remain = hh->resample_len - drop;
    if (remain > 0) {
      memmove(hh->resample_l, hh->resample_l + drop, (size_t)remain * sizeof(float));
      memmove(hh->resample_r, hh->resample_r + drop, (size_t)remain * sizeof(float));
    }
    hh->resample_len = remain;
    hh->resample_idx -= drop;
  }
#endif
}

static void toggle_extra(dp_handheld_state *hh, uint32_t idx) {
  if (idx >= hh->extra_count || !hh->extra_avail[idx]) return;
  hh->extra_on[idx] = hh->extra_on[idx] ? 0u : 1u;
  apply_extras_and_start_point(hh);
}

static void handle_3ds_touch(dp_handheld_state *hh, int tx, int ty) {
  if (tx >= 16 && tx < 154 && ty >= 134 && ty < 164) {
    hh->integer_scale = !hh->integer_scale;
  } else if (tx >= 166 && tx < 304 && ty >= 134 && ty < 164) {
    if (hh->started) {
      hh->phase = (hh->phase == DP_HH_PHASE_PLAY) ? DP_HH_PHASE_PAUSE : DP_HH_PHASE_PLAY;
      hh->pause_focus = 0;
      if (hh->phase == DP_HH_PHASE_PAUSE) clear_handheld_audio(hh);
    } else {
      (void)try_locate_and_start(hh);
    }
  } else if (tx >= 16 && tx < 154 && ty >= 172 && ty < 198) {
    toggle_extra(hh, 0u);
  } else if (tx >= 166 && tx < 304 && ty >= 172 && ty < 198) {
    toggle_extra(hh, 1u);
  } else if (tx >= 16 && tx < 304 && ty >= 206 && ty < 230) {
    hh->should_exit = 1;
  }
}

dp_handheld_state *dp_handheld_create(const dp_handheld_config *cfg) {
  if (!cfg || !cfg->info) return NULL;
  dp_handheld_state *hh = (dp_handheld_state *)calloc(1u, sizeof *hh);
  if (!hh) return NULL;

  hh->cfg = *cfg;
  hh->info = cfg->info;
  hh->integer_scale = 1;
  hh->game_w = hh->info->screen_width > 0 ? hh->info->screen_width : HH_UI_W;
  hh->game_h = hh->info->screen_height > 0 ? hh->info->screen_height : HH_UI_H;

  const char *gid = (hh->info->game_id && hh->info->game_id[0]) ? hh->info->game_id : "game";
  if (cfg->data_dir && cfg->data_dir[0]) {
    snprintf(hh->data_dir, sizeof hh->data_dir, "%s", cfg->data_dir);
  } else {
    snprintf(hh->data_dir, sizeof hh->data_dir, ".");
  }
  if (cfg->fallback_dir && cfg->fallback_dir[0]) {
    snprintf(hh->fallback_dir, sizeof hh->fallback_dir, "%s", cfg->fallback_dir);
  }
  if (cfg->display_folder && cfg->display_folder[0]) {
    snprintf(hh->display_folder, sizeof hh->display_folder, "%s", cfg->display_folder);
  } else {
    snprintf(hh->display_folder, sizeof hh->display_folder, "%s", hh->data_dir);
  }

  snprintf(hh->save_path, sizeof hh->save_path, "%s/%.64s.sav", hh->data_dir, gid);
  snprintf(hh->ach_path, sizeof hh->ach_path, "%s/achievements.jsonl", hh->data_dir);

  ensure_dir_tree(hh->data_dir);
  char aerr[128];
  (void)dp_achievements_load(&hh->ach, hh->ach_path, aerr, sizeof aerr);
  hh->ach_total = hh->info->achievement_count;
  hh->ach_earned = hh->info->achievements
    ? dp_achievements_count_earned(&hh->ach, gid, hh->info->achievements, hh->info->achievement_count)
    : 0u;

  if (!try_locate_and_start(hh)) {
    hh->phase = DP_HH_PHASE_SETUP;
    render_setup_ui(hh);
  }
  return hh;
}

void dp_handheld_destroy(dp_handheld_state *hh) {
  if (!hh) return;
  kit_host_on_unlock(NULL, NULL);
  dp_achievements_free(&hh->ach);
  free(hh);
}

dp_handheld_phase dp_handheld_get_phase(const dp_handheld_state *hh) {
  return hh ? hh->phase : DP_HH_PHASE_SETUP;
}

int dp_handheld_get_integer_scale(const dp_handheld_state *hh) {
  return hh ? hh->integer_scale : 1;
}

void dp_handheld_set_integer_scale(dp_handheld_state *hh, int integer_scale) {
  if (hh) hh->integer_scale = integer_scale ? 1 : 0;
}

uint32_t dp_handheld_saves_count(const dp_handheld_state *hh) {
  (void)hh;
  return kit_host_saves();
}

void dp_handheld_trophy_counts(const dp_handheld_state *hh, uint32_t *out_earned, uint32_t *out_total) {
  if (out_earned) *out_earned = hh ? hh->ach_earned : 0u;
  if (out_total) *out_total = hh ? hh->ach_total : 0u;
}

const char *dp_handheld_status_text(const dp_handheld_state *hh) {
  return hh ? hh->status_msg : "";
}

int dp_handheld_step(dp_handheld_state *hh, const dp_handheld_input *in) {
  if (!hh) return 0;
  dp_handheld_input def;
  memset(&def, 0, sizeof def);
  const dp_handheld_input *ev = in ? in : &def;

  int edge_chord = ev->menu_chord && !hh->prev_menu_chord;
  int edge_up = ev->ui_up && !hh->prev_up;
  int edge_down = ev->ui_down && !hh->prev_down;
  int edge_left = ev->ui_left && !hh->prev_left;
  int edge_right = ev->ui_right && !hh->prev_right;
  int edge_accept = ev->ui_accept && !hh->prev_accept;
  int edge_back = ev->ui_back && !hh->prev_back;
  int edge_touch = ev->touch_down && !hh->prev_touch_down;

  hh->prev_menu_chord = ev->menu_chord ? 1 : 0;
  hh->prev_up = ev->ui_up ? 1 : 0;
  hh->prev_down = ev->ui_down ? 1 : 0;
  hh->prev_left = ev->ui_left ? 1 : 0;
  hh->prev_right = ev->ui_right ? 1 : 0;
  hh->prev_accept = ev->ui_accept ? 1 : 0;
  hh->prev_back = ev->ui_back ? 1 : 0;
  hh->prev_touch_down = ev->touch_down ? 1 : 0;

  if (hh->cfg.target == DP_HH_3DS && edge_touch) {
    handle_3ds_touch(hh, ev->touch_x, ev->touch_y);
  }
  if (hh->should_exit) return 0;

  if (hh->phase == DP_HH_PHASE_SETUP) {
    if (edge_back) return 0;
    if (edge_accept) {
      if (try_locate_and_start(hh)) return 1;
    }
    render_setup_ui(hh);
    return 1;
  }

  if (edge_chord) {
    hh->phase = (hh->phase == DP_HH_PHASE_PLAY) ? DP_HH_PHASE_PAUSE : DP_HH_PHASE_PLAY;
    hh->pause_focus = 0;
    if (hh->phase == DP_HH_PHASE_PAUSE) {
      clear_handheld_audio(hh);
      render_pause_ui(hh);
      return 1;
    }
  }

  if (hh->phase == DP_HH_PHASE_PAUSE) {
    int total_rows = 4 + (int)hh->extra_count;
    if (edge_up) hh->pause_focus = (hh->pause_focus + total_rows - 1) % total_rows;
    if (edge_down) hh->pause_focus = (hh->pause_focus + 1) % total_rows;
    if (edge_back) {
      hh->phase = DP_HH_PHASE_PLAY;
      return 1;
    }
    if (edge_accept || edge_left || edge_right) {
      if (hh->pause_focus == 0 && edge_accept) {
        hh->phase = DP_HH_PHASE_PLAY;
        return 1;
      } else if (hh->pause_focus == 1) {
        hh->integer_scale = !hh->integer_scale;
      } else if (hh->pause_focus >= 2 && hh->pause_focus < 2 + (int)hh->extra_count) {
        toggle_extra(hh, (uint32_t)(hh->pause_focus - 2));
      } else if (hh->pause_focus == total_rows - 1 && edge_accept) {
        hh->should_exit = 1;
        return 0;
      }
    }
    render_pause_ui(hh);
    return 1;
  }

  uint32_t buttons = console_buttons(hh, ev->buttons);
#if DP_HH_CONSOLE_GBA
  dp_vblank_keys(buttons);
#endif
  (void)kit_host_frame(buttons, NULL, NULL);
  hh->last_game_rgba = dp_draw();
  mix_frame_audio(hh);
  hh->frame_no++;
  return 1;
}

const uint32_t *dp_handheld_video_rgba(const dp_handheld_state *hh, int *out_w, int *out_h) {
  if (!hh) return NULL;
  if (hh->phase == DP_HH_PHASE_PLAY && hh->last_game_rgba) {
    if (out_w) *out_w = hh->game_w;
    if (out_h) *out_h = hh->game_h;
    return hh->last_game_rgba;
  }
  if (out_w) *out_w = HH_UI_W;
  if (out_h) *out_h = HH_UI_H;
  return hh->ui_rgba;
}

int dp_handheld_audio_available(const dp_handheld_state *hh) {
  return hh ? hh->audio_count : 0;
}

int dp_handheld_sound_pcm16(dp_handheld_state *hh, int16_t *out_stereo, int want_frames) {
  if (!hh || !out_stereo || want_frames <= 0) return 0;
  int take = want_frames < hh->audio_count ? want_frames : hh->audio_count;
  for (int i = 0; i < take; i++) {
    int pos = hh->audio_rd * 2;
    int16_t l = hh->audio_fifo[pos];
    int16_t r = hh->audio_fifo[pos + 1];
    out_stereo[i * 2] = l;
    out_stereo[i * 2 + 1] = r;
    hh->audio_last_l = l;
    hh->audio_last_r = r;
    hh->audio_rd = (hh->audio_rd + 1) % HH_AUDIO_FIFO_CAP;
  }
  hh->audio_count -= take;
  /* Fade tail smoothly to zero on underrun instead of stepping abruptly. */
  int rem = want_frames - take;
  if (rem > 0) {
    int fade_len = rem < 64 ? rem : 64;
    for (int j = 0; j < rem; j++) {
      int idx = (take + j) * 2;
      if (j < fade_len && (hh->audio_last_l != 0 || hh->audio_last_r != 0)) {
        int scale = fade_len - 1 - j;
        out_stereo[idx] = (int16_t)(((int32_t)hh->audio_last_l * scale) / fade_len);
        out_stereo[idx + 1] = (int16_t)(((int32_t)hh->audio_last_r * scale) / fade_len);
      } else {
        out_stereo[idx] = 0;
        out_stereo[idx + 1] = 0;
      }
    }
    hh->audio_last_l = 0;
    hh->audio_last_r = 0;
  }
  return take;
}

static void compute_scale_rect(int src_w, int src_h, int dst_w, int dst_h, int integer_scale,
                               int *ox, int *oy, int *ow, int *oh) {
  double sx = (double)dst_w / (double)src_w;
  double sy = (double)dst_h / (double)src_h;
  double fit = sx < sy ? sx : sy;
  double scale = (integer_scale && fit >= 1.0) ? floor(fit) : fit;
  int w = (int)floor((double)src_w * scale + 0.5);
  int h = (int)floor((double)src_h * scale + 0.5);
  if (w < 1) w = 1;
  if (h < 1) h = 1;
  if (w > dst_w) w = dst_w;
  if (h > dst_h) h = dst_h;
  *ox = (dst_w - w) / 2;
  *oy = (dst_h - h) / 2;
  *ow = w;
  *oh = h;
}

#define HH_BLIT_CACHE_MAX 1024
typedef struct {
  int valid;
  int src_w, src_h, dst_w, dst_h, integer_scale;
  int ox, oy, ow, oh;
  int xmap[HH_BLIT_CACHE_MAX];
  int ymap[HH_BLIT_CACHE_MAX];
} hh_blit_cache;
static hh_blit_cache hh_blit;

static void blit_fill_black(uint32_t *p, int n) {
  for (int i = 0; i < n; i++) p[i] = 0xFF000000u;
}

void dp_handheld_blit_rgba8888_ex(
  const uint32_t *src,
  int src_w,
  int src_h,
  uint32_t *dst,
  int dst_w,
  int dst_h,
  int dst_stride_pixels,
  int integer_scale,
  int clear_borders
) {
  if (!dst || dst_w <= 0 || dst_h <= 0 || dst_stride_pixels < dst_w) return;
  if (!src || src_w <= 0 || src_h <= 0) {
    if (clear_borders) {
      for (int y = 0; y < dst_h; y++) blit_fill_black(dst + (size_t)y * (size_t)dst_stride_pixels, dst_w);
    }
    return;
  }
  int is_int = integer_scale ? 1 : 0;
  int maxed = dst_w <= HH_BLIT_CACHE_MAX && dst_h <= HH_BLIT_CACHE_MAX;
  int ox = 0, oy = 0, ow = 0, oh = 0;
  if (maxed) {
    if (!hh_blit.valid || hh_blit.src_w != src_w || hh_blit.src_h != src_h ||
        hh_blit.dst_w != dst_w || hh_blit.dst_h != dst_h || hh_blit.integer_scale != is_int) {
      compute_scale_rect(src_w, src_h, dst_w, dst_h, is_int, &hh_blit.ox, &hh_blit.oy, &hh_blit.ow, &hh_blit.oh);
      hh_blit.src_w = src_w; hh_blit.src_h = src_h;
      hh_blit.dst_w = dst_w; hh_blit.dst_h = dst_h; hh_blit.integer_scale = is_int;
      for (int dx = 0; dx < hh_blit.ow; dx++) hh_blit.xmap[dx] = (int)(((long long)dx * src_w) / hh_blit.ow);
      for (int dy = 0; dy < hh_blit.oh; dy++) hh_blit.ymap[dy] = (int)(((long long)dy * src_h) / hh_blit.oh);
      hh_blit.valid = 1;
    }
    ox = hh_blit.ox; oy = hh_blit.oy; ow = hh_blit.ow; oh = hh_blit.oh;
  } else {
    compute_scale_rect(src_w, src_h, dst_w, dst_h, is_int, &ox, &oy, &ow, &oh);
  }

  if (clear_borders) {
    for (int y = 0; y < oy; y++) blit_fill_black(dst + (size_t)y * (size_t)dst_stride_pixels, dst_w);
    for (int y = oy; y < oy + oh; y++) {
      uint32_t *row = dst + (size_t)y * (size_t)dst_stride_pixels;
      if (ox > 0) blit_fill_black(row, ox);
      if (ox + ow < dst_w) blit_fill_black(row + ox + ow, dst_w - ox - ow);
    }
    for (int y = oy + oh; y < dst_h; y++) blit_fill_black(dst + (size_t)y * (size_t)dst_stride_pixels, dst_w);
  }

  int prev_sy = -1;
  int identity_x = ow == src_w;
  for (int dy = 0; dy < oh; dy++) {
    int sy = maxed ? hh_blit.ymap[dy] : (int)(((long long)dy * src_h) / oh);
    uint32_t *drow = dst + (size_t)(oy + dy) * (size_t)dst_stride_pixels + ox;
    if (dy > 0 && sy == prev_sy) {
      memcpy(drow, drow - dst_stride_pixels, (size_t)ow * sizeof(uint32_t));
      continue;
    }
    const uint32_t *srow = src + (size_t)sy * (size_t)src_w;
    if (identity_x) {
      int dx = 0;
      for (; dx + 4 <= ow; dx += 4) {
        drow[dx + 0] = srow[dx + 0] | 0xFF000000u;
        drow[dx + 1] = srow[dx + 1] | 0xFF000000u;
        drow[dx + 2] = srow[dx + 2] | 0xFF000000u;
        drow[dx + 3] = srow[dx + 3] | 0xFF000000u;
      }
      for (; dx < ow; dx++) drow[dx] = srow[dx] | 0xFF000000u;
    } else {
      for (int dx = 0; dx < ow; dx++) {
        int sx = maxed ? hh_blit.xmap[dx] : (int)(((long long)dx * src_w) / ow);
        drow[dx] = srow[sx] | 0xFF000000u;
      }
    }
    prev_sy = sy;
  }
}

void dp_handheld_blit_rgba8888(
  const uint32_t *src,
  int src_w,
  int src_h,
  uint32_t *dst,
  int dst_w,
  int dst_h,
  int dst_stride_pixels,
  int integer_scale
) {
  dp_handheld_blit_rgba8888_ex(src, src_w, src_h, dst, dst_w, dst_h, dst_stride_pixels, integer_scale, 1);
}

static void write_rotated_bgr8(const uint32_t *rgba, int w, int h, uint8_t *dst_bgr8) {
  for (int x = 0; x < w; x++) {
    for (int y = 0; y < h; y++) {
      uint32_t px = rgba[(size_t)y * (size_t)w + (size_t)x];
      uint8_t r = (uint8_t)(px & 0xFFu);
      uint8_t g = (uint8_t)((px >> 8) & 0xFFu);
      uint8_t b = (uint8_t)((px >> 16) & 0xFFu);
      size_t off = ((size_t)x * (size_t)h + (size_t)(h - 1 - y)) * 3u;
      dst_bgr8[off + 0u] = b;
      dst_bgr8[off + 1u] = g;
      dst_bgr8[off + 2u] = r;
    }
  }
}

void dp_handheld_blit_3ds_top_bgr8(
  const uint32_t *src,
  int src_w,
  int src_h,
  uint8_t *dst_bgr8,
  int integer_scale
) {
  if (!dst_bgr8) return;
  const int tw = 400;
  const int th = 240;
  memset(dst_bgr8, 0, (size_t)tw * (size_t)th * 3u);
  if (!src || src_w <= 0 || src_h <= 0) return;

  int ox = 0, oy = 0, ow = 0, oh = 0;
  compute_scale_rect(src_w, src_h, tw, th, integer_scale, &ox, &oy, &ow, &oh);
  for (int dy = 0; dy < oh; dy++) {
    int sy = (int)(((long long)dy * src_h) / oh);
    const uint32_t *srow = src + (size_t)sy * (size_t)src_w;
    int screen_y = oy + dy;
    int rev_y = th - 1 - screen_y;
    for (int dx = 0; dx < ow; dx++) {
      int sx = (int)(((long long)dx * src_w) / ow);
      uint32_t px = srow[sx];
      int screen_x = ox + dx;
      size_t off = ((size_t)screen_x * (size_t)th + (size_t)rev_y) * 3u;
      dst_bgr8[off + 0u] = (uint8_t)((px >> 16) & 0xFFu);
      dst_bgr8[off + 1u] = (uint8_t)((px >> 8) & 0xFFu);
      dst_bgr8[off + 2u] = (uint8_t)(px & 0xFFu);
    }
  }
}

void dp_handheld_render_3ds_bottom_bgr8(dp_handheld_state *hh, uint8_t *dst_bgr8) {
  if (!hh || !dst_bgr8) return;
  const dp_theme_palette *pal = dp_theme_palette_for(DP_THEME_MODE_DARK);
  fill_rect(hh->bottom_rgba, HH_3DS_BOT_W, HH_3DS_BOT_H, 0, 0, HH_3DS_BOT_W, HH_3DS_BOT_H, pal->page);

  char heading[64];
  const char *title = (hh->info && hh->info->title && hh->info->title[0]) ? hh->info->title : NULL;
  if (!title) {
    snprintf(heading, sizeof heading, "Dreamports %.48s", console_label(hh));
    title = heading;
  }
  fill_rect(hh->bottom_rgba, HH_3DS_BOT_W, HH_3DS_BOT_H, 16, 12, 288, 28, pal->card);
  stroke_rect(hh->bottom_rgba, HH_3DS_BOT_W, HH_3DS_BOT_H, 16, 12, 288, 28, pal->line);
  draw_text_clipped(hh->bottom_rgba, HH_3DS_BOT_W, HH_3DS_BOT_H, 24, 22, title, pal->ink, 44);

  fill_rect(hh->bottom_rgba, HH_3DS_BOT_W, HH_3DS_BOT_H, 16, 48, 288, 76, pal->card);
  stroke_rect(hh->bottom_rgba, HH_3DS_BOT_W, HH_3DS_BOT_H, 16, 48, 288, 76, pal->line);
  draw_text_clipped(hh->bottom_rgba, HH_3DS_BOT_W, HH_3DS_BOT_H, 24, 58, hh->status_msg,
                    hh->started ? pal->ok : pal->warn, 44);

  char stats[64];
  snprintf(stats, sizeof stats, "Saves: %u   Trophies: %u/%u",
           (unsigned)kit_host_saves(), (unsigned)hh->ach_earned, (unsigned)hh->ach_total);
  draw_text_clipped(hh->bottom_rgba, HH_3DS_BOT_W, HH_3DS_BOT_H, 24, 78, stats, pal->sky, 44);
  draw_text_clipped(hh->bottom_rgba, HH_3DS_BOT_W, HH_3DS_BOT_H, 24, 98, "Hold L+R+Select+Start for menu", pal->dim, 44);

  fill_rect(hh->bottom_rgba, HH_3DS_BOT_W, HH_3DS_BOT_H, 16, 134, 138, 30, pal->chip);
  stroke_rect(hh->bottom_rgba, HH_3DS_BOT_W, HH_3DS_BOT_H, 16, 134, 138, 30, pal->focus);
  draw_text_clipped(hh->bottom_rgba, HH_3DS_BOT_W, HH_3DS_BOT_H, 24, 145,
                    hh->integer_scale ? "Screen: Integer" : "Screen: Fit", pal->on_chip, 20);

  fill_rect(hh->bottom_rgba, HH_3DS_BOT_W, HH_3DS_BOT_H, 166, 134, 138, 30, pal->act);
  stroke_rect(hh->bottom_rgba, HH_3DS_BOT_W, HH_3DS_BOT_H, 166, 134, 138, 30, pal->focus);
  draw_text_clipped(hh->bottom_rgba, HH_3DS_BOT_W, HH_3DS_BOT_H, 174, 145,
                    hh->phase == DP_HH_PHASE_PAUSE ? "Resume" : (hh->started ? "Menu" : "Retry copy"),
                    pal->on_act, 20);

  for (uint32_t i = 0u; i < 2u; i++) {
    int bx = i == 0u ? 16 : 166;
    fill_rect(hh->bottom_rgba, HH_3DS_BOT_W, HH_3DS_BOT_H, bx, 172, 138, 26, pal->card_dim);
    stroke_rect(hh->bottom_rgba, HH_3DS_BOT_W, HH_3DS_BOT_H, bx, 172, 138, 26, pal->line);
    if (i < hh->extra_count && hh->info && hh->info->extras) {
      char elbl[24];
      snprintf(elbl, sizeof elbl, "%.14s: %s",
               hh->info->extras[i].name ? hh->info->extras[i].name : "Extra",
               !hh->extra_avail[i] ? "Lock" : (hh->extra_on[i] ? "ON" : "OFF"));
      draw_text_clipped(hh->bottom_rgba, HH_3DS_BOT_W, HH_3DS_BOT_H, bx + 8, 181, elbl,
                        hh->extra_on[i] ? pal->ok : pal->ink, 20);
    } else {
      draw_text_clipped(hh->bottom_rgba, HH_3DS_BOT_W, HH_3DS_BOT_H, bx + 8, 181, "No extra", pal->dim, 20);
    }
  }

  fill_rect(hh->bottom_rgba, HH_3DS_BOT_W, HH_3DS_BOT_H, 16, 206, 288, 24, pal->chip);
  stroke_rect(hh->bottom_rgba, HH_3DS_BOT_W, HH_3DS_BOT_H, 16, 206, 288, 24, pal->err);
  draw_text_clipped(hh->bottom_rgba, HH_3DS_BOT_W, HH_3DS_BOT_H, 118, 214, "Save and exit", pal->warn, 20);

  write_rotated_bgr8(hh->bottom_rgba, HH_3DS_BOT_W, HH_3DS_BOT_H, dst_bgr8);
}
