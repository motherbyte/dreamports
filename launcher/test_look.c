/*
 * Standalone unit and fuzz tests for launcher/media.c, launcher/mark.c,
 * launcher/catalog.c look metadata/clips, launcher/catalog_ui.c horizontal card
 * row / inspect card / search / filter, launcher/settings_ui.c look settings,
 * and dp_profile_forget_choices. Zero SDL3 dependencies; MIT licensed.
 *
 * SPDX-License-Identifier: MIT
 */

#include "catalog.h"
#include "catalog_ui.h"
#include "labels_bg.h"
#include "mark.h"
#include "media.h"
#include "profile.h"
#include "settings_ui.h"
#include "ui_draw.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void fail_msg(const char *msg) {
  fprintf(stderr, "FAIL: %s\n", msg);
  exit(1);
}

#define CHECK(cond, msg) do { if (!(cond)) fail_msg(msg); } while (0)

static void put_be32(uint8_t *p, uint32_t v) {
  p[0] = (uint8_t)((v >> 24) & 0xFFu);
  p[1] = (uint8_t)((v >> 16) & 0xFFu);
  p[2] = (uint8_t)((v >> 8) & 0xFFu);
  p[3] = (uint8_t)(v & 0xFFu);
}

static uint32_t test_crc32(const uint8_t *data, size_t len) {
  uint32_t c = 0xFFFFFFFFu;
  for (size_t i = 0u; i < len; i++) {
    c ^= data[i];
    for (int k = 0; k < 8; k++) c = (c & 1u) ? ((c >> 1) ^ 0xEDB88320u) : (c >> 1);
  }
  return c ^ 0xFFFFFFFFu;
}

static uint32_t test_adler32(const uint8_t *data, size_t len) {
  uint32_t s1 = 1u;
  uint32_t s2 = 0u;
  for (size_t i = 0u; i < len; i++) {
    s1 = (s1 + data[i]) % 65521u;
    s2 = (s2 + s1) % 65521u;
  }
  return (s2 << 16) | s1;
}

static size_t append_png_chunk(uint8_t *out, const char type[4], const uint8_t *payload, uint32_t plen) {
  put_be32(out, plen);
  memcpy(out + 4, type, 4u);
  if (plen > 0u && payload) memcpy(out + 8, payload, plen);
  uint32_t crc = test_crc32(out + 4, (size_t)plen + 4u);
  put_be32(out + 8u + plen, crc);
  return (size_t)plen + 12u;
}

/* Encodes an 8-bit PNG using a single zlib Type-0 stored block. */
static size_t build_test_png(
  uint8_t *out,
  int w,
  int h,
  uint8_t color_type,
  const uint8_t *scanlines,
  size_t scan_len,
  const uint8_t *plte,
  uint32_t plte_len,
  const uint8_t *trns,
  uint32_t trns_len
) {
  static const uint8_t SIG[8] = {137u, 80u, 78u, 71u, 13u, 10u, 26u, 10u};
  size_t pos = 0u;
  memcpy(out + pos, SIG, 8u);
  pos += 8u;

  uint8_t ihdr[13];
  put_be32(ihdr, (uint32_t)w);
  put_be32(ihdr + 4, (uint32_t)h);
  ihdr[8] = 8u;
  ihdr[9] = color_type;
  ihdr[10] = 0u;
  ihdr[11] = 0u;
  ihdr[12] = 0u;
  pos += append_png_chunk(out + pos, "IHDR", ihdr, 13u);

  if (plte && plte_len > 0u) pos += append_png_chunk(out + pos, "PLTE", plte, plte_len);
  if (trns && trns_len > 0u) pos += append_png_chunk(out + pos, "tRNS", trns, trns_len);

  uint8_t *zbuf = (uint8_t *)malloc(scan_len + 16u);
  CHECK(zbuf != NULL, "alloc zbuf");
  zbuf[0] = 0x78u;
  zbuf[1] = 0x01u;
  zbuf[2] = 0x01u; /* BFINAL=1, BTYPE=00 (stored) */
  uint16_t len16 = (uint16_t)scan_len;
  uint16_t nlen16 = (uint16_t)~len16;
  zbuf[3] = (uint8_t)(len16 & 0xFFu);
  zbuf[4] = (uint8_t)((len16 >> 8) & 0xFFu);
  zbuf[5] = (uint8_t)(nlen16 & 0xFFu);
  zbuf[6] = (uint8_t)((nlen16 >> 8) & 0xFFu);
  memcpy(zbuf + 7, scanlines, scan_len);
  put_be32(zbuf + 7u + scan_len, test_adler32(scanlines, scan_len));
  pos += append_png_chunk(out + pos, "IDAT", zbuf, (uint32_t)(scan_len + 11u));
  free(zbuf);

  pos += append_png_chunk(out + pos, "IEND", NULL, 0u);
  return pos;
}

static uint32_t px_rgba(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
  return (uint32_t)r | ((uint32_t)g << 8) | ((uint32_t)b << 16) | ((uint32_t)a << 24);
}

static void test_png_color_types_and_filters(void) {
  uint8_t png[2048];
  char err[256];
  dp_media_frame f;

  /* 1. Color type 2 (RGB), testing all 5 filters (None, Sub, Up, Average, Paeth) in one 2x5 image. */
  const uint8_t target[5][6] = {
    { 10u, 20u, 30u,   40u, 50u, 60u },   /* row 0: None */
    { 15u, 25u, 35u,   55u, 75u, 95u },   /* row 1: Sub */
    { 20u, 40u, 60u,   80u,100u,120u },   /* row 2: Up */
    { 30u, 50u, 70u,  100u,130u,160u },   /* row 3: Average */
    { 32u, 48u, 64u,  128u,144u,160u }    /* row 4: Paeth */
  };
  uint8_t scan[5 * 7];
  /* Row 0: filter 0 (None) */
  scan[0] = 0u;
  memcpy(scan + 1, target[0], 6u);
  /* Row 1: filter 1 (Sub) */
  scan[7] = 1u;
  scan[8] = target[1][0]; scan[9] = target[1][1]; scan[10] = target[1][2];
  scan[11] = (uint8_t)(target[1][3] - target[1][0]);
  scan[12] = (uint8_t)(target[1][4] - target[1][1]);
  scan[13] = (uint8_t)(target[1][5] - target[1][2]);
  /* Row 2: filter 2 (Up) */
  scan[14] = 2u;
  for (int i = 0; i < 6; i++) scan[15 + i] = (uint8_t)(target[2][i] - target[1][i]);
  /* Row 3: filter 3 (Average) */
  scan[21] = 3u;
  for (int i = 0; i < 6; i++) {
    uint8_t left = (i >= 3) ? target[3][i - 3] : 0u;
    uint8_t up = target[2][i];
    scan[22 + i] = (uint8_t)(target[3][i] - ((left + up) >> 1));
  }
  /* Row 4: filter 4 (Paeth) */
  scan[28] = 4u;
  for (int i = 0; i < 6; i++) {
    int a = (i >= 3) ? target[4][i - 3] : 0;
    int b = target[3][i];
    int c = (i >= 3) ? target[3][i - 3] : 0;
    int p = a + b - c;
    int pa = p >= a ? p - a : a - p;
    int pb = p >= b ? p - b : b - p;
    int pc = p >= c ? p - c : c - p;
    int pr = (pa <= pb && pa <= pc) ? a : ((pb <= pc) ? b : c);
    scan[29 + i] = (uint8_t)(target[4][i] - pr);
  }

  size_t plen = build_test_png(png, 2, 5, 2u, scan, sizeof scan, NULL, 0u, NULL, 0u);
  memset(&f, 0, sizeof f);
  CHECK(dp_media_decode_png(png, plen, &f, err, sizeof err), err);
  CHECK(f.width == 2 && f.height == 5, "RGB 2x5 dims");
  for (int r = 0; r < 5; r++) {
    CHECK(f.pixels[r * 2 + 0] == px_rgba(target[r][0], target[r][1], target[r][2], 255u), "RGB px0");
    CHECK(f.pixels[r * 2 + 1] == px_rgba(target[r][3], target[r][4], target[r][5], 255u), "RGB px1");
  }
  dp_media_frame_free(&f);

  /* 2. Color type 0 (Gray) */
  const uint8_t gray_scan[3] = { 0u, 90u, 200u };
  plen = build_test_png(png, 2, 1, 0u, gray_scan, sizeof gray_scan, NULL, 0u, NULL, 0u);
  CHECK(dp_media_decode_png(png, plen, &f, err, sizeof err), err);
  CHECK(f.pixels[0] == px_rgba(90u, 90u, 90u, 255u), "Gray px0");
  CHECK(f.pixels[1] == px_rgba(200u, 200u, 200u, 255u), "Gray px1");
  dp_media_frame_free(&f);

  /* 3. Color type 3 (Indexed + PLTE + tRNS) */
  const uint8_t plte[6] = { 12u, 34u, 56u,   200u, 150u, 100u };
  const uint8_t trns[2] = { 128u, 255u };
  const uint8_t idx_scan[3] = { 0u, 0u, 1u };
  plen = build_test_png(png, 2, 1, 3u, idx_scan, sizeof idx_scan, plte, sizeof plte, trns, sizeof trns);
  CHECK(dp_media_decode_png(png, plen, &f, err, sizeof err), err);
  CHECK(f.pixels[0] == px_rgba(12u, 34u, 56u, 128u), "Indexed tRNS alpha 128");
  CHECK(f.pixels[1] == px_rgba(200u, 150u, 100u, 255u), "Indexed opaque");
  dp_media_frame_free(&f);

  /* 4. Color type 4 (Gray + Alpha) */
  const uint8_t ga_scan[5] = { 0u, 77u, 190u, 210u, 0u };
  plen = build_test_png(png, 2, 1, 4u, ga_scan, sizeof ga_scan, NULL, 0u, NULL, 0u);
  CHECK(dp_media_decode_png(png, plen, &f, err, sizeof err), err);
  CHECK(f.pixels[0] == px_rgba(77u, 77u, 77u, 190u), "GA px0");
  CHECK(f.pixels[1] == px_rgba(210u, 210u, 210u, 0u), "GA px1");
  dp_media_frame_free(&f);

  /* 5. Color type 6 (RGBA) */
  const uint8_t rgba_scan[9] = { 0u, 11u, 22u, 33u, 44u, 55u, 66u, 77u, 88u };
  plen = build_test_png(png, 2, 1, 6u, rgba_scan, sizeof rgba_scan, NULL, 0u, NULL, 0u);
  CHECK(dp_media_decode_png(png, plen, &f, err, sizeof err), err);
  CHECK(f.pixels[0] == px_rgba(11u, 22u, 33u, 44u), "RGBA px0");
  CHECK(f.pixels[1] == px_rgba(55u, 66u, 77u, 88u), "RGBA px1");
  dp_media_frame_free(&f);

  /* 6. Corruption & fuzz rejections */
  uint8_t bad[2048];
  memcpy(bad, png, plen);
  bad[0] ^= 0xFFu;
  CHECK(!dp_media_decode_png(bad, plen, &f, err, sizeof err), "reject bad PNG signature");

  memcpy(bad, png, plen);
  bad[20] ^= 0x01u; /* corrupt IHDR payload -> CRC mismatch */
  CHECK(!dp_media_decode_png(bad, plen, &f, err, sizeof err), "reject bad IHDR CRC");

  memcpy(bad, png, plen);
  bad[plen - 17u] ^= 0x01u; /* flip last byte of Adler-32 inside IDAT */
  uint32_t bad_idat_crc = test_crc32(bad + 37u, plen - 53u);
  put_be32(bad + plen - 16u, bad_idat_crc);
  CHECK(!dp_media_decode_png(bad, plen, &f, err, sizeof err), "reject bad zlib Adler-32");

  /* Oversized dimensions rejected safely */
  const uint8_t one_px[5] = { 0u, 1u, 2u, 3u, 4u };
  size_t over_len = build_test_png(bad, 5000, 1, 6u, one_px, sizeof one_px, NULL, 0u, NULL, 0u);
  CHECK(!dp_media_decode_png(bad, over_len, &f, err, sizeof err), "reject width > DP_MEDIA_MAX_DIM");
  CHECK(!dp_media_decode_png(png, 12u, &f, err, sizeof err), "reject truncated PNG");
  CHECK(!dp_media_decode_png(NULL, 0u, &f, err, sizeof err), "reject NULL buffer");
}

