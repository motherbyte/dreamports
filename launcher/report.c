/*
 * Problem report recorder, RFC 1951 deflate-raw save packer, replayable local
 * report writer, and explicit player-initiated report sender. Pure C11 with zero
 * SDL3 dependencies.
 *
 * SPDX-License-Identifier: MIT
 */

#if defined(__APPLE__)
#define _DARWIN_C_SOURCE 1
#elif !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#define _FILE_OFFSET_BITS 64
#endif

#include "report.h"
#include "controls.h"
#include "net.h"

#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <direct.h>
#include <io.h>
#include <process.h>
#include <sys/stat.h>
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

static void set_err(char *buf, size_t sz, const char *msg) {
  if (!buf || !sz) return;
  snprintf(buf, sz, "%s", msg ? msg : "");
}

const char *dp_report_reason_id(dp_report_reason reason) {
  switch (reason) {
    case DP_REPORT_REASON_LOOKED: return "looked";
    case DP_REPORT_REASON_SOUNDED: return "sounded";
    case DP_REPORT_REASON_STOPPED: return "stopped";
    case DP_REPORT_REASON_OTHER: return "other";
    default: return "other";
  }
}

const char *dp_report_reason_label(dp_report_reason reason) {
  switch (reason) {
    case DP_REPORT_REASON_LOOKED: return "It looked wrong";
    case DP_REPORT_REASON_SOUNDED: return "It sounded wrong";
    case DP_REPORT_REASON_STOPPED: return "It froze or stopped";
    case DP_REPORT_REASON_OTHER: return "Something else";
    default: return "Something else";
  }
}

int dp_report_reason_parse(const char *text, dp_report_reason *out) {
  if (!text || !out) return 0;
  for (int i = 0; i < (int)DP_REPORT_REASON_COUNT; i++) {
    dp_report_reason r = (dp_report_reason)i;
    if (strcmp(text, dp_report_reason_id(r)) == 0) {
      *out = r;
      return 1;
    }
  }
  return 0;
}

static void sanitize_slug_part(const char *src, size_t max_chars, char *dst, size_t dst_sz) {
  if (!dst || dst_sz == 0u) return;
  size_t pos = 0u;
  int prev_dash = 1;
  for (const char *p = src ? src : ""; *p && pos + 1u < dst_sz && pos < max_chars; p++) {
    unsigned char c = (unsigned char)*p;
    if (isalnum(c)) {
      dst[pos++] = (char)tolower(c);
      prev_dash = 0;
    } else if (!prev_dash) {
      dst[pos++] = '-';
      prev_dash = 1;
    }
  }
  while (pos > 0u && dst[pos - 1u] == '-') pos--;
  if (pos == 0u) {
    snprintf(dst, dst_sz, "game");
    return;
  }
  dst[pos] = '\0';
}

int dp_report_version_of(const char *game_id, char *out, size_t out_size) {
  if (!out || out_size < 8u) return 0;
  char raw[96];
  snprintf(raw, sizeof raw, "%s", (game_id && game_id[0]) ? game_id : "game");
  char *slash = strchr(raw, '/');
  char base[64];
  char lang[24];
  if (slash) {
    *slash = '\0';
    sanitize_slug_part(raw, 60u, base, sizeof base);
    size_t lp = 0u;
    for (const char *p = slash + 1; *p && lp + 1u < sizeof lang; p++) {
      unsigned char c = (unsigned char)*p;
      if (isalnum(c)) lang[lp++] = (char)tolower(c);
    }
    lang[lp] = '\0';
    if (!lang[0]) snprintf(lang, sizeof lang, "c");
  } else {
    sanitize_slug_part(raw, 60u, base, sizeof base);
    snprintf(lang, sizeof lang, "c");
  }
  int n = snprintf(out, out_size, "%s/%s", base, lang);
  return n > 0 && (size_t)n < out_size && (size_t)n <= 80u;
}

int dp_report_save_key_of(const char *game_id, char *out, size_t out_size) {
  if (!out || out_size < 8u) return 0;
  char raw[96];
  snprintf(raw, sizeof raw, "%s", (game_id && game_id[0]) ? game_id : "game");
  char *slash = strchr(raw, '/');
  if (slash) *slash = '\0';
  char base[40];
  sanitize_slug_part(raw, 34u, base, sizeof base);
  int n = snprintf(out, out_size, "%s.save", base);
  return n > 0 && (size_t)n < out_size && (size_t)n <= 40u;
}

static int valid_report_button_name(const char *s) {
  if (!s || !isalpha((unsigned char)s[0])) return 0;
  size_t len = 0u;
  for (const char *p = s; *p; p++) {
    unsigned char c = (unsigned char)*p;
    if (!isalnum(c) && c != '_') return 0;
    len++;
    if (len > 16u) return 0;
  }
  return 1;
}

static void sanitize_start_point(const char *src, char *dst, size_t dst_sz) {
  if (!dst || dst_sz == 0u) return;
  size_t pos = 0u;
  for (const char *p = src ? src : ""; *p && pos + 1u < dst_sz && pos < 200u; p++) {
    unsigned char c = (unsigned char)*p;
    if (isalnum(c) || c == '_' || c == '=' || c == '&' || c == '.' || c == '-') {
      dst[pos++] = (char)c;
    } else if (c == ' ') {
      dst[pos++] = '_';
    }
  }
  dst[pos] = '\0';
}

int dp_report_session_init(
  dp_report_session *session,
  const dp_module_info *info,
  const char *start_point
) {
  if (!session) return 0;
  memset(session, 0, sizeof *session);
  const char *gid = (info && info->game_id && info->game_id[0]) ? info->game_id : "game";
  if (!dp_report_version_of(gid, session->game_version, sizeof session->game_version) ||
      !dp_report_save_key_of(gid, session->save_key, sizeof session->save_key)) {
    return 0;
  }
  const char *title = (info && info->title && info->title[0]) ? info->title : gid;
  snprintf(session->game_title, sizeof session->game_title, "%s", title);
  sanitize_start_point(start_point, session->start_point, sizeof session->start_point);

  if (info && info->buttons && info->button_count > 0u) {
    for (uint32_t i = 0u; i < info->button_count && i < 32u && session->button_count < DP_REPORT_MOST_BUTTONS; i++) {
      const char *b = info->buttons[i];
      if (!valid_report_button_name(b)) continue;
      int dup = 0;
      for (uint32_t j = 0u; j < session->button_count; j++) {
        if (strcmp(session->button_names[j], b) == 0) {
          dup = 1;
          break;
        }
      }
      if (dup) continue;
      uint32_t idx = session->button_count++;
      snprintf(session->button_names[idx], sizeof session->button_names[idx], "%s", b);
      uint32_t bit = dp_controls_button_bit(info->console_id, b, i);
      session->button_orig_bit[idx] = (uint8_t)(bit < 32u ? bit : i);
    }
    /* Sort lexicographically so held button arrays match kit/gba/session.js. */
    for (uint32_t i = 0u; i + 1u < session->button_count; i++) {
      for (uint32_t j = i + 1u; j < session->button_count; j++) {
        if (strcmp(session->button_names[i], session->button_names[j]) > 0) {
          char tmp_name[24];
          memcpy(tmp_name, session->button_names[i], sizeof tmp_name);
          memcpy(session->button_names[i], session->button_names[j], sizeof session->button_names[i]);
          memcpy(session->button_names[j], tmp_name, sizeof session->button_names[j]);
          uint8_t tmp_bit = session->button_orig_bit[i];
          session->button_orig_bit[i] = session->button_orig_bit[j];
          session->button_orig_bit[j] = tmp_bit;
        }
      }
    }
  }
  return 1;
}

