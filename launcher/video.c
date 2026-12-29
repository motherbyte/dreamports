/*
 * MP4 reading and looping playback for the cards' recordings (see video.h). The MP4 boxes are those of ISO/IEC
 * 14496-12 and the avcC record that of ISO/IEC 14496-15.
 *
 * SPDX-License-Identifier: MIT
 */

#if !defined(_WIN32) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L
#endif

#include "video.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <pthread.h>
#endif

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

/* ---------------- Asynchronous Background H.264 Clip Decoder ---------------- */

#define DP_VIDEO_ASYNC_SLOTS 4
#define DP_VIDEO_ASYNC_LOOKAHEAD 3u

enum {
  DP_VSLOT_FREE = 0,
  DP_VSLOT_WRITING = 1,
  DP_VSLOT_QUEUED = 2,
  DP_VSLOT_FRONT = 3
};

typedef struct dp_video_slot {
  int state;
  int frame_index;
  int width;
  int height;
  int stride_y;
  int stride_c;
  int full_range;
  int matrix;
  uint32_t *rgba;
  uint8_t *y;
  uint8_t *u;
  uint8_t *v;
} dp_video_slot;

struct dp_video_async {
  char *path;
  dp_video *video;

  int width;
  int height;
  uint32_t frame_count;
  uint32_t duration_ms;
  uint32_t *start_ms;

  int opened;
  int failed;
  int stop;
  int loop0_ready;
  int front_slot; /* -1 when showing loop0 or before first poll */
  uint64_t target_time_ms;
  char err[192];

  dp_video_slot loop0;
  dp_video_slot slots[DP_VIDEO_ASYNC_SLOTS];

#if defined(_WIN32)
  CRITICAL_SECTION mu;
  CONDITION_VARIABLE cv;
  HANDLE thread;
#else
  pthread_mutex_t mu;
  pthread_cond_t cv;
  pthread_t thread;
#endif
  int thread_started;
};

static void async_lock(dp_video_async *a) {
#if defined(_WIN32)
  EnterCriticalSection(&a->mu);
#else
  pthread_mutex_lock(&a->mu);
#endif
}

static void async_unlock(dp_video_async *a) {
#if defined(_WIN32)
  LeaveCriticalSection(&a->mu);
#else
  pthread_mutex_unlock(&a->mu);
#endif
}

static void async_signal(dp_video_async *a) {
#if defined(_WIN32)
  WakeConditionVariable(&a->cv);
#else
  pthread_cond_signal(&a->cv);
#endif
}

static void async_wait(dp_video_async *a) {
#if defined(_WIN32)
  SleepConditionVariableCS(&a->cv, &a->mu, INFINITE);
#else
  pthread_cond_wait(&a->cv, &a->mu);
#endif
}

static void slot_free(dp_video_slot *s) {
  if (!s) return;
  free(s->rgba);
  free(s->y);
  free(s->u);
  free(s->v);
  memset(s, 0, sizeof *s);
  s->frame_index = -1;
}

static int slot_alloc(dp_video_slot *s, int w, int h) {
  memset(s, 0, sizeof *s);
  s->frame_index = -1;
  if (w <= 0 || h <= 0) return 0;
  int cw = (w + 1) / 2;
  int ch = (h + 1) / 2;
  s->rgba = (uint32_t *)malloc((size_t)w * (size_t)h * sizeof(uint32_t));
  s->y = (uint8_t *)malloc((size_t)w * (size_t)h);
  s->u = (uint8_t *)malloc((size_t)cw * (size_t)ch);
  s->v = (uint8_t *)malloc((size_t)cw * (size_t)ch);
  if (!s->rgba || !s->y || !s->u || !s->v) {
    slot_free(s);
    return 0;
  }
  s->width = w;
  s->height = h;
  s->stride_y = w;
  s->stride_c = cw;
  return 1;
}