static uint64_t hash_pixels(const uint32_t *px, int n) {
  uint64_t h = 14695981039346656037ULL;
  for (int i = 0; i < n; i++) {
    h ^= px[i];
    h *= 1099511628211ULL;
  }
  return h;
}

static void test_mark_transitions_and_audio(void) {
  uint32_t *buf = (uint32_t *)malloc(128u * 128u * sizeof(uint32_t));
  CHECK(buf != NULL, "alloc mark canvas");

  /* Render all 9 pose x colour combos across Light & Dark and verify distinction */
  uint64_t hashes[3][3][2];
  for (int p = 0; p < 3; p++) {
    for (int c = 0; c < 3; c++) {
      for (int m = 0; m < 2; m++) {
        memset(buf, 0, 128u * 128u * sizeof(uint32_t));
        dp_mark_draw(
          buf, 128, 128, 8, 8, 112,
          (dp_logo_pose)p, (dp_logo_colour)c,
          m ? DP_THEME_MODE_DARK : DP_THEME_MODE_LIGHT, 0
        );
        hashes[p][c][m] = hash_pixels(buf, 128 * 128);
        int non_bg = 0;
        for (int i = 0; i < 128 * 128; i++) {
          if (buf[i] != 0u) non_bg++;
        }
        CHECK(non_bg > 500, "mark rendered visible dolphin silhouette");
      }
    }
  }
  CHECK(hashes[0][0][0] != hashes[1][0][0], "leap != jump");
  CHECK(hashes[1][0][0] != hashes[2][0][0], "jump != sleep");
  CHECK(hashes[0][0][0] != hashes[0][1][0], "deep != soft");
  CHECK(hashes[0][1][0] != hashes[0][2][0], "soft != lagoon");

  /* Render alone=1 omits stars/waves compared to alone=0 */
  memset(buf, 0, 128u * 128u * sizeof(uint32_t));
  dp_mark_draw(buf, 128, 128, 8, 8, 112, DP_LOGO_POSE_JUMP, DP_LOGO_COLOUR_DEEP, DP_THEME_MODE_LIGHT, 1);
  CHECK(hash_pixels(buf, 128 * 128) != hashes[1][0][0], "alone omits background flourish");
  free(buf);

  /* Transitions: Pixels, Power, Dive across 640x400 frames */
  size_t pxn = (size_t)DP_CATALOG_WIDTH * (size_t)DP_CATALOG_HEIGHT;
  uint32_t *menu = (uint32_t *)malloc(pxn * sizeof(uint32_t));
  uint32_t *dst = (uint32_t *)malloc(pxn * sizeof(uint32_t));
  CHECK(menu && dst, "alloc transition frames");
  for (size_t i = 0u; i < pxn; i++) menu[i] = px_rgba(0xECu, 0xF4u, 0xFCu, 255u);

  for (int k = 0; k < 3; k++) {
    dp_transition_render(
      dst, DP_CATALOG_WIDTH, DP_CATALOG_HEIGHT, menu, NULL, NULL,
      200, 120, 220, 140, 0xFFFCF4ECu, (dp_transition_kind)k, DP_FX_COVER, 0.5f
    );
    uint64_t mid_hash = hash_pixels(dst, (int)pxn);
    CHECK(mid_hash != hash_pixels(menu, (int)pxn), "transition mid-frame modifies pixels");
  }

  /* each move at the site's length, and its frames at chosen moments (src/scripts/launch-transitions.ts) */
  {
    const int TW = DP_CATALOG_WIDTH, TH = DP_CATALOG_HEIGHT;
    const uint32_t MENU = px_rgba(0xECu, 0xF4u, 0xFCu, 255u);
    const uint32_t NIGHT = px_rgba(0x05u, 0x0Au, 0x24u, 255u);
    const uint32_t BLUE = px_rgba(0x1Fu, 0x5Fu, 0xD0u, 255u);
    const uint32_t SKY = px_rgba(0x8Fu, 0xD1u, 0xFFu, 255u);
    const uint32_t RED = px_rgba(0xFFu, 0x00u, 0x00u, 255u);
    #define FX(kind, phase, t, pic) dp_transition_render(dst, TW, TH, menu, NULL, pic, 200, 120, 60, 30, MENU, kind, phase, t)
    #define ALL(colour, ok) do { ok = 1; for (size_t i = 0u; i < pxn; i++) if ((dst[i] | 0xFF000000u) != (colour)) { ok = 0; break; } } while (0)
    #define AT(x, y) (dst[(size_t)(y) * (size_t)TW + (size_t)(x)] | 0xFF000000u)
    int ok = 0;
    CHECK(dp_transition_ms(DP_TRANSITION_PIXELS, DP_FX_COVER) == 460u && dp_transition_ms(DP_TRANSITION_PIXELS, DP_FX_UNCOVER) == 460u, "Pixels takes 460 ms each way");
    CHECK(dp_transition_ms(DP_TRANSITION_POWER, DP_FX_COVER) == 190u && dp_transition_ms(DP_TRANSITION_POWER, DP_FX_UNCOVER) == 260u, "Power's night takes 190 ms on and 260 off");
    CHECK(dp_transition_ms(DP_TRANSITION_DIVE, DP_FX_COVER) == 590u && dp_transition_ms(DP_TRANSITION_DIVE, DP_FX_UNCOVER) == 680u, "Dive takes 590 ms in and 680 back");
    CHECK(dp_transition_ms(DP_TRANSITION_FADE, DP_FX_COVER) == 180u && dp_transition_ms(DP_TRANSITION_FADE, DP_FX_UNCOVER) == 180u, "the fade takes 180 ms each way");

    for (int k = 0; k < 4; k++) {
      if (k == DP_TRANSITION_DIVE) continue;
      FX((dp_transition_kind)k, DP_FX_COVER, 0.0f, NULL); ALL(MENU, ok); CHECK(ok, "a move to night starts from the menu whole");
      FX((dp_transition_kind)k, DP_FX_COVER, 1.0f, NULL); ALL(NIGHT, ok); CHECK(ok, "and ends all night");
      FX((dp_transition_kind)k, DP_FX_UNCOVER, 0.0f, NULL); ALL(NIGHT, ok); CHECK(ok, "the way back starts all night");
      FX((dp_transition_kind)k, DP_FX_UNCOVER, 1.0f, NULL); ALL(MENU, ok); CHECK(ok, "and ends with the menu whole");
    }

    /* Pixels: 30 square cells across, so 19 rows of 21.33 in 640 by 400, only its three shades, the near corner first */
    FX(DP_TRANSITION_PIXELS, DP_FX_COVER, 0.5f, NULL);
    ok = 1;
    int seen_sky = 0, seen_blue = 0, seen_night = 0, seen_menu = 0;
    for (size_t i = 0u; i < pxn; i++) {
      uint32_t c = dst[i] | 0xFF000000u;
      if (c == SKY) seen_sky = 1; else if (c == BLUE) seen_blue = 1; else if (c == NIGHT) seen_night = 1; else if (c == MENU) seen_menu = 1; else ok = 0;
    }
    CHECK(ok && seen_sky && seen_blue && seen_night && seen_menu, "Pixels shows the menu, sky, blue and night, and nothing else");
    CHECK(AT(2, 2) == NIGHT && AT(TW - 3, TH - 3) == MENU, "Pixels sweeps from the near corner");
    CHECK(AT(0, 0) == AT(21, 21) && AT(22, 0) == AT(42, 21), "its squares are 21.33 wide and as high");
    FX(DP_TRANSITION_PIXELS, DP_FX_UNCOVER, 0.5f, NULL);
    CHECK(AT(2, 2) == NIGHT && AT(TW - 3, TH - 3) == MENU, "the way back clears from the far corner");
    dp_transition_render(dst, 400, 400, menu, NULL, NULL, 0, 0, 0, 0, MENU, DP_TRANSITION_PIXELS, DP_FX_COVER, 0.5f);
    CHECK(dst[0] == dst[28u * 400u + 28u] , "a narrow window has 14 squares across, 28.57 wide");

    /* the fade and Power's night are half way at different moments: ease-in-out, ease-in, ease-out */
    FX(DP_TRANSITION_FADE, DP_FX_COVER, 0.5f, NULL);
    CHECK((AT(9, 9) & 0xFFu) >= 0x77u && (AT(9, 9) & 0xFFu) <= 0x7Au, "the fade is half night half way");
    FX(DP_TRANSITION_POWER, DP_FX_COVER, 0.5f, NULL);
    CHECK((AT(9, 9) & 0xFFu) > 0x9Au, "Power's night comes slowly at first");
    FX(DP_TRANSITION_POWER, DP_FX_UNCOVER, 0.5f, NULL);
    CHECK((AT(9, 9) & 0xFFu) > 0x9Au, "and comes off fast at first");

    /* Dive: the picture holds on its place, glides to the largest box of its shape in the middle, and back */
    uint32_t red[8];
    for (int i = 0; i < 8; i++) red[i] = RED;
    dp_media_frame pic = { red, 4, 2 };
    FX(DP_TRANSITION_DIVE, DP_FX_COVER, 0.0f, &pic);
    CHECK(AT(210, 130) == RED && AT(199, 130) == MENU && AT(260, 130) == MENU && AT(320, 300) == MENU, "Dive starts with the picture on its place and the menu whole");
    FX(DP_TRANSITION_DIVE, DP_FX_COVER, 89.0f / 590.0f, &pic);
    CHECK(AT(201, 121) == RED && AT(199, 130) != RED && AT(260, 130) != RED, "the picture holds 90 ms");
    FX(DP_TRANSITION_DIVE, DP_FX_COVER, 1.0f, &pic);
    CHECK(AT(320, 200) == RED && AT(1, 41) == RED && AT(TW - 2, TH - 42) == RED && AT(320, 39) == NIGHT && AT(320, TH - 39) == NIGHT, "and ends 640 by 320 in the middle, over night");
    FX(DP_TRANSITION_DIVE, DP_FX_UNCOVER, 0.0f, &pic);
    CHECK(AT(320, 200) == RED && AT(320, 39) == NIGHT, "the way back starts there");
    FX(DP_TRANSITION_DIVE, DP_FX_UNCOVER, 500.0f / 680.0f, &pic);
    CHECK(AT(210, 130) == RED && AT(199, 130) != RED && AT(320, 300) != RED, "it has landed after 500 ms");
    FX(DP_TRANSITION_DIVE, DP_FX_UNCOVER, 1.0f, &pic);
    ALL(MENU, ok);
    CHECK(ok, "and fades off the menu, left whole");
    /* with no picture to fly, Dive fades */
    FX(DP_TRANSITION_DIVE, DP_FX_COVER, 0.5f, NULL);
    uint64_t dive_plain = hash_pixels(dst, (int)pxn);
    FX(DP_TRANSITION_FADE, DP_FX_COVER, 0.5f, NULL);
    CHECK(dive_plain == hash_pixels(dst, (int)pxn), "Dive with no picture is the fade");
    #undef FX
    #undef ALL
    #undef AT
  }
  free(menu);
  free(dst);

  /* UI Sound synth: all 10 site sound recipes produce distinct, bounded, finite samples */
  enum { SND_CAP = 16384 };
  float *l = (float *)malloc(SND_CAP * sizeof(float));
  float *r = (float *)malloc(SND_CAP * sizeof(float));
  CHECK(l && r, "alloc sound");
  uint64_t snd_hash[DP_UI_SND_COUNT];
  for (int s = 0; s < (int)DP_UI_SND_COUNT; s++) {
    int n = dp_ui_sound_synth((dp_ui_sound_kind)s, 48000.0, l, r, SND_CAP);
    CHECK(n > 1000 && n <= SND_CAP, "sound sample count matches site duration");
    double energy = 0.0;
    uint64_t h = 1469598103934665603ULL;
    for (int i = 0; i < n; i++) {
      CHECK(isfinite(l[i]) && fabs(l[i]) <= 0.25f, "sound sample bounded");
      CHECK(l[i] == r[i], "stereo mono-centered UI chime");
      energy += (double)l[i] * (double)l[i];
      uint32_t bits = 0u;
      memcpy(&bits, &l[i], sizeof bits);
      h ^= bits;
      h *= 1099511628211ULL;
    }
    CHECK(energy > 0.01, "sound has audible energy");
    snd_hash[s] = h;
    for (int p = 0; p < s; p++) {
      CHECK(snd_hash[p] != snd_hash[s], "each menu sound recipe is distinct");
    }
  }
  free(l);
  free(r);
}