int dp_report_session_snapshot_save(dp_report_session *session, const char *save_path) {
  if (!session) return 0;
  free(session->initial_save);
  session->initial_save = NULL;
  session->initial_save_size = 0u;
  session->kept_save = 0;
  session->save_attached = 0;
  session->omitted_save_bytes = 0u;

  if (!save_path || !save_path[0]) return 1;
  FILE *f = fopen(save_path, "rb");
  if (!f) return 1;

  if (fseek(f, 0, SEEK_END) != 0) {
    fclose(f);
    return 0;
  }
  long sz = ftell(f);
  if (sz <= 0) {
    fclose(f);
    return 1;
  }
  if ((unsigned long)sz > DP_REPORT_MOST_SAVE_BYTES) {
    fclose(f);
    session->kept_save = 1;
    session->save_attached = 0;
    session->omitted_save_bytes = (uint64_t)sz;
    return 1;
  }
  if (fseek(f, 0, SEEK_SET) != 0) {
    fclose(f);
    return 0;
  }
  uint8_t *buf = (uint8_t *)malloc((size_t)sz);
  if (!buf) {
    fclose(f);
    return 0;
  }
  size_t got = fread(buf, 1u, (size_t)sz, f);
  fclose(f);
  if (got != (size_t)sz) {
    free(buf);
    return 0;
  }
  session->initial_save = buf;
  session->initial_save_size = (uint32_t)sz;
  session->kept_save = 1;

  uint8_t *zdata = NULL;
  size_t zlen = 0u;
  if (dp_deflate_raw(buf, (size_t)sz, &zdata, &zlen)) {
    char *b64 = NULL;
    size_t b64len = 0u;
    if (dp_base64_encode(zdata, zlen, &b64, &b64len)) {
      if (b64len <= DP_REPORT_MOST_SAVES_PACKED) {
        session->save_attached = 1;
        session->omitted_save_bytes = 0u;
      } else {
        session->save_attached = 0;
        session->omitted_save_bytes = (uint64_t)sz;
      }
      free(b64);
    } else {
      session->save_attached = 0;
      session->omitted_save_bytes = (uint64_t)sz;
    }
    free(zdata);
  } else {
    session->save_attached = 0;
    session->omitted_save_bytes = (uint64_t)sz;
  }
  return 1;
}

int dp_report_session_record_frame(dp_report_session *session, uint32_t raw_buttons) {
  if (!session) return 0;
  if (session->frames >= DP_REPORT_MOST_FRAMES) return 1;

  uint32_t sorted_mask = 0u;
  for (uint32_t i = 0u; i < session->button_count; i++) {
    uint8_t ob = session->button_orig_bit[i];
    if (ob < 32u && ((raw_buttons & (1u << ob)) != 0u)) {
      sorted_mask |= (1u << i);
    }
  }

  if (!session->has_prev_mask || sorted_mask != session->prev_mask) {
    if (session->change_count >= session->change_cap) {
      uint32_t ncap = session->change_cap ? session->change_cap * 2u : 128u;
      if (ncap < session->change_count + 1u) ncap = session->change_count + 1u;
      dp_report_change *nc = (dp_report_change *)realloc(
        session->changes, (size_t)ncap * sizeof *nc
      );
      if (!nc) return 0;
      session->changes = nc;
      session->change_cap = ncap;
    }
    session->changes[session->change_count].frame = (uint32_t)session->frames;
    session->changes[session->change_count].mask = sorted_mask;
    session->change_count++;
    session->prev_mask = sorted_mask;
    session->has_prev_mask = 1;
  }
  session->frames++;
  return 1;
}

void dp_report_session_truncate(dp_report_session *session, uint64_t frames) {
  if (!session || frames >= session->frames) return;
  while (session->change_count > 0u && session->changes[session->change_count - 1u].frame >= frames) {
    session->change_count--;
  }
  session->has_prev_mask = session->change_count > 0u ? 1 : 0;
  session->prev_mask = session->change_count > 0u ? session->changes[session->change_count - 1u].mask : 0u;
  session->frames = frames;
}

int dp_report_session_clone(dp_report_session *dst, const dp_report_session *src) {
  if (!dst || !src) return 0;
  *dst = *src;
  dst->initial_save = NULL;
  dst->changes = NULL;
  dst->change_cap = 0u;

  if (src->initial_save && src->initial_save_size > 0u) {
    dst->initial_save = (uint8_t *)malloc(src->initial_save_size);
    if (!dst->initial_save) return 0;
    memcpy(dst->initial_save, src->initial_save, src->initial_save_size);
  }
  if (src->changes && src->change_count > 0u) {
    dst->changes = (dp_report_change *)malloc((size_t)src->change_count * sizeof *dst->changes);
    if (!dst->changes) {
      free(dst->initial_save);
      dst->initial_save = NULL;
      return 0;
    }
    memcpy(dst->changes, src->changes, (size_t)src->change_count * sizeof *dst->changes);
    dst->change_cap = src->change_count;
  }
  return 1;
}

void dp_report_session_free(dp_report_session *session) {
  if (!session) return;
  free(session->initial_save);
  free(session->changes);
  memset(session, 0, sizeof *session);
}

/* --- Pure C11 RFC 1951 deflate-raw & Standard Base64 -------------------------------------- */

typedef struct bit_writer {
  uint8_t *buf;
  size_t len;
  size_t cap;
  uint32_t bitbuf;
  int bitcount;
} bit_writer;

static int bw_reserve(bit_writer *bw, size_t extra) {
  if (bw->len + extra <= bw->cap) return 1;
  size_t ncap = bw->cap ? bw->cap * 2u : 1024u;
  while (ncap < bw->len + extra) {
    if (ncap > (1024u * 1024u)) return 0;
    ncap *= 2u;
  }
  uint8_t *nb = (uint8_t *)realloc(bw->buf, ncap);
  if (!nb) return 0;
  bw->buf = nb;
  bw->cap = ncap;
  return 1;
}

static int bw_write_bits_lsb(bit_writer *bw, uint32_t val, int nbits) {
  bw->bitbuf |= (val & ((1u << nbits) - 1u)) << bw->bitcount;
  bw->bitcount += nbits;
  while (bw->bitcount >= 8) {
    if (!bw_reserve(bw, 1u)) return 0;
    bw->buf[bw->len++] = (uint8_t)(bw->bitbuf & 0xFFu);
    bw->bitbuf >>= 8;
    bw->bitcount -= 8;
  }
  return 1;
}

static int bw_write_bits_msb(bit_writer *bw, uint32_t code, int nbits) {
  uint32_t rev = 0u;
  for (int i = 0; i < nbits; i++) {
    rev = (rev << 1) | ((code >> i) & 1u);
  }
  return bw_write_bits_lsb(bw, rev, nbits);
}

static int bw_flush(bit_writer *bw) {
  if (bw->bitcount > 0) {
    if (!bw_reserve(bw, 1u)) return 0;
    bw->buf[bw->len++] = (uint8_t)(bw->bitbuf & 0xFFu);
    bw->bitbuf = 0u;
    bw->bitcount = 0;
  }
  return 1;
}

