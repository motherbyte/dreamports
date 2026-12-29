/*
 * The cards' recordings decode exactly as ffmpeg decodes them: every frame of every recording in public/media,
 * Constrained Baseline and High profile alike, in the order they are shown, Y then U then V, gives ffmpeg's CRC-32
 * (`ffmpeg -i <clip>.h264.mp4 -f rawvideo -pix_fmt yuv420p -`). Playback loops, and the kinds of picture the decoder
 * leaves out are refused with a plain reason.
 *
 * SPDX-License-Identifier: MIT
 */

#if !defined(_WIN32) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L
#endif

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <time.h>
#endif

#include "video.h"

static void tiny_sleep_ms(int ms) {
#if defined(_WIN32)
  Sleep((DWORD)ms);
#else
  struct timespec ts;
  ts.tv_sec = ms / 1000;
  ts.tv_nsec = (long)(ms % 1000) * 1000000L;
  nanosleep(&ts, NULL);
#endif
}

static uint32_t crc_async_frame(uint32_t crc, const dp_video_async_frame *f);

static uint32_t crc_table[256];

static void crc_init(void) {
  for (uint32_t i = 0; i < 256u; i++) {
    uint32_t c = i;
    for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0xEDB88320u & (uint32_t)(-(int32_t)(c & 1u)));
    crc_table[i] = c;
  }
}

static uint32_t crc_add(uint32_t crc, const uint8_t *p, size_t n) {
  crc = ~crc;
  for (size_t i = 0; i < n; i++) crc = crc_table[(crc ^ p[i]) & 0xFFu] ^ (crc >> 8);
  return ~crc;
}

static uint32_t crc_frame(uint32_t crc, const dp_h264_frame *f) {
  for (int y = 0; y < f->height; y++) crc = crc_add(crc, f->y + (size_t)y * (size_t)f->stride_y, (size_t)f->width);
  for (int y = 0; y < f->height / 2; y++) crc = crc_add(crc, f->u + (size_t)y * (size_t)f->stride_c, (size_t)f->width / 2u);
  for (int y = 0; y < f->height / 2; y++) crc = crc_add(crc, f->v + (size_t)y * (size_t)f->stride_c, (size_t)f->width / 2u);
  return crc;
}

static uint32_t crc_async_frame(uint32_t crc, const dp_video_async_frame *f) {
  for (int y = 0; y < f->height; y++) crc = crc_add(crc, f->y + (size_t)y * (size_t)f->stride_y, (size_t)f->width);
  for (int y = 0; y < f->height / 2; y++) crc = crc_add(crc, f->u + (size_t)y * (size_t)f->stride_c, (size_t)f->width / 2u);
  for (int y = 0; y < f->height / 2; y++) crc = crc_add(crc, f->v + (size_t)y * (size_t)f->stride_c, (size_t)f->width / 2u);
  return crc;
}

typedef struct clip_case {
  const char *name;
  int width, height;
  uint32_t frames;
  uint32_t crc;
} clip_case;

static const clip_case CLIPS[] = {
  { "crash-bandicoot-purple-dreamport", 480, 320, 185u, 0xceecc2c2u },
  { "ghosts-n-goblins-dreamport", 512, 480, 324u, 0x3b587a71u },
  { "sonic-advance-2-dreamport", 480, 320, 225u, 0xda8c5062u },
  { "sonic-advance-3-dreamport", 480, 320, 262u, 0xb1d6c03fu },
  { "sonic-battle-dreamport", 480, 320, 311u, 0x497f5b9au },
  { "the-sims-dreamport", 640, 448, 255u, 0xbd5131afu },
  /* High profile: CABAC, B pictures shown out of decoding order, 8x8 transforms */
  { "sonic-advance-dreamport", 736, 416, 351u, 0xe9f56980u },
  { "sonic-boost-mode", 480, 320, 221u, 0xc2e21d21u },
  { "sonic-rush-boost", 480, 320, 123u, 0x86c83721u },
  { "sonic-tricks", 480, 320, 423u, 0x6298dbdfu },
  { "sonic-widescreen", 736, 416, 274u, 0x16902539u },
};