static void slot_copy_video(dp_video_slot *s, const dp_video *v) {
  const dp_h264_frame *f = dp_video_yuv(v);
  if (!s || !f) return;
  int w = f->width;
  int h = f->height;
  int cw = (w + 1) / 2;
  int ch = (h + 1) / 2;
  for (int y = 0; y < h; y++) {
    memcpy(s->y + (size_t)y * (size_t)s->stride_y, f->y + (size_t)y * (size_t)f->stride_y, (size_t)w);
  }
  for (int y = 0; y < ch; y++) {
    memcpy(s->u + (size_t)y * (size_t)s->stride_c, f->u + (size_t)y * (size_t)f->stride_c, (size_t)cw);
    memcpy(s->v + (size_t)y * (size_t)s->stride_c, f->v + (size_t)y * (size_t)f->stride_c, (size_t)cw);
  }
  dp_video_to_rgba(v, s->rgba, s->width);
  s->frame_index = dp_video_current(v);
  s->full_range = f->full_range;
  s->matrix = f->matrix;
}

static void slot_to_view(const dp_video_slot *s, dp_video_async_frame *out) {
  out->frame_index = s->frame_index;
  out->width = s->width;
  out->height = s->height;
  out->rgba = s->rgba;
  out->y = s->y;
  out->u = s->u;
  out->v = s->v;
  out->stride_y = s->stride_y;
  out->stride_c = s->stride_c;
  out->full_range = s->full_range;
  out->matrix = s->matrix;
}

static uint32_t frame_at_table(const uint32_t *start_ms, uint32_t count, uint32_t duration_ms, uint64_t ms) {
  if (!start_ms || count == 0u || duration_ms == 0u) return 0u;
  uint32_t t = (uint32_t)(ms % (uint64_t)duration_ms);
  uint32_t lo = 0u, hi = count - 1u;
  while (lo < hi) {
    uint32_t mid = (lo + hi + 1u) / 2u;
    if (start_ms[mid] <= t) lo = mid;
    else hi = mid - 1u;
  }
  return lo;
}

static uint32_t mod_dist_fwd(uint32_t from, uint32_t to, uint32_t count) {
  if (count == 0u) return 0u;
  return to >= from ? (to - from) : (count - from + to);
}

static int async_has_frame_locked(const dp_video_async *a, int idx) {
  if (idx == 0 && a->loop0_ready) return 1;
  for (int i = 0; i < DP_VIDEO_ASYNC_SLOTS; i++) {
    int st = a->slots[i].state;
    if ((st == DP_VSLOT_QUEUED || st == DP_VSLOT_FRONT) && a->slots[i].frame_index == idx) return 1;
  }
  return 0;
}

static int async_pick_write_slot_locked(dp_video_async *a, uint32_t want) {
  for (int i = 0; i < DP_VIDEO_ASYNC_SLOTS; i++) {
    if (a->slots[i].state == DP_VSLOT_FREE) return i;
  }
  /* If all non-front slots are queued with frames outside our current lookahead window, recycle the stale one. */
  int best = -1;
  uint32_t best_dist = 0u;
  for (int i = 0; i < DP_VIDEO_ASYNC_SLOTS; i++) {
    if (a->slots[i].state != DP_VSLOT_QUEUED) continue;
    uint32_t d = mod_dist_fwd(want, (uint32_t)a->slots[i].frame_index, a->frame_count);
    if (d >= DP_VIDEO_ASYNC_LOOKAHEAD && d >= best_dist) {
      best_dist = d;
      best = i;
    }
  }
  return best;
}