static int emit_fixed_lit(bit_writer *bw, uint32_t sym) {
  if (sym <= 143u) {
    return bw_write_bits_msb(bw, 0x30u + sym, 8);
  }
  if (sym <= 255u) {
    return bw_write_bits_msb(bw, 0x190u + (sym - 144u), 9);
  }
  if (sym <= 279u) {
    return bw_write_bits_msb(bw, sym - 256u, 7);
  }
  return bw_write_bits_msb(bw, 0xC0u + (sym - 280u), 8);
}

static int emit_fixed_len(bit_writer *bw, uint32_t length) {
  static const uint16_t len_base[29] = {
    3, 4, 5, 6, 7, 8, 9, 10, 11, 13,
    15, 17, 19, 23, 27, 31, 35, 43, 51, 59,
    67, 83, 99, 115, 131, 163, 195, 227, 258
  };
  static const uint8_t len_extra[29] = {
    0, 0, 0, 0, 0, 0, 0, 0, 1, 1,
    1, 1, 2, 2, 2, 2, 3, 3, 3, 3,
    4, 4, 4, 4, 5, 5, 5, 5, 0
  };
  for (int i = 0; i < 29; i++) {
    uint32_t base = len_base[i];
    uint32_t extra = len_extra[i];
    uint32_t top = (i == 28) ? 258u : (uint32_t)len_base[i + 1] - 1u;
    if (length >= base && length <= top) {
      if (!emit_fixed_lit(bw, 257u + (uint32_t)i)) return 0;
      if (extra > 0u) return bw_write_bits_lsb(bw, length - base, (int)extra);
      return 1;
    }
  }
  return 0;
}

static int emit_fixed_dist(bit_writer *bw, uint32_t dist) {
  static const uint16_t dist_base[30] = {
    1, 2, 3, 4, 5, 7, 9, 13, 17, 25,
    33, 49, 65, 97, 129, 193, 257, 385, 513, 769,
    1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577
  };
  static const uint8_t dist_extra[30] = {
    0, 0, 0, 0, 1, 1, 2, 2, 3, 3,
    4, 4, 5, 5, 6, 6, 7, 7, 8, 8,
    9, 9, 10, 10, 11, 11, 12, 12, 13, 13
  };
  for (int i = 0; i < 30; i++) {
    uint32_t base = dist_base[i];
    uint32_t extra = dist_extra[i];
    uint32_t top = (i == 29) ? 32768u : (uint32_t)dist_base[i + 1] - 1u;
    if (dist >= base && dist <= top) {
      if (!bw_write_bits_msb(bw, (uint32_t)i, 5)) return 0;
      if (extra > 0u) return bw_write_bits_lsb(bw, dist - base, (int)extra);
      return 1;
    }
  }
  return 0;
}

static uint32_t hash3(const uint8_t *p) {
  return (((uint32_t)p[0] << 10) ^ ((uint32_t)p[1] << 5) ^ (uint32_t)p[2]) & 4095u;
}

static int deflate_stored(const uint8_t *in, size_t in_len, uint8_t **out_data, size_t *out_len) {
  size_t num_blocks = in_len == 0u ? 1u : (in_len + 65534u) / 65535u;
  size_t total = in_len + num_blocks * 5u;
  uint8_t *buf = (uint8_t *)malloc(total ? total : 5u);
  if (!buf) return 0;
  size_t out_pos = 0u;
  size_t in_pos = 0u;
  for (size_t b = 0u; b < num_blocks; b++) {
    size_t chunk = in_len - in_pos;
    if (chunk > 65535u) chunk = 65535u;
    int final = (in_pos + chunk == in_len) ? 1 : 0;
    uint16_t len16 = (uint16_t)chunk;
    uint16_t nlen16 = (uint16_t)(~len16);
    buf[out_pos++] = (uint8_t)final;
    buf[out_pos++] = (uint8_t)(len16 & 0xFFu);
    buf[out_pos++] = (uint8_t)(len16 >> 8);
    buf[out_pos++] = (uint8_t)(nlen16 & 0xFFu);
    buf[out_pos++] = (uint8_t)(nlen16 >> 8);
    if (chunk > 0u) memcpy(buf + out_pos, in + in_pos, chunk);
    out_pos += chunk;
    in_pos += chunk;
  }
  *out_data = buf;
  *out_len = out_pos;
  return 1;
}

int dp_deflate_raw(const uint8_t *in, size_t in_len, uint8_t **out_data, size_t *out_len) {
  if (!out_data || !out_len) return 0;
  *out_data = NULL;
  *out_len = 0u;
  if (in_len > 0u && !in) return 0;

  bit_writer bw;
  memset(&bw, 0, sizeof bw);
  /* BFINAL=1 (1 bit LSB), BTYPE=01 fixed Huffman (2 bits LSB). */
  if (!bw_write_bits_lsb(&bw, 1u, 1) || !bw_write_bits_lsb(&bw, 1u, 2)) {
    free(bw.buf);
    return 0;
  }

  int32_t *head = (int32_t *)malloc(4096u * sizeof *head);
  int32_t *prev = (int32_t *)malloc(32768u * sizeof *prev);
  if (!head || !prev) {
    free(head);
    free(prev);
    free(bw.buf);
    return 0;
  }
  for (size_t i = 0u; i < 4096u; i++) head[i] = -1;
  for (size_t i = 0u; i < 32768u; i++) prev[i] = -1;

  size_t pos = 0u;
  int ok = 1;
  while (pos < in_len) {
    uint32_t best_len = 0u;
    uint32_t best_dist = 0u;
    if (pos + 3u <= in_len) {
      uint32_t h = hash3(in + pos);
      int32_t cand = head[h];
      prev[pos & 32767u] = cand;
      head[h] = (int32_t)pos;

      int steps = 0;
      while (cand >= 0 && (size_t)cand < pos && (pos - (size_t)cand) <= 32768u && steps < 64) {
        size_t max_len = in_len - pos;
        if (max_len > 258u) max_len = 258u;
        const uint8_t *a = in + (size_t)cand;
        const uint8_t *b = in + pos;
        if (a[0] == b[0] && a[1] == b[1] && a[2] == b[2]) {
          uint32_t mlen = 3u;
          while (mlen < (uint32_t)max_len && a[mlen] == b[mlen]) mlen++;
          if (mlen > best_len) {
            best_len = mlen;
            best_dist = (uint32_t)(pos - (size_t)cand);
            if (best_len == 258u) break;
          }
        }
        int32_t next_cand = prev[(size_t)cand & 32767u];
        if (next_cand >= cand) break;
        cand = next_cand;
        steps++;
      }
    }

    if (best_len >= 3u) {
      if (!emit_fixed_len(&bw, best_len) || !emit_fixed_dist(&bw, best_dist)) {
        ok = 0;
        break;
      }
      for (uint32_t k = 1u; k < best_len; k++) {
        size_t np = pos + k;
        if (np + 3u <= in_len) {
          uint32_t nh = hash3(in + np);
          prev[np & 32767u] = head[nh];
          head[nh] = (int32_t)np;
        }
      }
      pos += best_len;
    } else {
      if (!emit_fixed_lit(&bw, in[pos])) {
        ok = 0;
        break;
      }
      pos++;
    }
  }
  free(head);
  free(prev);

  if (!ok || !emit_fixed_lit(&bw, 256u) || !bw_flush(&bw)) {
    free(bw.buf);
    return 0;
  }

  size_t stored_est = in_len + (in_len == 0u ? 1u : (in_len + 65534u) / 65535u) * 5u;
  if (in_len > 0u && bw.len > stored_est) {
    uint8_t *sbuf = NULL;
    size_t slen = 0u;
    if (deflate_stored(in, in_len, &sbuf, &slen)) {
      free(bw.buf);
      *out_data = sbuf;
      *out_len = slen;
      return 1;
    }
  }

  *out_data = bw.buf;
  *out_len = bw.len;
  return 1;
}

