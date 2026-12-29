/*
 * MP4 reading and looping playback for the cards' recordings (see video.h). The MP4 boxes are those of ISO/IEC
 * 14496-12 and the avcC record that of ISO/IEC 14496-15.
 *
 * SPDX-License-Identifier: MIT
 */

#include "video.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_SAMPLES (1u << 20)
#define MAX_PARAM_SETS 64

struct dp_video {
  uint8_t *file;
  size_t file_len;
  int nal_len; /* bytes before each NAL unit in a sample */
  uint32_t count;
  uint64_t *offset;
  uint32_t *size;
  uint32_t *start_ms; /* by frame in display order */
  uint32_t duration_ms;
  int width, height;
  dp_h264 *dec;
  dp_h264_frame frame;
  int current;         /* the frame on show, in display order */
  uint32_t next;       /* the next sample to decode, in decoding order */
  int flushed;         /* every sample decoded and the decoder told so */
  int broken;
  /* the parameter sets from avcC, given to the decoder again whenever it starts over */
  uint32_t ps_count;
  uint32_t ps_at[MAX_PARAM_SETS];
  uint16_t ps_len[MAX_PARAM_SETS];
  const uint8_t *ps_base;
};

static void set_err(char *err, size_t n, const char *msg) {
  if (err && n) snprintf(err, n, "%s", msg);
}

static uint32_t be16(const uint8_t *p) { return ((uint32_t)p[0] << 8) | p[1]; }
static uint32_t be32(const uint8_t *p) {
  return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}
static uint64_t be64(const uint8_t *p) { return ((uint64_t)be32(p) << 32) | be32(p + 4); }

/* the box of type `type` directly inside [p, end), or NULL; its payload goes to *body and *body_end */
static const uint8_t *find_box(const uint8_t *p, const uint8_t *end, const char *type, const uint8_t **body,
                               const uint8_t **body_end) {
  while (end - p >= 8) {
    uint64_t size = be32(p);
    size_t head = 8;
    if (size == 1u) {
      if (end - p < 16) return NULL;
      size = be64(p + 8);
      head = 16;
    } else if (size == 0u) {
      size = (uint64_t)(end - p);
    }
    if (size < head || size > (uint64_t)(end - p)) return NULL;
    if (memcmp(p + 4, type, 4) == 0) {
      *body = p + head;
      *body_end = p + size;
      return p;
    }
    p += size;
  }
  return NULL;
}

static int path_box(const uint8_t *p, const uint8_t *end, const char *const *path, int n, const uint8_t **b,
                    const uint8_t **e) {
  for (int i = 0; i < n; i++) {
    if (!find_box(p, end, path[i], b, e)) return 0;
    p = *b;
    end = *e;
  }
  return 1;
}

static int parse_avcc(dp_video *v, const uint8_t *p, const uint8_t *end) {
  if (end - p < 7 || p[0] != 1u) return 0;
  v->nal_len = (p[4] & 3) + 1;
  v->ps_base = v->file;
  const uint8_t *q = p + 5;
  for (int kind = 0; kind < 2; kind++) {
    if (q >= end) return 0;
    uint32_t n = kind == 0 ? (*q & 31u) : *q;
    q++;
    for (uint32_t i = 0; i < n; i++) {
      if (end - q < 2) return 0;
      uint32_t len = be16(q);
      q += 2;
      if ((uint32_t)(end - q) < len || v->ps_count >= MAX_PARAM_SETS) return 0;
      v->ps_at[v->ps_count] = (uint32_t)(q - v->file);
      v->ps_len[v->ps_count] = (uint16_t)len;
      v->ps_count++;
      q += len;
    }
  }
  return v->ps_count >= 2u;
}