static void test_forget_choices_and_settings_ui(void) {
  dp_profile *prof = (dp_profile *)calloc(1u, sizeof *prof);
  CHECK(prof != NULL, "alloc profile");
  snprintf(prof->settings.name, sizeof prof->settings.name, "Aria");
  snprintf(prof->settings.theme, sizeof prof->settings.theme, "dark");
  prof->settings.menu_sounds = 1;
  snprintf(prof->settings.motion, sizeof prof->settings.motion, "calm");
  prof->settings.early_dreamports = 1;
  snprintf(prof->settings.transition, sizeof prof->settings.transition, "dive");
  snprintf(prof->settings.logo_pose, sizeof prof->settings.logo_pose, "sleep");
  snprintf(prof->settings.logo_colour, sizeof prof->settings.logo_colour, "lagoon");
  prof->settings.sync_enabled = 1;
  prof->settings.volume = 0.7f;

  dp_profile_forget_choices(&prof->settings);
  CHECK(strcmp(prof->settings.theme, "system") == 0, "theme reset to system");
  CHECK(prof->settings.menu_sounds == 0, "menu sounds reset to off");
  CHECK(strcmp(prof->settings.motion, "full") == 0, "motion reset to full");
  CHECK(prof->settings.early_dreamports == 0, "early dreamports reset to off");
  CHECK(strcmp(prof->settings.transition, "pixels") == 0, "transition reset to pixels");
  CHECK(strcmp(prof->settings.logo_pose, "leap") == 0, "logo pose reset to leap");
  CHECK(strcmp(prof->settings.logo_colour, "deep") == 0, "logo colour reset to deep");
  CHECK(strcmp(prof->settings.name, "Aria") == 0, "player name preserved");
  CHECK(prof->settings.sync_enabled == 1, "sync toggle preserved");
  CHECK(prof->settings.volume > 0.69f && prof->settings.volume < 0.71f, "audio volume preserved");
  free(prof);

  dp_settings_ui *sui = (dp_settings_ui *)malloc(sizeof *sui);
  CHECK(sui != NULL, "alloc settings_ui");
  dp_settings_ui_init(sui);
  CHECK(dp_settings_ui_step_input(sui, DP_UI_ACTIVATE, -1, -1, 0) == DP_SETTINGS_ACT_MENU_SOUNDS_TOGGLE,
        "row 0 triggers menu sounds toggle");
  CHECK(dp_settings_ui_step_input(sui, DP_UI_DOWN, -1, -1, 0) == DP_SETTINGS_ACT_NONE, "move to theme");
  CHECK(dp_settings_ui_step_input(sui, DP_UI_DOWN, -1, -1, 0) == DP_SETTINGS_ACT_NONE, "move to motion");
  CHECK(dp_settings_ui_step_input(sui, DP_UI_ACTIVATE, -1, -1, 0) == DP_SETTINGS_ACT_MOTION_TOGGLE, "row 2 motion");
  /* Forget my choices is under the box, after every setting, as on the site */
  for (int i = 0; i < 11; i++) dp_settings_ui_step_input(sui, DP_UI_DOWN, -1, -1, 0);
  CHECK(sui->focus == 13, "focus on Forget my choices");
  CHECK(dp_settings_ui_step_input(sui, DP_UI_ACTIVATE, -1, -1, 0) == DP_SETTINGS_ACT_FORGET_CHOICES,
        "Forget my choices triggers forget choices");

  dp_settings_view sview;
  memset(&sview, 0, sizeof sview);
  sview.volume = 1.0f;
  sview.touch_opacity = 60;
  dp_frame f;
  /* All defaults -> Forget my choices is hidden (#forget-wrap[hidden]), Down from 12 skips 13 to 14 (Your privacy) */
  dp_settings_ui_render(sui, &sview, &f);
  CHECK(sui->has_choices == 0, "default settings hide Forget my choices");
  sui->focus = 12;
  (void)dp_settings_ui_step_input(sui, DP_UI_DOWN, -1, -1, 0);
  CHECK(sui->focus == 14, "Down skips hidden Forget my choices to Your privacy");
  /* Changing any choice reveals Forget my choices at row 13 */
  sview.menu_sounds = 1;
  sview.motion = DP_MOTION_CALM;
  sview.early_dreamports = 1;
  sview.transition = DP_TRANSITION_DIVE;
  sview.logo_pose = DP_LOGO_POSE_SLEEP;
  sview.logo_colour = DP_LOGO_COLOUR_LAGOON;
  dp_settings_ui_render(sui, &sview, &f);
  CHECK(sui->has_choices == 1, "changed settings reveal Forget my choices");
  sui->focus = 12;
  (void)dp_settings_ui_step_input(sui, DP_UI_DOWN, -1, -1, 0);
  CHECK(sui->focus == 13, "Down lands on visible Forget my choices");
  CHECK(f.width == DP_SETTINGS_UI_WIDTH && f.height == DP_SETTINGS_UI_HEIGHT && f.pixels != NULL,
        "settings frame rendered");
  dp_settings_ui_free(sui);
  free(sui);
}

static void test_real_media_and_catalog_ui(const char *share_png, const char *clip_dir) {
  if (share_png && share_png[0]) {
    dp_media_frame f;
    dp_media_frame scaled;
    char err[256];
    memset(&f, 0, sizeof f);
    memset(&scaled, 0, sizeof scaled);
    CHECK(dp_media_load_png_file(share_png, &f, err, sizeof err), err);
    CHECK(f.width == 1200 && f.height == 630, "real share PNG 1200x630 decoded");
    int non_black = 0;
    for (int i = 0; i < f.width * f.height; i++) {
      if ((f.pixels[i] & 0x00FFFFFFu) != 0u) non_black++;
    }
    CHECK(non_black > 10000, "real share PNG has non-black capture content");
    CHECK(dp_media_downscale_fit(&f, DP_MEDIA_PREVIEW_MAX_W, DP_MEDIA_PREVIEW_MAX_H, &scaled), "downscale fit");
    CHECK(scaled.width <= DP_MEDIA_PREVIEW_MAX_W && scaled.height <= DP_MEDIA_PREVIEW_MAX_H, "scaled fits preview");
    dp_media_frame_free(&scaled);
    dp_media_frame_free(&f);
  }

  /* Build a synthetic 2-game catalog with glow, console_id, early flag, and 2-frame real PNG clip. */
  dp_catalog *cat = (dp_catalog *)calloc(1u, sizeof *cat);
  dp_catalog_ui *ui = (dp_catalog_ui *)malloc(sizeof *ui);
  CHECK(cat && ui, "alloc catalog + ui");
  dp_catalog_init(cat);
  cat->games = (dp_catalog_game *)calloc(2u, sizeof *cat->games);
  CHECK(cat->games != NULL, "alloc games");
  cat->capacity = 2u;
  cat->count = 2u;
  snprintf(cat->games[0].game_id, sizeof cat->games[0].game_id, "sonic-advance");
  snprintf(cat->games[0].title, sizeof cat->games[0].title, "Sonic Advance");
  snprintf(cat->games[0].console_id, sizeof cat->games[0].console_id, "gba");
  snprintf(cat->games[0].platform, sizeof cat->games[0].platform, "Game Boy Advance");
  cat->games[0].glow_rgba = px_rgba(48u, 118u, 224u, 255u);
  cat->games[0].has_glow = 1;
  cat->games[0].copies_ready = 1;

  if (clip_dir && clip_dir[0]) {
    char fake_mod[2048];
    snprintf(fake_mod, sizeof fake_mod, "%s/dummy.so", clip_dir);
    dp_media_load_clip(cat->games[0].game_id, fake_mod, NULL, NULL, &cat->games[0].preview);
    CHECK(cat->games[0].preview.frame_count == 2u, "loaded 2-frame clip from clip_dir");
  }

  snprintf(cat->games[1].game_id, sizeof cat->games[1].game_id, "zelda-test");
  snprintf(cat->games[1].title, sizeof cat->games[1].title, "Zelda Preview");
  snprintf(cat->games[1].console_id, sizeof cat->games[1].console_id, "nds");
  snprintf(cat->games[1].platform, sizeof cat->games[1].platform, "Nintendo DS");
  cat->games[1].is_early = 1;

  dp_catalog_ui_init(ui, cat);
  dp_frame f0, f1;

  /* With early_dreamports=0, only Sonic is visible; search filters down cleanly */
  dp_catalog_ui_set_look(ui, DP_MOTION_FULL, 0, DP_LOGO_POSE_LEAP, DP_LOGO_COLOUR_DEEP);
  dp_catalog_ui_render(ui, cat, &f0);
  uint64_t h_frame0 = hash_pixels(f0.pixels, DP_CATALOG_WIDTH * DP_CATALOG_HEIGHT);

  /* Tick beyond frame_delay_ms in Full motion -> frame changes from frame 0 to frame 1 */
  dp_catalog_ui_tick(ui, cat, 1500u);
  dp_catalog_ui_render(ui, cat, &f1);
  uint64_t h_frame1 = hash_pixels(f1.pixels, DP_CATALOG_WIDTH * DP_CATALOG_HEIGHT);
  if (cat->games[0].preview.frame_count >= 2u) {
    CHECK(h_frame0 != h_frame1, "silent clip advances in Motion Full");
  }

  /* In Calm motion, animation freezes cleanly on frame 0 even after ticks */
  dp_catalog_ui_set_look(ui, DP_MOTION_CALM, 0, DP_LOGO_POSE_LEAP, DP_LOGO_COLOUR_DEEP);
  ui->anim_ms = 0u;
  dp_catalog_ui_tick(ui, cat, 1500u);
  dp_catalog_ui_render(ui, cat, &f1);
  CHECK(hash_pixels(f1.pixels, DP_CATALOG_WIDTH * DP_CATALOG_HEIGHT) != h_frame1 ||
          cat->games[0].preview.frame_count < 2u,
        "Calm freezes clip at frame 0");

  /* Enabling Early Dreamports + Next pane enters system, then toggles Row/Grid on Dreamports game view */
  dp_catalog_ui_set_look(ui, DP_MOTION_FULL, 1, DP_LOGO_POSE_JUMP, DP_LOGO_COLOUR_LAGOON);
  int gidx = -1;
  CHECK(dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_NEXT_PANE, -1, -1, 0, &gidx) == DP_CATALOG_ACT_NONE, "enter system via Tab");
  CHECK(ui->in_system_view == 1 && ui->grid_mode == 0, "first Tab from Systems root enters first system in Row mode");
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_NEXT_PANE, -1, -1, 0, &gidx);
  CHECK(ui->grid_mode == 1, "second Tab inside Dreamports system toggles Grid mode");
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_NEXT_PANE, -1, -1, 0, &gidx);
  CHECK(ui->grid_mode == 0, "third Tab returns to Row mode");
  dp_catalog_ui_render(ui, cat, &f1);

  /* Return to Systems root and test live search */
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_BACK, -1, -1, 0, &gidx);
  CHECK(ui->in_system_view == 0 && ui->filter_idx == 0, "Back returns to Systems root");
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_SEARCH, -1, -1, 0, &gidx);
  CHECK(ui->search_active == 1 && ui->search_in_results == 0, "search active after /");
  dp_catalog_ui_handle_text(ui, cat, "zel", 0);
  CHECK(ui->selected == 1, "live search selected Zelda Preview");
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_ACTIVATE, -1, -1, 0, &gidx);
  CHECK(ui->search_active == 1 && ui->search_in_results == 1 && ui->pane == DP_CATALOG_VIEW_ROW,
        "first Enter in search moves focus to results");
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_ACTIVATE, -1, -1, 0, &gidx);
  CHECK(ui->search_active == 1 && ui->pane == DP_CATALOG_VIEW_INSPECT,
        "second Enter in search results opens Inspect");

  /* Escape on Inspect returns to search results; Escape closes search into system; Escape returns to Systems row */
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_BACK, -1, -1, 0, &gidx);
  CHECK(ui->pane == DP_CATALOG_VIEW_ROW && ui->search_active == 1, "Escape on Inspect returns to search results");
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_BACK, -1, -1, 0, &gidx);
  CHECK(!ui->search_active && ui->in_system_view == 1, "Escape on search closes search and enters system");
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_BACK, -1, -1, 0, &gidx);
  CHECK(ui->pane == DP_CATALOG_VIEW_ROW && !ui->search_active && !ui->in_system_view, "back to systems row view");

  dp_catalog_ui_set_look(ui, DP_MOTION_FULL, 1, DP_LOGO_POSE_LEAP, DP_LOGO_COLOUR_DEEP);
  ui->sys_sel = 0;
  ui->selected = 0;
  ui->wheel_has_last = 0;
  CHECK(dp_catalog_ui_scroll_wheel(ui, cat, -1) == 1 && ui->selected == 1 && ui->last_sound == DP_UI_SND_MOVE,
        "wheel down advances selection with move sound");
  CHECK(dp_catalog_ui_scroll_wheel(ui, cat, 1) == 0 && ui->selected == 1,
        "wheel throttles repeated notches within 130 ms");
  dp_catalog_ui_tick(ui, cat, 140u);
  CHECK(dp_catalog_ui_scroll_wheel(ui, cat, 1) == 1 && ui->selected == 0 && ui->last_sound == DP_UI_SND_MOVE,
        "wheel up steps selection back after 130 ms");
  dp_catalog_ui_tick(ui, cat, 140u);
  CHECK(dp_catalog_ui_scroll_wheel(ui, cat, 1) == 1 && ui->selected == 0 && ui->last_sound == DP_UI_SND_EDGE,
        "wheel bump at row start plays edge sound");

  /* Drag past row start rubber-bands negative, then drags right-to-left with move sound and suppresses stray click */
  int suppress_click = 0;
  dp_catalog_ui_drag(ui, cat, 320, 130, 1, &suppress_click);
  dp_catalog_ui_drag(ui, cat, 400, 130, 1, &suppress_click);
  CHECK(ui->cam_x < 0.0f && ui->selected == 0, "dragging past slot 0 rubber-bands negative");
  dp_catalog_ui_tick(ui, cat, 16u);
  dp_catalog_ui_drag(ui, cat, 120, 130, 1, &suppress_click);
  CHECK(ui->selected == 1 && ui->cam_x > 100.0f && ui->last_sound == DP_UI_SND_MOVE,
        "horizontal drag scrolls row to next game with move sound");
  dp_catalog_ui_drag(ui, cat, 120, 130, 0, &suppress_click);
  CHECK(suppress_click == 1, "drag release suppresses accidental click");

  /* Fast left fling from slot 0 advances to slot 1 even if dragged less than half a card */
  ui->sys_sel = 0;
  ui->selected = 0;
  ui->cam_x = ui->cam_from = ui->cam_to = ui->cam_last = 0.0f;
  dp_catalog_ui_drag(ui, cat, 320, 130, 1, &suppress_click);
  dp_catalog_ui_tick(ui, cat, 16u);
  dp_catalog_ui_drag(ui, cat, 270, 130, 1, &suppress_click);
  dp_catalog_ui_drag(ui, cat, 270, 130, 0, &suppress_click);
  CHECK(ui->sys_sel == 1 && ui->selected == 1 && ui->last_sound == DP_UI_SND_MOVE,
        "fast drag release flings to next card");

  /* Cached thumbnail + halo render parity across repeated renders */
  ui->selected = 0;
  ui->anim_ms = 0u;
  dp_catalog_ui_set_look(ui, DP_MOTION_CALM, 0, DP_LOGO_POSE_LEAP, DP_LOGO_COLOUR_DEEP);
  dp_catalog_ui_render(ui, cat, &f0);
  uint64_t cached_h0 = hash_pixels(f0.pixels, DP_CATALOG_WIDTH * DP_CATALOG_HEIGHT);
  for (int rep = 0; rep < 60; rep++) {
    dp_catalog_ui_render(ui, cat, &f1);
  }
  uint64_t cached_h1 = hash_pixels(f1.pixels, DP_CATALOG_WIDTH * DP_CATALOG_HEIGHT);
  CHECK(cached_h0 == cached_h1, "cached catalog renders stay bit-identical");

  dp_catalog_ui_free(ui);
  dp_catalog_free(cat);
  free(cat);
  free(ui);
}

