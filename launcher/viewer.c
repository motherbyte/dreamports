/*
 * In-memory copy decoder and asset model for the Dreamports native launcher.
 * Decodes copy headers, tile sheets, embedded textures (PS1 TIM, BMP), and
 * playable sound previews (VAG SPU-ADPCM, SNES BRR, CD-DA, raw PCM) strictly
 * in memory. Pure C11 with zero SDL3 dependencies.
 *
 * SPDX-License-Identifier: MIT
 */

#include "viewer.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define RGBA(r, g, b) (0xFF000000u | ((uint32_t)(b) << 16) | ((uint32_t)(g) << 8) | (uint32_t)(r))

static void set_err(char *buf, size_t sz, const char *msg) {
  if (!buf || !sz) return;
  snprintf(buf, sz, "%s", msg ? msg : "");
}

static uint16_t rd16le(const uint8_t *p) { return (uint16_t)(p[0] | ((uint16_t)p[1] << 8)); }
static uint32_t rd32le(const uint8_t *p) {
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static uint32_t rd32be(const uint8_t *p) {
  return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

static uint32_t bgr555_to_rgba(uint16_t c) {
  uint32_t r = c & 31u;
  uint32_t g = (c >> 5) & 31u;
  uint32_t b = (c >> 10) & 31u;
  return RGBA((r << 3) | (r >> 2), (g << 3) | (g >> 2), (b << 3) | (b >> 2));
}

static const char *base_of(const char *path) {
  const char *last = path ? path : "";
  for (const char *p = last; *p; p++) {
    if (*p == '/' || *p == '\\') last = p + 1;
  }
  return last;
}

static void clean_ascii(const uint8_t *src, size_t n, char *out, size_t out_sz) {
  if (!out || out_sz == 0u) return;
  size_t pos = 0u;
  for (size_t i = 0u; i < n && pos + 1u < out_sz; i++) {
    uint8_t c = src[i];
    if (c == 0u) break;
    out[pos++] = (c >= 32u && c <= 126u) ? (char)c : ' ';
  }
  while (pos > 0u && out[pos - 1u] == ' ') pos--;
  out[pos] = '\0';
}

static void add_fact(dp_viewer_doc *doc, const char *label, const char *val) {
  if (!doc || doc->fact_count >= DP_VIEWER_MAX_FACTS) return;
  dp_viewer_fact *f = &doc->facts[doc->fact_count++];
  snprintf(f->label, sizeof f->label, "%s", label ? label : "");
  snprintf(f->value, sizeof f->value, "%s", (val && val[0]) ? val : "-");
}

static int add_picture(
  dp_viewer_doc *doc,
  const char *part_title,
  const char *pic_title,
  int width,
  int height,
  const uint32_t *src_pixels,
  uint32_t *owned_pixels,
  int is_builtin
) {
  if (!doc || doc->picture_count >= DP_VIEWER_MAX_PICTURES || doc->part_count >= DP_VIEWER_MAX_PARTS) return -1;
  if (width <= 0 || height <= 0 || width > 2048 || height > 2048) {
    free(owned_pixels);
    return -1;
  }
  size_t count = (size_t)width * (size_t)height;
  uint32_t *buf = owned_pixels;
  if (!buf) {
    if (!src_pixels) return -1;
    buf = (uint32_t *)malloc(count * sizeof(uint32_t));
    if (!buf) return -1;
    memcpy(buf, src_pixels, count * sizeof(uint32_t));
  }
  uint32_t pidx = doc->picture_count++;
  dp_viewer_picture *pic = &doc->pictures[pidx];
  snprintf(pic->title, sizeof pic->title, "%s", pic_title ? pic_title : "Pictures");
  pic->pixels = buf;
  pic->width = width;
  pic->height = height;
  pic->is_builtin_sheet = is_builtin ? 1 : 0;

  dp_viewer_part *part = &doc->parts[doc->part_count++];
  snprintf(part->title, sizeof part->title, "%s", part_title ? part_title : "Pictures");
  part->kind = DP_VIEWER_PART_PICTURE;
  part->pic_index = pidx;
  return (int)pidx;
}

static int add_sound(
  dp_viewer_doc *doc,
  const char *title,
  const float *src_l,
  const float *src_r,
  float *owned_l,
  float *owned_r,
  uint32_t samples,
  uint32_t rate
) {
  if (!doc || doc->sound_count >= DP_VIEWER_MAX_SOUNDS || samples == 0u || rate < 1000u || rate > 192000u) {
    free(owned_l);
    free(owned_r);
    return -1;
  }
  if (samples > rate * 12u) samples = rate * 12u;
  float *lbuf = owned_l;
  float *rbuf = owned_r;
  if (!lbuf) {
    if (!src_l) return -1;
    lbuf = (float *)malloc((size_t)samples * sizeof(float));
    rbuf = (float *)malloc((size_t)samples * sizeof(float));
    if (!lbuf || !rbuf) {
      free(lbuf);
      free(rbuf);
      return -1;
    }
    memcpy(lbuf, src_l, (size_t)samples * sizeof(float));
    memcpy(rbuf, src_r ? src_r : src_l, (size_t)samples * sizeof(float));
  } else if (!rbuf) {
    rbuf = (float *)malloc((size_t)samples * sizeof(float));
    if (!rbuf) {
      free(lbuf);
      return -1;
    }
    memcpy(rbuf, lbuf, (size_t)samples * sizeof(float));
  }

  dp_viewer_sound *snd = &doc->sounds[doc->sound_count++];
  snprintf(snd->title, sizeof snd->title, "%s", title ? title : "Sound");
  snd->left = lbuf;
  snd->right = rbuf;
  snd->sample_count = samples;
  snd->sample_rate = rate;
  return (int)(doc->sound_count - 1u);
}

/* --- Built-in Palettes & GBA/SNES BGR555 Scanner ------------------------------------------ */

static const uint32_t BUILTIN_PALETTES[DP_VIEWER_PALETTE_COUNT][16] = {
  /* 0: DMG Green */
  {
    RGBA(224, 248, 208), RGBA(136, 192, 112), RGBA(52, 104, 86), RGBA(8, 24, 32),
    RGBA(224, 248, 208), RGBA(180, 220, 160), RGBA(136, 192, 112), RGBA(94, 148, 99),
    RGBA(52, 104, 86), RGBA(30, 64, 59), RGBA(8, 24, 32), RGBA(168, 210, 140),
    RGBA(110, 170, 100), RGBA(72, 128, 92), RGBA(28, 48, 42), RGBA(242, 255, 232)
  },
  /* 1: Crisp Grayscale */
  {
    RGBA(16, 18, 24), RGBA(88, 92, 102), RGBA(168, 174, 184), RGBA(246, 248, 252),
    RGBA(32, 34, 40), RGBA(48, 52, 60), RGBA(68, 72, 82), RGBA(104, 110, 120),
    RGBA(124, 130, 142), RGBA(146, 152, 164), RGBA(186, 192, 202), RGBA(204, 210, 218),
    RGBA(222, 226, 234), RGBA(236, 240, 246), RGBA(60, 64, 72), RGBA(255, 255, 255)
  },
  /* 2: Vibrant Pixel */
  {
    RGBA(18, 24, 48), RGBA(255, 208, 64), RGBA(58, 152, 248), RGBA(242, 76, 88),
    RGBA(76, 212, 118), RGBA(250, 134, 56), RGBA(186, 114, 246), RGBA(255, 255, 255),
    RGBA(110, 134, 178), RGBA(248, 174, 198), RGBA(92, 224, 224), RGBA(180, 118, 72),
    RGBA(56, 84, 140), RGBA(208, 220, 242), RGBA(38, 122, 84), RGBA(140, 44, 62)
  },
  /* 3: Auto-scanned ROM palette 1 (populated dynamically or falls back to Warm Amber) */
  {
    RGBA(24, 18, 14), RGBA(184, 124, 72), RGBA(232, 190, 134), RGBA(255, 242, 214),
    RGBA(64, 42, 28), RGBA(104, 68, 42), RGBA(144, 96, 56), RGBA(210, 156, 98),
    RGBA(246, 218, 168), RGBA(88, 128, 96), RGBA(128, 172, 134), RGBA(168, 78, 58),
    RGBA(218, 108, 82), RGBA(92, 104, 138), RGBA(148, 164, 198), RGBA(255, 250, 236)
  },
  /* 4: Auto-scanned ROM palette 2 (or Cool Slate) */
  {
    RGBA(12, 20, 38), RGBA(56, 102, 168), RGBA(132, 188, 240), RGBA(236, 246, 255),
    RGBA(26, 42, 74), RGBA(40, 68, 118), RGBA(84, 142, 208), RGBA(176, 218, 252),
    RGBA(248, 198, 84), RGBA(218, 86, 106), RGBA(84, 198, 148), RGBA(166, 134, 224),
    RGBA(48, 84, 96), RGBA(102, 154, 168), RGBA(182, 202, 218), RGBA(255, 255, 255)
  }
};

const char *dp_viewer_palette_name(int palette_idx) {
  switch ((palette_idx % DP_VIEWER_PALETTE_COUNT + DP_VIEWER_PALETTE_COUNT) % DP_VIEWER_PALETTE_COUNT) {
    case 0: return "DMG Green";
    case 1: return "Grayscale";
    case 2: return "Vibrant";
    case 3: return "ROM Pal 1";
    case 4: return "ROM Pal 2";
    default: return "Grayscale";
  }
}

const char *dp_viewer_bpp_label(const dp_viewer_doc *doc, int bpp_mode) {
  int alt = bpp_mode ? 1 : 0;
  const char *cid = (doc && doc->console_id[0]) ? doc->console_id : "";
  if (strcmp(cid, "nes") == 0 || strcmp(cid, "gb") == 0 || strcmp(cid, "gbc") == 0) {
    return alt ? "1bpp" : "2bpp";
  }
  if (strcmp(cid, "snes") == 0) {
    return alt ? "2bpp" : "4bpp";
  }
  return alt ? "8bpp" : "4bpp";
}

static void scan_bgr555_palettes(dp_viewer_doc *doc, size_t start_off) {
  doc->scanned_palette_count = 0u;
  if (!doc->raw_data || doc->raw_size < start_off + 32u) return;
  size_t lim = doc->raw_size - 32u;
  if (lim > 512u * 1024u) lim = 512u * 1024u;
  for (size_t off = start_off; off <= lim && doc->scanned_palette_count < 4u; off += 32u) {
    int ok = 1;
    uint16_t uniq[16];
    int ucnt = 0;
    for (int i = 0; i < 16; i++) {
      uint16_t c = rd16le(doc->raw_data + off + (size_t)i * 2u);
      if (c & 0x8000u) {
        ok = 0;
        break;
      }
      int seen = 0;
      for (int u = 0; u < ucnt; u++) {
        if (uniq[u] == c) {
          seen = 1;
          break;
        }
      }
      if (!seen) uniq[ucnt++] = c;
    }
    if (!ok || ucnt < 5) continue;
    uint32_t pi = doc->scanned_palette_count++;
    for (int i = 0; i < 16; i++) {
      doc->scanned_palettes[pi][i] = bgr555_to_rgba(rd16le(doc->raw_data + off + (size_t)i * 2u));
    }
  }
}

static void resolve_palette16(const dp_viewer_doc *doc, uint32_t out_pal[16]) {
  int idx = (doc->palette_idx % DP_VIEWER_PALETTE_COUNT + DP_VIEWER_PALETTE_COUNT) % DP_VIEWER_PALETTE_COUNT;
  if ((idx == 3 || idx == 4) && doc->scanned_palette_count > (uint32_t)(idx - 3)) {
    memcpy(out_pal, doc->scanned_palettes[idx - 3], 16u * sizeof(uint32_t));
    return;
  }
  memcpy(out_pal, BUILTIN_PALETTES[idx], 16u * sizeof(uint32_t));
}

/* --- Console Header Decoders ---------------------------------------------------------------- */

static const char *gb_mapper_name(uint8_t t) {
  switch (t) {
    case 0x00: return "ROM only";
    case 0x01: case 0x02: case 0x03: return "MBC1";
    case 0x05: case 0x06: return "MBC2";
    case 0x0F: case 0x10: case 0x11: case 0x12: case 0x13: return "MBC3";
    case 0x19: case 0x1A: case 0x1B: case 0x1C: case 0x1D: case 0x1E: return "MBC5";
    default: return "Other";
  }
}

static void parse_gba_facts(dp_viewer_doc *doc) {
  if (doc->raw_size < 0xC0u) return;
  char title[16], code[8], maker[8], rev[16], csum[24];
  clean_ascii(doc->raw_data + 0xA0, 12u, title, sizeof title);
  clean_ascii(doc->raw_data + 0xAC, 4u, code, sizeof code);
  clean_ascii(doc->raw_data + 0xB0, 2u, maker, sizeof maker);
  uint32_t sum = 0u;
  for (size_t i = 0xA0u; i <= 0xBCu; i++) sum += doc->raw_data[i];
  uint8_t expected = (uint8_t)((-(int)(sum + 0x19u)) & 0xFF);
  uint8_t actual = doc->raw_data[0xBD];
  snprintf(rev, sizeof rev, "%u", (unsigned)doc->raw_data[0xBC]);
  snprintf(csum, sizeof csum, "0x%02X (%s)", actual, actual == expected ? "OK" : "Mismatch");
  add_fact(doc, "Internal title", title);
  add_fact(doc, "Game code", code);
  add_fact(doc, "Maker code", maker);
  add_fact(doc, "Revision", rev);
  add_fact(doc, "Header check", csum);
}

static void parse_gb_facts(dp_viewer_doc *doc) {
  if (doc->raw_size < 0x150u) return;
  char title[20], mstr[32], rom_s[32], cgb_s[24], csum[24];
  clean_ascii(doc->raw_data + 0x134, 15u, title, sizeof title);
  uint8_t cgb = doc->raw_data[0x143];
  uint8_t mtype = doc->raw_data[0x147];
  uint8_t rcode = doc->raw_data[0x148];
  snprintf(cgb_s, sizeof cgb_s, "%s", (cgb == 0xC0) ? "GBC only" : (cgb == 0x80 ? "DMG + GBC" : "DMG"));
  snprintf(mstr, sizeof mstr, "%s (0x%02X)", gb_mapper_name(mtype), mtype);
  if (rcode <= 8u) snprintf(rom_s, sizeof rom_s, "%u KiB", 32u << rcode);
  else snprintf(rom_s, sizeof rom_s, "Code 0x%02X", rcode);
  uint8_t x = 0u;
  for (size_t i = 0x134u; i <= 0x14Cu; i++) x = (uint8_t)(x - doc->raw_data[i] - 1u);
  snprintf(csum, sizeof csum, "0x%02X (%s)", doc->raw_data[0x14D], doc->raw_data[0x14D] == x ? "OK" : "Mismatch");
  add_fact(doc, "Internal title", title);
  add_fact(doc, "System", cgb_s);
  add_fact(doc, "Mapper", mstr);
  add_fact(doc, "Declared ROM", rom_s);
  add_fact(doc, "Header check", csum);
}

static void parse_nes_facts(dp_viewer_doc *doc) {
  if (doc->raw_size < 16u || memcmp(doc->raw_data, "NES\x1A", 4u) != 0) return;
  const uint8_t *h = doc->raw_data;
  int nes2 = ((h[7] & 0x0Cu) == 0x08u);
  uint32_t mapper = (uint32_t)(h[6] >> 4) | ((uint32_t)(h[7] & 0xF0u));
  if (nes2) mapper |= ((uint32_t)(h[8] & 0x0Fu) << 8);
  uint32_t prg_kb = (uint32_t)h[4] * 16u;
  uint32_t chr_kb = (uint32_t)h[5] * 8u;
  char fmt[24], map[32], prg[32], chr[32], mir[32];
  snprintf(fmt, sizeof fmt, "%s", nes2 ? "NES 2.0" : "iNES");
  snprintf(map, sizeof map, "%u", (unsigned)mapper);
  snprintf(prg, sizeof prg, "%u KiB", (unsigned)prg_kb);
  snprintf(chr, sizeof chr, "%u KiB%s", (unsigned)chr_kb, chr_kb == 0u ? " (CHR-RAM)" : "");
  snprintf(mir, sizeof mir, "%s%s", (h[6] & 8u) ? "Four-screen" : ((h[6] & 1u) ? "Vertical" : "Horizontal"),
           (h[6] & 2u) ? ", Battery" : "");
  add_fact(doc, "Header format", fmt);
  add_fact(doc, "Mapper", map);
  add_fact(doc, "PRG-ROM", prg);
  add_fact(doc, "CHR-ROM", chr);
  add_fact(doc, "Board", mir);
}

static int score_snes_header(const uint8_t *buf, size_t len, size_t off) {
  if (off + 0x40u > len) return -1;
  uint16_t comp = rd16le(buf + off + 0x1Cu);
  uint16_t csum = rd16le(buf + off + 0x1Eu);
  int score = ((uint32_t)comp + (uint32_t)csum == 0xFFFFu) ? 4 : 0;
  int ascii_ok = 0;
  for (size_t i = 0u; i < 21u; i++) {
    uint8_t c = buf[off + i];
    if (c >= 32u && c <= 126u) ascii_ok++;
  }
  if (ascii_ok >= 16) score += 2;
  uint8_t mode = buf[off + 0x15u] & 0x0Fu;
  if (mode == 0u || mode == 1u || mode == 5u) score += 1;
  return score;
}

static void parse_snes_facts(dp_viewer_doc *doc, size_t *out_smc_skip) {
  size_t smc = (doc->raw_size >= 512u && (doc->raw_size % 1024u) == 512u) ? 512u : 0u;
  *out_smc_skip = smc;
  const uint8_t *rom = doc->raw_data + smc;
  size_t rlen = doc->raw_size > smc ? doc->raw_size - smc : 0u;
  size_t cands[3] = { 0x7FC0u, 0xFFC0u, 0x40FFC0u };
  const char *names[3] = { "LoROM", "HiROM", "ExHiROM" };
  int best = -1;
  size_t best_off = 0u;
  const char *best_name = "Unknown";
  for (int i = 0; i < 3; i++) {
    int s = score_snes_header(rom, rlen, cands[i]);
    if (s > best) {
      best = s;
      best_off = cands[i];
      best_name = names[i];
    }
  }
  if (best < 1 || best_off + 0x40u > rlen) return;
  char title[24], rom_s[32], csum[32];
  clean_ascii(rom + best_off, 21u, title, sizeof title);
  uint8_t rpow = rom[best_off + 0x17u];
  if (rpow <= 15u) snprintf(rom_s, sizeof rom_s, "%u KiB", 1u << rpow);
  else snprintf(rom_s, sizeof rom_s, "-");
  uint16_t comp = rd16le(rom + best_off + 0x1Cu);
  uint16_t csum_v = rd16le(rom + best_off + 0x1Eu);
  snprintf(csum, sizeof csum, "0x%04X (%s)", csum_v, ((uint32_t)comp + csum_v == 0xFFFFu) ? "OK" : "Mismatch");
  add_fact(doc, "Internal title", title);
  add_fact(doc, "Mapping", best_name);
  add_fact(doc, "Declared ROM", rom_s);
  add_fact(doc, "Checksum", csum);
}

static void parse_n64_facts(dp_viewer_doc *doc) {
  if (doc->raw_size < 0x40u) return;
  uint8_t h[64];
  memcpy(h, doc->raw_data, 64u);
  const char *order = ".z64 (big-endian)";
  if (h[0] == 0x37u && h[1] == 0x80u) {
    order = ".v64 (byte-swapped)";
    for (size_t i = 0u; i + 1u < 64u; i += 2u) {
      uint8_t t = h[i];
      h[i] = h[i + 1u];
      h[i + 1u] = t;
    }
  } else if (h[0] == 0x40u && h[1] == 0x12u) {
    order = ".n64 (little-endian)";
    for (size_t i = 0u; i + 3u < 64u; i += 4u) {
      uint8_t a = h[i], b = h[i + 1u], c = h[i + 2u], d = h[i + 3u];
      h[i] = d;
      h[i + 1u] = c;
      h[i + 2u] = b;
      h[i + 3u] = a;
    }
  }
  char title[24], gid[8], crc[32];
  clean_ascii(h + 0x20, 20u, title, sizeof title);
  clean_ascii(h + 0x3B, 4u, gid, sizeof gid);
  snprintf(crc, sizeof crc, "%08X / %08X", (unsigned)rd32be(h + 0x10), (unsigned)rd32be(h + 0x14));
  add_fact(doc, "Byte order", order);
  add_fact(doc, "Internal title", title);
  add_fact(doc, "Game ID", gid);
  add_fact(doc, "CRC1 / CRC2", crc);
}

static void parse_nds_facts(dp_viewer_doc *doc) {
  if (doc->raw_size < 0x160u) return;
  char title[16], code[8], arm9[32], arm7[32];
  clean_ascii(doc->raw_data, 12u, title, sizeof title);
  clean_ascii(doc->raw_data + 0x0C, 4u, code, sizeof code);
  snprintf(arm9, sizeof arm9, "0x%X (%u KiB)", (unsigned)rd32le(doc->raw_data + 0x20),
           (unsigned)(rd32le(doc->raw_data + 0x2C) / 1024u));
  snprintf(arm7, sizeof arm7, "0x%X (%u KiB)", (unsigned)rd32le(doc->raw_data + 0x30),
           (unsigned)(rd32le(doc->raw_data + 0x3C) / 1024u));
  add_fact(doc, "Internal title", title);
  add_fact(doc, "Game code", code);
  add_fact(doc, "ARM9 binary", arm9);
  add_fact(doc, "ARM7 binary", arm7);
}

/* --- ISO-9660 & GameCube Disc Header Scanner ----------------------------------------------- */

static const uint8_t *iso_sector_ptr(
  const uint8_t *buf,
  size_t len,
  uint32_t lba,
  uint32_t sector_stride,
  uint32_t data_off
) {
  uint64_t pos = (uint64_t)lba * sector_stride + data_off;
  if (pos + 2048u > len) return NULL;
  return buf + (size_t)pos;
}

static int find_iso_pvd(
  const uint8_t *buf,
  size_t len,
  uint32_t *out_stride,
  uint32_t *out_data_off,
  const uint8_t **out_pvd
) {
  static const uint32_t STRIDES[2] = { 2048u, 2352u };
  static const uint32_t OFFSETS[3] = { 0u, 16u, 24u };
  for (int si = 0; si < 2; si++) {
    uint32_t stride = STRIDES[si];
    int oi_max = (stride == 2048u) ? 1 : 3;
    for (int oi = (stride == 2048u ? 0 : 1); oi < oi_max; oi++) {
      const uint8_t *sec = iso_sector_ptr(buf, len, 16u, stride, OFFSETS[oi]);
      if (sec && sec[0] == 1u && memcmp(sec + 1u, "CD001\x01", 6u) == 0) {
        *out_stride = stride;
        *out_data_off = OFFSETS[oi];
        *out_pvd = sec;
        return 1;
      }
    }
  }
  return 0;
}

static int ci_eq(const char *a, const char *b) {
  if (!a || !b) return 0;
  while (*a && *b) {
    if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return 0;
    a++;
    b++;
  }
  return *a == '\0' && *b == '\0';
}

static int ci_starts_with_n(const uint8_t *buf, size_t rem, const char *lit) {
  size_t n = strlen(lit);
  if (rem < n) return 0;
  for (size_t i = 0u; i < n; i++) {
    if (tolower((unsigned char)buf[i]) != tolower((unsigned char)lit[i])) return 0;
  }
  return 1;
}

static void extract_system_cnf_boot(const uint8_t *data, size_t len, char *out, size_t out_sz) {
  out[0] = '\0';
  for (size_t i = 0u; i < len; i++) {
    if (ci_starts_with_n(data + i, len - i, "BOOT")) {
      const uint8_t *eq = (const uint8_t *)memchr(data + i, '=', len - i);
      if (!eq) continue;
      eq++;
      while ((size_t)(eq - data) < len && (*eq == ' ' || *eq == '\t')) eq++;
      size_t pos = 0u;
      while ((size_t)(eq - data) < len && *eq >= 32u && *eq <= 126u && *eq != ';' && pos + 1u < out_sz) {
        out[pos++] = (char)*eq++;
      }
      while (pos > 0u && (out[pos - 1u] == ' ' || out[pos - 1u] == '\r')) pos--;
      out[pos] = '\0';
      if (out[0]) return;
    }
  }
}

static void parse_disc_facts(dp_viewer_doc *doc, const dp_disc_window_info *winfo) {
  if (!doc->raw_data || doc->raw_size < 0x40u) return;

  if (doc->raw_size >= 0x40u && rd32be(doc->raw_data + 0x1C) == 0xC2339F3Du) {
    char gid[8], title[128], ver[16];
    clean_ascii(doc->raw_data, 6u, gid, sizeof gid);
    clean_ascii(doc->raw_data + 0x20, 96u, title, sizeof title);
    snprintf(ver, sizeof ver, "Disc %u, v%u", doc->raw_data[6], doc->raw_data[7]);
    add_fact(doc, "Disc ID", gid);
    add_fact(doc, "Internal title", title);
    add_fact(doc, "Disc info", ver);
    return;
  }

  uint32_t stride = 2048u, data_off = 0u;
  const uint8_t *pvd = NULL;
  if (!find_iso_pvd(doc->raw_data, doc->raw_size, &stride, &data_off, &pvd)) return;

  char vol[36], secs[32];
  clean_ascii(pvd + 40u, 32u, vol, sizeof vol);
  snprintf(secs, sizeof secs, "%u sectors", (unsigned)rd32le(pvd + 80u));
  add_fact(doc, "Volume ID", vol);
  add_fact(doc, "Disc sectors", secs);
  if (winfo && winfo->track_count > 1) {
    char tbuf[32];
    snprintf(tbuf, sizeof tbuf, "%d%s", winfo->track_count, winfo->has_audio_track ? " (with CD audio)" : "");
    add_fact(doc, "Tracks", tbuf);
  }

  /* Inspect Root Directory inside the loaded window. */
  uint32_t root_lba = rd32le(pvd + 156u + 2u);
  uint32_t root_sz = rd32le(pvd + 156u + 10u);
  const uint8_t *rdir = iso_sector_ptr(doc->raw_data, doc->raw_size, root_lba, stride, data_off);
  if (!rdir || root_sz == 0u) return;
  size_t lim = root_sz < 2048u ? root_sz : 2048u;
  char listing[192];
  listing[0] = '\0';
  size_t lpos = 0u;
  int shown = 0;

  for (size_t off = 0u; off + 34u <= lim;) {
    uint8_t rlen = rdir[off];
    if (rlen == 0u) break;
    if (off + rlen > lim) break;
    uint8_t nlen = rdir[off + 32u];
    if (nlen > 0u && off + 33u + nlen <= off + rlen) {
      char fname[48];
      size_t fn_copy = nlen < sizeof fname - 1u ? nlen : sizeof fname - 1u;
      memcpy(fname, rdir + off + 33u, fn_copy);
      fname[fn_copy] = '\0';
      char *semi = strchr(fname, ';');
      if (semi) *semi = '\0';
      if (!(nlen == 1u && (rdir[off + 33u] == 0u || rdir[off + 33u] == 1u))) {
        if (shown < 6) {
          int w = snprintf(listing + lpos, sizeof listing - lpos, "%s%s", shown ? ", " : "", fname);
          if (w > 0 && lpos + (size_t)w < sizeof listing) lpos += (size_t)w;
          shown++;
        }
        if (ci_eq(fname, "SYSTEM.CNF")) {
          uint32_t clba = rd32le(rdir + off + 2u);
          uint32_t csz = rd32le(rdir + off + 10u);
          const uint8_t *cnf = iso_sector_ptr(doc->raw_data, doc->raw_size, clba, stride, data_off);
          if (cnf && csz > 0u) {
            char boot[96];
            extract_system_cnf_boot(cnf, csz < 2048u ? csz : 2048u, boot, sizeof boot);
            if (boot[0]) add_fact(doc, "Boot ID", boot);
          }
        }
      }
    }
    off += rlen;
  }
  if (listing[0]) add_fact(doc, "Root files", listing);
}

/* --- Built-in Tile Sheets & Embedded Picture Decoders (PS1 TIM / BMP) ----------------------- */

static void render_builtin_tile_sheet(dp_viewer_doc *doc, dp_viewer_picture *pic) {
  const int W = 128;
  const int H = 128;
  if (!pic->pixels || pic->width != W || pic->height != H) return;

  uint32_t pal[16];
  resolve_palette16(doc, pal);
  for (int i = 0; i < W * H; i++) pic->pixels[i] = pal[0];

  if (!doc->raw_data || doc->raw_size < 16u) return;

  const uint8_t *src = doc->raw_data;
  size_t len = doc->raw_size;
  size_t base_off = 0u;

  if (strcmp(doc->console_id, "nes") == 0 && len >= 16u && memcmp(src, "NES\x1A", 4u) == 0) {
    uint32_t prg_bytes = (uint32_t)src[4] * 16384u;
    uint32_t chr_bytes = (uint32_t)src[5] * 8192u;
    if (chr_bytes > 0u && 16u + (size_t)prg_bytes < len) base_off = 16u + prg_bytes;
    else base_off = 16u;
    doc->is_2bpp_sheet = (doc->bpp_mode == 0);
  } else if (strcmp(doc->console_id, "nes") == 0) {
    base_off = 0u;
    doc->is_2bpp_sheet = (doc->bpp_mode == 0);
  } else if (strcmp(doc->console_id, "gb") == 0 || strcmp(doc->console_id, "gbc") == 0) {
    doc->is_2bpp_sheet = (doc->bpp_mode == 0);
    base_off = (len > 0x4200u) ? 0x4000u : 0u;
  } else if (strcmp(doc->console_id, "snes") == 0) {
    size_t smc = (len >= 512u && (len % 1024u) == 512u) ? 512u : 0u;
    base_off = smc + (len > smc + 0x8000u ? 0x8000u : 0u);
    doc->is_2bpp_sheet = (doc->bpp_mode == 1);
  } else if (strcmp(doc->console_id, "gba") == 0) {
    base_off = (len > 0x1000u) ? 0x1000u : 0u;
    doc->is_2bpp_sheet = 0;
  } else {
    base_off = 0u;
    doc->is_2bpp_sheet = 0;
  }

  size_t page_bytes = 4096u;
  if (len > base_off) {
    doc->max_pages = (uint32_t)((len - base_off + page_bytes - 1u) / page_bytes);
    if (doc->max_pages == 0u) doc->max_pages = 1u;
  } else {
    doc->max_pages = 1u;
  }
  uint32_t page = doc->offset_page % doc->max_pages;
  size_t off = base_off + (size_t)page * page_bytes;
  if (off >= len) off = base_off;

  const uint8_t *td = src + off;
  size_t rem = len - off;

  if (strcmp(doc->console_id, "nes") == 0) {
    if (doc->bpp_mode == 1) {
      /* 1bpp 8x8 tiles (8 bytes/tile). */
      for (int t = 0; t < 256 && (size_t)(t * 8 + 8) <= rem; t++) {
        int tx = (t % 16) * 8;
        int ty = (t / 16) * 8;
        const uint8_t *tile = td + (size_t)t * 8u;
        for (int y = 0; y < 8; y++) {
          uint8_t row = tile[y];
          for (int x = 0; x < 8; x++) {
            int bit = 7 - x;
            pic->pixels[(ty + y) * W + (tx + x)] = ((row >> bit) & 1u) ? pal[3] : pal[0];
          }
        }
      }
    } else {
      /* 2bpp planar 8x8 tiles (16 bytes/tile). */
      for (int t = 0; t < 256 && (size_t)(t * 16 + 16) <= rem; t++) {
        int tx = (t % 16) * 8;
        int ty = (t / 16) * 8;
        const uint8_t *tile = td + (size_t)t * 16u;
        for (int y = 0; y < 8; y++) {
          uint8_t p0 = tile[y];
          uint8_t p1 = tile[y + 8];
          for (int x = 0; x < 8; x++) {
            int bit = 7 - x;
            uint8_t c = (uint8_t)(((p0 >> bit) & 1u) | (((p1 >> bit) & 1u) << 1));
            pic->pixels[(ty + y) * W + (tx + x)] = pal[c];
          }
        }
      }
    }
  } else if (strcmp(doc->console_id, "gb") == 0 || strcmp(doc->console_id, "gbc") == 0) {
    if (doc->bpp_mode == 1) {
      /* 1bpp 8x8 tiles (8 bytes/tile). */
      for (int t = 0; t < 256 && (size_t)(t * 8 + 8) <= rem; t++) {
        int tx = (t % 16) * 8;
        int ty = (t / 16) * 8;
        const uint8_t *tile = td + (size_t)t * 8u;
        for (int y = 0; y < 8; y++) {
          uint8_t row = tile[y];
          for (int x = 0; x < 8; x++) {
            int bit = 7 - x;
            pic->pixels[(ty + y) * W + (tx + x)] = ((row >> bit) & 1u) ? pal[3] : pal[0];
          }
        }
      }
    } else {
      /* 2bpp row-interleaved 8x8 tiles (16 bytes/tile). */
      for (int t = 0; t < 256 && (size_t)(t * 16 + 16) <= rem; t++) {
        int tx = (t % 16) * 8;
        int ty = (t / 16) * 8;
        const uint8_t *tile = td + (size_t)t * 16u;
        for (int y = 0; y < 8; y++) {
          uint8_t lo = tile[y * 2];
          uint8_t hi = tile[y * 2 + 1];
          for (int x = 0; x < 8; x++) {
            int bit = 7 - x;
            uint8_t c = (uint8_t)(((lo >> bit) & 1u) | (((hi >> bit) & 1u) << 1));
            pic->pixels[(ty + y) * W + (tx + x)] = pal[c];
          }
        }
      }
    }
  } else if (strcmp(doc->console_id, "snes") == 0) {
    if (doc->bpp_mode == 1) {
      /* SNES 2bpp planar 8x8 tiles (16 bytes/tile, row-interleaved bitplanes 0 and 1). */
      for (int t = 0; t < 256 && (size_t)(t * 16 + 16) <= rem; t++) {
        int tx = (t % 16) * 8;
        int ty = (t / 16) * 8;
        const uint8_t *tile = td + (size_t)t * 16u;
        for (int y = 0; y < 8; y++) {
          uint8_t b0 = tile[y * 2];
          uint8_t b1 = tile[y * 2 + 1];
          for (int x = 0; x < 8; x++) {
            int bit = 7 - x;
            uint8_t c = (uint8_t)(((b0 >> bit) & 1u) | (((b1 >> bit) & 1u) << 1));
            pic->pixels[(ty + y) * W + (tx + x)] = pal[c];
          }
        }
      }
    } else {
      /* SNES 4bpp planar 8x8 tiles (32 bytes/tile). */
      for (int t = 0; t < 256 && (size_t)(t * 32 + 32) <= rem; t++) {
        int tx = (t % 16) * 8;
        int ty = (t / 16) * 8;
        const uint8_t *tile = td + (size_t)t * 32u;
        for (int y = 0; y < 8; y++) {
          uint8_t b0 = tile[y * 2], b1 = tile[y * 2 + 1];
          uint8_t b2 = tile[16 + y * 2], b3 = tile[16 + y * 2 + 1];
          for (int x = 0; x < 8; x++) {
            int bit = 7 - x;
            uint8_t c = (uint8_t)(((b0 >> bit) & 1u) | (((b1 >> bit) & 1u) << 1) |
                                  (((b2 >> bit) & 1u) << 2) | (((b3 >> bit) & 1u) << 3));
            pic->pixels[(ty + y) * W + (tx + x)] = pal[c];
          }
        }
      }
    }
  } else if (doc->bpp_mode == 1) {
    /* 8bpp linear 8x8 tiles (64 bytes/tile) or RGB555 preview. */
    for (int t = 0; t < 256 && (size_t)(t * 64 + 64) <= rem; t++) {
      int tx = (t % 16) * 8;
      int ty = (t / 16) * 8;
      const uint8_t *tile = td + (size_t)t * 64u;
      for (int y = 0; y < 8; y++) {
        for (int x = 0; x < 8; x++) {
          uint8_t idx = tile[y * 8 + x];
          pic->pixels[(ty + y) * W + (tx + x)] = pal[idx & 15u];
        }
      }
    }
  } else {
    /* GBA / default 4bpp linear 8x8 tiles (32 bytes/tile, low nibble = even pixel). */
    for (int t = 0; t < 256 && (size_t)(t * 32 + 32) <= rem; t++) {
      int tx = (t % 16) * 8;
      int ty = (t / 16) * 8;
      const uint8_t *tile = td + (size_t)t * 32u;
      for (int y = 0; y < 8; y++) {
        for (int x = 0; x < 8; x += 2) {
          uint8_t byte = tile[y * 4 + (x / 2)];
          pic->pixels[(ty + y) * W + (tx + x)] = pal[byte & 0x0Fu];
          pic->pixels[(ty + y) * W + (tx + x + 1)] = pal[(byte >> 4) & 0x0Fu];
        }
      }
    }
  }
}

static void scan_ps1_tim_pictures(dp_viewer_doc *doc) {
  if (!doc->raw_data || doc->raw_size < 32u) return;
  const uint8_t *buf = doc->raw_data;
  size_t len = doc->raw_size;
  int found = 0;

  for (size_t off = 0u; off + 28u <= len && found < 4 && doc->picture_count < DP_VIEWER_MAX_PICTURES; off += 4u) {
    if (rd32le(buf + off) != 0x00000010u) continue;
    uint32_t flags = rd32le(buf + off + 4u);
    uint32_t pmode = flags & 7u;
    int has_clut = (flags & 8u) != 0u;
    if ((flags & ~15u) != 0u) continue;
    if (pmode > 2u) continue;
    if ((pmode == 0u || pmode == 1u) && !has_clut) continue;

    size_t pos = off + 8u;
    uint32_t clut[256];
    for (int i = 0; i < 256; i++) clut[i] = RGBA(0, 0, 0);
    if (has_clut) {
      if (pos + 12u > len) continue;
      uint32_t cbnum = rd32le(buf + pos);
      uint16_t cw = rd16le(buf + pos + 8u);
      uint16_t ch = rd16le(buf + pos + 10u);
      if (cbnum < 12u || cw == 0u || cw > 256u || ch == 0u || ch > 64u) continue;
      if ((size_t)cbnum > len - pos || cbnum < 12u + (uint32_t)cw * (uint32_t)ch * 2u) continue;
      size_t ncolors = (size_t)cw * (size_t)ch;
      if (ncolors > 256u) ncolors = 256u;
      for (size_t ci = 0u; ci < ncolors; ci++) {
        clut[ci] = bgr555_to_rgba(rd16le(buf + pos + 12u + ci * 2u));
      }
      pos += cbnum;
    }

    if (pos + 12u > len) continue;
    uint32_t ibnum = rd32le(buf + pos);
    uint16_t iw_words = rd16le(buf + pos + 8u);
    uint16_t ih = rd16le(buf + pos + 10u);
    if (ibnum < 12u || iw_words == 0u || ih == 0u || ih > 512u) continue;
    if ((size_t)ibnum > len - pos || ibnum < 12u + (uint32_t)iw_words * (uint32_t)ih * 2u) continue;

    int px_w = (pmode == 0u) ? (int)iw_words * 4 : (pmode == 1u ? (int)iw_words * 2 : (int)iw_words);
    int px_h = (int)ih;
    if (px_w <= 0 || px_w > 512) continue;

    uint32_t *rgba = (uint32_t *)malloc((size_t)px_w * (size_t)px_h * sizeof(uint32_t));
    if (!rgba) break;
    const uint8_t *px = buf + pos + 12u;
    if (pmode == 0u) {
      for (int y = 0; y < px_h; y++) {
        const uint8_t *row = px + (size_t)y * iw_words * 2u;
        for (int x = 0; x < px_w; x += 2) {
          uint8_t b = row[x / 2];
          rgba[y * px_w + x] = clut[b & 0x0Fu];
          rgba[y * px_w + x + 1] = clut[(b >> 4) & 0x0Fu];
        }
      }
    } else if (pmode == 1u) {
      for (int y = 0; y < px_h; y++) {
        const uint8_t *row = px + (size_t)y * iw_words * 2u;
        for (int x = 0; x < px_w; x++) rgba[y * px_w + x] = clut[row[x]];
      }
    } else {
      for (int y = 0; y < px_h; y++) {
        const uint8_t *row = px + (size_t)y * iw_words * 2u;
        for (int x = 0; x < px_w; x++) rgba[y * px_w + x] = bgr555_to_rgba(rd16le(row + (size_t)x * 2u));
      }
    }

    char pname[48], title[64];
    snprintf(pname, sizeof pname, "TIM #%d", found + 1);
    snprintf(title, sizeof title, "PS1 TIM (%dx%d)", px_w, px_h);
    (void)add_picture(doc, pname, title, px_w, px_h, NULL, rgba, 0);
    found++;
    off = pos + ibnum - 4u;
  }
}

/* --- Sound Decoders (VAG SPU-ADPCM, SNES BRR, CD-DA, Raw PCM) ------------------------------ */

static int16_t clamp_i16(int32_t v) {
  if (v > 32767) return 32767;
  if (v < -32768) return -32768;
  return (int16_t)v;
}

static void scan_vag_sounds(dp_viewer_doc *doc) {
  static const int32_t POS_F[5] = { 0, 60, 115, 98, 122 };
  static const int32_t NEG_F[5] = { 0, 0, -52, -55, -60 };
  if (!doc->raw_data || doc->raw_size < 64u) return;

  const uint8_t *buf = doc->raw_data;
  size_t len = doc->raw_size;
  int found = 0;

  for (size_t off = 0u; off + 64u <= len && found < 4 && doc->sound_count < DP_VIEWER_MAX_SOUNDS; off += 4u) {
    if (memcmp(buf + off, "VAGp", 4u) != 0) continue;
    uint32_t dsize = rd32be(buf + off + 12u);
    uint32_t rate = rd32be(buf + off + 16u);
    if (rate < 4000u || rate > 96000u || dsize < 16u || dsize > 1024u * 1024u) continue;
    size_t adpcm_off = off + 48u;
    if (adpcm_off >= len) continue;
    size_t avail = len - adpcm_off;
    if (avail > dsize) avail = dsize;
    uint32_t blocks = (uint32_t)(avail / 16u);
    if (blocks == 0u) continue;
    uint32_t samples = blocks * 28u;
    if (samples > rate * 8u) {
      blocks = (rate * 8u) / 28u;
      samples = blocks * 28u;
    }
    float *lbuf = (float *)malloc((size_t)samples * sizeof(float));
    if (!lbuf) break;

    int32_t s1 = 0, s2 = 0;
    uint32_t out_i = 0u;
    for (uint32_t b = 0u; b < blocks; b++) {
      const uint8_t *blk = buf + adpcm_off + (size_t)b * 16u;
      int shift = (int)(blk[0] & 0x0Fu);
      if (shift > 12) shift = 9;
      int filt = (int)((blk[0] >> 4) & 0x07u);
      if (filt > 4) filt = 0;
      uint8_t flags = blk[1];
      for (int i = 2; i < 16; i++) {
        uint8_t byte = blk[i];
        int nib[2] = { (int)(byte & 0x0Fu), (int)((byte >> 4) & 0x0Fu) };
        for (int n = 0; n < 2; n++) {
          int32_t v = nib[n];
          if (v >= 8) v -= 16;
          int32_t scale = (shift <= 12) ? (1 << (12 - shift)) : 1;
          int32_t samp = (v * scale) + ((s1 * POS_F[filt] + s2 * NEG_F[filt] + 32) / 64);
          int16_t cl = clamp_i16(samp);
          s2 = s1;
          s1 = cl;
          lbuf[out_i++] = (float)cl / 32768.0f;
        }
      }
      if ((flags & 7u) == 7u || (flags & 1u) != 0u) break;
    }

    char vname[20], title[64];
    clean_ascii(buf + off + 32u, 16u, vname, sizeof vname);
    snprintf(title, sizeof title, "VAG #%d%s%s (%u Hz)",
             found + 1, vname[0] ? ": " : "", vname, (unsigned)rate);
    (void)add_sound(doc, title, NULL, NULL, lbuf, NULL, out_i, rate);
    found++;
    off = adpcm_off + (size_t)blocks * 16u - 4u;
  }
}

static void scan_snes_brr_sounds(dp_viewer_doc *doc) {
  if (!doc->raw_data || doc->raw_size < 72u) return;
  const uint8_t *buf = doc->raw_data;
  size_t len = doc->raw_size;
  int found = 0;

  for (size_t off = 0u; off + 72u <= len && found < 3 && doc->sound_count < DP_VIEWER_MAX_SOUNDS; off++) {
    uint32_t blocks = 0u;
    int valid_end = 0;
    while (off + (size_t)(blocks + 1u) * 9u <= len && blocks < 1024u) {
      uint8_t hdr = buf[off + (size_t)blocks * 9u];
      uint8_t shift = (uint8_t)(hdr >> 4);
      if (shift > 12u) break;
      blocks++;
      if (hdr & 1u) {
        valid_end = 1;
        break;
      }
    }
    if (!valid_end || blocks < 8u) {
      off += (size_t)blocks * 9u;
      continue;
    }

    uint32_t samples = blocks * 16u;
    float *lbuf = (float *)malloc((size_t)samples * sizeof(float));
    if (!lbuf) break;
    int32_t s1 = 0, s2 = 0;
    uint32_t out_i = 0u;
    for (uint32_t b = 0u; b < blocks; b++) {
      const uint8_t *blk = buf + off + (size_t)b * 9u;
      uint8_t hdr = blk[0];
      int shift = (int)(hdr >> 4);
      int filt = (int)((hdr >> 2) & 3u);
      for (int i = 1; i < 9; i++) {
        uint8_t byte = blk[i];
        int nib[2] = { (int)((byte >> 4) & 0x0Fu), (int)(byte & 0x0Fu) };
        for (int n = 0; n < 2; n++) {
          int32_t v = nib[n];
          if (v >= 8) v -= 16;
          int32_t scaled = (shift <= 12) ? (v * (1 << shift)) : (v < 0 ? -4096 : 0);
          int32_t d = (scaled >= 0) ? (scaled >> 1) : -((-scaled) >> 1);
          if (filt == 1) d += s1 + ((-s1) >> 4);
          else if (filt == 2) d += 2 * s1 + ((-3 * s1) >> 5) - s2 + (s2 >> 4);
          else if (filt == 3) d += 2 * s1 + ((-13 * s1) >> 6) - s2 + ((3 * s2) >> 4);
          int16_t cl = clamp_i16(d);
          s2 = s1;
          s1 = cl;
          lbuf[out_i++] = (float)cl / 32768.0f;
        }
      }
    }
    char title[64];
    snprintf(title, sizeof title, "BRR sample #%d (32000 Hz)", found + 1);
    (void)add_sound(doc, title, NULL, NULL, lbuf, NULL, out_i, 32000u);
    found++;
    off += (size_t)blocks * 9u - 1u;
  }
}

static void scan_pcm8_sounds(dp_viewer_doc *doc) {
  if (!doc->raw_data || doc->raw_size < 1024u) return;
  const uint8_t *buf = doc->raw_data;
  size_t len = doc->raw_size;
  int found = 0;

  for (size_t off = 256u; off + 1024u <= len && found < 2 && doc->sound_count < DP_VIEWER_MAX_SOUNDS; off += 256u) {
    int smooth = 0;
    int zero_cross = 0;
    int clipped = 0;
    int8_t prev = (int8_t)buf[off];
    for (size_t i = 1u; i < 1024u; i++) {
      int8_t cur = (int8_t)buf[off + i];
      int diff = (int)cur - (int)prev;
      if (diff < 0) diff = -diff;
      if (diff <= 40) smooth++;
      if ((prev < 0 && cur >= 0) || (prev >= 0 && cur < 0)) zero_cross++;
      if (cur == -1 || cur == 0 || cur == -128 || cur == 127) clipped++;
      prev = cur;
    }
    if (smooth < 920 || zero_cross < 12 || zero_cross > 280 || clipped > 256) continue;

    uint32_t samples = 4096u;
    if (off + samples > len) samples = (uint32_t)(len - off);
    float *lbuf = (float *)malloc((size_t)samples * sizeof(float));
    if (!lbuf) break;
    for (uint32_t i = 0u; i < samples; i++) {
      lbuf[i] = (float)(int8_t)buf[off + i] / 128.0f;
    }
    char title[64];
    snprintf(title, sizeof title, "PCM wave #%d (13379 Hz)", found + 1);
    (void)add_sound(doc, title, NULL, NULL, lbuf, NULL, samples, 13379u);
    found++;
    off += samples;
  }
}

/* --- Public Viewer Lifecycle ---------------------------------------------------------------- */

int dp_viewer_load_file(
  dp_viewer_doc *doc,
  const char *console_id,
  const char *game_title,
  const char *copy_label,
  const char *copy_path,
  const char *sha1_opt,
  const char *matched_version_opt,
  int is_disc,
  dp_module_assets_fn assets_fn,
  char *err,
  size_t err_size
) {
  if (!doc) return 0;
  memset(doc, 0, sizeof *doc);
  snprintf(doc->console_id, sizeof doc->console_id, "%s", console_id ? console_id : "");
  snprintf(doc->game_title, sizeof doc->game_title, "%s", (game_title && game_title[0]) ? game_title : "Asset viewer");
  snprintf(doc->copy_label, sizeof doc->copy_label, "%s", (copy_label && copy_label[0]) ? copy_label : "Game copy");
  doc->is_disc = is_disc ? 1 : 0;

  if (!copy_path || !copy_path[0]) {
    doc->has_copy = 0;
    if (assets_fn) {
      const dp_asset_bundle *bundle = assets_fn(NULL);
      if (bundle && bundle->struct_size == sizeof(*bundle)) {
        for (uint32_t i = 0u; i < bundle->fact_count; i++) {
          add_fact(doc, bundle->facts[i].label, bundle->facts[i].value);
        }
        if (doc->fact_count > 0u && doc->part_count < DP_VIEWER_MAX_PARTS) {
          dp_viewer_part *fp = &doc->parts[doc->part_count++];
          snprintf(fp->title, sizeof fp->title, "Facts");
          fp->kind = DP_VIEWER_PART_FACTS;
        }
        for (uint32_t i = 0u; i < bundle->picture_count; i++) {
          const dp_asset_picture *bp = &bundle->pictures[i];
          (void)add_picture(doc, bp->title, bp->title, bp->width, bp->height, bp->pixels, NULL, 0);
        }
        for (uint32_t i = 0u; i < bundle->sound_count; i++) {
          const dp_asset_sound *bs = &bundle->sounds[i];
          (void)add_sound(doc, bs->title, bs->left, bs->right, NULL, NULL, bs->sample_count, bs->sample_rate);
        }
        if (bundle->release) bundle->release(bundle);
      }
    }
    if (doc->sound_count > 0u && doc->part_count < DP_VIEWER_MAX_PARTS) {
      dp_viewer_part *sp = &doc->parts[doc->part_count++];
      snprintf(sp->title, sizeof sp->title, "Sounds");
      sp->kind = DP_VIEWER_PART_SOUNDS;
    }
    return 1;
  }

  snprintf(doc->copy_path, sizeof doc->copy_path, "%s", copy_path);
  doc->has_copy = 1;

  uint8_t *win = (uint8_t *)malloc(DP_VIEWER_MAX_WINDOW_BYTES);
  if (!win) {
    set_err(err, err_size, "Out of memory opening asset viewer.");
    dp_viewer_free(doc);
    return 0;
  }
  dp_disc_window_info winfo;
  if (!dp_copy_read_window(copy_path, is_disc, 0u, win, DP_VIEWER_MAX_WINDOW_BYTES, &winfo, err, err_size)) {
    free(win);
    dp_viewer_free(doc);
    return 0;
  }
  if (winfo.bytes_read == 0u) {
    free(win);
    set_err(err, err_size, "Copy file is empty.");
    dp_viewer_free(doc);
    return 0;
  }
  uint8_t *shrunk = (uint8_t *)realloc(win, winfo.bytes_read);
  doc->raw_data = shrunk ? shrunk : win;
  doc->raw_size = winfo.bytes_read;
  doc->sector_size = winfo.data_sector_size;
  snprintf(doc->format, sizeof doc->format, "%s", winfo.format);

  /* Copy facts part is always first. */
  dp_viewer_part *fpart = &doc->parts[doc->part_count++];
  snprintf(fpart->title, sizeof fpart->title, "%s", is_disc ? "Disc" : "ROM");
  fpart->kind = DP_VIEWER_PART_FACTS;

  add_fact(doc, "File", base_of(copy_path));
  char szbuf[64];
  if (winfo.image_size >= 1024ULL * 1024ULL) {
    snprintf(szbuf, sizeof szbuf, "%.2f MiB (%llu bytes)",
             (double)winfo.image_size / (1024.0 * 1024.0), (unsigned long long)winfo.image_size);
  } else {
    snprintf(szbuf, sizeof szbuf, "%llu bytes", (unsigned long long)winfo.image_size);
  }
  add_fact(doc, "Size", szbuf);
  add_fact(doc, "Format", doc->format);

  if (sha1_opt && sha1_opt[0]) {
    add_fact(doc, "SHA-1", sha1_opt);
  } else if (winfo.image_size > 0u) {
    dp_hash_result hr;
    char herr[128];
    if (dp_hash_file_image(copy_path, is_disc, 0u, &hr, herr, sizeof herr)) {
      add_fact(doc, "SHA-1", hr.sha1);
    }
  }
  add_fact(
    doc,
    "Version",
    (matched_version_opt && matched_version_opt[0]) ? matched_version_opt : "Not on the tested list"
  );

  size_t snes_smc = 0u;
  if (strcmp(doc->console_id, "gba") == 0) parse_gba_facts(doc);
  else if (strcmp(doc->console_id, "gb") == 0 || strcmp(doc->console_id, "gbc") == 0) parse_gb_facts(doc);
  else if (strcmp(doc->console_id, "nes") == 0) parse_nes_facts(doc);
  else if (strcmp(doc->console_id, "snes") == 0) parse_snes_facts(doc, &snes_smc);
  else if (strcmp(doc->console_id, "n64") == 0) parse_n64_facts(doc);
  else if (strcmp(doc->console_id, "nds") == 0) parse_nds_facts(doc);
  if (is_disc) parse_disc_facts(doc, &winfo);

  scan_bgr555_palettes(doc, strcmp(doc->console_id, "snes") == 0 ? snes_smc : 0u);
  if (doc->scanned_palette_count > 0u) doc->palette_idx = 3;
  else doc->palette_idx = 2;

  /* Merge optional module-provided facts, pictures, and sounds first. */
  if (assets_fn) {
    const dp_asset_bundle *bundle = assets_fn(copy_path);
    if (bundle && bundle->struct_size == sizeof(*bundle)) {
      for (uint32_t i = 0u; i < bundle->fact_count; i++) {
        add_fact(doc, bundle->facts[i].label, bundle->facts[i].value);
      }
      for (uint32_t i = 0u; i < bundle->picture_count; i++) {
        const dp_asset_picture *bp = &bundle->pictures[i];
        (void)add_picture(doc, bp->title, bp->title, bp->width, bp->height, bp->pixels, NULL, 0);
      }
      for (uint32_t i = 0u; i < bundle->sound_count; i++) {
        const dp_asset_sound *bs = &bundle->sounds[i];
        (void)add_sound(doc, bs->title, bs->left, bs->right, NULL, NULL, bs->sample_count, bs->sample_rate);
      }
      if (bundle->release) bundle->release(bundle);
    }
  }

  /* Disc embedded TIM textures and built-in tile/pixel inspection sheet. */
  if (is_disc || strcmp(doc->console_id, "ps1") == 0) {
    scan_ps1_tim_pictures(doc);
  }
  uint32_t *sheet_px = (uint32_t *)calloc(128u * 128u, sizeof(uint32_t));
  if (sheet_px) {
    const char *stitle = (strcmp(doc->console_id, "nes") == 0 || strcmp(doc->console_id, "gb") == 0 ||
                          strcmp(doc->console_id, "gbc") == 0)
      ? "Pattern tiles"
      : "Tiles & pixels";
    int sp = add_picture(doc, doc->picture_count == 0u ? "Pictures" : "Raw tiles", stitle, 128, 128, NULL, sheet_px, 1);
    if (sp >= 0) {
      doc->sheet_pic_index = (uint32_t)sp;
      doc->has_sheet_pic = 1;
      render_builtin_tile_sheet(doc, &doc->pictures[sp]);
    }
  }

  /* Sounds decoding: VAG (PS1/PS2/PSP), BRR (SNES), CD-DA audio tracks (.cue/CHD), raw PCM. */
  if (is_disc) {
    scan_vag_sounds(doc);
    if (winfo.has_audio_track && doc->sound_count < DP_VIEWER_MAX_SOUNDS) {
      int16_t *pcm = NULL;
      uint32_t frames = 0u;
      char aerr[128];
      if (dp_disc_read_audio_preview(copy_path, 44100u * 2u, &pcm, &frames, aerr, sizeof aerr) && frames > 0u) {
        float *fl = (float *)malloc((size_t)frames * sizeof(float));
        float *fr = (float *)malloc((size_t)frames * sizeof(float));
        if (fl && fr) {
          for (uint32_t i = 0u; i < frames; i++) {
            fl[i] = (float)pcm[i * 2u + 0u] / 32768.0f;
            fr[i] = (float)pcm[i * 2u + 1u] / 32768.0f;
          }
          (void)add_sound(doc, "CD audio track (44100 Hz)", NULL, NULL, fl, fr, frames, 44100u);
        } else {
          free(fl);
          free(fr);
        }
        free(pcm);
      }
    }
  }
  if (strcmp(doc->console_id, "snes") == 0) {
    scan_snes_brr_sounds(doc);
  }
  scan_pcm8_sounds(doc);

  if (doc->part_count < DP_VIEWER_MAX_PARTS) {
    dp_viewer_part *spart = &doc->parts[doc->part_count++];
    snprintf(spart->title, sizeof spart->title, "Sounds");
    spart->kind = DP_VIEWER_PART_SOUNDS;
  }

  return 1;
}

int dp_viewer_load(
  dp_viewer_doc *doc,
  const dp_module_info *info,
  const dp_copy_slot_state *main_slot,
  dp_module_assets_fn assets_fn,
  char *err,
  size_t err_size
) {
  const char *cid = (info && info->console_id) ? info->console_id : "";
  const char *title = (info && info->title) ? info->title : "Asset viewer";
  const char *lbl = (main_slot && main_slot->label[0]) ? main_slot->label
    : ((info && info->copy_count > 0u && info->copies[0].label) ? info->copies[0].label : title);
  int is_disc = main_slot ? (main_slot->kind == DP_COPY_DISC) : (info ? info->uses_disc : 0);
  const char *path = (main_slot && main_slot->ready && main_slot->path[0]) ? main_slot->path : NULL;
  const char *sha1 = (main_slot && main_slot->ready && main_slot->sha1[0]) ? main_slot->sha1 : NULL;
  const char *ver = (main_slot && main_slot->ready && main_slot->version_name[0]) ? main_slot->version_name : NULL;
  return dp_viewer_load_file(doc, cid, title, lbl, path, sha1, ver, is_disc, assets_fn, err, err_size);
}

int dp_viewer_update_sheet(
  dp_viewer_doc *doc,
  int palette_idx,
  int bpp_mode,
  uint32_t offset_page
) {
  if (!doc || !doc->has_sheet_pic || doc->sheet_pic_index >= doc->picture_count) return 0;
  doc->palette_idx = (palette_idx % DP_VIEWER_PALETTE_COUNT + DP_VIEWER_PALETTE_COUNT) % DP_VIEWER_PALETTE_COUNT;
  doc->bpp_mode = bpp_mode ? 1 : 0;
  doc->offset_page = doc->max_pages > 0u ? (offset_page % doc->max_pages) : 0u;
  render_builtin_tile_sheet(doc, &doc->pictures[doc->sheet_pic_index]);
  return 1;
}

int dp_viewer_mix_preview(
  const dp_viewer_sound *snd,
  double *io_phase,
  double out_rate,
  float *out_l,
  float *out_r,
  int out_frames
) {
  if (!snd || !io_phase || !out_l || !out_r || out_frames <= 0 ||
      snd->sample_count == 0u || snd->sample_rate == 0u || out_rate <= 0.0) {
    if (out_l && out_r && out_frames > 0) {
      memset(out_l, 0, (size_t)out_frames * sizeof(float));
      memset(out_r, 0, (size_t)out_frames * sizeof(float));
    }
    return 0;
  }
  double step = (double)snd->sample_rate / out_rate;
  double ph = *io_phase;
  int active = 1;
  for (int i = 0; i < out_frames; i++) {
    uint32_t idx = (uint32_t)ph;
    if (idx >= snd->sample_count) {
      out_l[i] = 0.0f;
      out_r[i] = 0.0f;
      active = 0;
    } else {
      double frac = ph - (double)idx;
      uint32_t nxt = (idx + 1u < snd->sample_count) ? (idx + 1u) : idx;
      float l0 = snd->left[idx];
      float l1 = snd->left[nxt];
      float r0 = snd->right ? snd->right[idx] : l0;
      float r1 = snd->right ? snd->right[nxt] : l1;
      out_l[i] = (float)(l0 + (l1 - l0) * frac);
      out_r[i] = (float)(r0 + (r1 - r0) * frac);
      ph += step;
    }
  }
  *io_phase = ph;
  return active;
}

void dp_viewer_free(dp_viewer_doc *doc) {
  if (!doc) return;
  for (uint32_t i = 0u; i < doc->picture_count; i++) {
    free(doc->pictures[i].pixels);
  }
  for (uint32_t i = 0u; i < doc->sound_count; i++) {
    free(doc->sounds[i].left);
    free(doc->sounds[i].right);
  }
  free(doc->raw_data);
  memset(doc, 0, sizeof *doc);
}