/* the video track's tables: where each sample is, how big, and when it starts */
static int parse_track(dp_video *v, const uint8_t *trak, const uint8_t *trak_end, char *err, size_t en) {
  const uint8_t *b, *e;
  static const char *const hdlr_path[] = { "mdia", "hdlr" };
  if (!path_box(trak, trak_end, hdlr_path, 2, &b, &e) || e - b < 12 || memcmp(b + 8, "vide", 4) != 0) return 0;
  static const char *const mdhd_path[] = { "mdia", "mdhd" };
  if (!path_box(trak, trak_end, mdhd_path, 2, &b, &e) || e - b < 24) return 0;
  uint32_t timescale = b[0] == 1u ? (e - b >= 32 ? be32(b + 20) : 0u) : be32(b + 12);
  if (!timescale) {
    set_err(err, en, "The recording has no timescale.");
    return -1;
  }
  static const char *const stbl_path[] = { "mdia", "minf", "stbl" };
  const uint8_t *stbl, *stbl_end;
  if (!path_box(trak, trak_end, stbl_path, 3, &stbl, &stbl_end)) return 0;

  if (!find_box(stbl, stbl_end, "stsd", &b, &e) || e - b < 8 + 8 + 78) return 0;
  const uint8_t *entry = b + 8;
  if (memcmp(entry + 4, "avc1", 4) != 0 && memcmp(entry + 4, "avc3", 4) != 0) {
    set_err(err, en, "The recording isn't H.264.");
    return -1;
  }
  uint32_t entry_size = be32(entry);
  if (entry_size < 8u + 78u || entry_size > (uint32_t)(e - entry)) return 0;
  const uint8_t *ab, *ae;
  if (!find_box(entry + 8 + 78, entry + entry_size, "avcC", &ab, &ae) || !parse_avcc(v, ab, ae)) {
    set_err(err, en, "The recording has no H.264 parameter sets.");
    return -1;
  }

  /* sizes */
  if (!find_box(stbl, stbl_end, "stsz", &b, &e) || e - b < 12) return 0;
  uint32_t fixed = be32(b + 4), count = be32(b + 8);
  if (!count || count > MAX_SAMPLES || (!fixed && (uint64_t)(e - b - 12) < (uint64_t)count * 4u)) return 0;
  v->count = count;
  v->offset = (uint64_t *)calloc(count, sizeof *v->offset);
  v->size = (uint32_t *)calloc(count, sizeof *v->size);
  v->start_ms = (uint32_t *)calloc(count, sizeof *v->start_ms);
  if (!v->offset || !v->size || !v->start_ms) {
    set_err(err, en, "Out of memory.");
    return -1;
  }
  for (uint32_t i = 0; i < count; i++) v->size[i] = fixed ? fixed : be32(b + 12 + 4u * i);

  /* chunk offsets */
  const uint8_t *cb, *ce;
  int wide = 0;
  if (!find_box(stbl, stbl_end, "stco", &cb, &ce)) {
    if (!find_box(stbl, stbl_end, "co64", &cb, &ce)) return 0;
    wide = 1;
  }
  if (ce - cb < 8) return 0;
  uint32_t chunks = be32(cb + 4);
  if ((uint64_t)(ce - cb - 8) < (uint64_t)chunks * (wide ? 8u : 4u)) return 0;

  /* samples to chunks */
  if (!find_box(stbl, stbl_end, "stsc", &b, &e) || e - b < 8) return 0;
  uint32_t runs = be32(b + 4);
  if (!runs || (uint64_t)(e - b - 8) < (uint64_t)runs * 12u) return 0;
  uint32_t s = 0;
  for (uint32_t r = 0; r < runs && s < count; r++) {
    const uint8_t *rp = b + 8 + 12u * r;
    uint32_t first = be32(rp), per = be32(rp + 4);
    uint32_t last = r + 1u < runs ? be32(rp + 12) : chunks + 1u;
    if (!first || first > last || last > chunks + 1u || !per) return 0;
    for (uint32_t c = first; c < last && s < count; c++) {
      uint64_t off = wide ? be64(cb + 8 + 8u * (c - 1u)) : be32(cb + 8 + 4u * (c - 1u));
      for (uint32_t k = 0; k < per && s < count; k++) {
        v->offset[s] = off;
        off += v->size[s];
        s++;
      }
    }
  }
  if (s != count) return 0;
  for (uint32_t i = 0; i < count; i++) {
    if (v->offset[i] > v->file_len || v->size[i] > v->file_len - v->offset[i]) {
      set_err(err, en, "A frame lies outside the recording.");
      return -1;
    }
  }

  /* times: each sample's decoding time, plus its composition offset when there's a ctts, gives when it's shown */
  if (!find_box(stbl, stbl_end, "stts", &b, &e) || e - b < 8) return 0;
  uint32_t n = be32(b + 4);
  if ((uint64_t)(e - b - 8) < (uint64_t)n * 8u) return 0;
  int64_t *shown = (int64_t *)calloc(count, sizeof *shown);
  if (!shown) {
    set_err(err, en, "Out of memory.");
    return -1;
  }
  uint64_t t = 0;
  s = 0;
  for (uint32_t r = 0; r < n && s < count; r++) {
    uint32_t times = be32(b + 8 + 8u * r), delta = be32(b + 12 + 8u * r);
    for (uint32_t k = 0; k < times && s < count; k++) {
      shown[s++] = (int64_t)t;
      t += delta;
    }
  }
  if (s != count) {
    free(shown);
    return 0;
  }
  if (find_box(stbl, stbl_end, "ctts", &b, &e) && e - b >= 8) {
    uint32_t runs2 = be32(b + 4);
    if ((uint64_t)(e - b - 8) >= (uint64_t)runs2 * 8u) {
      s = 0;
      for (uint32_t r = 0; r < runs2 && s < count; r++) {
        uint32_t times = be32(b + 8 + 8u * r);
        int32_t off = (int32_t)be32(b + 12 + 8u * r);
        for (uint32_t k = 0; k < times && s < count; k++) shown[s++] += off;
      }
    }
  }
  /* display order is the order of those times */
  for (uint32_t i = 1; i < count; i++) {
    int64_t x = shown[i];
    uint32_t j = i;
    for (; j > 0 && shown[j - 1] > x; j--) shown[j] = shown[j - 1];
    shown[j] = x;
  }
  for (uint32_t i = 0; i < count; i++) v->start_ms[i] = (uint32_t)((uint64_t)(shown[i] - shown[0]) * 1000u / timescale);
  free(shown);
  v->duration_ms = (uint32_t)(t * 1000u / timescale);
  if (v->duration_ms <= v->start_ms[count - 1u]) v->duration_ms = v->start_ms[count - 1u] + 1u;
  return 1;
}