static void async_worker_run(dp_video_async *a) {
  char open_err[192];
  open_err[0] = '\0';
  dp_video *v = dp_video_open(a->path, open_err, sizeof open_err);

  async_lock(a);
  int early_stop = a->stop;
  async_unlock(a);
  if (early_stop) {
    dp_video_close(v);
    return;
  }
  if (!v) {
    async_lock(a);
    set_err(a->err, sizeof a->err, open_err[0] ? open_err : "Could not open recording.");
    a->failed = 1;
    async_unlock(a);
    return;
  }

  int w = dp_video_width(v);
  int h = dp_video_height(v);
  uint32_t count = dp_video_frame_count(v);
  uint32_t dur = dp_video_duration_ms(v);
  uint32_t *starts = (uint32_t *)malloc((size_t)count * sizeof(uint32_t));
  int alloc_ok = (starts != NULL) && slot_alloc(&a->loop0, w, h);
  for (int i = 0; alloc_ok && i < DP_VIDEO_ASYNC_SLOTS; i++) {
    alloc_ok = slot_alloc(&a->slots[i], w, h);
  }
  if (!alloc_ok) {
    free(starts);
    dp_video_close(v);
    async_lock(a);
    set_err(a->err, sizeof a->err, "Out of memory.");
    a->failed = 1;
    async_unlock(a);
    return;
  }

  for (uint32_t i = 0u; i < count; i++) starts[i] = dp_video_frame_start_ms(v, i);
  slot_copy_video(&a->loop0, v);

  async_lock(a);
  a->video = v;
  a->width = w;
  a->height = h;
  a->frame_count = count;
  a->duration_ms = dur;
  a->start_ms = starts;
  a->loop0_ready = 1;
  a->opened = 1;

  for (;;) {
    if (a->stop) break;

    uint32_t want = frame_at_table(a->start_ms, a->frame_count, a->duration_ms, a->target_time_ms);
    int desired = -1;
    if (a->frame_count > 1u) {
      uint32_t look = a->frame_count - 1u;
      if (look > DP_VIDEO_ASYNC_LOOKAHEAD) look = DP_VIDEO_ASYNC_LOOKAHEAD;
      for (uint32_t d = 0u; d < look; d++) {
        uint32_t cand = (want + d) % a->frame_count;
        if (cand == 0u) continue; /* frame 0 is permanently cached in immutable loop0 */
        if (!async_has_frame_locked(a, (int)cand)) {
          desired = (int)cand;
          break;
        }
      }
    }

    int slot_idx = desired >= 0 ? async_pick_write_slot_locked(a, want) : -1;
    if (desired < 0 || slot_idx < 0) {
      async_wait(a);
      continue;
    }

    a->slots[slot_idx].state = DP_VSLOT_WRITING;
    async_unlock(a);

    /* Decode forward to `desired` in small cancellable steps off the UI thread. */
    int decode_ok = 1;
    while (dp_video_current(v) != desired) {
      int r = dp_video_seek(v, (uint32_t)desired, 4);
      if (r < 0 || (r == 0 && dp_video_current(v) != desired)) {
        decode_ok = 0;
        break;
      }
      if (dp_video_current(v) == desired) break;
      async_lock(a);
      int stopping = a->stop;
      async_unlock(a);
      if (stopping) {
        decode_ok = 0;
        break;
      }
    }

    if (decode_ok) {
      slot_copy_video(&a->slots[slot_idx], v);
    }

    async_lock(a);
    if (a->stop) {
      a->slots[slot_idx].state = DP_VSLOT_FREE;
      break;
    }
    if (!decode_ok) {
      a->slots[slot_idx].state = DP_VSLOT_FREE;
      set_err(a->err, sizeof a->err, "Recording decode failed.");
      a->failed = 1;
      break;
    }
    a->slots[slot_idx].state = DP_VSLOT_QUEUED;
  }

  async_unlock(a);
}

#if defined(_WIN32)
static DWORD WINAPI async_thread_entry(LPVOID arg) {
  async_worker_run((dp_video_async *)arg);
  return 0;
}
#else
static void *async_thread_entry(void *arg) {
  async_worker_run((dp_video_async *)arg);
  return NULL;
}
#endif