int dp_base64_encode(const uint8_t *in, size_t in_len, char **out_str, size_t *out_len) {
  static const char B64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  if (!out_str || !out_len) return 0;
  *out_str = NULL;
  *out_len = 0u;
  if (in_len > 0u && !in) return 0;

  size_t elen = ((in_len + 2u) / 3u) * 4u;
  char *out = (char *)malloc(elen + 1u);
  if (!out) return 0;

  size_t oi = 0u;
  for (size_t i = 0u; i < in_len; i += 3u) {
    uint32_t a = in[i];
    uint32_t b = (i + 1u < in_len) ? in[i + 1u] : 0u;
    uint32_t c = (i + 2u < in_len) ? in[i + 2u] : 0u;
    uint32_t tri = (a << 16) | (b << 8) | c;
    out[oi++] = B64[(tri >> 18) & 0x3Fu];
    out[oi++] = B64[(tri >> 12) & 0x3Fu];
    out[oi++] = (i + 1u < in_len) ? B64[(tri >> 6) & 0x3Fu] : '=';
    out[oi++] = (i + 2u < in_len) ? B64[tri & 0x3Fu] : '=';
  }
  out[oi] = '\0';
  *out_str = out;
  *out_len = oi;
  return 1;
}

/* --- Dynamic String Builder & Base-36 Packing --------------------------------------------- */

typedef struct str_buf {
  char *data;
  size_t len;
  size_t cap;
} str_buf;

static int sb_append(str_buf *sb, const char *src, size_t n) {
  if (!sb || n > (4u * 1024u * 1024u) || sb->len > (4u * 1024u * 1024u) - n) return 0;
  size_t need = sb->len + n + 1u;
  if (need > sb->cap) {
    size_t ncap = sb->cap ? sb->cap * 2u : 256u;
    while (ncap < need) ncap *= 2u;
    char *nb = (char *)realloc(sb->data, ncap);
    if (!nb) return 0;
    sb->data = nb;
    sb->cap = ncap;
  }
  if (n > 0u) memcpy(sb->data + sb->len, src, n);
  sb->len += n;
  sb->data[sb->len] = '\0';
  return 1;
}

static int sb_append_cstr(str_buf *sb, const char *s) {
  return s ? sb_append(sb, s, strlen(s)) : 1;
}

static int sb_append_json_str(str_buf *sb, const char *s) {
  if (!sb_append(sb, "\"", 1u)) return 0;
  for (const unsigned char *p = (const unsigned char *)(s ? s : ""); *p; p++) {
    unsigned char ch = *p;
    if (ch == '"' || ch == '\\') {
      char esc[2] = { '\\', (char)ch };
      if (!sb_append(sb, esc, 2u)) return 0;
    } else if (ch == '\n') {
      if (!sb_append(sb, "\\n", 2u)) return 0;
    } else if (ch == '\r') {
      if (!sb_append(sb, "\\r", 2u)) return 0;
    } else if (ch == '\t') {
      if (!sb_append(sb, "\\t", 2u)) return 0;
    } else if (ch < 0x20u) {
      char esc[7];
      snprintf(esc, sizeof esc, "\\u%04x", (unsigned)ch);
      if (!sb_append(sb, esc, 6u)) return 0;
    } else {
      char c = (char)ch;
      if (!sb_append(sb, &c, 1u)) return 0;
    }
  }
  return sb_append(sb, "\"", 1u);
}

static void u32_to_base36(uint32_t v, char *out, size_t out_sz) {
  static const char DIGITS[] = "0123456789abcdefghijklmnopqrstuvwxyz";
  char tmp[16];
  size_t pos = 0u;
  if (v == 0u) {
    tmp[pos++] = '0';
  } else {
    while (v > 0u && pos < sizeof tmp) {
      tmp[pos++] = DIGITS[v % 36u];
      v /= 36u;
    }
  }
  size_t o = 0u;
  while (pos > 0u && o + 1u < out_sz) out[o++] = tmp[--pos];
  out[o] = '\0';
}

int dp_report_pack_held(
  const dp_report_session *session,
  char out_buttons[DP_REPORT_MOST_BUTTONS][24],
  uint32_t *out_button_count,
  char **out_held,
  char *err,
  size_t err_size
) {
  if (!session || !out_buttons || !out_button_count || !out_held) return 0;
  *out_button_count = 0u;
  *out_held = NULL;

  int map_idx[DP_REPORT_MOST_BUTTONS];
  for (uint32_t i = 0u; i < DP_REPORT_MOST_BUTTONS; i++) {
    map_idx[i] = -1;
    out_buttons[i][0] = '\0';
  }

  str_buf sb;
  memset(&sb, 0, sizeof sb);
  if (!sb_append(&sb, "", 0u)) {
    set_err(err, err_size, "Out of memory.");
    return 0;
  }

  uint32_t last_frame = 0u;
  for (uint32_t ci = 0u; ci < session->change_count; ci++) {
    const dp_report_change *ch = &session->changes[ci];
    if (ch->frame >= session->frames) continue;
    if (ci > 0u && ch->frame <= last_frame) continue;

    uint32_t packed_mask = 0u;
    for (uint32_t bi = 0u; bi < session->button_count; bi++) {
      if ((ch->mask & (1u << bi)) == 0u) continue;
      if (map_idx[bi] < 0) {
        if (*out_button_count >= DP_REPORT_MOST_BUTTONS) {
          free(sb.data);
          set_err(err, err_size, "Too many buttons.");
          return 0;
        }
        int at = (int)(*out_button_count)++;
        map_idx[bi] = at;
        snprintf(out_buttons[at], 24u, "%s", session->button_names[bi]);
      }
      packed_mask |= (1u << (uint32_t)map_idx[bi]);
    }

    char gap_s[16], mask_s[16], entry[36];
    u32_to_base36(ch->frame - last_frame, gap_s, sizeof gap_s);
    u32_to_base36(packed_mask, mask_s, sizeof mask_s);
    snprintf(entry, sizeof entry, "%s%s.%s", sb.len > 0u ? "," : "", gap_s, mask_s);
    if (!sb_append_cstr(&sb, entry)) {
      free(sb.data);
      set_err(err, err_size, "Out of memory.");
      return 0;
    }
    if (sb.len > DP_REPORT_MOST_PACKED) {
      free(sb.data);
      set_err(err, err_size, "It's too long to send.");
      return 0;
    }
    last_frame = ch->frame;
  }

  *out_held = sb.data;
  return 1;
}

static int pack_initial_save_b64(
  const dp_report_session *session,
  char **out_b64,
  int *out_kept_save
) {
  *out_b64 = NULL;
  *out_kept_save = session->kept_save ? 1 : 0;
  if (!session->initial_save || session->initial_save_size == 0u) return 1;
  *out_kept_save = 1;
  if (session->initial_save_size > DP_REPORT_MOST_SAVE_BYTES) return 1;

  uint8_t *zdata = NULL;
  size_t zlen = 0u;
  if (!dp_deflate_raw(session->initial_save, session->initial_save_size, &zdata, &zlen)) {
    return 0;
  }
  char *b64 = NULL;
  size_t b64len = 0u;
  int ok = dp_base64_encode(zdata, zlen, &b64, &b64len);
  free(zdata);
  if (!ok) return 0;

  if (b64len > DP_REPORT_MOST_SAVES_PACKED) {
    /* Mirrors packSaves() in kit/gba/report.js: drop saves[] but preserve keptSave: true. */
    free(b64);
    *out_b64 = NULL;
    return 1;
  }
  *out_b64 = b64;
  return 1;
}

