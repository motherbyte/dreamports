/*
 * The drifting rows of pixel-art scenes behind the launcher, as dreamports.net shows them
 * (the site's first launcher): the same rows, the
 * same scenes in the same places (label_scenes.c), tinted the site's blue, fainter around the game,
 * each row gliding the other way from the one below it at the site's own pace.
 * Pure C11, zero SDL3 headers.
 *
 * SPDX-License-Identifier: MIT
 */

#include "labels_bg.h"

#include "canvas.h"
#include "label_scenes.h"
#include "media.h"
#include "tokens.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define LABEL_ROW_H DP_TOK_LABEL_ROW_H
#define LABEL_PLACE_W DP_TOK_LABEL_PLACE_W
/* the site's first launcher DAYS: each community label shows for 30 UTC days from its start date */
#define LABEL_ACTIVE_DAYS ((int64_t)DP_TOK_LABEL_ACTIVE_DAYS)
#define LABEL_DAY_MS (24LL * 60LL * 60LL * 1000LL)
#define LABEL_MAX_JSON_BYTES (1024u * 1024u)
#define LABEL_MAX_ITEMS 256
/* the site's first launcher SPEED: pixels a second */
#define LABEL_SPEED_PX DP_TOK_LABEL_SPEED_PX
/* the site's first launcher waits this long after the window's size last changed before it draws the rows again, in milliseconds */
#define LABEL_SETTLE_MS DP_TOK_LABEL_SETTLE_MS

/* One row: its untinted picture, light/dark tinted caches, and how it moves. */
typedef struct label_strip {
  int half;            /* the picture's width: the row's places together, shown again and again */
  uint8_t *raw_rgba;   /* half x LABEL_ROW_H x 4 untinted RGBA (freed once both light & dark tints exist) */
  uint32_t *pixels[2]; /* [0] light, [1] dark: half x LABEL_ROW_H, tinted (A in high byte) */
  uint64_t keys[2];    /* the graphics card's names for them (canvas.h) */
  uint64_t period;     /* how long the row takes to move `half` pixels, in milliseconds */
  uint64_t ahead;      /* how far into that it starts, in milliseconds */
} label_strip;

struct dp_labels_bg {
  /* the size, the game's width and the theme the mask was made for */
  int w;
  int h;
  int card_w;
  int row_y;
  dp_theme_mode mode;
  int valid;

  /* decoded 240 x 60 RGBA community label images from labels.json */
  uint8_t **labels;
  int label_count;

  /* the rows, counted from the bottom, and the size and theme they were drawn for */
  label_strip *strips;
  int rows;
  int rows_w;
  int rows_h;
  dp_theme_mode rows_mode;
  int has_tint[2];
  uint64_t strips_gen;

  /* a size the rows are not yet drawn for, when the window last took it, and the clock at the last draw */
  int waiting;
  int want_w;
  int want_h;
  uint64_t changed_ms;
  uint64_t last_ms;

  uint8_t *alpha_mask; /* w * h: how much of the rows shows at each pixel (0..255) */

  /* for the graphics card, which draws the rows first: the background over them, as strong as the mask is weak */
  uint32_t *over;
  uint64_t over_key;
  uint64_t over_page; /* the background it was made from */

  /* composed W * H cache for DP_MOTION_CALM (where strip_shift is always 0) */
  uint32_t *calm_pixels;
  size_t calm_cap;
  int calm_valid;
  int calm_w;
  int calm_h;
  int calm_card_w;
  int calm_row_y;
  dp_theme_mode calm_mode;
  dp_contrast_mode calm_contrast;
  uint32_t calm_page;
  uint32_t calm_page_glow;
  uint64_t calm_strips_gen;
};

static uint8_t clamp_u8(float v) {
  if (v <= 0.0f) return 0u;
  if (v >= 255.0f) return 255u;
  return (uint8_t)(v + 0.5f);
}

/*
 * the site's first launcher's filter: feComponentTransfer softens the contrast and lifts the colour, towards white in
 * light mode and the night blue in dark, and feColorMatrix gives half of it the sky blue's colour. A
 * filter's step keeps each part between 0 and 1, so the first step's result is held there before the second.
 */