/* hand-made sequence parameter sets for pictures the decoder leaves out */
static const uint8_t SPS_444[] = { 0x67, 0x64, 0x00, 0x1e, 0x93, 0x3a, 0x05, 0x07, 0xe4 };
static const uint8_t SPS_INTERLACED[] = { 0x67, 0x42, 0x00, 0x1e, 0xf4, 0x0a, 0x0f, 0x24 };

static int exists(const char *path) {
  FILE *f = fopen(path, "rb");
  if (!f) return 0;
  fclose(f);
  return 1;
}

int main(int argc, char **argv) {
  const char *media = argc > 1 ? argv[1] : "public/media";
  char path[4096], err[160];
  crc_init();
  int checked = 0;

  for (size_t i = 0; i < sizeof CLIPS / sizeof CLIPS[0]; i++) {
    const clip_case *c = &CLIPS[i];
    snprintf(path, sizeof path, "%s/%s.h264.mp4", media, c->name);
    if (!exists(path)) continue;
    dp_video *v = dp_video_open(path, err, sizeof err);
    if (!v) {
      fprintf(stderr, "%s: %s\n", c->name, err);
      return 1;
    }
    assert(dp_video_width(v) == c->width && dp_video_height(v) == c->height);
    assert(dp_video_frame_count(v) == c->frames);
    uint32_t crc = crc_frame(0u, dp_video_yuv(v));
    for (uint32_t k = 1; k < c->frames; k++) {
      assert(dp_video_seek(v, k, 1) == 1);
      assert(dp_video_current(v) == (int)k);
      crc = crc_frame(crc, dp_video_yuv(v));
    }
    if (crc != c->crc) {
      fprintf(stderr, "%s: frames CRC-32 %08x, ffmpeg's %08x\n", c->name, crc, c->crc);
      return 1;
    }

    /* it loops: past its last frame it starts over, and decodes its first frame as before */
    uint32_t first_crc = 0u;
    {
      dp_video *w = dp_video_open(path, NULL, 0u);
      assert(w);
      first_crc = crc_frame(0u, dp_video_yuv(w));
      dp_video_close(w);
    }
    assert(dp_video_frame_at(v, (uint64_t)dp_video_duration_ms(v)) == 0u);
    assert(dp_video_frame_at(v, (uint64_t)dp_video_duration_ms(v) * 3u + dp_video_frame_start_ms(v, 5u)) == 5u);
    assert(dp_video_seek(v, 0u, 1) == 1);
    assert(dp_video_current(v) == 0);
    assert(crc_frame(0u, dp_video_yuv(v)) == first_crc);

    /* a slow moment skips ahead a few frames at a time rather than stalling */
    assert(dp_video_seek(v, 40u, 4) == 1);
    assert(dp_video_current(v) == 4);

    /* as pixels: opaque, the picture's own size */
    uint32_t *px = (uint32_t *)malloc((size_t)c->width * (size_t)c->height * sizeof(uint32_t));
    assert(px);
    dp_video_to_rgba(v, px, c->width);
    for (int p = 0; p < c->width * c->height; p++) assert((px[p] >> 24) == 0xFFu);
    free(px);
    dp_video_close(v);
    checked++;
  }

  /* 4:4:4 and interlaced pictures are refused, saying why */
  {
    dp_h264 *d = dp_h264_create();
    assert(d);
    assert(dp_h264_decode_nal(d, SPS_444, sizeof SPS_444) == 0);
    assert(strstr(dp_h264_error(d), "4:2:0"));
    dp_h264_destroy(d);
    d = dp_h264_create();
    assert(d);
    assert(dp_h264_decode_nal(d, SPS_INTERLACED, sizeof SPS_INTERLACED) == 0);
    assert(strstr(dp_h264_error(d), "Interlaced"));
    dp_h264_destroy(d);
  }

  /* not a recording at all */
  static const uint8_t junk[64] = { 0, 0, 0, 16, 'f', 't', 'y', 'p' };
  assert(!dp_video_open_memory(junk, sizeof junk, err, sizeof err));
  assert(!dp_video_open("no/such/file.h264.mp4", err, sizeof err));

  /* async background decoder: non-blocking open, exact frame-0/forward/loop-wrap parity, clean join & errors */
  {
    dp_video_async *bad = dp_video_async_open("no/such/file.h264.mp4", err, sizeof err);
    assert(bad != NULL);
    dp_video_async_frame af;
    int st = 0;
    for (int tries = 0; tries < 500; tries++) {
      st = dp_video_async_poll_frame(bad, &af);
      if (st != 0) break;
      tiny_sleep_ms(2);
    }
    assert(st == -1);
    assert(dp_video_async_error(bad)[0] != '\0');
    dp_video_async_close(bad);

    /* Find one real recording to verify bit-exact async YUV + RGBA handoff & loop wrap */
    for (size_t i = 0; i < sizeof CLIPS / sizeof CLIPS[0]; i++) {
      const clip_case *c = &CLIPS[i];
      snprintf(path, sizeof path, "%s/%s.h264.mp4", media, c->name);
      if (!exists(path)) continue;

      /* Rapid open/close cancellation test (must never deadlock or leak) */
      for (int r = 0; r < 4; r++) {
        dp_video_async *quick = dp_video_async_open(path, err, sizeof err);
        assert(quick != NULL);
        dp_video_async_close(quick);
      }

      dp_video *sync_v = dp_video_open(path, err, sizeof err);
      assert(sync_v != NULL);
      uint32_t sync_f0_crc = crc_frame(0u, dp_video_yuv(sync_v));
      uint32_t *sync_rgba = (uint32_t *)malloc((size_t)c->width * (size_t)c->height * sizeof(uint32_t));
      assert(sync_rgba != NULL);
      dp_video_to_rgba(sync_v, sync_rgba, c->width);

      dp_video_async *a = dp_video_async_open(path, err, sizeof err);
      assert(a != NULL);
      int got = 0;
      for (int tries = 0; tries < 2000; tries++) {
        got = dp_video_async_poll_frame(a, &af);
        if (got != 0) break;
        tiny_sleep_ms(2);
      }
      assert(got == 1);
      assert(af.frame_index == 0);
      assert(af.width == c->width && af.height == c->height);
      assert(dp_video_async_width(a) == c->width && dp_video_async_height(a) == c->height);
      assert(dp_video_async_frame_count(a) == c->frames);
      assert(dp_video_async_duration_ms(a) == dp_video_duration_ms(sync_v));
      assert(crc_async_frame(0u, &af) == sync_f0_crc);
      assert(memcmp(af.rgba, sync_rgba, (size_t)c->width * (size_t)c->height * sizeof(uint32_t)) == 0);

      /* Advance forward to frame 5 */
      uint32_t t5 = dp_video_frame_start_ms(sync_v, 5u);
      dp_video_async_advance(a, (uint64_t)t5);
      for (int tries = 0; tries < 2000; tries++) {
        got = dp_video_async_poll_frame(a, &af);
        assert(got == 1);
        if (af.frame_index == 5) break;
        tiny_sleep_ms(2);
      }
      assert(af.frame_index == 5);
      assert(dp_video_seek(sync_v, 5u, 10) == 1);
      assert(crc_async_frame(0u, &af) == crc_frame(0u, dp_video_yuv(sync_v)));

      /* Loop wrap past duration_ms returns pre-cached frame 0 instantaneously with exact CRC */
      uint32_t dur = dp_video_duration_ms(sync_v);
      dp_video_async_advance(a, (uint64_t)dur);
      assert(dp_video_async_poll_frame(a, &af) == 1);
      assert(af.frame_index == 0);
      assert(crc_async_frame(0u, &af) == sync_f0_crc);

      /* Continue past loop wrap to frame 2 */
      uint32_t t2 = dp_video_frame_start_ms(sync_v, 2u);
      dp_video_async_advance(a, (uint64_t)dur + (uint64_t)t2);
      for (int tries = 0; tries < 2000; tries++) {
        got = dp_video_async_poll_frame(a, &af);
        assert(got == 1);
        if (af.frame_index == 2) break;
        tiny_sleep_ms(2);
      }
      assert(af.frame_index == 2);
      assert(dp_video_seek(sync_v, 2u, (int)c->frames + 5) == 1);
      assert(crc_async_frame(0u, &af) == crc_frame(0u, dp_video_yuv(sync_v)));

      dp_video_async_close(a);
      dp_video_close(sync_v);
      free(sync_rgba);
      break;
    }
  }

  printf("video tests passed (%d recordings checked against ffmpeg)\n", checked);
  return 0;
}
