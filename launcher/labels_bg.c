/*
 * The drifting rows of pixel-art scenes behind the launcher, as dreamports.net shows them
 * (src/scripts/labels.ts, src/components/Labels.astro, src/styles/global.css): the same rows, the
 * same scenes in the same places (label_scenes.c), tinted the site's blue, fainter around the game,
 * each row gliding the other way from the one below it at the site's own pace.
 * Pure C11, zero SDL3 headers.
 *
 * SPDX-License-Identifier: MIT
 */

#include "labels_bg.h"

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
/* labels.ts DAYS: each community label shows for 30 UTC days from its start date */
#define LABEL_ACTIVE_DAYS ((int64_t)DP_TOK_LABEL_ACTIVE_DAYS)
#define LABEL_DAY_MS (24LL * 60LL * 60LL * 1000LL)
#define LABEL_MAX_JSON_BYTES (1024u * 1024u)
#define LABEL_MAX_ITEMS 256
/* labels.ts SPEED: pixels a second */
#define LABEL_SPEED_PX DP_TOK_LABEL_SPEED_PX
/* labels.ts waits this long after the window's size last changed before it draws the rows again, in milliseconds */
#define LABEL_SETTLE_MS DP_TOK_LABEL_SETTLE_MS

/* One row: its picture, tinted, and how it moves. */
typedef struct label_strip {
  int half;         /* the picture's width: the row's places together, shown again and again */
  uint32_t *pixels; /* half x LABEL_ROW_H, tinted (A in high byte) */
  uint64_t period;  /* how long the row takes to move `half` pixels, in milliseconds */
  uint64_t ahead;   /* how far into that it starts, in milliseconds */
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

  /* a size the rows are not yet drawn for, when the window last took it, and the clock at the last draw */
  int waiting;
  int want_w;
  int want_h;
  uint64_t changed_ms;
  uint64_t last_ms;

  uint8_t *alpha_mask; /* w * h: how much of the rows shows at each pixel (0..255) */
};

static uint8_t clamp_u8(float v) {
  if (v <= 0.0f) return 0u;
  if (v >= 255.0f) return 255u;
  return (uint8_t)(v + 0.5f);
}

/*
 * Labels.astro's filter: feComponentTransfer softens the contrast and lifts the colour, towards white in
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
  for (int r = 0; r < rows; r++) free(strips[r].pixels);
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

/* Number.toFixed(2), in hundredths: the times labels.ts gives the browser are written to two places. */
static uint64_t hundredths(double seconds) {
  return (uint64_t)floor(seconds * 100.0 + 0.5);
}

/*
 * The rows of a window `w` x `h`, as labels.ts builds them: the layout's places, any active community
 * labels placed into the rows furthest from the game first, scenes or invitations everywhere else,
 * softened as a whole, then tinted. Each row's track is twice its picture, and moves one picture's
 * width in `half / SPEED` seconds, starting `(r * 29) % seconds` into it.
 */
static int rebuild_rows(dp_labels_bg *bg, int w, int h, dp_theme_mode mode) {
  dp_label_rows *plan = dp_label_layout(w, h, bg->label_count, LABEL_ROW_H);
  label_strip *strips;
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
    double seconds = (double)row->half / (double)LABEL_SPEED_PX;
    strips[r].half = row->half;
    strips[r].pixels = (uint32_t *)malloc(count * sizeof(uint32_t));
    if (!rgba || !strips[r].pixels ||
        !dp_label_row_picture_with_labels(row, r, (const uint8_t *const *)bg->labels, bg->label_count, rgba)) {
      free(rgba);
      free_strips(strips, plan->count);
      dp_label_layout_free(plan);
      return 0;
    }
    for (size_t i = 0; i < count; i++) {
      strips[r].pixels[i] = tint_pixel_for_mode(
        rgba[i * 4u], rgba[i * 4u + 1u], rgba[i * 4u + 2u], rgba[i * 4u + 3u], mode
      );
    }
    free(rgba);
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
  free(bg->alpha_mask);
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
  dp_ui_draw_page_bg(fb, w, h, pal, mode, bg_cache);
  if (level <= 0 || !bg) return;
  if (level > 256) level = 256;

  /* the mask follows the window, the game and the theme at once, as the site's styles do */
  if (!bg->valid || bg->w != w || bg->h != h || bg->card_w != card_w || bg->row_y != row_y || bg->mode != mode) {
    if (!rebuild_mask(bg, w, h, card_w, row_y, mode)) {
      bg->valid = 0;
      return;
    }
  }

  /*
   * The rows are drawn again for a new theme at once. For a new size the site waits until the size has
   * stood still for a quarter of a second, showing the rows it has meanwhile, so a window being dragged
   * wider never draws them again at every step; with the clock standing still there is nothing to wait for.
   */
  if (!bg->strips || bg->rows_mode != mode) {
    if (!rebuild_rows(bg, w, h, mode)) return;
    bg->waiting = 0;
  } else if (bg->rows_w != w || bg->rows_h != h) {
    if (!bg->waiting || bg->want_w != w || bg->want_h != h) {
      bg->waiting = 1;
      bg->want_w = w;
      bg->want_h = h;
      bg->changed_ms = anim_ms;
    }
    if (bg->last_ms == anim_ms || anim_ms < bg->changed_ms || anim_ms - bg->changed_ms >= LABEL_SETTLE_MS) {
      if (!rebuild_rows(bg, w, h, mode)) return;
      bg->waiting = 0;
    }
  } else {
    bg->waiting = 0;
  }

  for (int r = 0; r < bg->rows; r++) {
    const label_strip *strip = &bg->strips[r];
    int hw = strip->half;
    int y_bot = h - r * LABEL_ROW_H;
    int y_top = y_bot - LABEL_ROW_H;
    int shift = strip_shift(strip, r, motion, anim_ms);
    int y0 = y_top < 0 ? 0 : y_top;
    int y1 = y_bot > h ? h : y_bot;
    for (int y = y0; y < y1; y++) {
      int sy = y - y_top;
      const uint32_t *srow = strip->pixels + (size_t)sy * (size_t)hw;
      const uint8_t *arow = bg->alpha_mask + (size_t)y * (size_t)w;
      uint32_t *drow = fb + (size_t)y * (size_t)w;
      int sx = shift;
      for (int x = 0; x < w; x++) {
        uint32_t a = arow[x];
        if (a > 0u) {
          uint32_t sp = srow[sx];
          uint32_t sa = (sp >> 24) & 0xFFu;
          if (sa < 255u) a = (a * sa + 127u) / 255u;
          if (level < 256) a = (a * (uint32_t)level) >> 8;
          if (a > 0u) {
            uint32_t dp = drow[x];
            uint32_t inv = 256u - a;
            uint32_t rr = (((sp & 0xFFu) * a) + ((dp & 0xFFu) * inv)) >> 8;
            uint32_t gg = ((((sp >> 8) & 0xFFu) * a) + (((dp >> 8) & 0xFFu) * inv)) >> 8;
            uint32_t bb = ((((sp >> 16) & 0xFFu) * a) + (((dp >> 16) & 0xFFu) * inv)) >> 8;
            drow[x] = 0xFF000000u | (bb << 16) | (gg << 8) | rr;
          }
        }
        if (++sx >= hw) sx = 0;
      }
    }
  }
  bg->last_ms = anim_ms;
}