static uint32_t tint_pixel_for_mode(uint8_t r, uint8_t g, uint8_t b, uint8_t a, dp_theme_mode mode) {
  float slope = (mode == DP_THEME_MODE_DARK) ? 0.45f : 0.63f;
  float inter = (mode == DP_THEME_MODE_DARK) ? 0.10f : 0.385f;
  float fr = ((float)r / 255.0f) * slope + inter;
  float fg = ((float)g / 255.0f) * slope + inter;
  float fb = ((float)b / 255.0f) * slope + inter;
  if (fr > 1.0f) fr = 1.0f;
  if (fg > 1.0f) fg = 1.0f;
  if (fb > 1.0f) fb = 1.0f;

  float or_f = 0.65f * fr + 0.295f * fg + 0.055f * fb - 0.1005f;
  float og_f = 0.15f * fr + 0.795f * fg + 0.055f * fb + 0.0289f;
  float ob_f = 0.15f * fr + 0.295f * fg + 0.555f * fb + 0.1191f;

  uint8_t tr = clamp_u8(or_f * 255.0f);
  uint8_t tg = clamp_u8(og_f * 255.0f);
  uint8_t tb = clamp_u8(ob_f * 255.0f);
  return ((uint32_t)a << 24) | ((uint32_t)tb << 16) | ((uint32_t)tg << 8) | (uint32_t)tr;
}

static void free_strips(label_strip *strips, int rows) {
  if (!strips) return;
  for (int r = 0; r < rows; r++) {
    dp_canvas_forget(strips[r].keys[0]);
    dp_canvas_forget(strips[r].keys[1]);
    free(strips[r].raw_rgba);
    free(strips[r].pixels[0]);
    free(strips[r].pixels[1]);
  }
  free(strips);
}

static void free_loaded_labels(dp_labels_bg *bg) {
  if (!bg || !bg->labels) return;
  for (int i = 0; i < bg->label_count; i++) free(bg->labels[i]);
  free(bg->labels);
  bg->labels = NULL;
  bg->label_count = 0;
}

static int is_leap_year(int y) {
  return (y % 4 == 0 && y % 100 != 0) || (y % 400 == 0);
}