int dp_report_build_json(
  const dp_report_session *session,
  dp_report_reason reason,
  int require_min_frames,
  char **out_json,
  size_t *out_json_len,
  char *err,
  size_t err_size
) {
  if (!session || !out_json || !out_json_len) return 0;
  *out_json = NULL;
  *out_json_len = 0u;

  if (require_min_frames && session->frames < DP_REPORT_FEWEST_FRAMES) {
    set_err(err, err_size, DP_REPORT_TOO_SHORT_MSG);
    return 0;
  }
  if (session->frames > DP_REPORT_MOST_FRAMES) {
    set_err(err, err_size, "It's too long to send.");
    return 0;
  }

  char packed_buttons[DP_REPORT_MOST_BUTTONS][24];
  uint32_t packed_btn_count = 0u;
  char *held = NULL;
  if (!dp_report_pack_held(session, packed_buttons, &packed_btn_count, &held, err, err_size)) {
    return 0;
  }

  char *save_b64 = NULL;
  int kept_save = 0;
  if (!pack_initial_save_b64(session, &save_b64, &kept_save)) {
    free(held);
    set_err(err, err_size, "Could not compress save memory.");
    return 0;
  }

  str_buf sb;
  memset(&sb, 0, sizeof sb);
  int ok = 1;
  ok &= sb_append_cstr(&sb, "{\"game\":");
  ok &= sb_append_json_str(&sb, session->game_version);
  ok &= sb_append_cstr(&sb, ",\"reason\":");
  ok &= sb_append_json_str(&sb, dp_report_reason_id(reason));
  ok &= sb_append_cstr(&sb, ",\"start\":");
  ok &= sb_append_json_str(&sb, session->start_point);
  ok &= sb_append_cstr(&sb, kept_save ? ",\"keptSave\":true,\"saves\":[" : ",\"keptSave\":false,\"saves\":[");
  if (save_b64 && session->save_key[0]) {
    ok &= sb_append_cstr(&sb, "{\"key\":");
    ok &= sb_append_json_str(&sb, session->save_key);
    ok &= sb_append_cstr(&sb, ",\"packed\":");
    ok &= sb_append_json_str(&sb, save_b64);
    ok &= sb_append_cstr(&sb, "}");
  }
  char frames_buf[32];
  snprintf(frames_buf, sizeof frames_buf, ",\"frames\":%llu", (unsigned long long)session->frames);
  ok &= sb_append_cstr(&sb, "]");
  ok &= sb_append_cstr(&sb, frames_buf);
  ok &= sb_append_cstr(&sb, ",\"buttons\":[");
  for (uint32_t i = 0u; i < packed_btn_count; i++) {
    if (i > 0u) ok &= sb_append_cstr(&sb, ",");
    ok &= sb_append_json_str(&sb, packed_buttons[i]);
  }
  ok &= sb_append_cstr(&sb, "],\"held\":");
  ok &= sb_append_json_str(&sb, held);
  ok &= sb_append_cstr(&sb, "}");

  free(held);
  free(save_b64);
  if (!ok) {
    free(sb.data);
    set_err(err, err_size, "Out of memory.");
    return 0;
  }
  *out_json = sb.data;
  *out_json_len = sb.len;
  return 1;
}

/* --- Atomic File I/O & Local Recording Writer --------------------------------------------- */

static int mkdir_mode(const char *dir, int restricted_0700) {
#ifdef _WIN32
  (void)restricted_0700;
  if (_mkdir(dir) == 0) return 1;
  return errno == EEXIST;
#else
  mode_t m = restricted_0700 ? 0700 : 0755;
  if (mkdir(dir, m) == 0) {
    if (restricted_0700) (void)chmod(dir, 0700);
    return 1;
  }
  if (errno == EEXIST) {
    struct stat st;
    if (stat(dir, &st) == 0 && S_ISDIR(st.st_mode)) {
      if (restricted_0700) (void)chmod(dir, 0700);
      return 1;
    }
  }
  return 0;
#endif
}

static int ensure_dir_tree(const char *dir_path, int leaf_0700) {
  char buf[DP_PROFILE_PATH_MAX];
  if (!dir_path || !dir_path[0] || snprintf(buf, sizeof buf, "%s", dir_path) >= (int)sizeof buf) return 0;
  size_t len = strlen(buf);
  while (len > 1u && (buf[len - 1u] == '/' || buf[len - 1u] == '\\')) buf[--len] = '\0';
  for (size_t i = 1u; i < len; i++) {
    if (buf[i] == '/' || buf[i] == '\\') {
#ifdef _WIN32
      if (i == 2u && buf[1] == ':') continue;
#endif
      char saved = buf[i];
      buf[i] = '\0';
      if (!mkdir_mode(buf, 0)) return 0;
      buf[i] = saved;
    }
  }
  return mkdir_mode(buf, leaf_0700);
}

static int write_file_atomic(const char *path, const void *data, size_t len, int mode_0600, char *err, size_t err_size) {
  if (!path || !path[0]) return 0;
  char tmp[DP_PROFILE_PATH_MAX];
#ifdef _WIN32
  unsigned long pid = (unsigned long)_getpid();
#else
  unsigned long pid = (unsigned long)getpid();
#endif
  if (snprintf(tmp, sizeof tmp, "%s.tmp.%lu", path, pid) >= (int)sizeof tmp) {
    set_err(err, err_size, "Report path too long.");
    return 0;
  }

#ifdef _WIN32
  (void)mode_0600;
  FILE *f = fopen(tmp, "wb");
#else
  int fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC, mode_0600 ? 0600 : 0644);
  FILE *f = fd >= 0 ? fdopen(fd, "wb") : NULL;
  if (!f && fd >= 0) close(fd);
#endif
  if (!f) {
    set_err(err, err_size, "Could not open report file for writing.");
    return 0;
  }
  if (len > 0u && fwrite(data, 1u, len, f) != len) {
    fclose(f);
    remove(tmp);
    set_err(err, err_size, "Failed writing report file.");
    return 0;
  }
  int synced = (fflush(f) == 0);
#ifdef _WIN32
  synced = synced && (_commit(_fileno(f)) == 0);
#else
  synced = synced && (fsync(fileno(f)) == 0);
#endif
  if (fclose(f) != 0 || !synced) {
    remove(tmp);
    set_err(err, err_size, "Failed flushing report file.");
    return 0;
  }
#ifndef _WIN32
  if (mode_0600) (void)chmod(tmp, 0600);
  if (rename(tmp, path) != 0) {
    remove(tmp);
    set_err(err, err_size, "Failed saving report file.");
    return 0;
  }
#else
  if (!MoveFileExA(tmp, path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
    remove(tmp);
    set_err(err, err_size, "Failed saving report file.");
    return 0;
  }
#endif
  return 1;
}

static void utc_ymd_hms(int *y, int *mo, int *d, int *h, int *mi, int *s) {
  time_t now = time(NULL);
  const struct tm *tm = NULL;
#ifdef _WIN32
  tm = gmtime(&now);
#else
  struct tm tmbuf;
  tm = gmtime_r(&now, &tmbuf);
#endif
  if (tm) {
    *y = tm->tm_year + 1900;
    *mo = tm->tm_mon + 1;
    *d = tm->tm_mday;
    *h = tm->tm_hour;
    *mi = tm->tm_min;
    *s = tm->tm_sec;
  } else {
    *y = 2026;
    *mo = 1;
    *d = 1;
    *h = 0;
    *mi = 0;
    *s = 0;
  }
}