static void test_community_labels_and_opening_cover(const char *work_dir) {
  /* 1. Community labels (labels.json 30-day UTC filtering, safe path checks, PNG decoding & furthest-row placement) */
  if (work_dir && work_dir[0]) {
    char png_path[512];
    char json_path[512];
    snprintf(png_path, sizeof png_path, "%s/demo-label.png", work_dir);
    snprintf(json_path, sizeof json_path, "%s/labels.json", work_dir);

    /* Build a valid 4x4 bright-red RGBA PNG so its tinted pixels clearly differ from procedural scenes */
    uint8_t scan[4 * (1 + 4 * 4)];
    for (int y = 0; y < 4; y++) {
      uint8_t *row = scan + y * (1 + 16);
      row[0] = 0u; /* filter None */
      for (int x = 0; x < 4; x++) {
        row[1 + x * 4 + 0] = 255u;
        row[1 + x * 4 + 1] = 20u;
        row[1 + x * 4 + 2] = 20u;
        row[1 + x * 4 + 3] = 255u;
      }
    }
    uint8_t png_buf[1024];
    size_t png_len = build_test_png(png_buf, 4, 4, 6u, scan, sizeof scan, NULL, 0u, NULL, 0u);
    FILE *pf = fopen(png_path, "wb");
    CHECK(pf != NULL && fwrite(png_buf, 1u, png_len, pf) == png_len, "write demo-label.png");
    fclose(pf);

    const char *json =
      "[\n"
      "  {\"src\":\"/labels/demo-label.png\",\"start\":\"2026-12-01\",\"name\":\"Active\"},\n"
      "  {\"src\":\"/labels/demo-label.png\",\"start\":\"2026-10-01\",\"name\":\"Expired\"},\n"
      "  {\"src\":\"/labels/demo-label.png\",\"start\":\"2026-12-20\",\"name\":\"Future\"},\n"
      "  {\"src\":\"../demo-label.png\",\"start\":\"2026-12-01\",\"name\":\"Traversal\"}\n"
      "]\n";
    FILE *jf = fopen(json_path, "wb");
    CHECK(jf != NULL && fwrite(json, 1u, strlen(json), jf) == strlen(json), "write labels.json");
    fclose(jf);

    /* 2026-12-10T12:00:00Z = 1796904000000 ms */
    const int64_t now_ms = 1796904000000LL;
    dp_labels_bg *bg_plain = dp_labels_bg_create();
    dp_labels_bg *bg_loaded = dp_labels_bg_create();
    CHECK(bg_plain != NULL && bg_loaded != NULL, "alloc labels_bg");

    int loaded = dp_labels_bg_load_dir(bg_loaded, work_dir, now_ms);
    CHECK(loaded == 1 && dp_labels_bg_label_count(bg_loaded) == 1,
          "labels.json loads strictly the 1 active safe entry (ignoring expired, future, and traversal)");

    const int w = 1280, h = 760;
    uint32_t *fb_plain = (uint32_t *)calloc((size_t)w * (size_t)h, sizeof(uint32_t));
    uint32_t *fb_loaded = (uint32_t *)calloc((size_t)w * (size_t)h, sizeof(uint32_t));
    CHECK(fb_plain != NULL && fb_loaded != NULL, "alloc label fbs");
    const dp_theme_palette *pal = dp_theme_palette_for(DP_THEME_MODE_LIGHT);
    dp_labels_bg_draw(bg_plain, fb_plain, w, h, 435, 368, pal, DP_THEME_MODE_LIGHT, DP_MOTION_CALM, 0u, 1, NULL);
    dp_labels_bg_draw(bg_loaded, fb_loaded, w, h, 435, 368, pal, DP_THEME_MODE_LIGHT, DP_MOTION_CALM, 0u, 1, NULL);

    /* At h=760, row 12 (top band y=0..40, far=370) is furthest from center (row 0 is far=350),
     * so the single active label must appear in the top band and leave the center band untouched. */
    int top_diff = 0;
    for (int y = 0; y < 40; y++) {
      for (int x = 0; x < w; x++) {
        if (fb_plain[(size_t)y * (size_t)w + (size_t)x] != fb_loaded[(size_t)y * (size_t)w + (size_t)x]) top_diff++;
      }
    }
    int mid_diff = 0;
    for (int y = 340; y < 400; y++) {
      for (int x = 0; x < w; x++) {
        if (fb_plain[(size_t)y * (size_t)w + (size_t)x] != fb_loaded[(size_t)y * (size_t)w + (size_t)x]) mid_diff++;
      }
    }
    CHECK(top_diff > 1000 && mid_diff == 0, "active community label renders into furthest-from-center row only");

    /* Missing directory clears loaded labels cleanly */
    CHECK(dp_labels_bg_load_dir(bg_loaded, "/nonexistent/dreamports-labels-dir", now_ms) == 0 &&
          dp_labels_bg_label_count(bg_loaded) == 0,
          "missing labels directory resets count to 0 cleanly");

    free(fb_plain);
    free(fb_loaded);
    dp_labels_bg_destroy(bg_plain);
    dp_labels_bg_destroy(bg_loaded);
    remove(json_path);
    remove(png_path);
  }

  /* 2. Delayed Opening launch cover (.game-cover) */
  const int cw = 1280, ch = 760;
  uint32_t *fb0 = (uint32_t *)calloc((size_t)cw * (size_t)ch, sizeof(uint32_t));
  uint32_t *fb1 = (uint32_t *)calloc((size_t)cw * (size_t)ch, sizeof(uint32_t));
  CHECK(fb0 != NULL && fb1 != NULL, "alloc opening cover fbs");

  int rect[4] = {1, 1, 1, 1};
  dp_ui_draw_opening_cover(fb0, cw, ch, "Sonic Advance Dreamport", 500u,
                           DP_LOGO_POSE_LEAP, DP_LOGO_COLOUR_DEEP, DP_MOTION_FULL, DP_UI_INPUT_KEYS, 0, 0, dp_mark_draw, rect);
  CHECK(rect[2] == 0 && rect[3] == 0, "Opening cover hides Back button before 6000 ms");
  int non_night = 0;
  for (size_t i = 0; i < (size_t)cw * (size_t)ch; i++) {
    if (fb0[i] != 0xFF240A05u) non_night++;
  }
  CHECK(non_night == 0, "Opening cover shows solid night alone before 700 ms");

  dp_ui_draw_opening_cover(fb0, cw, ch, "Sonic Advance Dreamport", 1200u,
                           DP_LOGO_POSE_LEAP, DP_LOGO_COLOUR_DEEP, DP_MOTION_FULL, DP_UI_INPUT_KEYS, 0, 0, dp_mark_draw, rect);
  CHECK(rect[2] == 0 && rect[3] == 0, "Opening cover still hides Back button at 1200 ms");
  uint64_t h1200 = hash_pixels(fb0, (size_t)cw * (size_t)ch);
  dp_ui_draw_opening_cover(fb1, cw, ch, "Sonic Advance Dreamport", 1500u,
                           DP_LOGO_POSE_LEAP, DP_LOGO_COLOUR_DEEP, DP_MOTION_FULL, DP_UI_INPUT_KEYS, 0, 0, dp_mark_draw, rect);
  CHECK(hash_pixels(fb1, (size_t)cw * (size_t)ch) != h1200, "Opening cover animates dots every 300 ms on Full motion");

  dp_ui_draw_opening_cover(fb0, cw, ch, "Sonic Advance Dreamport", 1200u,
                           DP_LOGO_POSE_LEAP, DP_LOGO_COLOUR_DEEP, DP_MOTION_CALM, DP_UI_INPUT_KEYS, 0, 0, dp_mark_draw, rect);
  uint64_t hcalm0 = hash_pixels(fb0, (size_t)cw * (size_t)ch);
  dp_ui_draw_opening_cover(fb1, cw, ch, "Sonic Advance Dreamport", 1500u,
                           DP_LOGO_POSE_LEAP, DP_LOGO_COLOUR_DEEP, DP_MOTION_CALM, DP_UI_INPUT_KEYS, 0, 0, dp_mark_draw, rect);
  CHECK(hash_pixels(fb1, (size_t)cw * (size_t)ch) == hcalm0, "Opening cover holds dots still under Calm motion");

  int rect_keys[4] = {0}, rect_touch[4] = {0};
  dp_ui_draw_opening_cover(fb0, cw, ch, "Sonic Advance Dreamport", 6000u,
                           DP_LOGO_POSE_LEAP, DP_LOGO_COLOUR_DEEP, DP_MOTION_FULL, DP_UI_INPUT_KEYS, 0, 1, dp_mark_draw, rect_keys);
  CHECK(rect_keys[2] > 40 && rect_keys[3] == 50, "Opening cover reveals 50px Back button at 6000 ms");
  dp_ui_draw_opening_cover(fb1, cw, ch, "Sonic Advance Dreamport", 6000u,
                           DP_LOGO_POSE_LEAP, DP_LOGO_COLOUR_DEEP, DP_MOTION_FULL, DP_UI_INPUT_TOUCH, 1, 0, dp_mark_draw, rect_touch);
  CHECK(rect_touch[2] > 0 && rect_touch[2] < rect_keys[2], "Touch Back button omits keycap and narrows cleanly");

  free(fb0);
  free(fb1);
}