dp_video_async *dp_video_async_open(const char *path, char *err, size_t err_size) {
  set_err(err, err_size, "");
  if (!path || !path[0]) {
    set_err(err, err_size, "No recording path provided.");
    return NULL;
  }
  dp_video_async *a = (dp_video_async *)calloc(1u, sizeof *a);
  if (!a) {
    set_err(err, err_size, "Out of memory.");
    return NULL;
  }
  size_t plen = strlen(path);
  a->path = (char *)malloc(plen + 1u);
  if (!a->path) {
    free(a);
    set_err(err, err_size, "Out of memory.");
    return NULL;
  }
  memcpy(a->path, path, plen + 1u);
  a->front_slot = -1;
  a->loop0.frame_index = -1;
  for (int i = 0; i < DP_VIDEO_ASYNC_SLOTS; i++) a->slots[i].frame_index = -1;

#if defined(_WIN32)
  InitializeCriticalSection(&a->mu);
  InitializeConditionVariable(&a->cv);
  a->thread = CreateThread(NULL, 0, async_thread_entry, a, 0, NULL);
  if (!a->thread) {
    DeleteCriticalSection(&a->mu);
    free(a->path);
    free(a);
    set_err(err, err_size, "Could not start video decoder thread.");
    return NULL;
  }
  a->thread_started = 1;
#else
  if (pthread_mutex_init(&a->mu, NULL) != 0) {
    free(a->path);
    free(a);
    set_err(err, err_size, "Could not initialize video decoder mutex.");
    return NULL;
  }
  if (pthread_cond_init(&a->cv, NULL) != 0) {
    pthread_mutex_destroy(&a->mu);
    free(a->path);
    free(a);
    set_err(err, err_size, "Could not initialize video decoder condition variable.");
    return NULL;
  }
  if (pthread_create(&a->thread, NULL, async_thread_entry, a) != 0) {
    pthread_cond_destroy(&a->cv);
    pthread_mutex_destroy(&a->mu);
    free(a->path);
    free(a);
    set_err(err, err_size, "Could not start video decoder thread.");
    return NULL;
  }
  a->thread_started = 1;
#endif
  return a;
}

void dp_video_async_advance(dp_video_async *a, uint64_t time_ms) {
  if (!a) return;
  async_lock(a);
  a->target_time_ms = time_ms;
  async_signal(a);
  async_unlock(a);
}

int dp_video_async_poll_frame(dp_video_async *a, dp_video_async_frame *out) {
  if (!a || !out) return -1;
  memset(out, 0, sizeof *out);
  out->frame_index = -1;

  async_lock(a);
  if (!a->opened) {
    int failed = a->failed;
    async_unlock(a);
    return failed ? -1 : 0;
  }

  uint32_t want = frame_at_table(a->start_ms, a->frame_count, a->duration_ms, a->target_time_ms);
  int wake = 0;

  if (want == 0u && a->loop0_ready) {
    if (a->front_slot >= 0) {
      a->slots[a->front_slot].state = DP_VSLOT_FREE;
      a->front_slot = -1;
      wake = 1;
    }
    /* Release any stale queued slots outside lookahead [1..LOOKAHEAD) so worker refills immediately. */
    for (int i = 0; i < DP_VIDEO_ASYNC_SLOTS; i++) {
      if (a->slots[i].state == DP_VSLOT_QUEUED &&
          mod_dist_fwd(0u, (uint32_t)a->slots[i].frame_index, a->frame_count) >= DP_VIDEO_ASYNC_LOOKAHEAD) {
        a->slots[i].state = DP_VSLOT_FREE;
        wake = 1;
      }
    }
    slot_to_view(&a->loop0, out);
    if (wake) async_signal(a);
    async_unlock(a);
    return 1;
  }

  /* Check if the already-pinned front slot already matches `want`. */
  if (a->front_slot >= 0 && a->slots[a->front_slot].frame_index == (int)want) {
    slot_to_view(&a->slots[a->front_slot], out);
    async_unlock(a);
    return 1;
  }

  /* Search queued slots for an exact match on `want`, or the closest queued frame behind `want`. */
  int exact = -1;
  int fallback = -1;
  uint32_t fallback_lag = UINT32_MAX;
  for (int i = 0; i < DP_VIDEO_ASYNC_SLOTS; i++) {
    if (a->slots[i].state != DP_VSLOT_QUEUED) continue;
    int fi = a->slots[i].frame_index;
    if (fi == (int)want) {
      exact = i;
      break;
    }
    uint32_t lag = mod_dist_fwd((uint32_t)fi, want, a->frame_count);
    if (lag > 0u && lag <= 8u && lag < fallback_lag) {
      fallback_lag = lag;
      fallback = i;
    }
  }

  int pick = exact >= 0 ? exact : fallback;
  if (pick >= 0) {
    if (a->front_slot >= 0 && a->front_slot != pick) {
      a->slots[a->front_slot].state = DP_VSLOT_FREE;
    }
    a->slots[pick].state = DP_VSLOT_FRONT;
    a->front_slot = pick;
    wake = 1;
  }

  /* Recycle queued slots that have fallen behind the target window. */
  for (int i = 0; i < DP_VIDEO_ASYNC_SLOTS; i++) {
    if (a->slots[i].state != DP_VSLOT_QUEUED) continue;
    uint32_t ahead = mod_dist_fwd(want, (uint32_t)a->slots[i].frame_index, a->frame_count);
    if (ahead >= DP_VIDEO_ASYNC_LOOKAHEAD) {
      a->slots[i].state = DP_VSLOT_FREE;
      wake = 1;
    }
  }

  if (a->front_slot >= 0) {
    slot_to_view(&a->slots[a->front_slot], out);
  } else if (a->loop0_ready) {
    slot_to_view(&a->loop0, out);
  }

  if (wake || exact < 0) async_signal(a);
  int ret = (out->frame_index >= 0) ? 1 : (a->failed ? -1 : 0);
  async_unlock(a);
  return ret;
}