static const char *path_basename_c(const char *p) {
  const char *last = p;
  for (const char *q = p; q && *q; q++) {
    if (*q == '/' || *q == '\\') last = q + 1;
  }
  return last;
}

int dp_report_save_files(
  const dp_report_session *session,
  dp_report_reason reason,
  const char *out_json_path,
  char *err,
  size_t err_size
) {
  if (!session || !out_json_path || !out_json_path[0]) {
    set_err(err, err_size, "Missing report output path.");
    return 0;
  }
  if (session->frames == 0u) {
    set_err(err, err_size, "Play a game first before saving a report.");
    return 0;
  }

  /* Create parent directories when specified. */
  const char *last_sep = NULL;
  for (const char *p = out_json_path; *p; p++) {
    if (*p == '/' || *p == '\\') last_sep = p;
  }
  if (last_sep && last_sep > out_json_path) {
    char dir[DP_PROFILE_PATH_MAX];
    size_t dlen = (size_t)(last_sep - out_json_path);
    if (dlen >= sizeof dir) {
      set_err(err, err_size, "Report folder path too long.");
      return 0;
    }
    memcpy(dir, out_json_path, dlen);
    dir[dlen] = '\0';
    if (!ensure_dir_tree(dir, 1)) {
      set_err(err, err_size, "Can't create report folder.");
      return 0;
    }
  }

  char sav_path[DP_PROFILE_PATH_MAX];
  char sav_name[DP_PROFILE_PATH_MAX];
  int write_sav = (session->initial_save && session->initial_save_size > 0u && session->save_key[0]);
  if (write_sav) {
    size_t plen = strlen(out_json_path);
    size_t stem_len = plen;
    if (plen > 5u && strcmp(out_json_path + plen - 5u, ".json") == 0) stem_len = plen - 5u;
    if (stem_len + 2u + strlen(session->save_key) + 5u >= sizeof sav_path) {
      set_err(err, err_size, "Report save path too long.");
      return 0;
    }
    memcpy(sav_path, out_json_path, stem_len);
    snprintf(sav_path + stem_len, sizeof sav_path - stem_len, ".%s.sav", session->save_key);
    const char *base_sav = path_basename_c(sav_path);
    snprintf(sav_name, sizeof sav_name, "%s", base_sav);
    if (!write_file_atomic(sav_path, session->initial_save, session->initial_save_size, 1, err, err_size)) {
      return 0;
    }
  }

  int y, mo, d, h, mi, s;
  utc_ymd_hms(&y, &mo, &d, &h, &mi, &s);
  char day[48];
  snprintf(day, sizeof day, "%04d-%02d-%02d", y, mo, d);
  char reason_lower[64];
  snprintf(reason_lower, sizeof reason_lower, "%s", dp_report_reason_label(reason));
  if (reason_lower[0]) reason_lower[0] = (char)tolower((unsigned char)reason_lower[0]);

  char about[512];
  snprintf(
    about, sizeof about,
    "A player's report of %s, kept from the launcher on %s: %s. Say what it plays once it's been looked at.",
    session->game_version, day, reason_lower
  );

  str_buf sb;
  memset(&sb, 0, sizeof sb);
  int ok = 1;
  ok &= sb_append_cstr(&sb, "{\n  \"about\": ");
  ok &= sb_append_json_str(&sb, about);
  if (session->start_point[0]) {
    ok &= sb_append_cstr(&sb, ",\n  \"start\": ");
    ok &= sb_append_json_str(&sb, session->start_point);
  }
  char frames_line[64];
  snprintf(frames_line, sizeof frames_line, ",\n  \"frames\": %llu,\n  \"held\": [\n", (unsigned long long)session->frames);
  ok &= sb_append_cstr(&sb, frames_line);

  for (uint32_t ci = 0u; ci < session->change_count; ci++) {
    const dp_report_change *ch = &session->changes[ci];
    if (ch->frame >= session->frames) continue;
    char head[32];
    snprintf(head, sizeof head, "    [%u,[", (unsigned)ch->frame);
    ok &= sb_append_cstr(&sb, head);
    int first_b = 1;
    for (uint32_t bi = 0u; bi < session->button_count; bi++) {
      if ((ch->mask & (1u << bi)) == 0u) continue;
      if (!first_b) ok &= sb_append_cstr(&sb, ",");
      ok &= sb_append_json_str(&sb, session->button_names[bi]);
      first_b = 0;
    }
    ok &= sb_append_cstr(&sb, ci + 1u < session->change_count && session->changes[ci + 1u].frame < session->frames ? "]],\n" : "]]\n");
  }
  ok &= sb_append_cstr(&sb, "  ]");
  if (write_sav) {
    ok &= sb_append_cstr(&sb, ",\n  \"saves\": {");
    ok &= sb_append_json_str(&sb, session->save_key);
    ok &= sb_append_cstr(&sb, ": ");
    ok &= sb_append_json_str(&sb, sav_name);
    ok &= sb_append_cstr(&sb, "}");
  }
  ok &= sb_append_cstr(&sb, "\n}\n");

  if (!ok) {
    free(sb.data);
    set_err(err, err_size, "Out of memory.");
    return 0;
  }
  int w_ok = write_file_atomic(out_json_path, sb.data, sb.len, 1, err, err_size);
  free(sb.data);
  return w_ok;
}

int dp_report_save_to_profile(
  const dp_report_session *session,
  dp_report_reason reason,
  const char *reports_dir,
  char *out_json_path,
  size_t out_json_size,
  char *err,
  size_t err_size
) {
  if (!session || !reports_dir || !reports_dir[0] || !out_json_path || out_json_size < 32u) {
    set_err(err, err_size, "Missing profile reports folder.");
    return 0;
  }
  if (!ensure_dir_tree(reports_dir, 1)) {
    set_err(err, err_size, "Can't create reports folder.");
    return 0;
  }

  int y, mo, d, h, mi, s;
  utc_ymd_hms(&y, &mo, &d, &h, &mi, &s);

  char slug[48];
  char raw[96];
  snprintf(raw, sizeof raw, "%s", session->game_version);
  char *slash = strchr(raw, '/');
  if (slash) *slash = '\0';
  sanitize_slug_part(raw, 40u, slug, sizeof slug);

#ifdef _WIN32
  char sep = '\\';
#else
  char sep = '/';
#endif
  size_t rlen = strlen(reports_dir);
  while (rlen > 1u && (reports_dir[rlen - 1u] == '/' || reports_dir[rlen - 1u] == '\\')) rlen--;

  for (unsigned seq = 0u; seq < 100u; seq++) {
    int n;
    if (seq == 0u) {
      n = snprintf(
        out_json_path, out_json_size,
        "%.*s%creport-%04d-%02d-%02d-%02d%02d%02d-%s.json",
        (int)rlen, reports_dir, sep, y, mo, d, h, mi, s, slug
      );
    } else {
      n = snprintf(
        out_json_path, out_json_size,
        "%.*s%creport-%04d-%02d-%02d-%02d%02d%02d-%s-%u.json",
        (int)rlen, reports_dir, sep, y, mo, d, h, mi, s, slug, seq
      );
    }
    if (n <= 0 || (size_t)n >= out_json_size) {
      set_err(err, err_size, "Report path too long.");
      return 0;
    }
    FILE *chk = fopen(out_json_path, "rb");
    if (chk) {
      fclose(chk);
      continue;
    }
    return dp_report_save_files(session, reason, out_json_path, err, err_size);
  }
  set_err(err, err_size, "Could not pick a unique report filename.");
  return 0;
}