static void test_catalog_ux_polish(void) {
  dp_catalog *cat = (dp_catalog *)calloc(1u, sizeof *cat);
  dp_catalog_ui *ui = (dp_catalog_ui *)calloc(1u, sizeof *ui);
  CHECK(cat != NULL && ui != NULL, "alloc polish catalog + ui");
  dp_catalog_init(cat);
  cat->games = (dp_catalog_game *)calloc(3u, sizeof *cat->games);
  CHECK(cat->games != NULL, "alloc polish games");
  cat->capacity = 3u;
  cat->count = 3u;

  /* Game 0: ready GBA game with proof parts, sources, versions, lead, achievements, and long body */
  dp_catalog_game *g0 = &cat->games[0];
  snprintf(g0->game_id, sizeof g0->game_id, "alpha-gba");
  snprintf(g0->title, sizeof g0->title, "Alpha Advance Dreamport");
  snprintf(g0->console_id, sizeof g0->console_id, "gba");
  snprintf(g0->platform, sizeof g0->platform, "Game Boy Advance");
  snprintf(g0->year, sizeof g0->year, "2001");
  snprintf(g0->needs, sizeof g0->needs, "Alpha ROM (.gba)");
  snprintf(g0->lead, sizeof g0->lead, "NahuelGenchi");
  snprintf(g0->kit, sizeof g0->kit, "gba");
  snprintf(g0->kit_name, sizeof g0->kit_name, "Game Boy Advance kit");
  snprintf(g0->module_path, sizeof g0->module_path, "/opt/alpha.so");
  g0->copies_ready = 1;
  g0->is_making = 1;
  g0->has_proof = 1;
  g0->issue = 42;
  g0->ported = 5000;
  g0->gameplay = 2500;
  g0->proven_parts = 1u;
  g0->total_parts = 2u;
  g0->source_count = 1u;
  snprintf(g0->sources[0].name, sizeof g0->sources[0].name, "GBA Video Ref");
  snprintf(g0->sources[0].href, sizeof g0->sources[0].href, "https://example.org/ref");
  snprintf(g0->sources[0].license, sizeof g0->sources[0].license, "MIT");
  snprintf(g0->sources[0].use, sizeof g0->sources[0].use, "code");
  g0->version_count = 2u;
  snprintf(g0->versions[0].language, sizeof g0->versions[0].language, "c");
  snprintf(g0->versions[0].label, sizeof g0->versions[0].label, "C");
  g0->versions[0].ported = 5000;
  g0->versions[0].gameplay = 2500;
  g0->versions[0].has_port_map = 1;
  g0->versions[0].has_recordings = 1;
  g0->versions[0].proven_parts = 1u;
  g0->versions[0].total_parts = 2u;
  g0->versions[0].part_count = 2u;
  g0->versions[0].parts = (dp_proof_part *)calloc(2u, sizeof(dp_proof_part));
  CHECK(g0->versions[0].parts != NULL, "alloc proof parts");
  snprintf(g0->versions[0].parts[0].name, sizeof g0->versions[0].parts[0].name, "Intro");
  snprintf(g0->versions[0].parts[0].recording, sizeof g0->versions[0].parts[0].recording, "intro");
  g0->versions[0].parts[0].proven = 1;
  snprintf(g0->versions[0].parts[1].name, sizeof g0->versions[0].parts[1].name, "Stage 1");
  snprintf(g0->versions[0].parts[1].recording, sizeof g0->versions[0].parts[1].recording, "stage1");
  snprintf(g0->versions[1].language, sizeof g0->versions[1].language, "js");
  snprintf(g0->versions[1].label, sizeof g0->versions[1].label, "JavaScript");
  g0->versions[1].ported = 9000;
  g0->versions[1].gameplay = 6000;
  g0->versions[1].has_port_map = 1;
  g0->versions[1].has_recordings = 1;
  g0->achievement_count = 8u;
  g0->achievements_earned = 3u;
  g0->achievements = (dp_catalog_achievement *)calloc(8u, sizeof(dp_catalog_achievement));
  CHECK(g0->achievements != NULL, "alloc achievements");
  for (uint32_t i = 0u; i < 8u; i++) {
    snprintf(g0->achievements[i].id, sizeof g0->achievements[i].id, "ach-%u", i);
    snprintf(g0->achievements[i].title, sizeof g0->achievements[i].title, "Trophy %u", i);
    g0->achievements[i].earned = (i < 3u) ? 1 : 0;
  }
  const char *long_body =
    "## Long Notes\n"
    "Paragraph one with plenty of copy so the inspect pane definitely has scrollable overflow below the fold.\n\n"
    "Paragraph two adds more detail for keyboard scroll and page down checks.\n\n"
    "Paragraph three ensures smooth scrolling reaches well past the viewport height.\n\n"
    "Paragraph four confirms the scroll thumb and bottom fade work cleanly.\n";
  g0->body = (char *)malloc(strlen(long_body) + 1u);
  CHECK(g0->body != NULL, "alloc long body");
  memcpy(g0->body, long_body, strlen(long_body) + 1u);

  /* Game 1: not-ready GBA game */
  dp_catalog_game *g1 = &cat->games[1];
  snprintf(g1->game_id, sizeof g1->game_id, "beta-gba");
  snprintf(g1->title, sizeof g1->title, "Beta Advance Dreamport");
  snprintf(g1->console_id, sizeof g1->console_id, "gba");
  snprintf(g1->platform, sizeof g1->platform, "Game Boy Advance");
  g1->copies_ready = 0;
  g1->is_making = 1;

  /* Game 2: SNES Make-only game with no module or ported code yet (not playable yet) */
  dp_catalog_game *g2 = &cat->games[2];
  snprintf(g2->game_id, sizeof g2->game_id, "gamma-snes");
  snprintf(g2->title, sizeof g2->title, "Gamma World Dreamport");
  snprintf(g2->console_id, sizeof g2->console_id, "snes");
  snprintf(g2->platform, sizeof g2->platform, "Super Nintendo");
  g2->copies_ready = 0;
  g2->is_making = 1;
  g2->has_proof = 1;
  g2->ported = 0;
  g2->gameplay = 0;

  dp_catalog_ui_init(ui, cat);
  dp_catalog_ui_ensure_labels_bg(ui);
  CHECK(ui->labels_bg != NULL, "ensure_labels_bg creates labels_bg before render");
  dp_catalog_ui_set_size(ui, 1280, 760);
  dp_catalog_ui_set_look(ui, DP_MOTION_FULL, 1, DP_LOGO_POSE_LEAP, DP_LOGO_COLOUR_DEEP);

  dp_frame f;
  int gidx = -1;

  /* 1. Search focus gating, wants_text_input, empty ArrowDown, and swipe drag in search results */
  CHECK(dp_catalog_ui_wants_text_input(ui) == 0, "wants_text_input off when search closed");
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_SEARCH, -1, -1, 0, &gidx);
  CHECK(dp_catalog_ui_wants_text_input(ui) == 1, "wants_text_input on while typing in search");
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_DOWN, -1, -1, 0, &gidx);
  CHECK(ui->search_active == 1 && ui->search_in_results == 0 && ui->in_system_view == 0,
        "ArrowDown with empty search stays in search without leaking into Systems");

  dp_catalog_ui_handle_text(ui, cat, "Advance", 0);
  CHECK(strcmp(ui->search_query, "Advance") == 0, "search_query accepts text while typing");
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_DOWN, -1, -1, 0, &gidx);
  CHECK(ui->search_in_results == 1 && dp_catalog_ui_wants_text_input(ui) == 0,
        "ArrowDown moves focus into search results and disables text input");
  dp_catalog_ui_handle_text(ui, cat, "s", 0);
  dp_catalog_ui_handle_text(ui, cat, NULL, 1);
  CHECK(strcmp(ui->search_query, "Advance") == 0,
        "typing/backspace while browsing search results never mutates search_query");

  /* Drag swipe works across search results while search_active == 1 */
  int suppress = 0;
  ui->selected = 0;
  dp_catalog_ui_drag(ui, cat, 640, 360, 1, &suppress);
  dp_catalog_ui_tick(ui, cat, 16u);
  dp_catalog_ui_drag(ui, cat, 360, 360, 1, &suppress);
  dp_catalog_ui_drag(ui, cat, 360, 360, 0, &suppress);
  CHECK(ui->selected == 1 && suppress == 1, "drag swipe switches search results while search is active");

  /* Pressing / while in search results refocuses the search box */
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_SEARCH, -1, -1, 0, &gidx);
  CHECK(ui->search_in_results == 0 && dp_catalog_ui_wants_text_input(ui) == 1,
        "DP_UI_SEARCH in results restores search box focus");
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_BACK, -1, -1, 0, &gidx);
  CHECK(!ui->search_active, "Back closes search");

  /* 2. Ready game focuses Play (detail_item == 1); unready game focuses Own (detail_item == 0) */
  ui->in_system_view = 1;
  snprintf(ui->filter_console, sizeof ui->filter_console, "gba");
  ui->selected = 0;
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_ACTIVATE, -1, -1, 0, &gidx);
  CHECK(ui->pane == DP_CATALOG_VIEW_INSPECT && ui->detail_item == 1,
        "ready game opens Inspect focused on Play (detail_item == 1)");

  /* Walk expanded folds, verify STOP_GP_PART / STOP_GP_EVID / STOP_BUILT_KIT / STOP_BUILT_SOURCE / STOP_LANG / STOP_LEAD */
  int saw_part = 0, saw_evid = 0, saw_kit = 0, saw_src = 0, saw_lead = 0, saw_lang = 0;
  for (int step = 0; step < 30; step++) {
    dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_DOWN, -1, -1, 0, &gidx);
    int prev_lang = ui->ins_lang_idx;
    int act = dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_ACTIVATE, -1, -1, 0, &gidx);
    if (act == DP_CATALOG_ACT_OPEN_URL) {
      if (strstr(ui->open_url, "/proof/recordings/intro") != NULL) saw_part = 1;
      if (strstr(ui->open_url, "/proof/recordings") != NULL && strstr(ui->open_url, "/intro") == NULL &&
          strstr(ui->open_url, "/stage1") == NULL) saw_evid = 1;
      if (strstr(ui->open_url, "/kit/gba") != NULL) saw_kit = 1;
      if (strcmp(ui->open_url, "https://example.org/ref") == 0) saw_src = 1;
      if (strcmp(ui->open_url, "https://github.com/NahuelGenchi") == 0) saw_lead = 1;
    }
    if (ui->ins_lang_idx != prev_lang) {
      saw_lang = 1;
    } else if (!saw_lang && saw_src) {
      int before_r = ui->detail_item;
      dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_RIGHT, -1, -1, 0, &gidx);
      if (ui->detail_item != before_r) {
        int prev_l = ui->ins_lang_idx;
        dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_ACTIVATE, -1, -1, 0, &gidx);
        if (ui->ins_lang_idx != prev_l) saw_lang = 1;
      }
    }
  }
  CHECK(saw_part && saw_evid, "expanded Gameplay proven part and evidence links reachable by keyboard");
  CHECK(saw_kit && saw_src, "expanded Built with kit and source links reachable by keyboard");
  CHECK(saw_lang && saw_lead, "switching Play it in keeps focus anchored so Made by link is not skipped");

  /* Continuing DP_UI_DOWN past last stop scrolls down to max_scroll and emits DP_UI_SND_EDGE */
  int saw_edge_bot = 0;
  for (int i = 0; i < 40; i++) {
    dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_DOWN, -1, -1, 0, &gidx);
    if (ui->last_sound == DP_UI_SND_EDGE) { saw_edge_bot = 1; break; }
  }
  CHECK(saw_edge_bot && ui->ins_scroll > 0 && ui->ins_scroll_thumb_ms > 0u,
        "DP_UI_DOWN past last stop scrolls to max_scroll and emits edge sound");

  /* Smooth scroll interpolates ins_scroll_vis toward ins_scroll and PageUp/Home scroll back up */
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_HOME, -1, -1, 0, &gidx);
  CHECK(ui->ins_scroll == 0, "DP_UI_HOME scrolls Inspect back to top");
  double vis_before = ui->ins_scroll_vis;
  dp_catalog_ui_tick(ui, cat, 32u);
  CHECK(ui->ins_scroll_vis < vis_before || vis_before == 0.0, "smooth scroll steps ins_scroll_vis toward target");
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_PAGE_NEXT, -1, -1, 0, &gidx);
  CHECK(ui->ins_scroll > 0, "DP_UI_PAGE_NEXT scrolls Inspect down");
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_PAGE_PREV, -1, -1, 0, &gidx);
  CHECK(ui->ins_scroll == 0, "DP_UI_PAGE_PREV scrolls Inspect back to top");
  dp_catalog_ui_render(ui, cat, &f);
  CHECK(f.pixels != NULL, "Inspect with 8 achievements and scroll thumb renders cleanly");

  /* Back out, inspect unready game 1 -> detail_item == 0 */
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_BACK, -1, -1, 0, &gidx);
  ui->selected = 1;
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_ACTIVATE, -1, -1, 0, &gidx);
  CHECK(ui->pane == DP_CATALOG_VIEW_INSPECT && ui->detail_item == 0,
        "unready game opens Inspect focused on Own checkbox (detail_item == 0)");
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_BACK, -1, -1, 0, &gidx);

  /* 3. Make page visual stop order (Play, Guide, Copy, Talk) and non-playable Play/Secondary guard */
  ui->in_system_view = 0;
  ui->filter_console[0] = '\0';
  ui->tab_idx = 1;
  ui->sys_sel = 0;
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_ACTIVATE, -1, -1, 0, &gidx);
  ui->selected = 0;
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_ACTIVATE, -1, -1, 0, &gidx);
  CHECK(ui->pane == DP_CATALOG_VIEW_INSPECT && ui->ins_is_make == 1, "opened Make page");
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_DOWN, -1, -1, 0, &gidx);
  CHECK(dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_ACTIVATE, -1, -1, 0, &gidx) == DP_CATALOG_ACT_OPEN_URL &&
        strstr(ui->open_url, "#make-a-dreamport") != NULL,
        "Make stop 1 is inline guide link in visual top-to-bottom order");
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_DOWN, -1, -1, 0, &gidx);
  CHECK(dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_ACTIVATE, -1, -1, 0, &gidx) == DP_CATALOG_ACT_COPY_TEXT,
        "Make stop 2 is Copy prompt");
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_DOWN, -1, -1, 0, &gidx);
  CHECK(dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_ACTIVATE, -1, -1, 0, &gidx) == DP_CATALOG_ACT_OPEN_URL &&
        strstr(ui->open_url, "/issues/42") != NULL,
        "Make stop 3 is Talk about it on GitHub");
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_BACK, -1, -1, 0, &gidx);

  /* Unplayable Make game guards DP_UI_PLAY and DP_UI_SECONDARY */
  ui->in_system_view = 1;
  snprintf(ui->filter_console, sizeof ui->filter_console, "snes");
  ui->selected = 2;
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_ACTIVATE, -1, -1, 0, &gidx);
  CHECK(ui->pane == DP_CATALOG_VIEW_INSPECT && ui->ins_is_make == 1, "opened unplayable SNES Make page");
  CHECK(dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_PLAY, -1, -1, 0, &gidx) == DP_CATALOG_ACT_NONE &&
        ui->last_sound == DP_UI_SND_EMPTY, "DP_UI_PLAY guarded when Make game is not playable");
  CHECK(dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_SECONDARY, -1, -1, 0, &gidx) == DP_CATALOG_ACT_NONE &&
        ui->last_sound == DP_UI_SND_EMPTY, "DP_UI_SECONDARY guarded when Make game is not playable");
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_BACK, -1, -1, 0, &gidx);

  /* 4. Tab (DP_UI_NEXT_PANE) on Make tab skips "_start" and syncs sys_sel */
  ui->in_system_view = 0;
  ui->filter_console[0] = '\0';
  ui->tab_idx = 1;
  for (int i = 0; i < 6; i++) {
    dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_NEXT_PANE, -1, -1, 0, &gidx);
    CHECK(strcmp(ui->filter_console, "_start") != 0, "Tab on Make tab never enters _start");
  }

  /* 5. Interactive top-level quit guard */
  ui->tab_idx = 0;
  ui->in_system_view = 0;
  ui->filter_console[0] = '\0';
  CHECK(dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_BACK, -1, -1, 0, &gidx) == DP_CATALOG_ACT_QUIT,
        "default interactive_quit_confirm=0 keeps direct DP_CATALOG_ACT_QUIT");
  dp_catalog_ui_set_quit_confirm(ui, 1);
  CHECK(dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_BACK, -1, -1, 0, &gidx) == DP_CATALOG_ACT_NONE &&
        ui->quit_confirm_open == 1 && ui->quit_confirm_focus == 0,
        "interactive quit confirm opens card focused on Keep browsing");
  dp_catalog_ui_render(ui, cat, &f);
  CHECK(dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_BACK, -1, -1, 0, &gidx) == DP_CATALOG_ACT_NONE &&
        ui->quit_confirm_open == 0, "Back cancels quit confirmation card");
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_BACK, -1, -1, 0, &gidx);
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_RIGHT, -1, -1, 0, &gidx);
  CHECK(ui->quit_confirm_focus == 1, "Right selects Exit in quit confirmation card");
  CHECK(dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_ACTIVATE, -1, -1, 0, &gidx) == DP_CATALOG_ACT_QUIT &&
        ui->quit_confirm_open == 0, "Activating Exit returns DP_CATALOG_ACT_QUIT");
  dp_catalog_ui_set_quit_confirm(ui, 0);

  /* 6. Hover hygiene: keyboard navigation clears hover and stationary cursor stays cleared */
  dp_catalog_ui_drag(ui, cat, 500, 400, 0, &suppress);
  CHECK(ui->hover_x == 500 && ui->hover_y == 400, "mouse move sets hover");
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_RIGHT, 500, 400, 0, &gidx);
  CHECK(ui->hover_x == -1 && ui->hover_y == -1, "ui_keys clears hover");
  dp_catalog_ui_drag(ui, cat, 500, 400, 0, &suppress);
  CHECK(ui->hover_x == -1 && ui->hover_y == -1, "stationary pointer keeps hover cleared");
  dp_catalog_ui_drag(ui, cat, 506, 400, 0, &suppress);
  CHECK(ui->hover_x == 506 && ui->hover_y == 400, "real mouse motion restores hover");

  /* 7. Horizontal wheel navigation */
  ui->sys_sel = 0;
  ui->wheel_has_last = 0;
  dp_catalog_ui_tick(ui, cat, 200u);
  dp_catalog_ui_scroll_wheel_x(ui, 40.0f);
  CHECK(ui->sys_sel == 1 && ui->last_sound == DP_UI_SND_MOVE, "horizontal wheel advances carousel");

  /* 8. Leak-free reclamp preserves allocations, anim_ms, theme, tab, and matching game_id */
  ui->in_system_view = 1;
  snprintf(ui->filter_console, sizeof ui->filter_console, "gba");
  ui->selected = 1; /* beta-gba */
  dp_catalog_ui_render(ui, cat, &f);
  uint32_t *saved_dyn = ui->dyn_pixels;
  dp_labels_bg *saved_bg = ui->labels_bg;
  uint32_t saved_anim = ui->anim_ms;
  ui->theme_mode = DP_THEME_MODE_DARK;

  dp_catalog *cat2 = (dp_catalog *)calloc(1u, sizeof *cat2);
  CHECK(cat2 != NULL, "alloc reordered catalog");
  dp_catalog_init(cat2);
  cat2->games = (dp_catalog_game *)calloc(2u, sizeof *cat2->games);
  CHECK(cat2->games != NULL, "alloc reordered games");
  cat2->capacity = 2u;
  cat2->count = 2u;
  /* Reorder so beta-gba is now at index 0 */
  snprintf(cat2->games[0].game_id, sizeof cat2->games[0].game_id, "beta-gba");
  snprintf(cat2->games[0].title, sizeof cat2->games[0].title, "Beta Advance Dreamport");
  snprintf(cat2->games[0].console_id, sizeof cat2->games[0].console_id, "gba");
  snprintf(cat2->games[0].platform, sizeof cat2->games[0].platform, "Game Boy Advance");
  snprintf(cat2->games[1].game_id, sizeof cat2->games[1].game_id, "alpha-gba");
  snprintf(cat2->games[1].title, sizeof cat2->games[1].title, "Alpha Advance Dreamport");
  snprintf(cat2->games[1].console_id, sizeof cat2->games[1].console_id, "gba");
  snprintf(cat2->games[1].platform, sizeof cat2->games[1].platform, "Game Boy Advance");

  dp_catalog_ui_reclamp(ui, cat2);
  CHECK(ui->selected == 0 && strcmp(ui->selected_game_id, "beta-gba") == 0,
        "reclamp follows selected game_id across catalog reorder");
  CHECK(ui->dyn_pixels == saved_dyn && ui->labels_bg == saved_bg &&
        ui->anim_ms == saved_anim && ui->theme_mode == DP_THEME_MODE_DARK,
        "reclamp preserves allocations, anim_ms, and theme without leak or reset");

  /* 9. Empty catalog Activate opens Get Games instead of error buzz */
  dp_catalog empty_cat;
  dp_catalog_init(&empty_cat);
  dp_catalog_ui_reclamp(ui, &empty_cat);
  CHECK(dp_catalog_ui_step_input(ui, &empty_cat, NULL, DP_UI_ACTIVATE, -1, -1, 0, &gidx) == DP_CATALOG_ACT_GET_GAMES,
        "empty catalog Activate returns DP_CATALOG_ACT_GET_GAMES");
  dp_catalog_ui_render(ui, &empty_cat, &f);

  dp_catalog_ui_free(ui);
  free(ui);
  dp_catalog_free(cat2);
  free(cat2);
  dp_catalog_free(cat);
  free(cat);
}