static int restart(dp_video *v) {
  dp_h264_reset(v->dec);
  for (uint32_t i = 0; i < v->ps_count; i++) {
    if (!dp_h264_decode_nal(v->dec, v->ps_base + v->ps_at[i], v->ps_len[i])) return 0;
  }
  v->current = -1;
  v->next = 0;
  v->flushed = 0;
  return 1;
}

/* puts the next frame in display order on show, decoding as many samples as that takes, and going round to the
   first frame after the last */
static int step(dp_video *v) {
  int restarted = 0;
  for (;;) {
    dp_h264_frame f;
    if (dp_h264_next_frame(v->dec, &f)) {
      if (v->current + 1 >= (int)v->count) {
        /* more pictures than samples: the stream is broken */
        return 0;
      }
      v->frame = f;
      v->current++;
      return 1;
    }
    if (v->next < v->count) {
      uint32_t i = v->next++;
      if (!dp_h264_decode_access_unit(v->dec, v->file + v->offset[i], v->size[i], v->nal_len)) return 0;
    } else if (!v->flushed) {
      dp_h264_flush(v->dec);
      v->flushed = 1;
    } else {
      if (restarted || !restart(v)) return 0;
      restarted = 1;
    }
  }
}

/* Takes ownership of `owned_buf`, freeing it on failure or inside dp_video_close(). */
static dp_video *video_open_owned(uint8_t *owned_buf, size_t len, char *err, size_t en) {
  set_err(err, en, "");
  if (!owned_buf || len < 16u || len > DP_VIDEO_MAX_FILE_BYTES) {
    free(owned_buf);
    set_err(err, en, "The recording is empty or too big.");
    return NULL;
  }
  dp_video *v = (dp_video *)calloc(1u, sizeof *v);
  if (!v) {
    free(owned_buf);
    set_err(err, en, "Out of memory.");
    return NULL;
  }
  v->file = owned_buf;
  v->file_len = len;
  v->current = -1;
  v->dec = dp_h264_create();
  if (!v->dec) {
    set_err(err, en, "Out of memory.");
    dp_video_close(v);
    return NULL;
  }
  const uint8_t *mb, *me;
  int found = 0;
  if (find_box(v->file, v->file + len, "moov", &mb, &me)) {
    const uint8_t *p = mb;
    const uint8_t *tb, *te;
    while (!found && find_box(p, me, "trak", &tb, &te)) {
      found = parse_track(v, tb, te, err, en);
      if (found < 0) break;
      p = te;
    }
  }
  if (found <= 0) {
    if (found == 0) set_err(err, en, "The recording has no video track this launcher reads.");
    dp_video_close(v);
    return NULL;
  }
  if (!restart(v) || !step(v)) {
    set_err(err, en, dp_h264_error(v->dec));
    dp_video_close(v);
    return NULL;
  }
  v->width = v->frame.width;
  v->height = v->frame.height;
  return v;
}