/* Parse strict YYYY-MM-DD into UTC midnight milliseconds since 1970-01-01. Returns 1 on success. */
static int parse_iso_date_utc_ms(const char *s, int64_t *out_ms) {
  static const int MDAYS[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  if (!s || !out_ms || strlen(s) != 10u) return 0;
  if (s[4] != '-' || s[7] != '-') return 0;
  for (int i = 0; i < 10; i++) {
    if (i == 4 || i == 7) continue;
    if (s[i] < '0' || s[i] > '9') return 0;
  }
  int y = (s[0] - '0') * 1000 + (s[1] - '0') * 100 + (s[2] - '0') * 10 + (s[3] - '0');
  int m = (s[5] - '0') * 10 + (s[6] - '0');
  int d = (s[8] - '0') * 10 + (s[9] - '0');
  if (m < 1 || m > 12) return 0;
  int max_d = MDAYS[m - 1] + (m == 2 && is_leap_year(y) ? 1 : 0);
  if (d < 1 || d > max_d) return 0;

  /* Howard Hinnant's civil-to-days algorithm (exact UTC days since 1970-01-01). */
  int64_t yy = (int64_t)y - (m <= 2 ? 1 : 0);
  int64_t era = (yy >= 0 ? yy : yy - 399) / 400;
  int64_t yoe = yy - era * 400;
  int64_t doy = (153 * (int64_t)(m + (m > 2 ? -3 : 9)) + 2) / 5 + (int64_t)d - 1;
  int64_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  int64_t days = era * 146097 + doe - 719468;
  *out_ms = days * LABEL_DAY_MS;
  return 1;
}

static void skip_json_ws(const char **p) {
  while (**p && (**p == ' ' || **p == '\t' || **p == '\r' || **p == '\n')) (*p)++;
}

static int parse_json_string(const char **p, char *out, size_t out_sz) {
  skip_json_ws(p);
  if (**p != '"') return 0;
  (*p)++;
  size_t len = 0u;
  while (**p && **p != '"') {
    char c = *(*p)++;
    if (c == '\\') {
      char e = **p;
      if (!e) return 0;
      (*p)++;
      if (e == '"' || e == '\\' || e == '/') c = e;
      else if (e == 'n') c = '\n';
      else if (e == 'r') c = '\r';
      else if (e == 't') c = '\t';
      else if (e == 'u') {
        /* Skip 4 hex digits; non-ASCII escapes are not needed for paths/dates. */
        for (int k = 0; k < 4 && **p; k++) (*p)++;
        continue;
      } else c = e;
    }
    if (out && out_sz > 0u && len + 1u < out_sz) out[len++] = c;
  }
  if (**p != '"') return 0;
  (*p)++;
  if (out && out_sz > 0u) out[len] = '\0';
  return 1;
}

static int skip_json_value(const char **p) {
  skip_json_ws(p);
  if (**p == '"') return parse_json_string(p, NULL, 0u);
  if (**p == '{' || **p == '[') {
    char open = *(*p)++;
    char close = (open == '{') ? '}' : ']';
    int depth = 1;
    while (**p && depth > 0) {
      if (**p == '"') {
        if (!parse_json_string(p, NULL, 0u)) return 0;
        continue;
      }
      if (**p == open) depth++;
      else if (**p == close) depth--;
      (*p)++;
    }
    return depth == 0;
  }
  if (!**p) return 0;
  while (**p && **p != ',' && **p != '}' && **p != ']' && !isspace((unsigned char)**p)) (*p)++;
  return 1;
}

static int sanitize_label_rel_path(const char *src, char *out, size_t out_sz) {
  if (!src || !src[0] || !out || out_sz == 0u) return 0;
  const char *rel = src;
  if (strncmp(rel, "/labels/", 8u) == 0) rel += 8u;
  else if (strncmp(rel, "labels/", 7u) == 0) rel += 7u;
  else if (rel[0] == '/') rel += 1u;
  if (!rel[0]) return 0;
  /* Reject traversal, backslashes, or drive prefixes. */
  const char *s = rel;
  while (*s) {
    if (*s == '\\' || *s == ':') return 0;
    if (s[0] == '.' && s[1] == '.' && (s == rel || s[-1] == '/') && (s[2] == '\0' || s[2] == '/')) return 0;
    s++;
  }
  size_t len = strlen(rel);
  if (len + 1u > out_sz) return 0;
  memcpy(out, rel, len + 1u);
  return 1;
}

static uint8_t *resample_label_rgba(const dp_media_frame *img) {
  if (!img || !img->pixels || img->width <= 0 || img->height <= 0) return NULL;
  uint8_t *rgba = (uint8_t *)malloc((size_t)LABEL_PLACE_W * (size_t)LABEL_ROW_H * 4u);
  if (!rgba) return NULL;
  for (int y = 0; y < LABEL_ROW_H; y++) {
    int sy = (img->height == LABEL_ROW_H) ? y : (int)(((int64_t)y * img->height) / LABEL_ROW_H);
    if (sy >= img->height) sy = img->height - 1;
    const uint32_t *srow = img->pixels + (size_t)sy * (size_t)img->width;
    uint8_t *drow = rgba + (size_t)y * (size_t)LABEL_PLACE_W * 4u;
    for (int x = 0; x < LABEL_PLACE_W; x++) {
      int sx = (img->width == LABEL_PLACE_W) ? x : (int)(((int64_t)x * img->width) / LABEL_PLACE_W);
      if (sx >= img->width) sx = img->width - 1;
      uint32_t px = srow[sx];
      drow[x * 4 + 0] = (uint8_t)(px & 0xFFu);
      drow[x * 4 + 1] = (uint8_t)((px >> 8) & 0xFFu);
      drow[x * 4 + 2] = (uint8_t)((px >> 16) & 0xFFu);
      drow[x * 4 + 3] = (uint8_t)((px >> 24) & 0xFFu);
    }
  }
  return rgba;
}

int dp_labels_bg_load_dir(dp_labels_bg *bg, const char *labels_dir, int64_t now_utc_ms) {
  if (!bg) return 0;
  free_loaded_labels(bg);
  free_strips(bg->strips, bg->rows);
  bg->strips = NULL;
  bg->rows = 0;
  bg->has_tint[0] = 0;
  bg->has_tint[1] = 0;
  bg->strips_gen++;
  bg->calm_valid = 0;
  bg->waiting = 0;
  if (!labels_dir || !labels_dir[0]) return 0;

  size_t dir_len = strlen(labels_dir);
  while (dir_len > 1u && (labels_dir[dir_len - 1u] == '/' || labels_dir[dir_len - 1u] == '\\')) dir_len--;
  char *json_path = (char *)malloc(dir_len + 16u);
  if (!json_path) return 0;
  memcpy(json_path, labels_dir, dir_len);
  memcpy(json_path + dir_len, "/labels.json", 13u);

  FILE *f = fopen(json_path, "rb");
  free(json_path);
  if (!f) return 0;
  if (fseek(f, 0, SEEK_END) != 0) {
    fclose(f);
    return 0;
  }
  long fsize = ftell(f);
  if (fsize <= 0 || (size_t)fsize > LABEL_MAX_JSON_BYTES || fseek(f, 0, SEEK_SET) != 0) {
    fclose(f);
    return 0;
  }
  char *buf = (char *)malloc((size_t)fsize + 1u);
  if (!buf) {
    fclose(f);
    return 0;
  }
  size_t nread = fread(buf, 1u, (size_t)fsize, f);
  fclose(f);
  buf[nread] = '\0';

  int64_t now_ms = (now_utc_ms > 0) ? now_utc_ms : ((int64_t)time(NULL) * 1000LL);
  const char *p = buf;
  skip_json_ws(&p);
  if (*p != '[') {
    free(buf);
    return 0;
  }
  p++;

  uint8_t **loaded = (uint8_t **)calloc((size_t)LABEL_MAX_ITEMS, sizeof(uint8_t *));
  char *full_path = (char *)malloc(dir_len + 512u);
  if (!loaded || !full_path) {
    free(loaded);
    free(full_path);
    free(buf);
    return 0;
  }
  int count = 0;

  while (*p && count < LABEL_MAX_ITEMS) {
    skip_json_ws(&p);
    if (*p == ']') break;
    if (*p == ',') {
      p++;
      continue;
    }
    if (*p != '{') {
      if (!skip_json_value(&p)) break;
      continue;
    }
    p++;
    char src[256];
    char start[32];
    src[0] = '\0';
    start[0] = '\0';
    while (*p) {
      skip_json_ws(&p);
      if (*p == '}') {
        p++;
        break;
      }
      if (*p == ',') {
        p++;
        continue;
      }
      char key[64];
      if (!parse_json_string(&p, key, sizeof key)) break;
      skip_json_ws(&p);
      if (*p != ':') break;
      p++;
      skip_json_ws(&p);
      if (strcmp(key, "src") == 0 && *p == '"') {
        if (!parse_json_string(&p, src, sizeof src)) break;
      } else if (strcmp(key, "start") == 0 && *p == '"') {
        if (!parse_json_string(&p, start, sizeof start)) break;
      } else {
        if (!skip_json_value(&p)) break;
      }
    }

    int64_t from_ms = 0;
    char rel[256];
    if (src[0] && start[0] && parse_iso_date_utc_ms(start, &from_ms) &&
        from_ms <= now_ms && now_ms < from_ms + LABEL_ACTIVE_DAYS * LABEL_DAY_MS &&
        sanitize_label_rel_path(src, rel, sizeof rel)) {
      int n = snprintf(full_path, dir_len + 512u, "%.*s/%s", (int)dir_len, labels_dir, rel);
      if (n > 0 && (size_t)n < dir_len + 512u) {
        dp_media_frame img;
        char err[128];
        memset(&img, 0, sizeof img);
        if (dp_media_load_image_file(full_path, &img, err, sizeof err)) {
          uint8_t *rgba = resample_label_rgba(&img);
          dp_media_frame_free(&img);
          if (rgba) loaded[count++] = rgba;
        }
      }
    }
  }

  free(full_path);
  free(buf);
  if (count > 0) {
    bg->labels = loaded;
    bg->label_count = count;
  } else {
    free(loaded);
  }
  return count;
}

int dp_labels_bg_label_count(const dp_labels_bg *bg) {
  return bg ? bg->label_count : 0;
}

/* Number.toFixed(2), in hundredths: the times the site's first launcher gives the browser are written to two places. */
static uint64_t hundredths(double seconds) {
  return (uint64_t)floor(seconds * 100.0 + 0.5);
}

static int mode_index(dp_theme_mode mode) {
  return (mode == DP_THEME_MODE_DARK) ? 1 : 0;
}

static int ensure_rows_tint(dp_labels_bg *bg, dp_theme_mode mode) {
  int mi = mode_index(mode);
  if (bg->has_tint[mi]) {
    bg->rows_mode = mode;
    return 1;
  }
  for (int r = 0; r < bg->rows; r++) {
    label_strip *s = &bg->strips[r];
    if (!s->raw_rgba) {
      for (int k = 0; k < r; k++) {
        dp_canvas_forget(bg->strips[k].keys[mi]);
        bg->strips[k].keys[mi] = 0u;
        free(bg->strips[k].pixels[mi]);
        bg->strips[k].pixels[mi] = NULL;
      }
      return 0;
    }
    size_t count = (size_t)s->half * (size_t)LABEL_ROW_H;
    uint32_t *tinted = (uint32_t *)malloc(count * sizeof(uint32_t));
    if (!tinted) {
      for (int k = 0; k < r; k++) {
        dp_canvas_forget(bg->strips[k].keys[mi]);
        bg->strips[k].keys[mi] = 0u;
        free(bg->strips[k].pixels[mi]);
        bg->strips[k].pixels[mi] = NULL;
      }
      return 0;
    }
    const uint8_t *rgba = s->raw_rgba;
    for (size_t i = 0; i < count; i++) {
      tinted[i] = tint_pixel_for_mode(
        rgba[i * 4u], rgba[i * 4u + 1u], rgba[i * 4u + 2u], rgba[i * 4u + 3u], mode
      );
    }
    s->pixels[mi] = tinted;
  }
  bg->has_tint[mi] = 1;
  bg->rows_mode = mode;
  /* Once both light and dark tinted caches exist, untinted source pixels are no longer needed. */
  if (bg->has_tint[0] && bg->has_tint[1]) {
    for (int r = 0; r < bg->rows; r++) {
      free(bg->strips[r].raw_rgba);
      bg->strips[r].raw_rgba = NULL;
    }
  }
  return 1;
}

/*
 * The rows of a window `w` x `h`, as the site's first launcher builds them: the layout's places, any active community
 * labels placed into the rows furthest from the game first, scenes or invitations everywhere else,
 * softened as a whole, then tinted. Each row's track is twice its picture, and moves one picture's
 * width in `half / SPEED` seconds, starting `(r * 29) % seconds` into it.
 */
static int rebuild_rows(dp_labels_bg *bg, int w, int h, dp_theme_mode mode) {
  dp_label_rows *plan = dp_label_layout(w, h, bg->label_count, LABEL_ROW_H);
  label_strip *strips;
  int mi = mode_index(mode);
  if (!plan) return 0;
  strips = (label_strip *)calloc((size_t)plan->count, sizeof(label_strip));
  if (!strips) {
    dp_label_layout_free(plan);
    return 0;
  }
  for (int r = 0; r < plan->count; r++) {
    const dp_label_row *row = &plan->rows[r];
    size_t count = (size_t)row->half * (size_t)LABEL_ROW_H;
    uint8_t *rgba = (uint8_t *)malloc(count * 4u);
    uint32_t *tinted = (uint32_t *)malloc(count * sizeof(uint32_t));
    double seconds = (double)row->half / (double)LABEL_SPEED_PX;
    strips[r].half = row->half;
    strips[r].raw_rgba = rgba;
    strips[r].pixels[mi] = tinted;
    if (!rgba || !tinted ||
        !dp_label_row_picture_with_labels(row, r, (const uint8_t *const *)bg->labels, bg->label_count, rgba)) {
      free_strips(strips, plan->count);
      dp_label_layout_free(plan);
      return 0;
    }
    for (size_t i = 0; i < count; i++) {
      tinted[i] = tint_pixel_for_mode(
        rgba[i * 4u], rgba[i * 4u + 1u], rgba[i * 4u + 2u], rgba[i * 4u + 3u], mode
      );
    }
    strips[r].period = hundredths(seconds) * 10u;
    strips[r].ahead = hundredths(fmod((double)r * 29.0, seconds)) * 10u;
    if (strips[r].period == 0u) strips[r].period = 1u;
  }
  free_strips(bg->strips, bg->rows);
  bg->strips = strips;
  bg->rows = plan->count;
  bg->rows_w = w;
  bg->rows_h = h;
  bg->rows_mode = mode;
  bg->has_tint[0] = (mi == 0);
  bg->has_tint[1] = (mi == 1);
  bg->strips_gen++;
  bg->calm_valid = 0;
  dp_label_layout_free(plan);
  return 1;
}

/*
 * global.css .label-clear: the page's own background over the rows, through
 * radial-gradient(card_w * 1.6  53% at 50% row_y, 0.65 at 55% -> 0 at 100%), centred on the game's row,, and .label-track's opacity under
 * it. Each pixel is read at its middle, as a browser reads a gradient.
 */
static int rebuild_mask(dp_labels_bg *bg, int w, int h, int card_w, int row_y, dp_theme_mode mode) {
  size_t mask_px = (size_t)w * (size_t)h;
  dp_canvas_forget(bg->over_key);
  bg->over_key = 0u;
  uint8_t *new_mask = (uint8_t *)realloc(bg->alpha_mask, mask_px);
  if (!new_mask) return 0;
  bg->alpha_mask = new_mask;

  float base_o = (mode == DP_THEME_MODE_DARK)
    ? ((float)DP_TOK_LABEL_OPACITY_DARK_PM / 1000.0f)
    : ((float)DP_TOK_LABEL_OPACITY_LIGHT_PM / 1000.0f);
  float rx = (float)(card_w > 0 ? card_w : 280) * 1.6f;
  float ry = (float)h * 0.53f;
  if (rx < 1.0f) rx = 1.0f;
  if (ry < 1.0f) ry = 1.0f;
  float cx = (float)w * 0.5f;
  float cy = (float)row_y;
  float inv_rx2 = 1.0f / (rx * rx);
  float inv_ry2 = 1.0f / (ry * ry);

  for (int y = 0; y < h; y++) {
    float dy = ((float)y + 0.5f) - cy;
    float dy2 = dy * dy * inv_ry2;
    uint8_t *mrow = bg->alpha_mask + (size_t)y * (size_t)w;
    for (int x = 0; x < w; x++) {
      float dx = ((float)x + 0.5f) - cx;
      float d2 = dx * dx * inv_rx2 + dy2;
      float clear_a = 0.0f;
      if (d2 < 1.0f) {
        float d = sqrtf(d2);
        if (d <= 0.55f) clear_a = 0.65f;
        else clear_a = 0.65f * (1.0f - (d - 0.55f) / 0.45f);
      }
      float eff = base_o * (1.0f - clear_a);
      int ia = (int)(eff * 255.0f + 0.5f);
      mrow[x] = (uint8_t)(ia < 0 ? 0 : (ia > 255 ? 255 : ia));
    }
  }

  bg->w = w;
  bg->h = h;
  bg->card_w = card_w;
  bg->row_y = row_y;
  bg->mode = mode;
  bg->valid = 1;
  return 1;
}

dp_labels_bg *dp_labels_bg_create(void) {
  return (dp_labels_bg *)calloc(1u, sizeof(dp_labels_bg));
}

void dp_labels_bg_destroy(dp_labels_bg *bg) {
  if (!bg) return;
  free_loaded_labels(bg);
  free_strips(bg->strips, bg->rows);
  dp_canvas_forget(bg->over_key);
  free(bg->over);
  free(bg->alpha_mask);
  free(bg->calm_pixels);
  free(bg);
}

/*
 * Which column of a row's picture stands at the window's left edge, `ms` after the rows began to move. The
 * track is at 0 when its time starts and a whole picture to the left when it ends, for an even row
 * (@keyframes labels-left), and the other way round for an odd one (labels-right); it stands on whole pixels,
 * the one at or left of where it is. Calm motion has no animation, so every row stands at its start.
 */
static int strip_shift(const label_strip *s, int r, dp_motion_pref motion, uint64_t ms) {
  uint64_t half = (uint64_t)s->half;
  uint64_t into, moved;
  if (motion == DP_MOTION_CALM) return 0;
  into = (ms % s->period + s->ahead) % s->period;
  if (r % 2 == 0) {
    /* the track's left edge is at -half * into / period: the pixel at or left of it */
    moved = (half * into + s->period - 1u) / s->period;
    return (int)(moved % half);
  }
  /* the track's left edge is at -half + half * into / period */
  moved = (half * into) / s->period;
  return (int)((half - moved) % half);
}

void dp_labels_bg_draw(
  dp_labels_bg *bg,
  uint32_t *fb,
  int w,
  int h,
  int card_w,
  int row_y,
  const dp_theme_palette *pal,
  dp_theme_mode mode,
  dp_motion_pref motion,
  uint64_t anim_ms,
  int show_rows,
  dp_ui_bg_cache *bg_cache
) {
  dp_labels_bg_draw_level(bg, fb, w, h, card_w, row_y, pal, mode, motion, anim_ms, show_rows ? 256 : 0, bg_cache);
}

static void composite_strip_span_full(
  uint32_t *dp,
  const uint32_t *bp,
  const uint32_t *sp,
  const uint8_t *ap,
  int span
) {
  for (int i = 0; i < span; i++) {
    uint32_t dst_px = bp[i];
    uint32_t a = ap[i];
    if (a > 0u) {
      uint32_t src_px = sp[i];
      uint32_t sa = src_px >> 24;
      if (sa < 255u) a = (a * sa + 127u) / 255u;
      if (a > 0u) {
        uint32_t inv = 256u - a;
        uint32_t rr = (((src_px & 0xFFu) * a) + ((dst_px & 0xFFu) * inv)) >> 8;
        uint32_t gg = ((((src_px >> 8) & 0xFFu) * a) + (((dst_px >> 8) & 0xFFu) * inv)) >> 8;
        uint32_t bb = ((((src_px >> 16) & 0xFFu) * a) + (((dst_px >> 16) & 0xFFu) * inv)) >> 8;
        dst_px = 0xFF000000u | (bb << 16) | (gg << 8) | rr;
      }
    }
    dp[i] = dst_px;
  }
}

static void composite_strip_span_level(
  uint32_t *dp,
  const uint32_t *bp,
  const uint32_t *sp,
  const uint8_t *ap,
  int span,
  uint32_t lvl
) {
  for (int i = 0; i < span; i++) {
    uint32_t dst_px = bp[i];
    uint32_t a = ap[i];
    if (a > 0u) {
      uint32_t src_px = sp[i];
      uint32_t sa = src_px >> 24;
      if (sa < 255u) a = (a * sa + 127u) / 255u;
      a = (a * lvl) >> 8;
      if (a > 0u) {
        uint32_t inv = 256u - a;
        uint32_t rr = (((src_px & 0xFFu) * a) + ((dst_px & 0xFFu) * inv)) >> 8;
        uint32_t gg = ((((src_px >> 8) & 0xFFu) * a) + (((dst_px >> 8) & 0xFFu) * inv)) >> 8;
        uint32_t bb = ((((src_px >> 16) & 0xFFu) * a) + (((dst_px >> 16) & 0xFFu) * inv)) >> 8;
        dst_px = 0xFF000000u | (bb << 16) | (gg << 8) | rr;
      }
    }
    dp[i] = dst_px;
  }
}

/* The same picture for the graphics card: the background, the rows whole, and the background over them again, clearing
   them around the game as the mask does. Returns 0 when the processor draws it. */
static int draw_on_canvas(dp_labels_bg *bg, uint32_t *fb, int w, int h, int mi, dp_motion_pref motion, uint64_t anim_ms,
                          int level, const dp_ui_bg_cache *page) {
  if (!dp_canvas_on(fb) || !page || !page->pixels || !page->canvas_key || page->width != w || page->height != h) return 0;
  if (!bg->over_key || bg->over_page != page->canvas_key) {
    dp_canvas_forget(bg->over_key);
    bg->over_key = 0u;
    size_t n = (size_t)w * (size_t)h;
    uint32_t *over = (uint32_t *)realloc(bg->over, n * sizeof(uint32_t));
    if (!over) return 0;
    bg->over = over;
    for (size_t i = 0; i < n; i++) over[i] = (page->pixels[i] & 0x00FFFFFFu) | ((uint32_t)(255u - bg->alpha_mask[i]) << 24);
    bg->over_key = dp_canvas_key();
    bg->over_page = page->canvas_key;
  }
  (void)dp_ui_page_bg_canvas(fb, w, h, page);
  for (int r = 0; r < bg->rows; r++) {
    label_strip *strip = &bg->strips[r];
    int hw = strip->half;
    if (hw <= 0 || !strip->pixels[mi]) continue;
    if (!strip->keys[mi]) strip->keys[mi] = dp_canvas_key();
    const dp_canvas_pic pic = { strip->keys[mi], 0u, DP_CANVAS_KEPT, hw, LABEL_ROW_H, hw, strip->pixels[mi], NULL };
    int y = h - (r + 1) * LABEL_ROW_H, sx = strip_shift(strip, r, motion, anim_ms);
    for (int x = 0; x < w; x += hw - sx, sx = 0) {
      (void)dp_canvas_pic_at(fb, w, h, x, y, &pic, sx, 0, hw - sx, LABEL_ROW_H, 0u, (level * 255 + 128) / 256);
      if (x + hw - sx >= w) break;
    }
  }
  const dp_canvas_pic over = { bg->over_key, 0u, DP_CANVAS_KEPT, w, h, w, bg->over, NULL };
  (void)dp_canvas_pic_at(fb, w, h, 0, 0, &over, 0, 0, w, h, 0u, 255);
  return 1;
}

void dp_labels_bg_draw_level(
  dp_labels_bg *bg,
  uint32_t *fb,
  int w,
  int h,
  int card_w,
  int row_y,
  const dp_theme_palette *pal,
  dp_theme_mode mode,
  dp_motion_pref motion,
  uint64_t anim_ms,
  int level,
  dp_ui_bg_cache *bg_cache
) {
  if (!fb || w <= 0 || h <= 0 || !pal) return;
  if (level <= 0 || !bg) {
    dp_ui_draw_page_bg(fb, w, h, pal, mode, bg_cache);
    return;
  }
  if (level > 256) level = 256;

  /* the mask follows the window, the game and the theme at once, as the site's styles do */
  if (!bg->valid || bg->w != w || bg->h != h || bg->card_w != card_w || bg->row_y != row_y || bg->mode != mode) {
    if (!rebuild_mask(bg, w, h, card_w, row_y, mode)) {
      bg->valid = 0;
      bg->calm_valid = 0;
      dp_ui_draw_page_bg(fb, w, h, pal, mode, bg_cache);
      return;
    }
    bg->calm_valid = 0;
  }

  /*
   * Theme switches re-tint or reuse cached light/dark strips without regenerating procedural
   * scenes. For a new size the site waits until the size has stood still for a quarter of a
   * second, showing the rows it has meanwhile; with the clock standing still there is nothing
   * to wait for.
   */
  int mi = mode_index(mode);
  if (!bg->strips) {
    if (!rebuild_rows(bg, w, h, mode)) {
      dp_ui_draw_page_bg(fb, w, h, pal, mode, bg_cache);
      return;
    }
    bg->waiting = 0;
  } else if (bg->rows_w != w || bg->rows_h != h) {
    if (bg->rows_mode != mode) {
      if (!rebuild_rows(bg, w, h, mode)) {
        dp_ui_draw_page_bg(fb, w, h, pal, mode, bg_cache);
        return;
      }
      bg->waiting = 0;
    } else {
      if (!bg->waiting || bg->want_w != w || bg->want_h != h) {
        bg->waiting = 1;
        bg->want_w = w;
        bg->want_h = h;
        bg->changed_ms = anim_ms;
      }
      if (bg->last_ms == anim_ms || anim_ms < bg->changed_ms || anim_ms - bg->changed_ms >= LABEL_SETTLE_MS) {
        if (!rebuild_rows(bg, w, h, mode)) {
          dp_ui_draw_page_bg(fb, w, h, pal, mode, bg_cache);
          return;
        }
        bg->waiting = 0;
      }
    }
  } else {
    bg->waiting = 0;
    if (bg->rows_mode != mode || !bg->has_tint[mi]) {
      if (!ensure_rows_tint(bg, mode)) {
        dp_ui_draw_page_bg(fb, w, h, pal, mode, bg_cache);
        return;
      }
    }
  }

  size_t total_px = (size_t)w * (size_t)h;
  dp_contrast_mode contrast = dp_theme_get_contrast();
  const uint32_t *bg_src = dp_ui_page_bg_ensure(w, h, pal, mode, bg_cache);

  if (draw_on_canvas(bg, fb, w, h, mi, motion, anim_ms, level, bg_cache)) {
    bg->last_ms = anim_ms;
    return;
  }

  /* Calm motion holds every strip at shift 0: serve composed full-screen cache via a single memcpy. */
  if (motion == DP_MOTION_CALM) {
    if (level == 256 && bg->calm_valid && bg->calm_pixels &&
        bg->calm_w == w && bg->calm_h == h && bg->calm_card_w == card_w && bg->calm_row_y == row_y &&
        bg->calm_mode == mode && bg->calm_contrast == contrast &&
        bg->calm_page == pal->page && bg->calm_page_glow == pal->page_glow &&
        bg->calm_strips_gen == bg->strips_gen) {
      memcpy(fb, bg->calm_pixels, total_px * sizeof(uint32_t));
      bg->last_ms = anim_ms;
      return;
    }
  } else if (bg->calm_pixels) {
    free(bg->calm_pixels);
    bg->calm_pixels = NULL;
    bg->calm_cap = 0u;
    bg->calm_valid = 0;
  }

  if (!bg_src) {
    dp_ui_draw_page_bg(fb, w, h, pal, mode, NULL);
    bg_src = fb;
  }

  /* Copy any top rows left uncovered while waiting for a taller resize to settle. */
  int y_uncovered = h - bg->rows * LABEL_ROW_H;
  if (bg_src != fb && y_uncovered > 0) {
    int rows_top = y_uncovered > h ? h : y_uncovered;
    memcpy(fb, bg_src, (size_t)rows_top * (size_t)w * sizeof(uint32_t));
  }

  for (int r = 0; r < bg->rows; r++) {
    const label_strip *strip = &bg->strips[r];
    int hw = strip->half;
    const uint32_t *strip_px = strip->pixels[mi];
    if (hw <= 0 || !strip_px) continue;
    int y_bot = h - r * LABEL_ROW_H;
    int y_top = y_bot - LABEL_ROW_H;
    int shift = strip_shift(strip, r, motion, anim_ms);
    int y0 = y_top < 0 ? 0 : y_top;
    int y1 = y_bot > h ? h : y_bot;
    for (int y = y0; y < y1; y++) {
      int sy = y - y_top;
      const uint32_t *srow = strip_px + (size_t)sy * (size_t)hw;
      const uint32_t *brow = bg_src + (size_t)y * (size_t)w;
      const uint8_t *arow = bg->alpha_mask + (size_t)y * (size_t)w;
      uint32_t *drow = fb + (size_t)y * (size_t)w;
      int x = 0;
      int sx = shift;
      while (x < w) {
        int span = hw - sx;
        if (span > w - x) span = w - x;
        if (level == 256) {
          composite_strip_span_full(drow + x, brow + x, srow + sx, arow + x, span);
        } else {
          composite_strip_span_level(drow + x, brow + x, srow + sx, arow + x, span, (uint32_t)level);
        }
        x += span;
        sx = 0;
      }
    }
  }

  if (motion == DP_MOTION_CALM && level == 256) {
    if (bg->calm_cap < total_px) {
      uint32_t *grown = (uint32_t *)realloc(bg->calm_pixels, total_px * sizeof(uint32_t));
      if (grown) {
        bg->calm_pixels = grown;
        bg->calm_cap = total_px;
      }
    }
    if (bg->calm_pixels && bg->calm_cap >= total_px) {
      memcpy(bg->calm_pixels, fb, total_px * sizeof(uint32_t));
      bg->calm_w = w;
      bg->calm_h = h;
      bg->calm_card_w = card_w;
      bg->calm_row_y = row_y;
      bg->calm_mode = mode;
      bg->calm_contrast = contrast;
      bg->calm_page = pal->page;
      bg->calm_page_glow = pal->page_glow;
      bg->calm_strips_gen = bg->strips_gen;
      bg->calm_valid = 1;
    }
  }
  bg->last_ms = anim_ms;
}