static void test_frontier_catalog_and_osk(void) {
  dp_catalog *cat = (dp_catalog *)calloc(1u, sizeof *cat);
  dp_catalog_ui *ui = (dp_catalog_ui *)calloc(1u, sizeof *ui);
  CHECK(cat != NULL && ui != NULL, "alloc frontier catalog + ui");
  dp_catalog_init(cat);
  const uint32_t N = 12u;
  cat->games = (dp_catalog_game *)calloc(N, sizeof *cat->games);
  CHECK(cat->games != NULL, "alloc frontier games");
  cat->capacity = N;
  cat->count = N;

  static const char *ids[12] = {
    "sonic-advance", "sonic-advance-2", "zelda-minish", "metroid-fusion",
    "mario-kart-sc", "pokemon-emerald", "castlevania-aos", "golden-sun",
    "wario-land-4", "fzero-mv", "kirby-nm", "advance-wars"
  };
  static const char *titles[12] = {
    "Sonic Advance Dreamport", "Sonic Advance 2 Dreamport", "Minish Cap Dreamport",
    "Metroid Fusion Dreamport", "Mario Kart SC Dreamport", "Emerald Dreamport",
    "Aria of Sorrow Dreamport", "Golden Sun Dreamport", "Wario Land 4 Dreamport",
    "F-Zero MV Dreamport", "Kirby Nightmare Dreamport", "Advance Wars Dreamport"
  };
  for (uint32_t i = 0u; i < N; i++) {
    dp_catalog_game *g = &cat->games[i];
    snprintf(g->game_id, sizeof g->game_id, "%s", ids[i]);
    snprintf(g->title, sizeof g->title, "%s", titles[i]);
    snprintf(g->console_id, sizeof g->console_id, "%s", (i < 8u) ? "gba" : "nds");
    snprintf(g->platform, sizeof g->platform, "%s", (i < 8u) ? "Game Boy Advance" : "Nintendo DS");
    snprintf(g->year, sizeof g->year, "2002");
    g->copies_ready = (i % 3u == 0u) ? 1 : 0;
    g->is_making = 1;
    g->ported = 8000;
    g->gameplay = 6000;
  }

  dp_catalog_ui_init(ui, cat);
  dp_catalog_ui_set_size(ui, 1280, 760);
  dp_catalog_ui_set_look(ui, DP_MOTION_FULL, 0, DP_LOGO_POSE_LEAP, DP_LOGO_COLOUR_DEEP);

  dp_frame f;
  int gidx = -1;

  /* 1. Fresh empty profile: Continue omitted, Systems default, Row mode (parity.mjs invariant) */
  CHECK(ui->shelf == DP_CATALOG_SHELF_SYSTEMS && ui->grid_mode == 0 && ui->in_system_view == 0,
        "fresh empty profile defaults to Systems shelf in Row mode");
  char sel_kind[32], sel_id[64];
  int slot_cnt = 0;
  dp_catalog_ui_describe_row(ui, cat, NULL, 0u, sel_kind, sizeof sel_kind, sel_id, sizeof sel_id, &slot_cnt);
  CHECK(strcmp(sel_kind, "system") == 0 && slot_cnt == 2, "fresh profile shows 2 systems");

  /* 2. Feed play history + favorites via decoupled setter -> Continue auto-selected, sorted by recency */
  const uint64_t now_ms = 1797000000000ULL;
  dp_catalog_ui_set_wall_time_ms(ui, now_ms);
  dp_catalog_game_meta meta[4];
  memset(meta, 0, sizeof meta);
  snprintf(meta[0].game_id, sizeof meta[0].game_id, "sonic-advance");
  meta[0].last_played_ms = now_ms - 3600000ULL; /* Today */
  meta[0].play_time_sec = 8100u; /* 2h 15m */
  meta[0].launches = 6u;
  meta[0].favorite = 1;
  meta[0].has_save = 1;
  snprintf(meta[1].game_id, sizeof meta[1].game_id, "metroid-fusion");
  meta[1].last_played_ms = now_ms - 2ULL * 86400000ULL; /* 2d ago */
  meta[1].play_time_sec = 2520u; /* 42m */
  meta[1].launches = 3u;
  meta[1].favorite = 0;
  snprintf(meta[2].game_id, sizeof meta[2].game_id, "mario-kart-sc");
  meta[2].last_played_ms = now_ms - 86400000ULL; /* Yesterday */
  meta[2].play_time_sec = 14400u; /* 4h */
  meta[2].launches = 9u;
  meta[2].favorite = 1;
  snprintf(meta[3].game_id, sizeof meta[3].game_id, "zelda-minish");
  meta[3].last_played_ms = now_ms - 20ULL * 86400000ULL; /* Date format */
  meta[3].play_time_sec = 30u; /* <1m */
  meta[3].launches = 1u;
  meta[3].favorite = 0;
  dp_catalog_ui_set_game_meta(ui, meta, 4);
  CHECK(ui->shelf == DP_CATALOG_SHELF_CONTINUE, "setting history auto-selects Continue shelf");
  dp_catalog_ui_describe_row(ui, cat, NULL, 0u, sel_kind, sizeof sel_kind, sel_id, sizeof sel_id, &slot_cnt);
  CHECK(strcmp(sel_kind, "game") == 0 && strcmp(sel_id, "sonic-advance") == 0 && slot_cnt == 4,
        "Continue shelf shows 4 recent games sorted by most recently played");

  /* Direct launch on Continue (ready game): Enter -> PLAY, Secondary -> Inspect */
  CHECK(dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_ACTIVATE, -1, -1, 0, &gidx) == DP_CATALOG_ACT_PLAY && gidx == 0,
        "Enter on Continue ready game launches directly");
  CHECK(dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_SECONDARY, -1, -1, 0, &gidx) == DP_CATALOG_ACT_NONE &&
        ui->pane == DP_CATALOG_VIEW_INSPECT,
        "DP_UI_SECONDARY on Continue opens Inspect");
  dp_catalog_ui_render(ui, cat, &f);
  CHECK(f.pixels != NULL, "Inspect with play-time metadata and Favorite star renders cleanly");

  /* Favorite toggle via DP_CATALOG_UI_FAVORITE_BIT on Inspect */
  CHECK(dp_catalog_ui_step_input(ui, cat, NULL, DP_CATALOG_UI_FAVORITE_BIT, -1, -1, 0, &gidx) == DP_CATALOG_ACT_TOGGLE_FAVORITE &&
        gidx == 0 && ui->last_sound == DP_UI_SND_OFF,
        "F on Inspect toggles favorite off");
  CHECK(dp_catalog_ui_step_input(ui, cat, NULL, DP_CATALOG_UI_FAVORITE_BIT, -1, -1, 0, &gidx) == DP_CATALOG_ACT_TOGGLE_FAVORITE &&
        gidx == 0 && ui->last_sound == DP_UI_SND_ON,
        "F on Inspect toggles favorite back on");
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_BACK, -1, -1, 0, &gidx);
  CHECK(ui->pane == DP_CATALOG_VIEW_ROW, "Back closes Inspect");

  /* 3. Quick Launch (DP_UI_PLAY) vs Profile (P = DP_UI_PROFILE | DP_UI_PLAY) */
  CHECK(dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_PROFILE | DP_UI_PLAY, -1, -1, 0, &gidx) == DP_CATALOG_ACT_PROFILE,
        "P chord (DP_UI_PROFILE | DP_UI_PLAY) keeps opening Profile");
  CHECK(dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_PLAY, -1, -1, 0, &gidx) == DP_CATALOG_ACT_PLAY && gidx == 0,
        "DP_UI_PLAY on ready game returns DP_CATALOG_ACT_PLAY");
  /* Next game on Continue is mario-kart-sc (index 4, copies_ready=0) */
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_RIGHT, -1, -1, 0, &gidx);
  CHECK(ui->selected == 4, "second recent game on Continue is mario-kart-sc");
  CHECK(dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_PLAY, -1, -1, 0, &gidx) == DP_CATALOG_ACT_SETUP_TO_PLAY && gidx == 4,
        "DP_UI_PLAY on unready game returns DP_CATALOG_ACT_SETUP_TO_PLAY");

  /* 4. Shelf/View Strip keyboard navigation: Up -> Right -> Activate -> Sort -> Row|Grid -> Down */
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_UP, -1, -1, 0, &gidx);
  CHECK(ui->shelf_focused == 1 && ui->shelf_focus_idx == 0, "Up from Row stage focuses active Continue shelf");
  /* Steps: 0=Continue, 1=Systems, 2=All, 3=Favorites, 4=Sort, 5=Row|Grid */
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_RIGHT, -1, -1, 0, &gidx);
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_RIGHT, -1, -1, 0, &gidx);
  CHECK(ui->shelf_focus_idx == 2, "Right moves strip focus to All");
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_ACTIVATE, -1, -1, 0, &gidx);
  CHECK(ui->shelf == DP_CATALOG_SHELF_ALL, "Activate switches to All shelf");
  dp_catalog_ui_describe_row(ui, cat, NULL, 0u, sel_kind, sizeof sel_kind, sel_id, sizeof sel_id, &slot_cnt);
  CHECK(slot_cnt == (int)N, "All shelf shows all 12 games");

  /* Cycle Sort -> Recent -> Most played -> Ready first */
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_RIGHT, -1, -1, 0, &gidx); /* Favorites */
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_RIGHT, -1, -1, 0, &gidx); /* Sort */
  CHECK(ui->shelf_focus_idx == 4, "strip focus reaches Sort button");
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_ACTIVATE, -1, -1, 0, &gidx); /* ALPHA -> RECENT */
  CHECK(ui->sort_mode == DP_CATALOG_SORT_RECENT, "Sort cycles from A-Z to Recent");
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_ACTIVATE, -1, -1, 0, &gidx); /* RECENT -> PLAYTIME */
  CHECK(ui->sort_mode == DP_CATALOG_SORT_PLAYTIME, "Sort cycles to Most played");
  dp_catalog_ui_describe_row(ui, cat, NULL, 0u, sel_kind, sizeof sel_kind, sel_id, sizeof sel_id, &slot_cnt);
  /* mario-kart-sc has 14400s (4h), highest playtime -> first when sorted by playtime (select Home) */
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_RIGHT, -1, -1, 0, &gidx); /* Row|Grid */
  CHECK(ui->shelf_focus_idx == 5, "strip focus reaches Row|Grid toggle");
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_ACTIVATE, -1, -1, 0, &gidx);
  CHECK(ui->grid_mode == 1, "Activate on Row|Grid enables Grid View");
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_DOWN, -1, -1, 0, &gidx);
  CHECK(ui->shelf_focused == 0, "Down returns focus from Shelf Strip to Grid stage");
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_HOME, -1, -1, 0, &gidx);
  CHECK(ui->selected == 4, "Most played sort puts 4h mario-kart-sc first");

  /* 5. Responsive Grid View column counts (2/3/4/5) + 2D D-pad navigation + smooth vertical scroll */
  dp_catalog_ui_set_size(ui, 480, 720);
  dp_catalog_ui_render(ui, cat, &f);
  CHECK(ui->grid_cols == 2, "Grid uses 2 columns at width 480 (<640)");
  dp_catalog_ui_set_size(ui, 800, 600);
  dp_catalog_ui_render(ui, cat, &f);
  CHECK(ui->grid_cols == 3, "Grid uses 3 columns at width 800 (640..959)");
  dp_catalog_ui_set_size(ui, 1280, 760);
  dp_catalog_ui_render(ui, cat, &f);
  CHECK(ui->grid_cols == 4, "Grid uses 4 columns at width 1280 (960..1399)");
  dp_catalog_ui_set_size(ui, 1440, 860);
  dp_catalog_ui_render(ui, cat, &f);
  CHECK(ui->grid_cols == 5, "Grid uses 5 columns at width 1440 (>=1400)");

  /* Set back to 1280x760 (4 cols) and test 2D Grid navigation & scroll settling */
  dp_catalog_ui_set_size(ui, 1280, 760);
  dp_catalog_ui_render(ui, cat, &f);
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_HOME, -1, -1, 0, &gidx);
  int row0_col0 = ui->selected;
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_RIGHT, -1, -1, 0, &gidx);
  int row0_col1 = ui->selected;
  CHECK(row0_col1 != row0_col0, "Grid Right steps to col 1");
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_DOWN, -1, -1, 0, &gidx);
  int row1_col1 = ui->selected;
  CHECK(row1_col1 != row0_col1, "Grid Down steps down by 4 columns");
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_UP, -1, -1, 0, &gidx);
  CHECK(ui->selected == row0_col1 && ui->shelf_focused == 0, "Grid Up from row 1 returns to row 0 col 1");
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_UP, -1, -1, 0, &gidx);
  CHECK(ui->shelf_focused == 1, "Grid Up from row 0 enters Shelf Strip");
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_BACK, -1, -1, 0, &gidx);
  CHECK(ui->shelf_focused == 0, "Back exits Shelf Strip focus");

  /* Scroll wheel + settle check: grid scroll interpolates smoothly in Full and is_animating returns 0 in Calm */
  dp_catalog_ui_set_size(ui, 1280, 520);
  dp_catalog_ui_render(ui, cat, &f);
  CHECK(dp_catalog_ui_scroll_wheel(ui, cat, -1) == 1 && ui->grid_scroll > 0, "wheel scrolls Grid View down");
  for (int i = 0; i < 120; i++) dp_catalog_ui_tick(ui, cat, 32u);
  CHECK(ui->grid_scroll_thumb_ms == 0u &&
        (ui->grid_scroll_vis - (double)ui->grid_scroll) < 0.5 &&
        ((double)ui->grid_scroll - ui->grid_scroll_vis) < 0.5,
        "Grid View smooth scroll settles cleanly to target");
  dp_catalog_ui_set_look(ui, DP_MOTION_CALM, 0, DP_LOGO_POSE_LEAP, DP_LOGO_COLOUR_DEEP);
  dp_catalog_ui_tick(ui, cat, 32u);
  CHECK(dp_catalog_ui_is_animating(ui) == 0, "Grid View is_animating returns 0 once settled in Calm");
  dp_catalog_ui_set_look(ui, DP_MOTION_FULL, 0, DP_LOGO_POSE_LEAP, DP_LOGO_COLOUR_DEEP);

  /* 6. Favorites shelf + empty Favorites prompt + async loading + updates badge + Get corner click */
  dp_catalog_ui_set_size(ui, 1280, 760);
  dp_catalog_ui_set_shelf(ui, DP_CATALOG_SHELF_FAVORITES);
  dp_catalog_ui_reclamp(ui, cat);
  dp_catalog_ui_describe_row(ui, cat, NULL, 0u, sel_kind, sizeof sel_kind, sel_id, sizeof sel_id, &slot_cnt);
  CHECK(slot_cnt == 2, "Favorites shelf lists the 2 favorited games");
  /* Unfavorite both -> Favorites shelf becomes empty and renders calm prompt without crash */
  CHECK(dp_catalog_ui_step_input(ui, cat, NULL, DP_CATALOG_UI_FAVORITE_BIT, -1, -1, 0, &gidx) == DP_CATALOG_ACT_TOGGLE_FAVORITE,
        "unfavorite first favorite");
  CHECK(dp_catalog_ui_step_input(ui, cat, NULL, DP_CATALOG_UI_FAVORITE_BIT, -1, -1, 0, &gidx) == DP_CATALOG_ACT_TOGGLE_FAVORITE,
        "unfavorite second favorite");
  dp_catalog_ui_describe_row(ui, cat, NULL, 0u, sel_kind, sizeof sel_kind, sel_id, sizeof sel_id, &slot_cnt);
  CHECK(strcmp(sel_kind, "empty") == 0, "Favorites shelf empties cleanly when all stars removed");
  dp_catalog_ui_render(ui, cat, &f);
  CHECK(f.pixels != NULL, "Empty Favorites shelf renders cleanly");

  /* Updates badge + async loading + contextual footer across themes & input modes */
  dp_catalog_ui_set_shelf(ui, DP_CATALOG_SHELF_ALL);
  dp_catalog_ui_reclamp(ui, cat);
  dp_catalog_ui_set_grid_mode(ui, 0);
  dp_catalog_ui_set_updates_badge(ui, 3);
  CHECK(ui->updates_available == 3, "updates badge count recorded");
  dp_catalog_ui_set_async_loading(ui, 1, 5);
  CHECK(ui->async_loading == 1 && ui->async_loaded_count == 5, "async loading state recorded");
  dp_catalog_ui_set_async_loading(ui, 0, 12);
  dp_catalog_ui_set_theme(ui, DP_THEME_DARK, DP_THEME_MODE_DARK);
  dp_catalog_ui_set_input_mode(ui, DP_UI_INPUT_PAD);
  dp_ui_set_pad_style(DP_UI_PAD_STYLE_PS);
  dp_catalog_ui_render(ui, cat, &f);
  dp_ui_set_pad_style(DP_UI_PAD_STYLE_NINTENDO);
  dp_catalog_ui_render(ui, cat, &f);
  dp_ui_set_pad_style(DP_UI_PAD_STYLE_XBOX);
  dp_catalog_ui_set_theme(ui, DP_THEME_LIGHT, DP_THEME_MODE_LIGHT);
  dp_catalog_ui_set_input_mode(ui, DP_UI_INPUT_KEYS);
  dp_catalog_ui_render(ui, cat, &f);
  /* Click bottom-right corners at 1280x760: Search(1231), Profile(1159), Get(1087) */
  CHECK(dp_catalog_ui_step_input(ui, cat, NULL, 0u, 1087, 726, 1, &gidx) == DP_CATALOG_ACT_GET_GAMES,
        "clicking Get corner at (1087,726) opens Get Dreamports");
  CHECK(dp_catalog_ui_step_input(ui, cat, NULL, 0u, 1159, 726, 1, &gidx) == DP_CATALOG_ACT_PROFILE,
        "clicking Profile corner at (1159,726) opens Profile");
  CHECK(dp_catalog_ui_step_input(ui, cat, NULL, 0u, 1231, 726, 1, &gidx) == DP_CATALOG_ACT_NONE &&
        ui->search_active == 1,
        "clicking Search corner at exact parity coordinate (1231,726) opens Search");
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_BACK, -1, -1, 0, &gidx);

  /* 7. Docked 4x10 pixel-art Controller OSK (launcher/osk_ui.{h,c}) */
  dp_catalog_ui_set_input_mode(ui, DP_UI_INPUT_KEYS);
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_SEARCH, -1, -1, 0, &gidx);
  CHECK(ui->search_active == 1 && ui->osk.open == 0, "OSK NEVER auto-opens in KEYS mode (parity-safe)");
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_BACK, -1, -1, 0, &gidx);

  /* Pad mode auto-opens OSK when Search activates */
  dp_catalog_ui_set_input_mode(ui, DP_UI_INPUT_PAD);
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_SEARCH, -1, -1, 0, &gidx);
  CHECK(ui->search_active == 1 && ui->osk.open == 1 && ui->osk.page == 0,
        "OSK auto-opens on Alpha page in PAD mode");
  for (int i = 0; i < 20; i++) dp_catalog_ui_tick(ui, cat, 16u);
  CHECK(dp_osk_ui_is_animating(&ui->osk) == 0, "OSK slide-up settles cleanly in 180ms");
  dp_catalog_ui_render(ui, cat, &f);
  CHECK(f.pixels != NULL, "Search + Docked OSK renders cleanly at 1280x760");

  /* Navigate OSK: cursor starts at (0,0) = 'q', Down->(1,0)='a', Right->'s', Activate inserts 's' */
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_DOWN, -1, -1, 0, &gidx);
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_RIGHT, -1, -1, 0, &gidx);
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_ACTIVATE, -1, -1, 0, &gidx);
  CHECK(strcmp(ui->search_query, "s") == 0 && ui->osk_had_input == 1, "OSK inserts 's' into search_query");
  /* Horizontal wrap left from col 0 wraps to last col of row 1 ('-') */
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_LEFT, -1, -1, 0, &gidx); /* col 0 ('a') */
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_LEFT, -1, -1, 0, &gidx); /* wraps to col 9 ('-') */
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_ACTIVATE, -1, -1, 0, &gidx);
  CHECK(strcmp(ui->search_query, "s-") == 0, "OSK horizontal wrap reaches '-'");
  /* X (DP_UI_SECONDARY) deletes last char; Y chord (ABOUT|TROPHIES) inserts space */
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_SECONDARY, -1, -1, 0, &gidx);
  CHECK(strcmp(ui->search_query, "s") == 0, "OSK X shortcut backspaces last char");
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_ABOUT | DP_UI_TROPHIES, -1, -1, 0, &gidx);
  CHECK(strcmp(ui->search_query, "s ") == 0, "OSK Y shortcut inserts space");
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_SECONDARY, -1, -1, 0, &gidx);
  CHECK(strcmp(ui->search_query, "s") == 0, "backspace removes space");
  /* Switch to 123 symbols page (row 2, col 0) and back */
  ui->osk.row = 2;
  ui->osk.col = 0;
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_ACTIVATE, -1, -1, 0, &gidx);
  CHECK(ui->osk.page == 1, "123 key switches OSK to Digits/Symbols page");
  dp_catalog_ui_render(ui, cat, &f);
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_ACTIVATE, -1, -1, 0, &gidx);
  CHECK(ui->osk.page == 0, "ABC key switches OSK back to Alpha page");
  /* Start / DP_UI_PLAY (without DP_UI_PROFILE) commits to search results & closes OSK */
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_PLAY, -1, -1, 0, &gidx);
  CHECK(ui->search_in_results == 1 && ui->osk.open == 0, "OSK Done moves focus to results and closes OSK");
  /* Up from search results reopens OSK; first B clears OSK-typed query; second B closes Search */
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_UP, -1, -1, 0, &gidx);
  CHECK(ui->search_in_results == 0 && ui->osk.open == 1, "Up from search results reopens OSK in PAD mode");
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_BACK, -1, -1, 0, &gidx);
  CHECK(ui->search_active == 1 && ui->search_query[0] == '\0' && ui->osk.open == 1,
        "first B on OSK-typed query clears query and keeps OSK open");
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_BACK, -1, -1, 0, &gidx);
  CHECK(ui->search_active == 0 && ui->osk.open == 0, "second B closes Search and OSK");

  /* Small viewport render smoke test (384x480) with Grid + OSK */
  dp_catalog_ui_set_size(ui, 384, 480);
  dp_catalog_ui_set_grid_mode(ui, 1);
  dp_catalog_ui_render(ui, cat, &f);
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_SEARCH, -1, -1, 0, &gidx);
  dp_catalog_ui_render(ui, cat, &f);
  CHECK(f.pixels != NULL, "384x480 Grid + Docked OSK renders cleanly without clipping crash");

  dp_catalog_ui_free(ui);
  free(ui);
  dp_catalog_free(cat);
  free(cat);
}

int main(int argc, char **argv) {
  const char *share_png = (argc >= 2) ? argv[1] : "";
  const char *clip_dir = (argc >= 3) ? argv[2] : "";
  test_png_color_types_and_filters();
  test_mark_transitions_and_audio();
  test_forget_choices_and_settings_ui();
  test_real_media_and_catalog_ui(share_png, clip_dir);
  test_community_labels_and_opening_cover(clip_dir);
  test_catalog_ux_polish();
  test_frontier_catalog_and_osk();
  printf("look tests passed\n");
  return 0;
}