void dp_video_async_close(dp_video_async *a) {
  if (!a) return;
  if (a->thread_started) {
    async_lock(a);
    a->stop = 1;
    async_signal(a);
    async_unlock(a);
#if defined(_WIN32)
    WaitForSingleObject(a->thread, INFINITE);
    CloseHandle(a->thread);
    DeleteCriticalSection(&a->mu);
#else
    pthread_join(a->thread, NULL);
    pthread_cond_destroy(&a->cv);
    pthread_mutex_destroy(&a->mu);
#endif
  }
  dp_video_close(a->video);
  free(a->start_ms);
  slot_free(&a->loop0);
  for (int i = 0; i < DP_VIDEO_ASYNC_SLOTS; i++) slot_free(&a->slots[i]);
  free(a->path);
  free(a);
}

int dp_video_async_width(const dp_video_async *a) {
  if (!a) return 0;
  dp_video_async *m = (dp_video_async *)a;
  async_lock(m);
  int w = m->opened ? m->width : 0;
  async_unlock(m);
  return w;
}

int dp_video_async_height(const dp_video_async *a) {
  if (!a) return 0;
  dp_video_async *m = (dp_video_async *)a;
  async_lock(m);
  int h = m->opened ? m->height : 0;
  async_unlock(m);
  return h;
}

uint32_t dp_video_async_frame_count(const dp_video_async *a) {
  if (!a) return 0u;
  dp_video_async *m = (dp_video_async *)a;
  async_lock(m);
  uint32_t c = m->opened ? m->frame_count : 0u;
  async_unlock(m);
  return c;
}

uint32_t dp_video_async_duration_ms(const dp_video_async *a) {
  if (!a) return 0u;
  dp_video_async *m = (dp_video_async *)a;
  async_lock(m);
  uint32_t d = m->opened ? m->duration_ms : 0u;
  async_unlock(m);
  return d;
}

const char *dp_video_async_error(const dp_video_async *a) {
  if (!a) return "";
  dp_video_async *m = (dp_video_async *)a;
  async_lock(m);
  const char *e = m->failed ? m->err : "";
  async_unlock(m);
  return e;
}