/* --- Explicit Report Sender & Response JSON Helpers --------------------------------------- */

typedef struct json_cur {
  const char *p;
  const char *end;
} json_cur;

static void skip_ws(json_cur *jc) {
  while (jc->p < jc->end) {
    char c = *jc->p;
    if (c == ' ' || c == '\t' || c == '\r' || c == '\n') jc->p++;
    else break;
  }
}

static int parse_jstr(json_cur *jc, char *out, size_t out_sz) {
  skip_ws(jc);
  if (jc->p >= jc->end || *jc->p != '"') return 0;
  jc->p++;
  size_t o = 0u;
  while (jc->p < jc->end) {
    unsigned char c = (unsigned char)*jc->p++;
    if (c == '"') {
      if (out && out_sz) out[o] = '\0';
      return 1;
    }
    if (c < 0x20u) return 0;
    if (c == '\\') {
      if (jc->p >= jc->end) return 0;
      unsigned char esc = (unsigned char)*jc->p++;
      if (esc == 'n') c = '\n';
      else if (esc == 'r') c = '\r';
      else if (esc == 't') c = '\t';
      else c = esc;
    }
    if (out && o + 1u < out_sz) out[o++] = (char)c;
  }
  return 0;
}

static int skip_jval(json_cur *jc, int depth) {
  if (depth > 8) return 0;
  skip_ws(jc);
  if (jc->p >= jc->end) return 0;
  char c = *jc->p;
  if (c == '"') return parse_jstr(jc, NULL, 0u);
  if (c == '{') {
    jc->p++;
    skip_ws(jc);
    if (jc->p < jc->end && *jc->p == '}') {
      jc->p++;
      return 1;
    }
    for (;;) {
      if (!parse_jstr(jc, NULL, 0u)) return 0;
      skip_ws(jc);
      if (jc->p >= jc->end || *jc->p != ':') return 0;
      jc->p++;
      if (!skip_jval(jc, depth + 1)) return 0;
      skip_ws(jc);
      if (jc->p >= jc->end) return 0;
      if (*jc->p == '}') {
        jc->p++;
        return 1;
      }
      if (*jc->p != ',') return 0;
      jc->p++;
    }
  }
  if (c == '[') {
    jc->p++;
    skip_ws(jc);
    if (jc->p < jc->end && *jc->p == ']') {
      jc->p++;
      return 1;
    }
    for (;;) {
      if (!skip_jval(jc, depth + 1)) return 0;
      skip_ws(jc);
      if (jc->p >= jc->end) return 0;
      if (*jc->p == ']') {
        jc->p++;
        return 1;
      }
      if (*jc->p != ',') return 0;
      jc->p++;
    }
  }
  while (jc->p < jc->end) {
    c = *jc->p;
    if (c == ',' || c == '}' || c == ']' || c == ' ' || c == '\t' || c == '\r' || c == '\n') break;
    jc->p++;
  }
  return 1;
}

static void parse_open_response(const char *body, size_t len, int *out_open, char *out_key, size_t key_sz) {
  *out_open = 0;
  out_key[0] = '\0';
  json_cur jc = { body, body + len };
  skip_ws(&jc);
  if (jc.p >= jc.end || *jc.p != '{') return;
  jc.p++;
  skip_ws(&jc);
  if (jc.p < jc.end && *jc.p == '}') return;
  for (;;) {
    char key[64];
    if (!parse_jstr(&jc, key, sizeof key)) return;
    skip_ws(&jc);
    if (jc.p >= jc.end || *jc.p != ':') return;
    jc.p++;
    skip_ws(&jc);
    if (strcmp(key, "open") == 0) {
      if (jc.end - jc.p >= 4 && strncmp(jc.p, "true", 4) == 0) {
        *out_open = 1;
        jc.p += 4;
      } else if (jc.end - jc.p >= 5 && strncmp(jc.p, "false", 5) == 0) {
        *out_open = 0;
        jc.p += 5;
      } else if (!skip_jval(&jc, 1)) return;
    } else if (strcmp(key, "sitekey") == 0) {
      if (jc.end - jc.p >= 4 && strncmp(jc.p, "null", 4) == 0) {
        out_key[0] = '\0';
        jc.p += 4;
      } else if (*jc.p == '"') {
        if (!parse_jstr(&jc, out_key, key_sz)) return;
      } else if (!skip_jval(&jc, 1)) return;
    } else {
      if (!skip_jval(&jc, 1)) return;
    }
    skip_ws(&jc);
    if (jc.p >= jc.end || *jc.p == '}') return;
    if (*jc.p != ',') return;
    jc.p++;
  }
}

static void parse_error_field(const char *body, size_t len, char *out, size_t out_sz) {
  out[0] = '\0';
  if (!body || !len) return;
  json_cur jc = { body, body + len };
  skip_ws(&jc);
  if (jc.p >= jc.end || *jc.p != '{') return;
  jc.p++;
  skip_ws(&jc);
  if (jc.p < jc.end && *jc.p == '}') return;
  for (;;) {
    char key[64];
    if (!parse_jstr(&jc, key, sizeof key)) return;
    skip_ws(&jc);
    if (jc.p >= jc.end || *jc.p != ':') return;
    jc.p++;
    skip_ws(&jc);
    if (strcmp(key, "error") == 0 && *jc.p == '"') {
      (void)parse_jstr(&jc, out, out_sz);
      return;
    }
    if (!skip_jval(&jc, 1)) return;
    skip_ws(&jc);
    if (jc.p >= jc.end || *jc.p == '}') return;
    if (*jc.p != ',') return;
    jc.p++;
  }
}

/** Posts the report to the site, with the player's sign-in when `token` isn't NULL, and fills `out_res` with how it went. */
static void post_report(
  const char *norm_url,
  const char *token,
  const char *report_json,
  size_t report_len,
  dp_report_send_result *out_res
) {
  out_res->status = DP_REPORT_SEND_ERROR;
  out_res->http_status = 0;

  str_buf payload;
  memset(&payload, 0, sizeof payload);
  if (!sb_append_cstr(&payload, "{\"report\":") || !sb_append(&payload, report_json, report_len) ||
      !sb_append_cstr(&payload, ",\"token\":\"\"}")) {
    free(payload.data);
    snprintf(out_res->message, sizeof out_res->message, "Out of memory. Saved on this computer.");
    return;
  }

  dp_http_req post_req;
  memset(&post_req, 0, sizeof post_req);
  post_req.method = "POST";
  post_req.server_url = norm_url;
  post_req.path_query = "/api/reports";
  post_req.bearer_token = token;
  post_req.json_body = payload.data;
  post_req.body_len = payload.len;
  post_req.timeout_ms = DP_NET_DEFAULT_TIMEOUT_MS;

  dp_http_res post_res;
  memset(&post_res, 0, sizeof post_res);
  char net_err[256];
  int req_ok = dp_http_request(&post_req, &post_res, net_err, sizeof net_err);
  free(payload.data);
  if (!req_ok) {
    snprintf(out_res->message, sizeof out_res->message, "Couldn't reach the site. Saved on this computer.");
    return;
  }

  out_res->http_status = post_res.status_code;
  char srv_err[192];
  parse_error_field(post_res.body, post_res.body_len, srv_err, sizeof srv_err);
  dp_http_res_free(&post_res);

  if (out_res->http_status == 200 || out_res->http_status == 201) {
    out_res->status = DP_REPORT_SEND_OK;
    snprintf(out_res->message, sizeof out_res->message, "Report sent. Saved on this computer too.");
  } else if (out_res->http_status == 429) {
    out_res->status = DP_REPORT_SEND_RATE_LIMITED;
    if (srv_err[0]) {
      snprintf(out_res->message, sizeof out_res->message, "%.180s Saved on this computer.", srv_err);
    } else {
      snprintf(out_res->message, sizeof out_res->message, "Too many reports right now. Saved on this computer.");
    }
  } else if (srv_err[0]) {
    snprintf(out_res->message, sizeof out_res->message, "%.180s", srv_err);
  } else {
    snprintf(out_res->message, sizeof out_res->message, "Site returned HTTP %d. Saved on this computer.", out_res->http_status);
  }
}