dp_video *dp_video_open_memory(const uint8_t *data, size_t len, char *err, size_t en) {
  set_err(err, en, "");
  if (!data || len < 16u || len > DP_VIDEO_MAX_FILE_BYTES) {
    set_err(err, en, "The recording is empty or too big.");
    return NULL;
  }
  uint8_t *copy = (uint8_t *)malloc(len);
  if (!copy) {
    set_err(err, en, "Out of memory.");
    return NULL;
  }
  memcpy(copy, data, len);
  return video_open_owned(copy, len, err, en);
}

dp_video *dp_video_open(const char *path, char *err, size_t en) {
  set_err(err, en, "");
  FILE *f = path ? fopen(path, "rb") : NULL;
  if (!f) {
    set_err(err, en, "The recording isn't there.");
    return NULL;
  }
  long len = -1;
  if (fseek(f, 0, SEEK_END) == 0) len = ftell(f);
  if (len < 16 || (unsigned long)len > DP_VIDEO_MAX_FILE_BYTES || fseek(f, 0, SEEK_SET) != 0) {
    fclose(f);
    set_err(err, en, "The recording is empty or too big.");
    return NULL;
  }
  uint8_t *buf = (uint8_t *)malloc((size_t)len);
  if (!buf) {
    fclose(f);
    set_err(err, en, "Out of memory.");
    return NULL;
  }
  size_t got = fread(buf, 1u, (size_t)len, f);
  fclose(f);
  if (got != (size_t)len) {
    free(buf);
    set_err(err, en, "The recording couldn't be read.");
    return NULL;
  }
  return video_open_owned(buf, (size_t)len, err, en);
}

void dp_video_close(dp_video *v) {
  if (!v) return;
  dp_h264_destroy(v->dec);
  free(v->file);
  free(v->offset);
  free(v->size);
  free(v->start_ms);
  free(v);
}

int dp_video_width(const dp_video *v) { return v ? v->width : 0; }
int dp_video_height(const dp_video *v) { return v ? v->height : 0; }
uint32_t dp_video_frame_count(const dp_video *v) { return v ? v->count : 0u; }
uint32_t dp_video_frame_start_ms(const dp_video *v, uint32_t i) { return v && i < v->count ? v->start_ms[i] : 0u; }
uint32_t dp_video_duration_ms(const dp_video *v) { return v ? v->duration_ms : 0u; }
int dp_video_current(const dp_video *v) { return v ? v->current : -1; }
const dp_h264_frame *dp_video_yuv(const dp_video *v) { return v && v->current >= 0 ? &v->frame : NULL; }

uint32_t dp_video_frame_at(const dp_video *v, uint64_t ms) {
  if (!v || !v->count) return 0u;
  uint32_t t = (uint32_t)(ms % v->duration_ms);
  uint32_t lo = 0, hi = v->count - 1u;
  while (lo < hi) {
    uint32_t mid = (lo + hi + 1u) / 2u;
    if (v->start_ms[mid] <= t) lo = mid;
    else hi = mid - 1u;
  }
  return lo;
}

int dp_video_seek(dp_video *v, uint32_t index, int max_steps) {
  if (!v || v->broken || index >= v->count) return v && v->broken ? -1 : 0;
  if (v->current == (int)index) return 0;
  if (max_steps < 1) max_steps = 1;
  uint32_t ahead = v->current < 0 ? index + 1u
                                  : (index > (uint32_t)v->current ? index - (uint32_t)v->current
                                                                  : v->count - (uint32_t)v->current + index);
  int moved = 0;
  /* too far behind to catch up: go on from where it is, so the picture still moves */
  for (int i = 0; i < max_steps && ahead > 0u; i++, ahead--) {
    if (!step(v)) {
      v->broken = 1;
      return moved ? 1 : -1;
    }
    moved = 1;
  }
  return moved;
}

/* Y'CbCr to R'G'B' in 16.16 fixed point: BT.709 unless the recording says BT.601, limited range unless it says full */
void dp_video_to_rgba(const dp_video *v, uint32_t *dst, int stride) {
  const dp_h264_frame *f = dp_video_yuv(v);
  if (!f || !dst) return;
  int bt601 = f->matrix == 5 || f->matrix == 6;
  int32_t ky, kr, kgu, kgv, kb, y0;
  if (f->full_range) {
    y0 = 0;
    ky = 65536;
    kr = bt601 ? 91881 : 103206;
    kgu = bt601 ? 22554 : 12276;
    kgv = bt601 ? 46802 : 30679;
    kb = bt601 ? 116130 : 121609;
  } else {
    y0 = 16;
    ky = 76309;
    kr = bt601 ? 104597 : 117489;
    kgu = bt601 ? 25675 : 13975;
    kgv = bt601 ? 53279 : 34925;
    kb = bt601 ? 132201 : 138438;
  }
  int cw = (f->width + 1) / 2, ch = (f->height + 1) / 2;
  for (int y = 0; y < f->height; y++) {
    /* chroma sits between luma rows and on even luma columns (the default chroma location) */
    int ca = y & 1 ? (y - 1) / 2 : y / 2;
    int cb = y & 1 ? ca + 1 : ca - 1;
    if (cb < 0) cb = 0;
    if (cb >= ch) cb = ch - 1;
    const uint8_t *ya = f->y + (size_t)y * (size_t)f->stride_y;
    const uint8_t *ua = f->u + (size_t)ca * (size_t)f->stride_c, *ub = f->u + (size_t)cb * (size_t)f->stride_c;
    const uint8_t *va = f->v + (size_t)ca * (size_t)f->stride_c, *vb = f->v + (size_t)cb * (size_t)f->stride_c;
    uint32_t *out = dst + (size_t)y * (size_t)stride;
    for (int x = 0; x < f->width; x++) {
      int c0 = x / 2, c1 = (x & 1) && c0 + 1 < cw ? c0 + 1 : c0;
      /* 3/4 of the nearer chroma row and 1/4 of the other, then half of each column: in quarters of eighths */
      int u = (3 * ua[c0] + ub[c0] + 3 * ua[c1] + ub[c1]) * 4; /* x32 */
      int vv = (3 * va[c0] + vb[c0] + 3 * va[c1] + vb[c1]) * 4;
      int32_t yy = ((int32_t)ya[x] - y0) * ky + 32768;
      int32_t cu = u - 128 * 32, cv = vv - 128 * 32;
      int32_t r = (yy + ((kr * cv) >> 5)) >> 16;
      int32_t g = (yy - ((kgu * cu) >> 5) - ((kgv * cv) >> 5)) >> 16;
      int32_t b = (yy + ((kb * cu) >> 5)) >> 16;
      r = r < 0 ? 0 : (r > 255 ? 255 : r);
      g = g < 0 ? 0 : (g > 255 ? 255 : g);
      b = b < 0 ? 0 : (b > 255 ? 255 : b);
      out[x] = 0xFF000000u | ((uint32_t)b << 16) | ((uint32_t)g << 8) | (uint32_t)r;
    }
  }
}