int dp_report_send(
  const dp_report_session *session,
  dp_report_reason reason,
  const char *server_url,
  const char *app_token,
  const char *reports_dir,
  dp_report_send_result *out_res
) {
  if (!out_res) return 0;
  memset(out_res, 0, sizeof *out_res);
  out_res->status = DP_REPORT_SEND_ERROR;

  if (!session || session->frames < DP_REPORT_FEWEST_FRAMES) {
    out_res->status = DP_REPORT_SEND_TOO_SHORT;
    snprintf(out_res->message, sizeof out_res->message, "%s", DP_REPORT_TOO_SHORT_MSG);
    return 0;
  }

  /* Keep a local copy before talking to the network so nothing is ever lost. */
  if (reports_dir && reports_dir[0]) {
    char serr[256];
    (void)dp_report_save_to_profile(
      session, reason, reports_dir,
      out_res->saved_json_path, sizeof out_res->saved_json_path,
      serr, sizeof serr
    );
  }

  char *report_json = NULL;
  size_t report_len = 0u;
  char jerr[256];
  if (!dp_report_build_json(session, reason, 1, &report_json, &report_len, jerr, sizeof jerr)) {
    out_res->status = (session->frames < DP_REPORT_FEWEST_FRAMES) ? DP_REPORT_SEND_TOO_SHORT : DP_REPORT_SEND_ERROR;
    snprintf(out_res->message, sizeof out_res->message, "%s", jerr[0] ? jerr : "Could not pack report.");
    return 0;
  }

  char norm_url[256];
  const char *raw_url = (server_url && server_url[0]) ? server_url : DP_PROFILE_DEFAULT_SERVER;
  if (!dp_profile_normalize_server_url(raw_url, norm_url, sizeof norm_url)) {
    free(report_json);
    snprintf(out_res->message, sizeof out_res->message, "Invalid server URL. Saved on this computer.");
    return 0;
  }

  if (app_token && app_token[0]) {
    post_report(norm_url, app_token, report_json, report_len, out_res);
    /* a sign-in the site no longer takes leaves the report to go as anyone's */
    if (out_res->http_status != 401 && out_res->http_status != 403) {
      free(report_json);
      return out_res->status == DP_REPORT_SEND_OK;
    }
    out_res->status = DP_REPORT_SEND_ERROR;
    out_res->http_status = 0;
  }

  dp_http_req open_req;
  memset(&open_req, 0, sizeof open_req);
  open_req.method = "GET";
  open_req.server_url = norm_url;
  open_req.path_query = "/api/reports/open";
  open_req.timeout_ms = DP_NET_DEFAULT_TIMEOUT_MS;

  dp_http_res open_res;
  memset(&open_res, 0, sizeof open_res);
  char net_err[256];
  if (!dp_http_request(&open_req, &open_res, net_err, sizeof net_err)) {
    free(report_json);
    snprintf(out_res->message, sizeof out_res->message, "Couldn't reach the site. Saved on this computer.");
    return 0;
  }
  if (open_res.status_code < 200 || open_res.status_code >= 300 || !open_res.body) {
    out_res->http_status = open_res.status_code;
    dp_http_res_free(&open_res);
    free(report_json);
    snprintf(out_res->message, sizeof out_res->message, "Site isn't taking reports right now. Saved on this computer.");
    return 0;
  }

  int is_open = 0;
  parse_open_response(open_res.body, open_res.body_len, &is_open, out_res->sitekey, sizeof out_res->sitekey);
  dp_http_res_free(&open_res);

  if (!is_open) {
    free(report_json);
    out_res->status = DP_REPORT_SEND_CLOSED;
    snprintf(out_res->message, sizeof out_res->message, "Site has hit its daily report limit. Saved on this computer.");
    return 0;
  }
  if (out_res->sitekey[0] != '\0') {
    /* The check that a person sends it only runs in a browser, and is never gone around. */
    free(report_json);
    out_res->status = DP_REPORT_SEND_NEEDS_BROWSER;
    snprintf(out_res->message, sizeof out_res->message, "Sending it takes a browser, or a sign-in. Saved on this computer.");
    return 0;
  }

  post_report(norm_url, NULL, report_json, report_len, out_res);
  free(report_json);
  return out_res->status == DP_REPORT_SEND_OK;
}

static int sb_append_html_attribute(str_buf *sb, const char *text, size_t len) {
  for (size_t i = 0u; i < len; i++) {
    const char *as = text[i] == '&' ? "&amp;" : text[i] == '"' ? "&quot;" : text[i] == '<' ? "&lt;" : text[i] == '>' ? "&gt;" : NULL;
    if (!(as ? sb_append_cstr(sb, as) : sb_append(sb, text + i, 1u))) return 0;
  }
  return 1;
}

int dp_report_hand_over(
  const dp_report_session *session,
  dp_report_reason reason,
  const char *server_url,
  char *out_url,
  size_t out_url_size,
  char *err,
  size_t err_size
) {
  if (out_url && out_url_size) out_url[0] = '\0';
  char norm_url[256];
  if (!dp_profile_normalize_server_url((server_url && server_url[0]) ? server_url : DP_PROFILE_DEFAULT_SERVER, norm_url, sizeof norm_url)) {
    if (err && err_size) snprintf(err, err_size, "Invalid server URL.");
    return 0;
  }
  char *json = NULL;
  size_t len = 0u;
  if (!dp_report_build_json(session, reason, 1, &json, &len, err, err_size)) return 0;

  /* The report is too long for an address, so a form takes it, which sends itself. */
  str_buf page;
  memset(&page, 0, sizeof page);
  int ok = sb_append_cstr(&page, "<!doctype html><html lang=\"en\"><head><meta charset=\"utf-8\"><meta name=\"color-scheme\" content=\"light dark\">"
                                 "<title>Dreamports</title></head><body><form method=\"post\" action=\"") &&
           sb_append_html_attribute(&page, norm_url, strlen(norm_url)) &&
           sb_append_cstr(&page, "/report/\"><input type=\"hidden\" name=\"report\" value=\"") &&
           sb_append_html_attribute(&page, json, len) &&
           sb_append_cstr(&page, "\"><noscript><button>Send report</button></noscript></form>"
                                 "<script>document.forms[0].submit()</script></body></html>");
  free(json);
  if (!ok) {
    free(page.data);
    if (err && err_size) snprintf(err, err_size, "Out of memory.");
    return 0;
  }
  ok = dp_net_serve_page(page.data, page.len, out_url, out_url_size, err, err_size);
  free(page.data);
  return ok;
}
