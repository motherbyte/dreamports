/*
 * Clean-room MIT streaming SHA-1 and disc-image hashing (.cue, CSO/ZSO, CHD
 * v3-v5 with zlib/lzma/huff/flac/cdzl/cdlz/cdfl, ISO, BIN, GCM, and raw files).
 *
 * SPDX-License-Identifier: MIT
 */

#if defined(__APPLE__)
#define _DARWIN_C_SOURCE 1
#elif !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#define _FILE_OFFSET_BITS 64
#endif

#include "disc_hash.h"

#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

static void set_err(char *buf, size_t size, const char *msg) {
  if (!buf || !size) return;
  snprintf(buf, size, "%s", msg ? msg : "error");
}

static uint16_t u16be(const uint8_t *p) { return (uint16_t)(((uint16_t)p[0] << 8) | p[1]); }
static uint32_t u24be(const uint8_t *p) { return ((uint32_t)p[0] << 16) | ((uint32_t)p[1] << 8) | p[2]; }
static uint32_t u32be(const uint8_t *p) {
  return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}
static uint64_t u48be(const uint8_t *p) { return ((uint64_t)u16be(p) << 32) | u32be(p + 2); }
static uint64_t u64be(const uint8_t *p) { return ((uint64_t)u32be(p) << 32) | u32be(p + 4); }

static uint16_t u16le(const uint8_t *p) { return (uint16_t)(p[0] | ((uint16_t)p[1] << 8)); }
static uint32_t u32le(const uint8_t *p) {
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static uint64_t u64le(const uint8_t *p) { return (uint64_t)u32le(p) | ((uint64_t)u32le(p + 4) << 32); }

static int dp_fseek64(FILE *f, uint64_t off) {
#ifdef _WIN32
  if (off > (uint64_t)INT64_MAX) return -1;
  return _fseeki64(f, (__int64)off, SEEK_SET);
#else
  return fseeko(f, (off_t)off, SEEK_SET);
#endif
}

static int file_stat_regular(const char *path, uint64_t *out_size, char *err, size_t err_sz) {
  if (!path || !path[0]) {
    set_err(err, err_sz, "Missing file path.");
    return 0;
  }
#ifdef _WIN32
  struct _stat64 st;
  if (_stat64(path, &st) != 0) {
    snprintf(err, err_sz, "Can't read file %s: %s", path, strerror(errno));
    return 0;
  }
  if ((st.st_mode & _S_IFMT) != _S_IFREG) {
    set_err(err, err_sz, "Expected a file, not a folder.");
    return 0;
  }
  *out_size = st.st_size >= 0 ? (uint64_t)st.st_size : 0u;
#else
  struct stat st;
  if (stat(path, &st) != 0) {
    if (err && err_sz) snprintf(err, err_sz, "Can't read file %s: %s", path, strerror(errno));
    return 0;
  }
  if (!S_ISREG(st.st_mode)) {
    set_err(err, err_sz, "Expected a file, not a folder.");
    return 0;
  }
  *out_size = st.st_size >= 0 ? (uint64_t)st.st_size : 0u;
#endif
  if (*out_size == 0) {
    set_err(err, err_sz, "The copy file is empty.");
    return 0;
  }
  return 1;
}

static int read_exact_at(FILE *f, uint64_t off, uint8_t *buf, size_t len) {
  if (len == 0) return 1;
  if (dp_fseek64(f, off) != 0) return 0;
  size_t done = 0;
  while (done < len) {
    size_t got = fread(buf + done, 1, len - done, f);
    if (got == 0) return 0;
    done += got;
  }
  return 1;
}

/* --- Streaming FIPS 180-4 SHA-1 ------------------------------------------------------------ */

static uint32_t rol32(uint32_t v, int bits) { return (v << bits) | (v >> (32 - bits)); }

static void sha1_transform(uint32_t state[5], const uint8_t block[64]) {
  uint32_t w[80];
  for (int i = 0; i < 16; i++) w[i] = u32be(block + i * 4);
  for (int i = 16; i < 80; i++) w[i] = rol32(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);

  uint32_t a = state[0], b = state[1], c = state[2], d = state[3], e = state[4];
  for (int i = 0; i < 80; i++) {
    uint32_t f = 0, k = 0;
    if (i < 20) {
      f = (b & c) | ((~b) & d);
      k = 0x5A827999u;
    } else if (i < 40) {
      f = b ^ c ^ d;
      k = 0x6ED9EBA1u;
    } else if (i < 60) {
      f = (b & c) | (b & d) | (c & d);
      k = 0x8F1BBCDCu;
    } else {
      f = b ^ c ^ d;
      k = 0xCA62C1D6u;
    }
    uint32_t temp = rol32(a, 5) + f + e + k + w[i];
    e = d;
    d = c;
    c = rol32(b, 30);
    b = a;
    a = temp;
  }

  state[0] += a;
  state[1] += b;
  state[2] += c;
  state[3] += d;
  state[4] += e;
}

void dp_sha1_init(dp_sha1_ctx *ctx) {
  ctx->state[0] = 0x67452301u;
  ctx->state[1] = 0xEFCDAB89u;
  ctx->state[2] = 0x98BADCFEu;
  ctx->state[3] = 0x10325476u;
  ctx->state[4] = 0xC3D2E1F0u;
  ctx->count = 0;
}

void dp_sha1_update(dp_sha1_ctx *ctx, const uint8_t *data, size_t len) {
  if (!ctx || !data || len == 0) return;
  size_t fill = (size_t)(ctx->count & 63u);
  ctx->count += (uint64_t)len;
  size_t at = 0;
  if (fill > 0) {
    size_t take = 64u - fill;
    if (len < take) take = len;
    memcpy(ctx->buffer + fill, data, take);
    at += take;
    if (fill + take == 64u) sha1_transform(ctx->state, ctx->buffer);
  }
  while (at + 64u <= len) {
    sha1_transform(ctx->state, data + at);
    at += 64u;
  }
  if (at < len) memcpy(ctx->buffer, data + at, len - at);
}

void dp_sha1_final_hex(dp_sha1_ctx *ctx, char out_hex[41]) {
  static const char HEX[] = "0123456789abcdef";
  uint64_t total_bits = ctx->count * 8u;
  uint8_t pad = 0x80u;
  dp_sha1_update(ctx, &pad, 1);
  uint8_t zero = 0u;
  while ((ctx->count & 63u) != 56u) dp_sha1_update(ctx, &zero, 1);
  uint8_t len_be[8];
  for (int i = 0; i < 8; i++) len_be[i] = (uint8_t)((total_bits >> ((7 - i) * 8)) & 0xFFu);
  dp_sha1_update(ctx, len_be, 8);
  for (int i = 0; i < 5; i++) {
    uint32_t w = ctx->state[i];
    for (int j = 0; j < 8; j++) out_hex[i * 8 + j] = HEX[(w >> ((7 - j) * 4)) & 0xFu];
  }
  out_hex[40] = '\0';
}

/* --- RFC 1951 raw DEFLATE decoder ----------------------------------------------------------- */

typedef struct inf_table {
  int32_t lookup[32768];
  int max_bits;
} inf_table;

static int inf_build_table(inf_table *t, const uint8_t *lengths, int count) {
  int max_b = 0;
  for (int i = 0; i < count; i++) {
    if (lengths[i] > 15) return 0;
    if (lengths[i] > max_b) max_b = lengths[i];
  }
  if (max_b == 0) max_b = 1;
  t->max_bits = max_b;
  int size = 1 << max_b;
  for (int i = 0; i < size; i++) t->lookup[i] = -1;

  uint16_t hist[16] = {0};
  uint16_t next[16] = {0};
  for (int i = 0; i < count; i++) hist[lengths[i]]++;
  hist[0] = 0;
  uint32_t code = 0;
  for (int len = 1; len < 16; len++) {
    code = (code + hist[len - 1]) << 1;
    next[len] = (uint16_t)code;
  }
  for (int sym = 0; sym < count; sym++) {
    int len = lengths[sym];
    if (!len) continue;
    uint32_t c = next[len]++;
    int rev = 0;
    for (int i = 0; i < len; i++) {
      rev = (rev << 1) | (int)(c & 1u);
      c >>= 1;
    }
    int step = 1 << len;
    for (int at = rev; at < size; at += step) t->lookup[at] = (sym << 4) | len;
  }
  return 1;
}

typedef struct inf_bits {
  const uint8_t *in;
  size_t pos;
  size_t end;
  uint32_t buf;
  int cnt;
} inf_bits;

static int inf_need(inf_bits *b, int bits) {
  while (b->cnt < bits) {
    if (b->pos >= b->end) return 0;
    b->buf |= ((uint32_t)b->in[b->pos++]) << b->cnt;
    b->cnt += 8;
  }
  return 1;
}

static int inf_read(inf_bits *b, int bits, uint32_t *out) {
  if (bits == 0) {
    *out = 0;
    return 1;
  }
  if (!inf_need(b, bits)) return 0;
  *out = b->buf & ((1u << bits) - 1u);
  b->buf >>= bits;
  b->cnt -= bits;
  return 1;
}

static int inf_symbol(inf_bits *b, const inf_table *t, int *out_sym) {
  while (b->cnt < t->max_bits && b->pos < b->end) {
    b->buf |= ((uint32_t)b->in[b->pos++]) << b->cnt;
    b->cnt += 8;
  }
  int32_t entry = t->lookup[b->buf & (uint32_t)((1 << t->max_bits) - 1)];
  if (entry < 0 || (entry & 15) > b->cnt) return 0;
  b->buf >>= (entry & 15);
  b->cnt -= (entry & 15);
  *out_sym = entry >> 4;
  return 1;
}

static int inflate_raw_buf(const uint8_t *in, size_t in_len, uint8_t *out, size_t out_len, char *err, size_t err_sz) {
  static const uint16_t LEN_BASE[29] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
  static const uint8_t LEN_EXTRA[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
  static const uint16_t DIST_BASE[30] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
  static const uint8_t DIST_EXTRA[30] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};
  static const uint8_t ORDER[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};

  inf_table *lit_tab = (inf_table *)malloc(sizeof *lit_tab);
  inf_table *dist_tab = (inf_table *)malloc(sizeof *dist_tab);
  if (!lit_tab || !dist_tab) {
    free(lit_tab);
    free(dist_tab);
    set_err(err, err_sz, "Out of memory during inflate.");
    return 0;
  }

  inf_bits b = {in, 0, in_len, 0u, 0};
  size_t n = 0;
  uint32_t last = 0;

  while (!last) {
    uint32_t btype = 0;
    if (!inf_read(&b, 1, &last) || !inf_read(&b, 2, &btype)) {
      set_err(err, err_sz, "Deflate stream ends early.");
      goto fail;
    }
    if (btype == 0) {
      b.buf = 0;
      b.cnt = 0;
      if (b.pos + 4 > b.end) {
        set_err(err, err_sz, "Deflate uncompressed header truncated.");
        goto fail;
      }
      uint16_t len = u16le(b.in + b.pos);
      uint16_t nlen = u16le(b.in + b.pos + 2);
      if ((uint16_t)(len ^ 0xFFFFu) != nlen) {
        set_err(err, err_sz, "Deflate uncompressed length mismatch.");
        goto fail;
      }
      b.pos += 4;
      if (b.pos + len > b.end || n + len > out_len) {
        set_err(err, err_sz, "Deflate uncompressed block overflows.");
        goto fail;
      }
      memcpy(out + n, b.in + b.pos, len);
      b.pos += len;
      n += len;
      continue;
    }
    if (btype == 1) {
      uint8_t fl[288], fd[30];
      memset(fl, 8, 144);
      memset(fl + 144, 9, 112);
      memset(fl + 256, 7, 24);
      memset(fl + 280, 8, 8);
      memset(fd, 5, 30);
      if (!inf_build_table(lit_tab, fl, 288) || !inf_build_table(dist_tab, fd, 30)) {
        set_err(err, err_sz, "Invalid fixed deflate tables.");
        goto fail;
      }
    } else if (btype == 2) {
      uint32_t hlit_r = 0, hdist_r = 0, hclen_r = 0;
      if (!inf_read(&b, 5, &hlit_r) || !inf_read(&b, 5, &hdist_r) || !inf_read(&b, 4, &hclen_r)) {
        set_err(err, err_sz, "Deflate dynamic header truncated.");
        goto fail;
      }
      int hlit = (int)hlit_r + 257;
      int hdist = (int)hdist_r + 1;
      int hclen = (int)hclen_r + 4;
      if (hlit > 286 || hdist > 30) {
        set_err(err, err_sz, "Invalid deflate table counts.");
        goto fail;
      }
      uint8_t ord_len[19] = {0};
      for (int i = 0; i < hclen; i++) {
        uint32_t v = 0;
        if (!inf_read(&b, 3, &v)) {
          set_err(err, err_sz, "Deflate code-length table truncated.");
          goto fail;
        }
        ord_len[ORDER[i]] = (uint8_t)v;
      }
      if (!inf_build_table(lit_tab, ord_len, 19)) {
        set_err(err, err_sz, "Invalid deflate code-length table.");
        goto fail;
      }
      uint8_t lengths[320];
      memset(lengths, 0, sizeof lengths);
      for (int i = 0; i < hlit + hdist;) {
        int s = 0;
        if (!inf_symbol(&b, lit_tab, &s)) {
          set_err(err, err_sz, "Invalid deflate code-length symbol.");
          goto fail;
        }
        if (s < 16) {
          lengths[i++] = (uint8_t)s;
        } else {
          uint32_t extra = 0;
          int rep = 0;
          int val = 0;
          if (s == 16) {
            if (i == 0 || !inf_read(&b, 2, &extra)) {
              set_err(err, err_sz, "Invalid deflate repeat code.");
              goto fail;
            }
            rep = 3 + (int)extra;
            val = lengths[i - 1];
          } else if (s == 17) {
            if (!inf_read(&b, 3, &extra)) {
              set_err(err, err_sz, "Truncated deflate repeat code.");
              goto fail;
            }
            rep = 3 + (int)extra;
            val = 0;
          } else {
            if (!inf_read(&b, 7, &extra)) {
              set_err(err, err_sz, "Truncated deflate repeat code.");
              goto fail;
            }
            rep = 11 + (int)extra;
            val = 0;
          }
          if (i + rep > hlit + hdist) {
            set_err(err, err_sz, "Deflate lengths overflow table.");
            goto fail;
          }
          for (int k = 0; k < rep; k++) lengths[i++] = (uint8_t)val;
        }
      }
      if (!inf_build_table(lit_tab, lengths, hlit) || !inf_build_table(dist_tab, lengths + hlit, hdist)) {
        set_err(err, err_sz, "Invalid dynamic deflate Huffman tree.");
        goto fail;
      }
    } else {
      set_err(err, err_sz, "Invalid deflate block type.");
      goto fail;
    }

    for (;;) {
      int sym = 0;
      if (!inf_symbol(&b, lit_tab, &sym)) {
        set_err(err, err_sz, "Invalid deflate literal/length symbol.");
        goto fail;
      }
      if (sym < 256) {
        if (n >= out_len) {
          set_err(err, err_sz, "Deflate stream exceeds target size.");
          goto fail;
        }
        out[n++] = (uint8_t)sym;
      } else if (sym == 256) {
        break;
      } else {
        int li = sym - 257;
        if (li < 0 || li >= 29) {
          set_err(err, err_sz, "Invalid deflate length code.");
          goto fail;
        }
        uint32_t lex = 0, dex = 0;
        if (!inf_read(&b, LEN_EXTRA[li], &lex)) {
          set_err(err, err_sz, "Deflate length truncated.");
          goto fail;
        }
        int dsym = 0;
        if (!inf_symbol(&b, dist_tab, &dsym) || dsym < 0 || dsym >= 30) {
          set_err(err, err_sz, "Invalid deflate distance symbol.");
          goto fail;
        }
        if (!inf_read(&b, DIST_EXTRA[dsym], &dex)) {
          set_err(err, err_sz, "Deflate distance truncated.");
          goto fail;
        }
        size_t len = (size_t)LEN_BASE[li] + lex;
        size_t dist = (size_t)DIST_BASE[dsym] + dex;
        if (dist == 0 || dist > n || n + len > out_len) {
          set_err(err, err_sz, "Deflate match reaches outside output buffer.");
          goto fail;
        }
        for (size_t k = 0; k < len; k++, n++) out[n] = out[n - dist];
      }
    }
  }

  free(lit_tab);
  free(dist_tab);
  if (n != out_len) {
    set_err(err, err_sz, "Deflate stream ended before expected size.");
    return 0;
  }
  return 1;

fail:
  free(lit_tab);
  free(dist_tab);
  return 0;
}

/* --- LZ4 block decoder ---------------------------------------------------------------------- */

static int lz4_decode_block(const uint8_t *in, size_t in_len, uint8_t *out, size_t out_len, char *err, size_t err_sz) {
  size_t at = 0, n = 0;
  while (at < in_len) {
    uint8_t token = in[at++];
    size_t lits = token >> 4;
    if (lits == 15u) {
      uint8_t more = 255u;
      while (more == 255u) {
        if (at >= in_len) {
          set_err(err, err_sz, "LZ4 literal length truncated.");
          return 0;
        }
        more = in[at++];
        lits += more;
      }
    }
    if (lits > out_len - n || lits > in_len - at) {
      set_err(err, err_sz, "LZ4 literal block overflows.");
      return 0;
    }
    if (lits) memcpy(out + n, in + at, lits);
    at += lits;
    n += lits;
    if (at >= in_len || n >= out_len) break;
    if (at + 2u > in_len) {
      set_err(err, err_sz, "LZ4 offset truncated.");
      return 0;
    }
    size_t dist = (size_t)in[at] | ((size_t)in[at + 1] << 8);
    at += 2u;
    size_t len = (token & 15u) + 4u;
    if ((token & 15u) == 15u) {
      uint8_t more = 255u;
      while (more == 255u) {
        if (at >= in_len) {
          set_err(err, err_sz, "LZ4 match length truncated.");
          return 0;
        }
        more = in[at++];
        len += more;
      }
    }
    if (dist == 0 || dist > n || len > out_len - n) {
      set_err(err, err_sz, "LZ4 match reaches outside buffer.");
      return 0;
    }
    for (size_t i = 0; i < len; i++, n++) out[n] = out[n - dist];
  }
  if (n != out_len) {
    set_err(err, err_sz, "LZ4 block ended short.");
    return 0;
  }
  return 1;
}

/* --- ECMA-130 CD sync + Reed-Solomon P/Q ECC restoration ------------------------------------ */

static void cd_put_ecc_layer(uint8_t *sector, int base, int majors, int minors, int major_step, int minor_step, int at, const uint8_t *gf_f, const uint8_t *gf_b) {
  int size = majors * minors;
  for (int major = 0; major < majors; major++) {
    int idx = (major >> 1) * major_step + (major & 1);
    uint8_t a = 0, b = 0;
    for (int minor = 0; minor < minors; minor++) {
      uint8_t byte = sector[base + idx];
      idx += minor_step;
      if (idx >= size) idx -= size;
      a ^= byte;
      b ^= byte;
      a = gf_f[a];
    }
    a = gf_b[gf_f[a] ^ b];
    sector[at + major] = a;
    sector[at + major + majors] = a ^ b;
  }
}

static void cd_make_sync_and_ecc(uint8_t *sector) {
  static const uint8_t SYNC[12] = {0x00, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x00};
  static uint8_t gf_f[256];
  static uint8_t gf_b[256];
  static int init_done = 0;
  if (!init_done) {
    for (int i = 0; i < 256; i++) {
      uint8_t j = (uint8_t)((i << 1) ^ ((i & 0x80) ? 0x11D : 0));
      gf_f[i] = j;
      gf_b[i ^ j] = (uint8_t)i;
    }
    init_done = 1;
  }
  memcpy(sector, SYNC, 12);
  uint8_t hdr[4];
  int mode2 = sector[15] == 2;
  if (mode2) {
    memcpy(hdr, sector + 12, 4);
    memset(sector + 12, 0, 4);
  }
  cd_put_ecc_layer(sector, 12, 86, 24, 2, 86, 0x81C, gf_f, gf_b);
  cd_put_ecc_layer(sector, 12, 52, 43, 86, 88, 0x8C8, gf_f, gf_b);
  if (mode2) memcpy(sector + 12, hdr, 4);
}

/* --- CHD Huffman decoder (MSB-first canonical) ---------------------------------------------- */

typedef struct chd_bits {
  const uint8_t *bytes;
  size_t at;
  size_t end;
  uint32_t buffer;
  int count;
  int over;
} chd_bits;

static uint32_t chd_peek(chd_bits *b, int n) {
  if (n <= 0) return 0u;
  while (b->count < n) {
    uint32_t byte = b->at < b->end ? b->bytes[b->at] : 0u;
    b->at++;
    b->buffer |= byte << (24 - b->count);
    b->count += 8;
  }
  return b->buffer >> (32 - n);
}

static void chd_skip(chd_bits *b, int n) {
  b->buffer = n >= 32 ? 0u : (b->buffer << n);
  b->count -= n;
  if ((int64_t)(b->at * 8u) - b->count > (int64_t)(b->end * 8u)) b->over = 1;
}

static uint32_t chd_read(chd_bits *b, int n) {
  if (n > 24) {
    uint32_t hi = chd_read(b, n - 16);
    uint32_t lo = chd_read(b, 16);
    return (hi << 16) | lo;
  }
  uint32_t val = chd_peek(b, n);
  chd_skip(b, n);
  return val;
}

typedef struct chd_huff {
  int count;
  int longest;
  uint8_t lengths[256];
  uint32_t lookup[65536];
} chd_huff;

static int chd_huff_build(chd_huff *h) {
  uint32_t hist[33] = {0};
  for (int i = 0; i < h->count; i++) {
    if (h->lengths[i] > h->longest) return 0;
    hist[h->lengths[i]]++;
  }
  uint32_t start = 0;
  for (int len = 32; len > 0; len--) {
    uint32_t next = (start + hist[len]) >> 1;
    if (len != 1 && next * 2u != start + hist[len]) return 0;
    hist[len] = start;
    start = next;
  }
  size_t tab_sz = (size_t)1u << h->longest;
  memset(h->lookup, 0, tab_sz * sizeof(uint32_t));
  for (int val = 0; val < h->count; val++) {
    int len = h->lengths[val];
    if (!len) continue;
    uint32_t code = hist[len]++;
    int shift = h->longest - len;
    size_t lo = (size_t)code << shift;
    size_t hi = (size_t)(code + 1u) << shift;
    uint32_t entry = ((uint32_t)val << 5) | (uint32_t)len;
    for (size_t p = lo; p < hi; p++) h->lookup[p] = entry;
  }
  return 1;
}

static int chd_huff_read_rle(chd_huff *h, chd_bits *b, int count, int longest) {
  h->count = count;
  h->longest = longest;
  int width = longest >= 16 ? 5 : (longest >= 8 ? 4 : 3);
  for (int n = 0; n < count;) {
    uint32_t len = chd_read(b, width);
    if (len != 1u) {
      h->lengths[n++] = (uint8_t)len;
    } else {
      len = chd_read(b, width);
      if (len == 1u) {
        h->lengths[n++] = 1u;
      } else {
        int rep = (int)chd_read(b, width) + 3;
        if (n + rep > count) return 0;
        for (int k = 0; k < rep; k++) h->lengths[n++] = (uint8_t)len;
      }
    }
  }
  return !b->over && chd_huff_build(h);
}

static uint32_t chd_huff_decode(const chd_huff *h, chd_bits *b) {
  uint32_t entry = h->lookup[chd_peek(b, h->longest)];
  int len = (int)(entry & 0x1Fu);
  if (len == 0) {
    b->over = 1;
    return 0u;
  }
  chd_skip(b, len);
  return entry >> 5;
}

static int chd_huff_read_tree(chd_huff *h, chd_bits *b, int count, int longest) {
  chd_huff *small = (chd_huff *)calloc(1, sizeof *small);
  if (!small) return 0;
  small->count = 24;
  small->longest = 6;
  small->lengths[0] = (uint8_t)chd_read(b, 3);
  int start = (int)chd_read(b, 3) + 1;
  uint32_t run = 0;
  for (int i = 1; i < 24; i++) {
    if (i < start || run == 7u) {
      small->lengths[i] = 0;
    } else {
      run = chd_read(b, 3);
      small->lengths[i] = (uint8_t)(run == 7u ? 0u : run);
    }
  }
  if (!chd_huff_build(small)) {
    free(small);
    return 0;
  }
  int full = 0;
  for (int rest = count - 9; rest > 0; rest >>= 1) full++;
  h->count = count;
  h->longest = longest;
  uint32_t last = 0;
  for (int n = 0; n < count;) {
    uint32_t val = chd_huff_decode(small, b);
    if (b->over) {
      free(small);
      return 0;
    }
    if (val) {
      last = val - 1u;
      h->lengths[n++] = (uint8_t)last;
    } else {
      int rep = (int)chd_read(b, 3) + 2;
      if (rep == 9 && full > 0) rep += (int)chd_read(b, full);
      for (; rep > 0 && n < count; rep--) h->lengths[n++] = (uint8_t)last;
    }
  }
  free(small);
  return !b->over && chd_huff_build(h);
}

/* --- LZMA decoder (lc=3, lp=0, pb=2 for CHD) ------------------------------------------------ */

#define LZMA_MODEL 11
#define LZMA_MOVE 5
#define LZMA_HALF (1u << (LZMA_MODEL - 1))
#define LZMA_TOP (1u << 24)
#define LZMA_STATES 12
#define LZMA_POS_STATES 16
#define LZMA_END_MODEL 14
#define LZMA_FULL_DIST 128
#define LZMA_ALIGN 4

#define LZ_IS_MATCH 0
#define LZ_IS_REP (LZ_IS_MATCH + LZMA_STATES * LZMA_POS_STATES)
#define LZ_IS_REP_G0 (LZ_IS_REP + LZMA_STATES)
#define LZ_IS_REP_G1 (LZ_IS_REP_G0 + LZMA_STATES)
#define LZ_IS_REP_G2 (LZ_IS_REP_G1 + LZMA_STATES)
#define LZ_IS_REP0_LONG (LZ_IS_REP_G2 + LZMA_STATES)
#define LZ_POS_SLOT (LZ_IS_REP0_LONG + LZMA_STATES * LZMA_POS_STATES)
#define LZ_SPEC_POS (LZ_POS_SLOT + 4 * 64)
#define LZ_ALIGNED (LZ_SPEC_POS + 1 + LZMA_FULL_DIST - LZMA_END_MODEL)
#define LZ_LEN_LOW 2
#define LZ_LEN_MID (LZ_LEN_LOW + LZMA_POS_STATES * 8)
#define LZ_LEN_HIGH (LZ_LEN_MID + LZMA_POS_STATES * 8)
#define LZ_LEN_TOTAL (LZ_LEN_HIGH + 256)
#define LZ_MATCH_LEN (LZ_ALIGNED + (1 << LZMA_ALIGN))
#define LZ_REP_LEN (LZ_MATCH_LEN + LZ_LEN_TOTAL)
#define LZ_LITERAL (LZ_REP_LEN + LZ_LEN_TOTAL)

typedef struct lzma_rc {
  const uint8_t *in;
  size_t pos;
  size_t end;
  uint32_t range;
  uint32_t code;
} lzma_rc;

static uint32_t lzma_bit(lzma_rc *rc, uint16_t *p, int idx) {
  uint16_t prob = p[idx];
  uint32_t bound = (rc->range >> LZMA_MODEL) * prob;
  uint32_t res;
  if (rc->code < bound) {
    rc->range = bound;
    p[idx] = (uint16_t)(prob + ((2048u - prob) >> LZMA_MOVE));
    res = 0u;
  } else {
    rc->range -= bound;
    rc->code -= bound;
    p[idx] = (uint16_t)(prob - (prob >> LZMA_MOVE));
    res = 1u;
  }
  if (rc->range < LZMA_TOP) {
    rc->range <<= 8;
    rc->code = (rc->code << 8) | (rc->pos < rc->end ? rc->in[rc->pos] : 0u);
    rc->pos++;
  }
  return res;
}

static uint32_t lzma_direct(lzma_rc *rc, int cnt) {
  uint32_t res = 0u;
  for (; cnt > 0; cnt--) {
    rc->range >>= 1;
    uint32_t one = 0u;
    if (rc->code >= rc->range) {
      rc->code -= rc->range;
      one = 1u;
    }
    res = (res << 1) | one;
    if (rc->range < LZMA_TOP) {
      rc->range <<= 8;
      rc->code = (rc->code << 8) | (rc->pos < rc->end ? rc->in[rc->pos] : 0u);
      rc->pos++;
    }
  }
  return res;
}

static uint32_t lzma_tree(lzma_rc *rc, uint16_t *p, int base, int cnt) {
  uint32_t m = 1u;
  for (int i = 0; i < cnt; i++) m = (m << 1) | lzma_bit(rc, p, base + (int)m);
  return m - (1u << cnt);
}

static uint32_t lzma_reverse(lzma_rc *rc, uint16_t *p, int base, int cnt) {
  uint32_t m = 1u, sym = 0u;
  for (int i = 0; i < cnt; i++) {
    uint32_t b = lzma_bit(rc, p, base + (int)m);
    m = (m << 1) | b;
    sym |= b << i;
  }
  return sym;
}

static uint32_t lzma_length(lzma_rc *rc, uint16_t *p, int base, int pos_state) {
  if (!lzma_bit(rc, p, base + 0)) return lzma_tree(rc, p, base + LZ_LEN_LOW + pos_state * 8, 3);
  if (!lzma_bit(rc, p, base + 1)) return 8u + lzma_tree(rc, p, base + LZ_LEN_MID + pos_state * 8, 3);
  return 16u + lzma_tree(rc, p, base + LZ_LEN_HIGH, 8);
}

static int chd_lzma_decode(const uint8_t *in, size_t in_len, uint8_t *out, size_t out_len, char *err, size_t err_sz) {
  if (out_len == 0) return 1;
  if (in_len < 5u || in[0] != 0u) {
    set_err(err, err_sz, "Invalid LZMA stream header in CHD.");
    return 0;
  }
  const int lc = 3, pb_mask = 3;
  size_t prob_count = (size_t)LZ_LITERAL + ((size_t)0x300u << lc);
  uint16_t *p = (uint16_t *)malloc(prob_count * sizeof(uint16_t));
  if (!p) {
    set_err(err, err_sz, "Out of memory during LZMA decode.");
    return 0;
  }
  for (size_t i = 0; i < prob_count; i++) p[i] = (uint16_t)LZMA_HALF;

  lzma_rc rc = {in, 1u, in_len, 0xFFFFFFFFu, 0u};
  for (int i = 0; i < 4; i++) rc.code = (rc.code << 8) | in[rc.pos++];

  uint32_t state = 0u, rep0 = 0u, rep1 = 0u, rep2 = 0u, rep3 = 0u;
  size_t n = 0;

  while (n < out_len) {
    int pos_state = (int)(n & (size_t)pb_mask);
    if (!lzma_bit(&rc, p, LZ_IS_MATCH + (int)state * LZMA_POS_STATES + pos_state)) {
      uint8_t prev = n ? out[n - 1] : 0u;
      int base = LZ_LITERAL + 0x300 * (prev >> (8 - lc));
      uint32_t sym = 1u;
      if (state >= 7u) {
        uint8_t match = n > rep0 ? out[n - rep0 - 1] : 0u;
        do {
          uint32_t mbit = (match >> 7) & 1u;
          match <<= 1;
          uint32_t bit = lzma_bit(&rc, p, base + ((1 + (int)mbit) << 8) + (int)sym);
          sym = (sym << 1) | bit;
          if (mbit != bit) break;
        } while (sym < 0x100u);
      }
      while (sym < 0x100u) sym = (sym << 1) | lzma_bit(&rc, p, base + (int)sym);
      out[n++] = (uint8_t)(sym & 0xFFu);
      state = state < 4u ? 0u : (state < 10u ? state - 3u : state - 6u);
      continue;
    }

    uint32_t len = 0u;
    if (lzma_bit(&rc, p, LZ_IS_REP + (int)state)) {
      if (n == 0) {
        free(p);
        set_err(err, err_sz, "LZMA stream repeats before output.");
        return 0;
      }
      if (!lzma_bit(&rc, p, LZ_IS_REP_G0 + (int)state)) {
        if (!lzma_bit(&rc, p, LZ_IS_REP0_LONG + (int)state * LZMA_POS_STATES + pos_state)) {
          state = state < 7u ? 9u : 11u;
          out[n] = out[n - rep0 - 1];
          n++;
          continue;
        }
      } else {
        uint32_t dist = 0u;
        if (!lzma_bit(&rc, p, LZ_IS_REP_G1 + (int)state)) {
          dist = rep1;
        } else {
          if (!lzma_bit(&rc, p, LZ_IS_REP_G2 + (int)state)) {
            dist = rep2;
          } else {
            dist = rep3;
            rep3 = rep2;
          }
          rep2 = rep1;
        }
        rep1 = rep0;
        rep0 = dist;
      }
      len = lzma_length(&rc, p, LZ_REP_LEN, pos_state);
      state = state < 7u ? 8u : 11u;
    } else {
      rep3 = rep2;
      rep2 = rep1;
      rep1 = rep0;
      len = lzma_length(&rc, p, LZ_MATCH_LEN, pos_state);
      state = state < 7u ? 7u : 10u;
      uint32_t slot = lzma_tree(&rc, p, LZ_POS_SLOT + (int)(len < 3u ? len : 3u) * 64, 6);
      if (slot < 4u) {
        rep0 = slot;
      } else {
        int dbits = (int)(slot >> 1) - 1;
        uint32_t dist = (2u | (slot & 1u)) << dbits;
        if (slot < LZMA_END_MODEL) {
          dist += lzma_reverse(&rc, p, LZ_SPEC_POS + (int)(dist - slot), dbits);
        } else {
          dist += lzma_direct(&rc, dbits - LZMA_ALIGN) << LZMA_ALIGN;
          dist += lzma_reverse(&rc, p, LZ_ALIGNED, LZMA_ALIGN);
        }
        rep0 = dist;
        if (rep0 == 0xFFFFFFFFu) break;
      }
    }
    len += 2u;
    if ((size_t)rep0 >= n) {
      free(p);
      set_err(err, err_sz, "LZMA distance exceeds output length.");
      return 0;
    }
    size_t stop = n + len;
    if (stop > out_len) stop = out_len;
    for (size_t from = n - rep0 - 1; n < stop; n++, from++) out[n] = out[from];
  }

  free(p);
  if (n < out_len) {
    set_err(err, err_sz, "LZMA stream ended short in CHD.");
    return 0;
  }
  return 1;
}

/* --- RFC 9639 FLAC frame decoder (for CHD FLAC / CDFL) ------------------------------------- */

typedef struct flac_bits {
  const uint8_t *in;
  size_t at;
  size_t end;
  int bit;
} flac_bits;

static int flac_read_u32(flac_bits *b, int n, uint32_t *out) {
  uint32_t val = 0;
  while (n > 0) {
    if (b->at >= b->end) return 0;
    int left = 8 - b->bit;
    int take = n < left ? n : left;
    uint32_t byte = b->in[b->at];
    val = (val << take) | ((byte >> (left - take)) & ((1u << take) - 1u));
    b->bit += take;
    n -= take;
    if (b->bit == 8) {
      b->bit = 0;
      b->at++;
    }
  }
  *out = val;
  return 1;
}

static int flac_read_s32(flac_bits *b, int n, int32_t *out) {
  uint32_t u = 0;
  if (!flac_read_u32(b, n, &u)) return 0;
  if (n > 0 && n < 32 && (u & (1u << (n - 1)))) {
    u |= ~((1u << n) - 1u);
  }
  *out = (int32_t)u;
  return 1;
}

static int flac_read_unary(flac_bits *b, uint32_t *out) {
  uint32_t cnt = 0;
  for (;;) {
    if (b->at >= b->end) return 0;
    uint8_t byte = b->in[b->at];
    uint8_t mask = (uint8_t)((byte << b->bit) & 0xFFu);
    if (mask) {
      int zeros = 0;
      while ((mask & 0x80u) == 0u) {
        mask <<= 1;
        zeros++;
      }
      cnt += (uint32_t)zeros;
      b->bit += zeros + 1;
      if (b->bit >= 8) {
        b->bit -= 8;
        b->at++;
      }
      *out = cnt;
      return 1;
    }
    cnt += (uint32_t)(8 - b->bit);
    b->bit = 0;
    b->at++;
  }
}

static int flac_residual(flac_bits *b, int64_t *out, int count, int order) {
  uint32_t method = 0, porder = 0;
  if (!flac_read_u32(b, 2, &method) || method > 1u || !flac_read_u32(b, 4, &porder)) return 0;
  int pbits = method ? 5 : 4;
  uint32_t esc = method ? 31u : 15u;
  int parts = 1 << porder;
  if (parts <= 0 || (count & (parts - 1)) != 0) return 0;
  int each = count >> porder;
  if (each < order) return 0;
  int n = order;
  for (int p = 0; p < parts; p++) {
    int samples = p ? each : each - order;
    uint32_t param = 0;
    if (!flac_read_u32(b, pbits, &param)) return 0;
    if (param == esc) {
      uint32_t w = 0;
      if (!flac_read_u32(b, 5, &w)) return 0;
      for (int i = 0; i < samples; i++) {
        int32_t sv = 0;
        if (!flac_read_s32(b, (int)w, &sv)) return 0;
        out[n++] = sv;
      }
    } else {
      for (int i = 0; i < samples; i++) {
        uint32_t q = 0, r = 0;
        if (!flac_read_unary(b, &q) || !flac_read_u32(b, (int)param, &r)) return 0;
        uint64_t val = ((uint64_t)q << param) | r;
        out[n++] = (val & 1u) ? -(int64_t)((val + 1u) >> 1) : (int64_t)(val >> 1);
      }
    }
  }
  return 1;
}

static int flac_subframe(flac_bits *b, int count, int sample_bits, int64_t *out) {
  static const int32_t FIXED[5][4] = {{0}, {1, 0, 0, 0}, {2, -1, 0, 0}, {3, -3, 1, 0}, {4, -6, 4, -1}};
  uint32_t zero_bit = 0, type = 0, has_wasted = 0;
  if (!flac_read_u32(b, 1, &zero_bit) || zero_bit != 0u ||
      !flac_read_u32(b, 6, &type) || !flac_read_u32(b, 1, &has_wasted)) return 0;
  int wasted = 0;
  if (has_wasted) {
    uint32_t u = 0;
    if (!flac_read_unary(b, &u)) return 0;
    wasted = (int)u + 1;
  }
  int width = sample_bits - wasted;
  if (width <= 0 || width > 32) return 0;

  if (type == 0u) {
    int32_t c = 0;
    if (!flac_read_s32(b, width, &c)) return 0;
    for (int i = 0; i < count; i++) out[i] = c;
  } else if (type == 1u) {
    for (int i = 0; i < count; i++) {
      int32_t s = 0;
      if (!flac_read_s32(b, width, &s)) return 0;
      out[i] = s;
    }
  } else if (type >= 8u && type <= 12u) {
    int order = (int)type - 8;
    if (order > count) return 0;
    for (int i = 0; i < order; i++) {
      int32_t s = 0;
      if (!flac_read_s32(b, width, &s)) return 0;
      out[i] = s;
    }
    if (!flac_residual(b, out, count, order)) return 0;
    for (int i = order; i < count; i++) {
      int64_t sum = 0;
      for (int j = 0; j < order; j++) sum += (int64_t)FIXED[order][j] * out[i - j - 1];
      out[i] += sum;
    }
  } else if (type >= 32u) {
    int order = (int)type - 31;
    if (order > count || order > 32) return 0;
    for (int i = 0; i < order; i++) {
      int32_t s = 0;
      if (!flac_read_s32(b, width, &s)) return 0;
      out[i] = s;
    }
    uint32_t prec_r = 0;
    int32_t shift = 0;
    if (!flac_read_u32(b, 4, &prec_r) || prec_r == 15u || !flac_read_s32(b, 5, &shift) || shift < 0 || shift > 31) return 0;
    int prec = (int)prec_r + 1;
    int32_t coefs[32];
    for (int i = 0; i < order; i++) {
      if (!flac_read_s32(b, prec, &coefs[i])) return 0;
    }
    if (!flac_residual(b, out, count, order)) return 0;
    for (int i = order; i < count; i++) {
      int64_t sum = 0;
      for (int j = 0; j < order; j++) sum += (int64_t)coefs[j] * out[i - j - 1];
      out[i] += (sum >> shift);
    }
  } else {
    return 0;
  }

  if (wasted > 0 && wasted < 32) {
    for (int i = 0; i < count; i++) out[i] = (int64_t)((uint64_t)out[i] << wasted);
  }
  return 1;
}

static int chd_flac_decode(const uint8_t *in, size_t at, size_t end, size_t stereo_samples, uint8_t *out, int big_endian, size_t *out_end, char *err, size_t err_sz) {
  static const int BLOCK_SIZES[16] = {0, 192, 576, 1152, 2304, 4608, -1, -2, 256, 512, 1024, 2048, 4096, 8192, 16384, 32768};
  static const int SAMPLE_BITS[8] = {0, 8, 12, 0, 16, 20, 24, 32};

  size_t done = 0;
  size_t cap = 4096;
  int64_t *ch_a = (int64_t *)malloc(cap * sizeof(int64_t));
  int64_t *ch_b = (int64_t *)malloc(cap * sizeof(int64_t));
  if (!ch_a || !ch_b) {
    free(ch_a);
    free(ch_b);
    set_err(err, err_sz, "Out of memory during FLAC decode.");
    return 0;
  }

  while (done < stereo_samples) {
    flac_bits b = {in, at, end, 0};
    uint32_t sync = 0, res = 0, bcode = 0, rcode = 0, ch = 0, scode = 0, pad = 0, first = 0, crc8 = 0, crc16 = 0;
    if (!flac_read_u32(&b, 14, &sync) || sync != 0x3FFEu ||
        !flac_read_u32(&b, 2, &res) ||
        !flac_read_u32(&b, 4, &bcode) ||
        !flac_read_u32(&b, 4, &rcode) ||
        !flac_read_u32(&b, 4, &ch) ||
        !flac_read_u32(&b, 3, &scode) ||
        !flac_read_u32(&b, 1, &pad) ||
        !flac_read_u32(&b, 8, &first)) {
      free(ch_a);
      free(ch_b);
      set_err(err, err_sz, "Truncated FLAC header in CHD.");
      return 0;
    }
    uint8_t lead = (uint8_t)first;
    int extra_bytes = 0;
    if ((lead & 0x80u) != 0u) {
      uint8_t m = 0x40u;
      while (m && (lead & m)) {
        extra_bytes++;
        m >>= 1;
      }
    }
    for (int i = 0; i < extra_bytes; i++) {
      uint32_t d = 0;
      if (!flac_read_u32(&b, 8, &d)) {
        free(ch_a);
        free(ch_b);
        set_err(err, err_sz, "Truncated FLAC UTF-8 frame number.");
        return 0;
      }
    }
    int count = BLOCK_SIZES[bcode];
    if (count == -1) {
      uint32_t c = 0;
      if (!flac_read_u32(&b, 8, &c)) goto flac_fail;
      count = (int)c + 1;
    } else if (count == -2) {
      uint32_t c = 0;
      if (!flac_read_u32(&b, 16, &c)) goto flac_fail;
      count = (int)c + 1;
    }
    if (rcode == 12u) {
      uint32_t c = 0;
      if (!flac_read_u32(&b, 8, &c)) goto flac_fail;
    } else if (rcode == 13u || rcode == 14u) {
      uint32_t c = 0;
      if (!flac_read_u32(&b, 16, &c)) goto flac_fail;
    }
    if (!flac_read_u32(&b, 8, &crc8) || count <= 0) goto flac_fail;

    if ((size_t)count > cap) {
      size_t ncap = (size_t)count;
      int64_t *na = (int64_t *)realloc(ch_a, ncap * sizeof(int64_t));
      int64_t *nb = (int64_t *)realloc(ch_b, ncap * sizeof(int64_t));
      if (!na || !nb) {
        free(na ? na : ch_a);
        free(nb ? nb : ch_b);
        set_err(err, err_sz, "Out of memory in FLAC frame.");
        return 0;
      }
      ch_a = na;
      ch_b = nb;
      cap = ncap;
    }

    int sbits = SAMPLE_BITS[scode] ? SAMPLE_BITS[scode] : 16;
    if (ch == 1u) {
      if (!flac_subframe(&b, count, sbits, ch_a) || !flac_subframe(&b, count, sbits, ch_b)) goto flac_fail;
    } else if (ch >= 8u && ch <= 10u) {
      if (!flac_subframe(&b, count, sbits + (ch == 9u ? 1 : 0), ch_a) ||
          !flac_subframe(&b, count, sbits + (ch == 9u ? 0 : 1), ch_b)) goto flac_fail;
      if (ch == 8u) {
        for (int i = 0; i < count; i++) ch_b[i] = ch_a[i] - ch_b[i];
      } else if (ch == 9u) {
        for (int i = 0; i < count; i++) ch_a[i] = ch_a[i] + ch_b[i];
      } else {
        for (int i = 0; i < count; i++) {
          int64_t side = ch_b[i];
          int64_t mid = ch_a[i] * 2 + (side & 1);
          ch_a[i] = (mid + side) >> 1;
          ch_b[i] = (mid - side) >> 1;
        }
      }
    } else {
      goto flac_fail;
    }

    if (b.bit != 0) {
      b.bit = 0;
      b.at++;
    }
    if (!flac_read_u32(&b, 16, &crc16)) goto flac_fail;

    size_t take = (size_t)count;
    if (take > stereo_samples - done) take = stereo_samples - done;
    for (size_t i = 0; i < take; i++) {
      int16_t l = (int16_t)ch_a[i];
      int16_t r = (int16_t)ch_b[i];
      size_t o = (done + i) * 4u;
      if (big_endian) {
        out[o] = (uint8_t)(((uint16_t)l) >> 8);
        out[o + 1] = (uint8_t)(l & 0xFF);
        out[o + 2] = (uint8_t)(((uint16_t)r) >> 8);
        out[o + 3] = (uint8_t)(r & 0xFF);
      } else {
        out[o] = (uint8_t)(l & 0xFF);
        out[o + 1] = (uint8_t)(((uint16_t)l) >> 8);
        out[o + 2] = (uint8_t)(r & 0xFF);
        out[o + 3] = (uint8_t)(((uint16_t)r) >> 8);
      }
    }
    done += take;
    at = b.at;
  }

  free(ch_a);
  free(ch_b);
  if (out_end) *out_end = at;
  return 1;

flac_fail:
  free(ch_a);
  free(ch_b);
  set_err(err, err_sz, "Corrupt FLAC data in CHD.");
  return 0;
}

/* --- Streaming raw file --------------------------------------------------------------------- */

typedef struct hash_xfer_ctx {
  volatile int *cancel_flag;
  dp_hash_progress_fn on_progress;
  void *progress_userdata;
  uint64_t done_base;
  uint64_t total_bytes;
} hash_xfer_ctx;

static int hash_canceled(const hash_xfer_ctx *xfer) {
  return (xfer && xfer->cancel_flag && *xfer->cancel_flag != 0) ? 1 : 0;
}

static int stream_file_into_sha1(
  FILE *f,
  uint64_t size,
  dp_sha1_ctx *sha,
  const hash_xfer_ctx *xfer,
  char *err,
  size_t err_sz
) {
  size_t buf_sz = 1024u * 1024u;
  uint8_t *buf = (uint8_t *)malloc(buf_sz);
  if (!buf) {
    buf_sz = 65536u;
    buf = (uint8_t *)malloc(buf_sz);
  }
  if (!buf) {
    set_err(err, err_sz, "Out of memory while hashing file.");
    return 0;
  }
  if (dp_fseek64(f, 0u) != 0) {
    free(buf);
    set_err(err, err_sz, "Can't seek in copy file.");
    return 0;
  }
  uint64_t rem = size;
  uint64_t read_so_far = 0u;
  uint64_t total = (xfer && xfer->total_bytes > 0u) ? xfer->total_bytes : size;
  uint64_t base = xfer ? xfer->done_base : 0u;
  while (rem > 0u) {
    if (hash_canceled(xfer)) {
      free(buf);
      set_err(err, err_sz, "Cancelled.");
      return 0;
    }
    size_t want = rem > buf_sz ? buf_sz : (size_t)rem;
    size_t got = fread(buf, 1, want, f);
    if (got == 0u) {
      free(buf);
      set_err(err, err_sz, "Unexpected end of copy file.");
      return 0;
    }
    dp_sha1_update(sha, buf, got);
    rem -= got;
    read_so_far += got;
    if (xfer && xfer->on_progress) {
      xfer->on_progress(base + read_so_far, total, xfer->progress_userdata);
    }
  }
  free(buf);
  return 1;
}

/* --- .cue sheet inspection and hashing ------------------------------------------------------ */

static int eq_nocase_n(const char *a, const char *b, size_t n) {
  for (size_t i = 0; i < n; i++) {
    if (tolower((unsigned char)a[i]) != tolower((unsigned char)b[i])) return 0;
  }
  return 1;
}

static int eq_nocase(const char *a, const char *b) {
  while (*a && *b) {
    if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return 0;
    a++;
    b++;
  }
  return *a == '\0' && *b == '\0';
}

static int is_safe_relative_cue_track(const char *name) {
  if (!name || !name[0]) return 0;
  if (name[0] == '/' || name[0] == '\\') return 0;
  if (isalpha((unsigned char)name[0]) && name[1] == ':') return 0;
  const char *p = name;
  while (*p) {
    while (*p == '/' || *p == '\\') p++;
    if (!*p) break;
    const char *seg = p;
    while (*p && *p != '/' && *p != '\\') p++;
    size_t len = (size_t)(p - seg);
    if ((len == 2 && seg[0] == '.' && seg[1] == '.') || (len == 1 && seg[0] == '.')) return 0;
  }
  return 1;
}

static int resolve_beside_cue(const char *cue_path, const char *name, char *out, size_t out_sz) {
  if (!is_safe_relative_cue_track(name)) return 0;
  const char *slash1 = strrchr(cue_path, '/');
  const char *slash2 = strrchr(cue_path, '\\');
  const char *sep = slash1 > slash2 ? slash1 : slash2;
  if (!sep) return snprintf(out, out_sz, "%s", name) < (int)out_sz;
  size_t dlen = (size_t)(sep - cue_path + 1);
  if (dlen + strlen(name) >= out_sz) return 0;
  memcpy(out, cue_path, dlen);
  strcpy(out + dlen, name);
  return 1;
}

static int looks_like_cue_bytes(const uint8_t *head, size_t len) {
  size_t inspect = len < 4096u ? len : 4096u;
  int has_file = 0, has_track = 0;
  size_t line_start = 0;
  for (size_t i = 0; i <= inspect; i++) {
    uint8_t ch = i < inspect ? head[i] : (uint8_t)'\n';
    if (ch != '\r' && ch != '\n' && ch != '\t' && (ch < 0x20u || ch == 0x7Fu)) return 0;
    if (ch == '\n' || ch == '\r') {
      const char *p = (const char *)(head + line_start);
      size_t llen = i - line_start;
      while (llen > 0 && (*p == ' ' || *p == '\t')) {
        p++;
        llen--;
      }
      if (llen >= 5 && eq_nocase_n(p, "FILE", 4) && isspace((unsigned char)p[4])) has_file = 1;
      if (llen >= 7 && eq_nocase_n(p, "TRACK", 5) && isspace((unsigned char)p[5])) {
        size_t j = 5;
        while (j < llen && isspace((unsigned char)p[j])) j++;
        if (j < llen && isdigit((unsigned char)p[j])) has_track = 1;
      }
      line_start = i + 1;
    }
  }
  return has_file && has_track;
}

static int valid_cue_track_mode(const char *mode) {
  static const char *const MODES[] = {
    "MODE1/2048", "MODE1/2352", "MODE2/2048", "MODE2/2324",
    "MODE2/2336", "MODE2/2352", "CDI/2336", "CDI/2352", "AUDIO",
  };
  for (size_t i = 0; i < sizeof MODES / sizeof MODES[0]; i++) {
    if (eq_nocase(mode, MODES[i])) return 1;
  }
  return 0;
}

static int parse_cue_sheet(const char *cue_path, FILE *f, uint64_t fsize, char tracks_out[][4096], int max_tracks, int *out_count, char *err, size_t err_sz) {
  size_t len = fsize > 0x100000u ? 0x100000u : (size_t)fsize;
  char *buf = (char *)malloc(len + 1u);
  if (!buf) {
    set_err(err, err_sz, "Out of memory reading .cue sheet.");
    return 0;
  }
  if (!read_exact_at(f, 0u, (uint8_t *)buf, len)) {
    free(buf);
    set_err(err, err_sz, "Can't read .cue sheet.");
    return 0;
  }
  buf[len] = '\0';

  int count = 0;
  int have_file = 0;
  int total_tracks = 0;
  char *cur = buf;
  while (*cur) {
    char *eol = cur;
    while (*eol && *eol != '\n' && *eol != '\r') eol++;
    char saved = *eol;
    *eol = '\0';

    char *p = cur;
    while (*p == ' ' || *p == '\t') p++;
    char *cmd = p;
    while (*p && !isspace((unsigned char)*p)) p++;
    if (*p) *p++ = '\0';
    while (*p == ' ' || *p == '\t') p++;

    if (eq_nocase(cmd, "FILE")) {
      char name[1024];
      if (*p == '"') {
        p++;
        char *q = strchr(p, '"');
        if (!q || (size_t)(q - p) >= sizeof name) {
          free(buf);
          set_err(err, err_sz, "Invalid FILE quote in .cue sheet.");
          return 0;
        }
        memcpy(name, p, (size_t)(q - p));
        name[q - p] = '\0';
        p = q + 1;
      } else {
        char *start = p;
        while (*p && !isspace((unsigned char)*p)) p++;
        if (p == start || (size_t)(p - start) >= sizeof name) {
          free(buf);
          set_err(err, err_sz, "Missing filename in .cue FILE line.");
          return 0;
        }
        memcpy(name, start, (size_t)(p - start));
        name[p - start] = '\0';
      }
      while (*p && isspace((unsigned char)*p)) p++;
      char *kind = p;
      while (*p && !isspace((unsigned char)*p)) p++;
      *p = '\0';
      if (kind[0] && !eq_nocase(kind, "BINARY") && !eq_nocase(kind, "MOTOROLA")) {
        free(buf);
        set_err(err, err_sz, "Unsupported .cue track type (expected BINARY or MOTOROLA).");
        return 0;
      }
      if (count >= max_tracks) {
        free(buf);
        set_err(err, err_sz, "Too many files listed in .cue sheet.");
        return 0;
      }
      if (!resolve_beside_cue(cue_path, name, tracks_out[count], 4096)) {
        free(buf);
        set_err(err, err_sz, "The .cue points outside its own folder.");
        return 0;
      }
      have_file = 1;
      count++;
    } else if (eq_nocase(cmd, "TRACK")) {
      while (*p && isdigit((unsigned char)*p)) p++;
      while (*p && isspace((unsigned char)*p)) p++;
      char *mode = p;
      while (*p && !isspace((unsigned char)*p)) p++;
      *p = '\0';
      if (!have_file || !valid_cue_track_mode(mode)) {
        free(buf);
        set_err(err, err_sz, "Invalid or unsupported TRACK in .cue sheet.");
        return 0;
      }
      total_tracks++;
    }

    if (saved == '\r' && eol[1] == '\n') eol++;
    cur = saved ? eol + 1 : eol;
  }
  free(buf);
  if (count == 0 || total_tracks == 0) {
    set_err(err, err_sz, "The .cue sheet has no valid FILE or TRACK entries.");
    return 0;
  }
  *out_count = count;
  return 1;
}

int dp_cue_list_tracks(const char *cue_path, char paths_out[][4096], int max_tracks, int *out_count, char *error_buf, size_t error_size) {
  if (out_count) *out_count = 0;
  uint64_t size = 0;
  if (!file_stat_regular(cue_path, &size, error_buf, error_size)) return 0;
  FILE *f = fopen(cue_path, "rb");
  if (!f) {
    set_err(error_buf, error_size, "Can't open file.");
    return 0;
  }
  uint8_t head[4096];
  size_t hlen = fread(head, 1, size < sizeof head ? (size_t)size : sizeof head, f);
  if (!looks_like_cue_bytes(head, hlen)) {
    fclose(f);
    return 0;
  }
  int ok = parse_cue_sheet(cue_path, f, size, paths_out, max_tracks, out_count, error_buf, error_size);
  fclose(f);
  return ok;
}

static int hash_cue_files(
  const char *cue_path,
  FILE *cue_file,
  uint64_t cue_size,
  uint64_t max_bytes,
  const hash_xfer_ctx *xfer,
  dp_hash_result *out,
  char *err,
  size_t err_sz
) {
  char (*tracks)[4096] = calloc(99, sizeof *tracks);
  if (!tracks) {
    set_err(err, err_sz, "Out of memory.");
    return 0;
  }
  int ntracks = 0;
  if (!parse_cue_sheet(cue_path, cue_file, cue_size, tracks, 99, &ntracks, err, err_sz)) {
    free(tracks);
    return 0;
  }

  uint64_t *sizes = (uint64_t *)calloc((size_t)ntracks, sizeof(uint64_t));
  if (!sizes) {
    free(tracks);
    set_err(err, err_sz, "Out of memory.");
    return 0;
  }
  uint64_t total = 0;
  for (int i = 0; i < ntracks; i++) {
    if (!file_stat_regular(tracks[i], &sizes[i], err, err_sz)) {
      free(sizes);
      free(tracks);
      return 0;
    }
    if (total > UINT64_MAX - sizes[i]) {
      free(sizes);
      free(tracks);
      set_err(err, err_sz, "Disc image size overflows 64 bits.");
      return 0;
    }
    total += sizes[i];
  }
  if (max_bytes > 0 && total > max_bytes) {
    free(sizes);
    free(tracks);
    set_err(err, err_sz, "Disc image is larger than the slot allows.");
    return 0;
  }

  dp_sha1_ctx sha;
  dp_sha1_init(&sha);
  hash_xfer_ctx track_xfer;
  if (xfer) track_xfer = *xfer;
  else memset(&track_xfer, 0, sizeof track_xfer);
  track_xfer.total_bytes = total;
  uint64_t done = 0u;
  for (int i = 0; i < ntracks; i++) {
    if (hash_canceled(&track_xfer)) {
      free(sizes);
      free(tracks);
      set_err(err, err_sz, "Cancelled.");
      return 0;
    }
    track_xfer.done_base = done;
    FILE *tf = fopen(tracks[i], "rb");
    if (!tf || !stream_file_into_sha1(tf, sizes[i], &sha, &track_xfer, err, err_sz)) {
      if (tf) fclose(tf);
      free(sizes);
      free(tracks);
      if (!tf) set_err(err, err_sz, "Can't open .cue track file.");
      return 0;
    }
    fclose(tf);
    done += sizes[i];
  }
  dp_sha1_final_hex(&sha, out->sha1);
  out->size_bytes = total;
  out->is_disc = 1;
  snprintf(out->format, sizeof out->format, "cue");
  snprintf(out->detail, sizeof out->detail, "%d track%s", ntracks, ntracks == 1 ? "" : "s");
  free(sizes);
  free(tracks);
  return 1;
}

/* --- CSO / ZSO hashing & window reading ----------------------------------------------------- */

typedef struct cso_state {
  FILE *file;
  uint64_t file_size;
  uint64_t total_size;
  uint32_t block_size;
  uint8_t version;
  uint8_t align;
  int is_zso;
  size_t blocks;
  uint32_t *index;
  uint8_t *in_buf;
  size_t in_cap;
  uint8_t *out_buf;
} cso_state;

static void cso_free_state(cso_state *cs) {
  if (!cs) return;
  free(cs->index);
  free(cs->in_buf);
  free(cs->out_buf);
  memset(cs, 0, sizeof *cs);
}

static int cso_open_state(
  FILE *f,
  const uint8_t head[24],
  uint64_t file_size,
  uint64_t max_bytes,
  cso_state *cs,
  char *err,
  size_t err_sz
) {
  memset(cs, 0, sizeof *cs);
  cs->file = f;
  cs->file_size = file_size;
  cs->is_zso = head[0] == 'Z';
  uint32_t hdr_size = u32le(head + 4);
  if (hdr_size == 0) hdr_size = 24u;
  cs->total_size = u64le(head + 8);
  cs->block_size = u32le(head + 16);
  cs->version = head[20];
  cs->align = head[21];

  if (cs->block_size == 0 || (cs->block_size & (cs->block_size - 1u)) != 0 || cs->block_size > 4u * 1024u * 1024u) {
    set_err(err, err_sz, "Invalid CSO block size.");
    return 0;
  }
  if (!cs->is_zso && cs->version > 2) {
    set_err(err, err_sz, "Unsupported CSO version.");
    return 0;
  }
  if (cs->total_size == 0 || cs->align > 16u) {
    set_err(err, err_sz, "Invalid CSO image header.");
    return 0;
  }
  if (max_bytes > 0 && cs->total_size > max_bytes) {
    set_err(err, err_sz, "CSO disc exceeds maximum slot size.");
    return 0;
  }

  uint64_t blocks_u64 = (cs->total_size + cs->block_size - 1u) / cs->block_size;
  if (blocks_u64 == 0 || blocks_u64 > 16777216u || hdr_size + (blocks_u64 + 1u) * 4u > file_size) {
    set_err(err, err_sz, "Corrupt CSO block index table.");
    return 0;
  }

  cs->blocks = (size_t)blocks_u64;
  cs->index = (uint32_t *)malloc((cs->blocks + 1u) * sizeof(uint32_t));
  uint8_t *raw_idx = (uint8_t *)malloc((cs->blocks + 1u) * 4u);
  cs->in_cap = (size_t)cs->block_size * 2u + ((size_t)1u << cs->align);
  cs->in_buf = (uint8_t *)malloc(cs->in_cap);
  cs->out_buf = (uint8_t *)malloc(cs->block_size);
  if (!cs->index || !raw_idx || !cs->in_buf || !cs->out_buf) {
    free(raw_idx);
    cso_free_state(cs);
    set_err(err, err_sz, "Out of memory reading CSO.");
    return 0;
  }
  if (!read_exact_at(f, hdr_size, raw_idx, (cs->blocks + 1u) * 4u)) {
    free(raw_idx);
    cso_free_state(cs);
    set_err(err, err_sz, "Can't read CSO index table.");
    return 0;
  }
  for (size_t i = 0; i <= cs->blocks; i++) cs->index[i] = u32le(raw_idx + i * 4u);
  free(raw_idx);
  return 1;
}

static int cso_read_block(
  cso_state *cs,
  size_t n,
  const uint8_t **out_ptr,
  size_t *out_want,
  char *err,
  size_t err_sz
) {
  uint32_t val = cs->index[n];
  uint64_t start = (uint64_t)(val & 0x7FFFFFFFu) << cs->align;
  uint64_t next = (uint64_t)(cs->index[n + 1] & 0x7FFFFFFFu) << cs->align;
  if (next < start || start > cs->file_size || next > cs->file_size) {
    set_err(err, err_sz, "CSO block offset out of bounds.");
    return 0;
  }
  uint64_t stored = next - start;
  if (stored > cs->in_cap) stored = cs->in_cap;
  size_t want = (size_t)(cs->total_size - (uint64_t)n * cs->block_size < cs->block_size
    ? cs->total_size - (uint64_t)n * cs->block_size
    : cs->block_size);
  if (stored > 0 && !read_exact_at(cs->file, start, cs->in_buf, (size_t)stored)) {
    set_err(err, err_sz, "Can't read CSO data block.");
    return 0;
  }
  int flag = (val & 0x80000000u) != 0;
  const uint8_t *blk_out = cs->out_buf;
  if (cs->is_zso) {
    if (flag) {
      if (stored < want) {
        set_err(err, err_sz, "Truncated uncompressed ZSO block.");
        return 0;
      }
      blk_out = cs->in_buf;
    } else if (!lz4_decode_block(cs->in_buf, (size_t)stored, cs->out_buf, want, err, err_sz)) {
      return 0;
    }
  } else if (cs->version == 2) {
    if (flag) {
      if (!lz4_decode_block(cs->in_buf, (size_t)stored, cs->out_buf, want, err, err_sz)) return 0;
    } else if (stored >= cs->block_size) {
      if (stored < want) {
        set_err(err, err_sz, "Truncated uncompressed CSO v2 block.");
        return 0;
      }
      blk_out = cs->in_buf;
    } else if (!inflate_raw_buf(cs->in_buf, (size_t)stored, cs->out_buf, want, err, err_sz)) {
      return 0;
    }
  } else {
    if (flag) {
      if (stored < want) {
        set_err(err, err_sz, "Truncated uncompressed CSO block.");
        return 0;
      }
      blk_out = cs->in_buf;
    } else if (!inflate_raw_buf(cs->in_buf, (size_t)stored, cs->out_buf, want, err, err_sz)) {
      return 0;
    }
  }
  *out_ptr = blk_out;
  *out_want = want;
  return 1;
}

static int hash_cso(
  FILE *f,
  const uint8_t head[24],
  uint64_t file_size,
  uint64_t max_bytes,
  const hash_xfer_ctx *xfer,
  dp_hash_result *out,
  char *err,
  size_t err_sz
) {
  cso_state cs;
  if (!cso_open_state(f, head, file_size, max_bytes, &cs, err, err_sz)) return 0;

  dp_sha1_ctx sha;
  dp_sha1_init(&sha);
  uint64_t done_bytes = 0u;
  uint64_t next_report = 262144u;
  for (size_t n = 0; n < cs.blocks; n++) {
    if (hash_canceled(xfer)) {
      cso_free_state(&cs);
      set_err(err, err_sz, "Cancelled.");
      return 0;
    }
    const uint8_t *blk_out = NULL;
    size_t want = 0;
    if (!cso_read_block(&cs, n, &blk_out, &want, err, err_sz)) {
      cso_free_state(&cs);
      return 0;
    }
    dp_sha1_update(&sha, blk_out, want);
    done_bytes += want;
    if (xfer && xfer->on_progress && (done_bytes >= next_report || n + 1u == cs.blocks)) {
      xfer->on_progress(done_bytes, cs.total_size, xfer->progress_userdata);
      next_report = done_bytes + 262144u;
    }
  }

  dp_sha1_final_hex(&sha, out->sha1);
  out->size_bytes = cs.total_size;
  out->is_disc = 1;
  snprintf(out->format, sizeof out->format, "%s", cs.is_zso ? "zso" : "cso");
  out->detail[0] = '\0';
  cso_free_state(&cs);
  return 1;
}

/* --- CHD v3/v4/v5 hashing ------------------------------------------------------------------- */

#define CHD_TAG(a, b, c, d) (((uint32_t)(a) << 24) | ((uint32_t)(b) << 16) | ((uint32_t)(c) << 8) | (uint32_t)(d))
#define CHD_FRAME 2448u
#define CHD_SECTOR 2352u
#define CHD_SUBCODE 96u

typedef struct chd_track {
  int number;
  uint32_t data_size;
  uint32_t frames;
  int is_audio;
} chd_track;

typedef struct chd_state {
  FILE *file;
  uint64_t file_size;
  uint32_t version;
  uint32_t compression;
  uint32_t codecs[4];
  uint32_t hunk_bytes;
  uint32_t unit_bytes;
  uint64_t logical_bytes;
  uint32_t hunks;
  uint8_t *map_type;
  uint64_t *map_offset;
  uint32_t *map_length;
  uint16_t *map_crc;
  uint8_t *map_v4_raw;
  chd_huff *huff_codec[4];
  int huff_ready[4];

  /* Small LRU hunk cache for self-hunk references */
  uint32_t cache_idx[16];
  uint8_t *cache_buf[16];
  uint32_t cache_age[16];
  uint32_t tick;
  uint8_t *in_scratch;
  size_t in_scratch_cap;
  uint8_t *sec_scratch;
  uint8_t *sub_scratch;
} chd_state;

static uint16_t chd_crc16(const uint8_t *bytes, size_t len) {
  static uint16_t tab[256];
  static int init = 0;
  if (!init) {
    for (int i = 0; i < 256; i++) {
      uint16_t crc = (uint16_t)(i << 8);
      for (int bit = 0; bit < 8; bit++) crc = (crc & 0x8000u) ? (uint16_t)((crc << 1) ^ 0x1021u) : (uint16_t)(crc << 1);
      tab[i] = crc;
    }
    init = 1;
  }
  uint16_t crc = 0xFFFFu;
  for (size_t i = 0; i < len; i++) crc = (uint16_t)((crc << 8) ^ tab[((crc >> 8) ^ bytes[i]) & 0xFFu]);
  return crc;
}

static void chd_free_state(chd_state *st) {
  free(st->map_type);
  free(st->map_offset);
  free(st->map_length);
  free(st->map_crc);
  free(st->map_v4_raw);
  for (int i = 0; i < 4; i++) free(st->huff_codec[i]);
  for (int i = 0; i < 16; i++) free(st->cache_buf[i]);
  free(st->in_scratch);
  free(st->sec_scratch);
  free(st->sub_scratch);
}

static int chd_read_hunk_uncached(chd_state *st, uint32_t n, int depth, uint8_t *out, char *err, size_t err_sz);

static const uint8_t *chd_get_hunk(chd_state *st, uint32_t n, int depth, char *err, size_t err_sz) {
  if (n >= st->hunks) {
    set_err(err, err_sz, "CHD hunk index out of range.");
    return NULL;
  }
  for (int i = 0; i < 16; i++) {
    if (st->cache_buf[i] && st->cache_idx[i] == n) {
      st->cache_age[i] = ++st->tick;
      return st->cache_buf[i];
    }
  }
  int slot = 0;
  uint32_t best_age = UINT32_MAX;
  for (int i = 0; i < 16; i++) {
    if (!st->cache_buf[i]) {
      slot = i;
      break;
    }
    if (st->cache_age[i] < best_age) {
      best_age = st->cache_age[i];
      slot = i;
    }
  }
  if (!st->cache_buf[slot]) {
    st->cache_buf[slot] = (uint8_t *)malloc(st->hunk_bytes);
    if (!st->cache_buf[slot]) {
      set_err(err, err_sz, "Out of memory decoding CHD hunk.");
      return NULL;
    }
  }
  if (!chd_read_hunk_uncached(st, n, depth, st->cache_buf[slot], err, err_sz)) {
    free(st->cache_buf[slot]);
    st->cache_buf[slot] = NULL;
    return NULL;
  }
  st->cache_idx[slot] = n;
  st->cache_age[slot] = ++st->tick;
  return st->cache_buf[slot];
}

static int chd_decode_plain_codec(chd_state *st, int cidx, uint32_t codec, const uint8_t *in, size_t in_len, uint8_t *out, size_t out_len, char *err, size_t err_sz) {
  if (codec == CHD_TAG('z', 'l', 'i', 'b')) return inflate_raw_buf(in, in_len, out, out_len, err, err_sz);
  if (codec == CHD_TAG('l', 'z', 'm', 'a')) return chd_lzma_decode(in, in_len, out, out_len, err, err_sz);
  if (codec == CHD_TAG('h', 'u', 'f', 'f')) {
    if (!st->huff_codec[cidx]) {
      st->huff_codec[cidx] = (chd_huff *)calloc(1, sizeof(chd_huff));
      if (!st->huff_codec[cidx]) {
        set_err(err, err_sz, "Out of memory in CHD Huffman.");
        return 0;
      }
    }
    chd_bits bits = {in, 0, in_len, 0u, 0, 0};
    if (!chd_huff_read_tree(st->huff_codec[cidx], &bits, 256, 16)) {
      set_err(err, err_sz, "Invalid Huffman table in CHD hunk.");
      return 0;
    }
    for (size_t i = 0; i < out_len; i++) {
      out[i] = (uint8_t)chd_huff_decode(st->huff_codec[cidx], &bits);
    }
    if (bits.over) {
      set_err(err, err_sz, "Huffman CHD hunk ends early.");
      return 0;
    }
    return 1;
  }
  if (codec == CHD_TAG('f', 'l', 'a', 'c')) {
    if (in_len < 1u || (in[0] != 'L' && in[0] != 'B') || (out_len & 3u) != 0) {
      set_err(err, err_sz, "Invalid FLAC hunk in CHD.");
      return 0;
    }
    return chd_flac_decode(in, 1u, in_len, out_len / 4u, out, in[0] == 'B', NULL, err, err_sz);
  }
  set_err(err, err_sz, "CHD uses an unsupported codec (e.g. zstd).");
  return 0;
}

static int chd_read_hunk_uncached(chd_state *st, uint32_t n, int depth, uint8_t *out, char *err, size_t err_sz) {
  uint8_t type = st->map_type[n];
  uint64_t off = st->map_offset[n];
  uint32_t len = st->map_length[n];

  if (st->version == 5) {
    if (st->codecs[0] == 0u) {
      if (off == 0u) {
        memset(out, 0, st->hunk_bytes);
        return 1;
      }
      if (!read_exact_at(st->file, off, out, st->hunk_bytes)) {
        set_err(err, err_sz, "Can't read uncompressed CHD hunk.");
        return 0;
      }
      return 1;
    }
    if (type == 4u) {
      if (!read_exact_at(st->file, off, out, st->hunk_bytes) || chd_crc16(out, st->hunk_bytes) != st->map_crc[n]) {
        set_err(err, err_sz, "Corrupt uncompressed CHD hunk.");
        return 0;
      }
      return 1;
    }
    if (type == 5u) {
      if (depth >= 8) {
        set_err(err, err_sz, "CHD self-hunk reference loop.");
        return 0;
      }
      const uint8_t *ref = chd_get_hunk(st, (uint32_t)off, depth + 1, err, err_sz);
      if (!ref) return 0;
      memcpy(out, ref, st->hunk_bytes);
      return 1;
    }
    if (type > 3u || st->codecs[type] == 0u) {
      set_err(err, err_sz, "CHD hunk references parent or invalid codec.");
      return 0;
    }
    if (len > st->in_scratch_cap) {
      size_t ncap = len ? len : 1u;
      uint8_t *grown = (uint8_t *)realloc(st->in_scratch, ncap);
      if (!grown) {
        set_err(err, err_sz, "Out of memory reading CHD hunk.");
        return 0;
      }
      st->in_scratch = grown;
      st->in_scratch_cap = ncap;
    }
    if (!read_exact_at(st->file, off, st->in_scratch, len)) {
      set_err(err, err_sz, "Can't read compressed CHD hunk.");
      return 0;
    }
    uint32_t codec = st->codecs[type];
    if (codec == CHD_TAG('z', 'l', 'i', 'b') || codec == CHD_TAG('l', 'z', 'm', 'a') ||
        codec == CHD_TAG('h', 'u', 'f', 'f') || codec == CHD_TAG('f', 'l', 'a', 'c')) {
      if (!chd_decode_plain_codec(st, type, codec, st->in_scratch, len, out, st->hunk_bytes, err, err_sz)) return 0;
    } else if (codec == CHD_TAG('c', 'd', 'z', 'l') || codec == CHD_TAG('c', 'd', 'l', 'z') || codec == CHD_TAG('c', 'd', 'f', 'l')) {
      if ((st->hunk_bytes % CHD_FRAME) != 0) {
        set_err(err, err_sz, "CD CHD hunk size is not whole frames.");
        return 0;
      }
      uint32_t frames = st->hunk_bytes / CHD_FRAME;
      if (!st->sec_scratch) st->sec_scratch = (uint8_t *)malloc((size_t)frames * CHD_SECTOR);
      if (!st->sub_scratch) st->sub_scratch = (uint8_t *)malloc((size_t)frames * CHD_SUBCODE);
      if (!st->sec_scratch || !st->sub_scratch) {
        set_err(err, err_sz, "Out of memory allocating CD CHD scratch buffers.");
        return 0;
      }
      if (codec == CHD_TAG('c', 'd', 'f', 'l')) {
        size_t sub_at = 0;
        if (!chd_flac_decode(st->in_scratch, 0u, len, ((size_t)frames * CHD_SECTOR) / 4u, st->sec_scratch, 1, &sub_at, err, err_sz)) return 0;
        if (sub_at > len || !inflate_raw_buf(st->in_scratch + sub_at, len - sub_at, st->sub_scratch, (size_t)frames * CHD_SUBCODE, err, err_sz)) return 0;
      } else {
        uint32_t ecc_bytes = (frames + 7u) >> 3;
        uint32_t len_bytes = st->hunk_bytes < 65536u ? 2u : 3u;
        if (len < ecc_bytes + len_bytes) {
          set_err(err, err_sz, "Truncated CD CHD hunk header.");
          return 0;
        }
        uint32_t base_len = u16be(st->in_scratch + ecc_bytes);
        if (len_bytes == 3u) base_len = (base_len << 8) | st->in_scratch[ecc_bytes + 2u];
        uint32_t start = ecc_bytes + len_bytes;
        if ((uint64_t)start + base_len > len) {
          set_err(err, err_sz, "CD CHD base stream overflows hunk.");
          return 0;
        }
        uint32_t sub_codec = (codec == CHD_TAG('c', 'd', 'z', 'l')) ? CHD_TAG('z', 'l', 'i', 'b') : CHD_TAG('l', 'z', 'm', 'a');
        if (!chd_decode_plain_codec(st, type, sub_codec, st->in_scratch + start, base_len, st->sec_scratch, (size_t)frames * CHD_SECTOR, err, err_sz)) return 0;
        if (!inflate_raw_buf(st->in_scratch + start + base_len, len - (start + base_len), st->sub_scratch, (size_t)frames * CHD_SUBCODE, err, err_sz)) return 0;
        for (uint32_t f = 0; f < frames; f++) {
          if (st->in_scratch[f >> 3] & (1u << (f & 7u))) cd_make_sync_and_ecc(st->sec_scratch + (size_t)f * CHD_SECTOR);
        }
      }
      for (uint32_t f = 0; f < frames; f++) {
        memcpy(out + (size_t)f * CHD_FRAME, st->sec_scratch + (size_t)f * CHD_SECTOR, CHD_SECTOR);
        memcpy(out + (size_t)f * CHD_FRAME + CHD_SECTOR, st->sub_scratch + (size_t)f * CHD_SUBCODE, CHD_SUBCODE);
      }
    } else {
      set_err(err, err_sz, "CHD uses an unsupported codec.");
      return 0;
    }

    if (chd_crc16(out, st->hunk_bytes) != st->map_crc[n]) {
      set_err(err, err_sz, "Decoded CHD hunk failed CRC-16 check.");
      return 0;
    }
    return 1;
  }

  /* CHD v3 / v4 */
  if (type == 1u) {
    if (st->compression != 1u && st->compression != 2u) {
      set_err(err, err_sz, "Unsupported CHD v3/v4 compression.");
      return 0;
    }
    if (len > st->in_scratch_cap) {
      size_t ncap = len ? len : 1u;
      uint8_t *grown = (uint8_t *)realloc(st->in_scratch, ncap);
      if (!grown) return 0;
      st->in_scratch = grown;
      st->in_scratch_cap = ncap;
    }
    if (!read_exact_at(st->file, off, st->in_scratch, len)) {
      set_err(err, err_sz, "Can't read compressed CHD hunk.");
      return 0;
    }
    return inflate_raw_buf(st->in_scratch, len, out, st->hunk_bytes, err, err_sz);
  }
  if (type == 2u) {
    if (!read_exact_at(st->file, off, out, st->hunk_bytes)) {
      set_err(err, err_sz, "Can't read uncompressed CHD hunk.");
      return 0;
    }
    return 1;
  }
  if (type == 3u) {
    const uint8_t *eight = st->map_v4_raw + (size_t)n * 16u;
    for (uint32_t at = 0; at < st->hunk_bytes; at += 8u) {
      uint32_t take = st->hunk_bytes - at < 8u ? st->hunk_bytes - at : 8u;
      memcpy(out + at, eight, take);
    }
    return 1;
  }
  if (type == 4u) {
    if (depth >= 8) {
      set_err(err, err_sz, "CHD self-hunk reference loop.");
      return 0;
    }
    const uint8_t *ref = chd_get_hunk(st, (uint32_t)off, depth + 1, err, err_sz);
    if (!ref) return 0;
    memcpy(out, ref, st->hunk_bytes);
    return 1;
  }
  set_err(err, err_sz, "Unsupported CHD v3/v4 hunk type.");
  return 0;
}

static uint32_t cd_track_data_size(const char *type) {
  if (strcmp(type, "MODE1") == 0 || strcmp(type, "MODE2_FORM1") == 0) return 2048u;
  if (strcmp(type, "MODE2") == 0 || strcmp(type, "MODE2_FORM_MIX") == 0) return 2336u;
  if (strcmp(type, "MODE2_FORM2") == 0) return 2324u;
  return 2352u;
}

static int parse_chd_tracks(chd_state *st, uint64_t meta_off, chd_track *tracks, int max_tracks, int *out_count, char *err, size_t err_sz) {
  int cnt = 0;
  uint8_t entry[16];
  char buf[512];
  uint64_t at = meta_off;
  int guard = 0;

  while (at != 0u && guard++ < 512) {
    if (!read_exact_at(st->file, at, entry, 16)) {
      set_err(err, err_sz, "Truncated CHD metadata.");
      return 0;
    }
    uint32_t tag = u32be(entry);
    uint32_t length = u24be(entry + 5);
    uint64_t next = u64be(entry + 8);
    if (tag == CHD_TAG('C', 'H', 'T', '2') || tag == CHD_TAG('C', 'H', 'T', 'R')) {
      size_t rd = length < sizeof buf - 1u ? length : sizeof buf - 1u;
      if (rd > 0 && !read_exact_at(st->file, at + 16u, (uint8_t *)buf, rd)) {
        set_err(err, err_sz, "Can't read CHD track metadata.");
        return 0;
      }
      buf[rd] = '\0';
      int num = 0;
      uint32_t frames = 0;
      char tname[32] = {0};
      char *p = buf;
      while (*p) {
        while (*p && isspace((unsigned char)*p)) p++;
        if (!*p) break;
        char *tok = p;
        while (*p && !isspace((unsigned char)*p)) p++;
        if (*p) *p++ = '\0';
        char *colon = strchr(tok, ':');
        if (!colon) continue;
        *colon = '\0';
        const char *val = colon + 1;
        if (strcmp(tok, "TRACK") == 0) num = atoi(val);
        else if (strcmp(tok, "TYPE") == 0) snprintf(tname, sizeof tname, "%s", val);
        else if (strcmp(tok, "FRAMES") == 0) frames = (uint32_t)strtoul(val, NULL, 10);
      }
      if (num > 0 && tname[0] && cnt < max_tracks) {
        tracks[cnt].number = num;
        tracks[cnt].data_size = cd_track_data_size(tname);
        tracks[cnt].frames = frames;
        tracks[cnt].is_audio = strcmp(tname, "AUDIO") == 0;
        cnt++;
      }
    }
    at = next;
  }

  for (int i = 0; i < cnt; i++) {
    for (int j = i + 1; j < cnt; j++) {
      if (tracks[j].number < tracks[i].number) {
        chd_track tmp = tracks[i];
        tracks[i] = tracks[j];
        tracks[j] = tmp;
      }
    }
  }
  *out_count = cnt;
  return 1;
}

static int chd_open_all(
  FILE *f,
  const uint8_t head[124],
  uint64_t file_size,
  uint64_t max_bytes,
  chd_state *st,
  chd_track cd_tracks[99],
  int *out_ntracks,
  uint64_t *out_total_bytes,
  char *err,
  size_t err_sz
) {
  memset(st, 0, sizeof *st);
  st->file = f;
  st->file_size = file_size;
  st->version = u32be(head + 12);

  uint64_t map_off = 0, meta_off = 0;
  if (st->version == 5u) {
    for (int i = 0; i < 4; i++) st->codecs[i] = u32be(head + 16 + i * 4);
    st->logical_bytes = u64be(head + 32);
    map_off = u64be(head + 40);
    meta_off = u64be(head + 48);
    st->hunk_bytes = u32be(head + 56);
    st->unit_bytes = u32be(head + 60);
    for (int i = 0; i < 20; i++) {
      if (head[104 + i] != 0u) {
        set_err(err, err_sz, "This CHD needs a parent CHD and cannot be read alone.");
        return 0;
      }
    }
    if (st->hunk_bytes == 0u) {
      set_err(err, err_sz, "CHD has zero hunk size.");
      return 0;
    }
    uint64_t hc = (st->logical_bytes + st->hunk_bytes - 1u) / st->hunk_bytes;
    if (hc > 16777216u) {
      set_err(err, err_sz, "CHD hunk count exceeds supported limit.");
      return 0;
    }
    st->hunks = (uint32_t)hc;
  } else if (st->version == 3u || st->version == 4u) {
    uint32_t flags = u32be(head + 16);
    if (flags & 1u) {
      set_err(err, err_sz, "This CHD needs a parent CHD and cannot be read alone.");
      return 0;
    }
    st->compression = u32be(head + 20);
    st->hunks = u32be(head + 24);
    st->logical_bytes = u64be(head + 28);
    meta_off = u64be(head + 36);
    st->hunk_bytes = st->version == 3u ? u32be(head + 76) : u32be(head + 44);
    st->unit_bytes = st->hunk_bytes;
    map_off = st->version == 3u ? 120u : 108u;
  } else {
    set_err(err, err_sz, "Unsupported CHD version (only versions 3, 4, and 5 are supported).");
    return 0;
  }

  if (st->hunk_bytes == 0u || st->hunk_bytes > 4u * 1024u * 1024u || st->hunks == 0u) {
    set_err(err, err_sz, "Invalid CHD geometry.");
    return 0;
  }

  st->map_type = (uint8_t *)calloc(st->hunks, sizeof(uint8_t));
  st->map_offset = (uint64_t *)calloc(st->hunks, sizeof(uint64_t));
  st->map_length = (uint32_t *)calloc(st->hunks, sizeof(uint32_t));
  st->map_crc = (uint16_t *)calloc(st->hunks, sizeof(uint16_t));
  if (!st->map_type || !st->map_offset || !st->map_length || !st->map_crc) {
    chd_free_state(st);
    set_err(err, err_sz, "Out of memory allocating CHD map.");
    return 0;
  }

  if (st->version == 5u) {
    if (st->codecs[0] == 0u) {
      uint8_t *raw = (uint8_t *)malloc((size_t)st->hunks * 4u);
      if (!raw || !read_exact_at(f, map_off, raw, (size_t)st->hunks * 4u)) {
        free(raw);
        chd_free_state(st);
        set_err(err, err_sz, "Can't read uncompressed CHD v5 map.");
        return 0;
      }
      for (uint32_t n = 0; n < st->hunks; n++) st->map_offset[n] = (uint64_t)u32be(raw + (size_t)n * 4u) * st->hunk_bytes;
      free(raw);
    } else {
      uint8_t top[16];
      if (!read_exact_at(f, map_off, top, 16)) {
        chd_free_state(st);
        set_err(err, err_sz, "Can't read CHD v5 map header.");
        return 0;
      }
      uint32_t map_bytes = u32be(top);
      uint64_t first = u48be(top + 4);
      uint16_t map_crc = u16be(top + 10);
      uint8_t len_bits = top[12];
      uint8_t self_bits = top[13];
      uint8_t parent_bits = top[14];
      if (len_bits > 32u || self_bits > 32u || parent_bits > 32u || map_bytes > 32u * 1024u * 1024u) {
        chd_free_state(st);
        set_err(err, err_sz, "Invalid CHD v5 map parameters.");
        return 0;
      }
      uint8_t *mbuf = (uint8_t *)malloc(map_bytes);
      uint8_t *raw = (uint8_t *)malloc((size_t)st->hunks * 12u);
      chd_huff *kinds = (chd_huff *)calloc(1, sizeof *kinds);
      if (!mbuf || !raw || !kinds || !read_exact_at(f, map_off + 16u, mbuf, map_bytes)) {
        free(mbuf);
        free(raw);
        free(kinds);
        chd_free_state(st);
        set_err(err, err_sz, "Can't read CHD v5 compressed map.");
        return 0;
      }
      chd_bits bits = {mbuf, 0, map_bytes, 0u, 0, 0};
      if (!chd_huff_read_rle(kinds, &bits, 16, 8)) {
        free(mbuf);
        free(raw);
        free(kinds);
        chd_free_state(st);
        set_err(err, err_sz, "Corrupt CHD v5 map Huffman tree.");
        return 0;
      }
      int repeat = 0;
      uint8_t last = 0;
      for (uint32_t n = 0; n < st->hunks; n++) {
        if (repeat > 0) {
          st->map_type[n] = last;
          repeat--;
          continue;
        }
        uint32_t kind = chd_huff_decode(kinds, &bits);
        if (bits.over) break;
        if (kind == 7u) {
          st->map_type[n] = last;
          repeat = 2 + (int)chd_huff_decode(kinds, &bits);
        } else if (kind == 8u) {
          st->map_type[n] = last;
          uint32_t hi = chd_huff_decode(kinds, &bits);
          uint32_t lo = chd_huff_decode(kinds, &bits);
          repeat = 2 + 16 + (int)((hi << 4) | lo);
        } else {
          last = (uint8_t)kind;
          st->map_type[n] = last;
        }
      }
      free(kinds);
      uint64_t at = first, last_self = 0, last_parent = 0;
      uint64_t units_per_hunk = st->unit_bytes ? st->hunk_bytes / st->unit_bytes : 1u;
      for (uint32_t n = 0; n < st->hunks && !bits.over; n++) {
        uint64_t offset = at;
        uint32_t length = 0;
        uint16_t crc = 0;
        switch (st->map_type[n]) {
          case 0: case 1: case 2: case 3:
            length = chd_read(&bits, len_bits);
            at += length;
            crc = (uint16_t)chd_read(&bits, 16);
            break;
          case 4:
            length = st->hunk_bytes;
            at += length;
            crc = (uint16_t)chd_read(&bits, 16);
            break;
          case 5:
            offset = last_self = chd_read(&bits, self_bits);
            break;
          case 6:
            offset = last_parent = chd_read(&bits, parent_bits);
            break;
          case 10:
            last_self++;
            /* fallthrough */
          case 9:
            st->map_type[n] = 5u;
            offset = last_self;
            break;
          case 11:
            st->map_type[n] = 6u;
            offset = last_parent = (uint64_t)n * units_per_hunk;
            break;
          case 13:
            last_parent += units_per_hunk;
            /* fallthrough */
          case 12:
            st->map_type[n] = 6u;
            offset = last_parent;
            break;
          default:
            bits.over = 1;
            break;
        }
        st->map_offset[n] = offset;
        st->map_length[n] = length;
        st->map_crc[n] = crc;
        uint8_t *e = raw + (size_t)n * 12u;
        e[0] = st->map_type[n];
        e[1] = (uint8_t)(length >> 16);
        e[2] = (uint8_t)(length >> 8);
        e[3] = (uint8_t)length;
        for (int i = 0; i < 6; i++) e[4 + i] = (uint8_t)((offset >> (40 - i * 8)) & 0xFFu);
        e[10] = (uint8_t)(crc >> 8);
        e[11] = (uint8_t)crc;
      }
      int bad_map = bits.over || (chd_crc16(raw, (size_t)st->hunks * 12u) != map_crc);
      free(mbuf);
      free(raw);
      if (bad_map) {
        chd_free_state(st);
        set_err(err, err_sz, "Corrupt CHD v5 map checksum.");
        return 0;
      }
    }
  } else {
    st->map_v4_raw = (uint8_t *)malloc((size_t)st->hunks * 16u);
    if (!st->map_v4_raw || !read_exact_at(f, map_off, st->map_v4_raw, (size_t)st->hunks * 16u)) {
      chd_free_state(st);
      set_err(err, err_sz, "Can't read CHD v3/v4 map.");
      return 0;
    }
    for (uint32_t n = 0; n < st->hunks; n++) {
      const uint8_t *e = st->map_v4_raw + (size_t)n * 16u;
      st->map_offset[n] = u64be(e);
      st->map_length[n] = (uint32_t)u16be(e + 12) | ((uint32_t)e[14] << 16);
      st->map_type[n] = e[15] & 15u;
    }
  }

  int ntracks = 0;
  if (!parse_chd_tracks(st, meta_off, cd_tracks, 99, &ntracks, err, err_sz)) {
    chd_free_state(st);
    return 0;
  }

  uint64_t total_image_bytes = 0;
  if (ntracks > 0) {
    for (int i = 0; i < ntracks; i++) total_image_bytes += (uint64_t)cd_tracks[i].frames * cd_tracks[i].data_size;
  } else {
    total_image_bytes = st->logical_bytes;
  }
  if (max_bytes > 0 && total_image_bytes > max_bytes) {
    chd_free_state(st);
    set_err(err, err_sz, "CHD disc image is larger than the slot allows.");
    return 0;
  }
  *out_ntracks = ntracks;
  *out_total_bytes = total_image_bytes;
  return 1;
}

static int hash_chd(
  FILE *f,
  const uint8_t head[124],
  uint64_t file_size,
  uint64_t max_bytes,
  const hash_xfer_ctx *xfer,
  dp_hash_result *out,
  char *err,
  size_t err_sz
) {
  chd_state st;
  chd_track *cd_tracks = (chd_track *)calloc(99, sizeof *cd_tracks);
  if (!cd_tracks) {
    set_err(err, err_sz, "Out of memory.");
    return 0;
  }
  int ntracks = 0;
  uint64_t total_image_bytes = 0;
  if (!chd_open_all(f, head, file_size, max_bytes, &st, cd_tracks, &ntracks, &total_image_bytes, err, err_sz)) {
    free(cd_tracks);
    return 0;
  }

  dp_sha1_ctx sha;
  dp_sha1_init(&sha);
  uint64_t done_bytes = 0u;
  uint64_t next_report = 524288u;

  if (ntracks > 0) {
    if ((st.hunk_bytes % CHD_FRAME) != 0) {
      free(cd_tracks);
      chd_free_state(&st);
      set_err(err, err_sz, "CD CHD hunk size does not align to CD frames.");
      return 0;
    }
    uint32_t frames_per_hunk = st.hunk_bytes / CHD_FRAME;
    uint8_t *swap_buf = (uint8_t *)malloc(2352u);
    if (!swap_buf) {
      free(cd_tracks);
      chd_free_state(&st);
      set_err(err, err_sz, "Out of memory.");
      return 0;
    }
    uint64_t chd_frame = 0;
    for (int ti = 0; ti < ntracks; ti++) {
      const chd_track *t = &cd_tracks[ti];
      for (uint32_t i = 0; i < t->frames; i++) {
        if ((i & 31u) == 0u && hash_canceled(xfer)) {
          free(swap_buf);
          free(cd_tracks);
          chd_free_state(&st);
          set_err(err, err_sz, "Cancelled.");
          return 0;
        }
        uint64_t abs_frame = chd_frame + i;
        uint32_t hunk_n = (uint32_t)(abs_frame / frames_per_hunk);
        uint32_t within = (uint32_t)(abs_frame % frames_per_hunk);
        const uint8_t *hdata = chd_get_hunk(&st, hunk_n, 0, err, err_sz);
        if (!hdata) {
          free(swap_buf);
          free(cd_tracks);
          chd_free_state(&st);
          return 0;
        }
        const uint8_t *sec = hdata + (size_t)within * CHD_FRAME;
        if (t->is_audio) {
          for (uint32_t b = 0; b + 1u < t->data_size; b += 2u) {
            swap_buf[b] = sec[b + 1u];
            swap_buf[b + 1u] = sec[b];
          }
          dp_sha1_update(&sha, swap_buf, t->data_size);
        } else {
          dp_sha1_update(&sha, sec, t->data_size);
        }
        done_bytes += t->data_size;
        if (xfer && xfer->on_progress && done_bytes >= next_report) {
          xfer->on_progress(done_bytes, total_image_bytes, xfer->progress_userdata);
          next_report = done_bytes + 524288u;
        }
      }
      chd_frame += ((uint64_t)t->frames + 3u) & ~UINT64_C(3);
    }
    free(swap_buf);
  } else {
    uint64_t rem = st.logical_bytes;
    for (uint32_t n = 0; n < st.hunks && rem > 0; n++) {
      if (hash_canceled(xfer)) {
        free(cd_tracks);
        chd_free_state(&st);
        set_err(err, err_sz, "Cancelled.");
        return 0;
      }
      const uint8_t *hdata = chd_get_hunk(&st, n, 0, err, err_sz);
      if (!hdata) {
        free(cd_tracks);
        chd_free_state(&st);
        return 0;
      }
      size_t take = rem < st.hunk_bytes ? (size_t)rem : st.hunk_bytes;
      dp_sha1_update(&sha, hdata, take);
      rem -= take;
      done_bytes += take;
      if (xfer && xfer->on_progress && (done_bytes >= next_report || rem == 0u)) {
        xfer->on_progress(done_bytes, total_image_bytes, xfer->progress_userdata);
        next_report = done_bytes + 524288u;
      }
    }
  }
  if (xfer && xfer->on_progress) {
    xfer->on_progress(total_image_bytes, total_image_bytes, xfer->progress_userdata);
  }

  free(cd_tracks);
  chd_free_state(&st);
  dp_sha1_final_hex(&sha, out->sha1);
  out->size_bytes = total_image_bytes;
  out->is_disc = 1;
  snprintf(out->format, sizeof out->format, "chd");
  if (ntracks > 0) snprintf(out->detail, sizeof out->detail, "CHD v%u, %d track%s", (unsigned)st.version, ntracks, ntracks == 1 ? "" : "s");
  else snprintf(out->detail, sizeof out->detail, "CHD v%u", (unsigned)st.version);
  return 1;
}

/* --- A file's mark, so it is read once ------------------------------------------------------ */

/* How long a file has to have been left alone for its mark to count. FAT keeps the time of a writing in steps of two seconds. */
#define DP_MARK_SETTLED_S 3

static int mark_one_file(dp_sha1_ctx *sha, const char *path, int64_t now) {
  uint64_t size = 0;
  int64_t written = 0;
#ifdef _WIN32
  struct _stat64 st;
  if (_stat64(path, &st) != 0 || (st.st_mode & _S_IFMT) != _S_IFREG) return 0;
#else
  struct stat st;
  if (stat(path, &st) != 0 || !S_ISREG(st.st_mode)) return 0;
#endif
  size = st.st_size >= 0 ? (uint64_t)st.st_size : 0u;
  written = (int64_t)st.st_mtime;
  if (now - written < DP_MARK_SETTLED_S && written - now < DP_MARK_SETTLED_S) return 0;
  uint8_t bytes[16];
  for (int i = 0; i < 8; i++) {
    bytes[i] = (uint8_t)(size >> (8 * i));
    bytes[8 + i] = (uint8_t)((uint64_t)written >> (8 * i));
  }
  dp_sha1_update(sha, bytes, sizeof bytes);
  return 1;
}

int dp_image_mark(const char *path, int is_disc, char out[DP_IMAGE_MARK_SIZE]) {
  if (!out) return 0;
  out[0] = '\0';
  if (!path || !path[0]) return 0;
  int64_t now = (int64_t)time(NULL);
  dp_sha1_ctx sha;
  dp_sha1_init(&sha);
  if (!mark_one_file(&sha, path, now)) return 0;
  if (is_disc) {
    char (*tracks)[4096] = calloc(99, sizeof *tracks);
    if (!tracks) return 0;
    int count = 0, ok = 1;
    if (dp_cue_list_tracks(path, tracks, 99, &count, NULL, 0u)) {
      for (int i = 0; ok && i < count; i++) ok = mark_one_file(&sha, tracks[i], now);
    }
    free(tracks);
    if (!ok) return 0;
  }
  dp_sha1_final_hex(&sha, out);
  return 1;
}

/* --- Public image hashing entrypoint -------------------------------------------------------- */

static int hash_image(
  const char *path,
  int is_disc,
  uint64_t max_bytes,
  const hash_xfer_ctx *xfer,
  dp_hash_result *out,
  char *error_buf,
  size_t error_size
) {
  if (hash_canceled(xfer)) {
    set_err(error_buf, error_size, "Cancelled.");
    return 0;
  }

  uint64_t fsize = 0;
  if (!file_stat_regular(path, &fsize, error_buf, error_size)) return 0;

  FILE *f = fopen(path, "rb");
  if (!f) {
    set_err(error_buf, error_size, "Can't open copy file.");
    return 0;
  }

  uint8_t head[4096];
  memset(head, 0, sizeof head);
  size_t hlen = fread(head, 1, fsize < sizeof head ? (size_t)fsize : sizeof head, f);
  if (hlen == 0) {
    fclose(f);
    set_err(error_buf, error_size, "Can't read copy file header.");
    return 0;
  }

  if (is_disc) {
    if (hlen >= 8u && memcmp(head, "MComprHD", 8) == 0) {
      if (fsize < 108u) {
        fclose(f);
        set_err(error_buf, error_size, "Truncated CHD file header.");
        return 0;
      }
      int ok = hash_chd(f, head, fsize, max_bytes, xfer, out, error_buf, error_size);
      fclose(f);
      return ok;
    }
    if (hlen >= 4u && (memcmp(head, "CISO", 4) == 0 || memcmp(head, "ZISO", 4) == 0)) {
      if (fsize < 24u) {
        fclose(f);
        set_err(error_buf, error_size, "Truncated CSO header.");
        return 0;
      }
      int ok = hash_cso(f, head, fsize, max_bytes, xfer, out, error_buf, error_size);
      fclose(f);
      return ok;
    }
    if (looks_like_cue_bytes(head, hlen)) {
      int ok = hash_cue_files(path, f, fsize, max_bytes, xfer, out, error_buf, error_size);
      fclose(f);
      return ok;
    }
  }

  if (max_bytes > 0 && fsize > max_bytes) {
    fclose(f);
    set_err(error_buf, error_size, "The file is larger than the slot allows.");
    return 0;
  }

  dp_sha1_ctx sha;
  dp_sha1_init(&sha);
  hash_xfer_ctx raw_xfer;
  if (xfer) raw_xfer = *xfer;
  else memset(&raw_xfer, 0, sizeof raw_xfer);
  raw_xfer.done_base = 0u;
  raw_xfer.total_bytes = fsize;
  int ok = stream_file_into_sha1(f, fsize, &sha, &raw_xfer, error_buf, error_size);
  fclose(f);
  if (!ok) return 0;

  dp_sha1_final_hex(&sha, out->sha1);
  out->size_bytes = fsize;
  out->is_disc = is_disc ? 1 : 0;
  snprintf(out->format, sizeof out->format, "%s", is_disc ? "disc" : "rom");
  out->detail[0] = '\0';
  return 1;
}

int dp_hash_file_image_ex(
  const char *path,
  int is_disc,
  uint64_t max_bytes,
  volatile int *cancel_flag,
  dp_hash_progress_fn on_progress,
  void *progress_userdata,
  dp_hash_result *out,
  char *error_buf,
  size_t error_size
) {
  if (!out) {
    set_err(error_buf, error_size, "Internal error: NULL hash output.");
    return 0;
  }
  memset(out, 0, sizeof *out);
  hash_xfer_ctx xfer;
  memset(&xfer, 0, sizeof xfer);
  xfer.cancel_flag = cancel_flag;
  xfer.on_progress = on_progress;
  xfer.progress_userdata = progress_userdata;
  char before[DP_IMAGE_MARK_SIZE], after[DP_IMAGE_MARK_SIZE];
  int marked = dp_image_mark(path, is_disc, before);
  if (!hash_image(path, is_disc, max_bytes, &xfer, out, error_buf, error_size)) return 0;
  /* a file written while it was being read has no mark, so it is read again next time */
  if (marked && dp_image_mark(path, is_disc, after) && strcmp(before, after) == 0) {
    memcpy(out->mark, before, sizeof before);
  }
  return 1;
}

int dp_hash_file_image(const char *path, int is_disc, uint64_t max_bytes, dp_hash_result *out, char *error_buf, size_t error_size) {
  return dp_hash_file_image_ex(path, is_disc, max_bytes, NULL, NULL, NULL, out, error_buf, error_size);
}

/* --- Bounded In-Memory Window & CD Audio Preview Readers ------------------------------------ */

static uint32_t detect_raw_sector_size(const uint8_t *buf, size_t len) {
  static const uint8_t CD_SYNC[12] = { 0x00, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x00 };
  if (buf && len >= 2364u && memcmp(buf, CD_SYNC, 12u) == 0 && memcmp(buf + 2352u, CD_SYNC, 12u) == 0) {
    return 2352u;
  }
  return 2048u;
}

static int window_cso(
  FILE *f,
  const uint8_t head[24],
  uint64_t file_size,
  uint64_t offset,
  uint8_t *dst,
  size_t want_len,
  dp_disc_window_info *out_info,
  char *err,
  size_t err_sz
) {
  cso_state cs;
  if (!cso_open_state(f, head, file_size, 0u, &cs, err, err_sz)) return 0;

  uint32_t copied = 0u;
  if (offset < cs.total_size && want_len > 0u) {
    size_t start_blk = (size_t)(offset / cs.block_size);
    size_t blk_off = (size_t)(offset % cs.block_size);
    for (size_t n = start_blk; n < cs.blocks && (size_t)copied < want_len; n++) {
      const uint8_t *blk_out = NULL;
      size_t bw = 0u;
      if (!cso_read_block(&cs, n, &blk_out, &bw, err, err_sz)) {
        cso_free_state(&cs);
        return 0;
      }
      if (blk_off < bw) {
        size_t take = bw - blk_off;
        if (take > want_len - (size_t)copied) take = want_len - (size_t)copied;
        memcpy(dst + copied, blk_out + blk_off, take);
        copied += (uint32_t)take;
      }
      blk_off = 0u;
    }
  }

  if (out_info) {
    out_info->image_size = cs.total_size;
    out_info->bytes_read = copied;
    out_info->is_disc = 1;
    snprintf(out_info->format, sizeof out_info->format, "%s", cs.is_zso ? "zso" : "cso");
    out_info->track_count = 1;
    out_info->has_audio_track = 0;
    out_info->data_sector_size = detect_raw_sector_size(dst, copied);
  }
  cso_free_state(&cs);
  return 1;
}

static int window_chd(
  FILE *f,
  const uint8_t head[124],
  uint64_t file_size,
  uint64_t offset,
  uint8_t *dst,
  size_t want_len,
  dp_disc_window_info *out_info,
  char *err,
  size_t err_sz
) {
  chd_state st;
  chd_track *cd_tracks = (chd_track *)calloc(99, sizeof *cd_tracks);
  if (!cd_tracks) {
    set_err(err, err_sz, "Out of memory.");
    return 0;
  }
  int ntracks = 0;
  uint64_t total_image_bytes = 0;
  if (!chd_open_all(f, head, file_size, 0u, &st, cd_tracks, &ntracks, &total_image_bytes, err, err_sz)) {
    free(cd_tracks);
    return 0;
  }

  uint32_t copied = 0u;
  int has_audio = 0;
  uint32_t sec_sz = 2048u;

  if (ntracks > 0) {
    if ((st.hunk_bytes % CHD_FRAME) != 0u) {
      free(cd_tracks);
      chd_free_state(&st);
      set_err(err, err_sz, "CD CHD hunk size does not align to CD frames.");
      return 0;
    }
    for (int i = 0; i < ntracks; i++) {
      if (cd_tracks[i].is_audio) has_audio = 1;
    }
    sec_sz = cd_tracks[0].data_size;
    uint32_t frames_per_hunk = st.hunk_bytes / CHD_FRAME;
    uint64_t chd_frame = 0u;
    uint64_t img_pos = 0u;

    for (int ti = 0; ti < ntracks && (size_t)copied < want_len; ti++) {
      const chd_track *t = &cd_tracks[ti];
      uint64_t track_bytes = (uint64_t)t->frames * t->data_size;
      if (img_pos + track_bytes <= offset) {
        img_pos += track_bytes;
        chd_frame += ((uint64_t)t->frames + 3u) & ~UINT64_C(3);
        continue;
      }
      uint32_t start_fr = 0u;
      if (offset > img_pos) {
        start_fr = (uint32_t)((offset - img_pos) / t->data_size);
        img_pos += (uint64_t)start_fr * t->data_size;
      }
      for (uint32_t fr = start_fr; fr < t->frames && (size_t)copied < want_len; fr++) {
        uint64_t abs_frame = chd_frame + fr;
        uint32_t hunk_n = (uint32_t)(abs_frame / frames_per_hunk);
        uint32_t within = (uint32_t)(abs_frame % frames_per_hunk);
        const uint8_t *hdata = chd_get_hunk(&st, hunk_n, 0, err, err_sz);
        if (!hdata) {
          free(cd_tracks);
          chd_free_state(&st);
          return 0;
        }
        const uint8_t *sec = hdata + (size_t)within * CHD_FRAME;
        size_t in_sec_off = offset > img_pos ? (size_t)(offset - img_pos) : 0u;
        if (in_sec_off < t->data_size) {
          size_t take = t->data_size - in_sec_off;
          if (take > want_len - (size_t)copied) take = want_len - (size_t)copied;
          if (t->is_audio) {
            for (size_t b = 0u; b < take; b++) {
              size_t sb = in_sec_off + b;
              dst[copied + b] = sec[(sb ^ 1u) < t->data_size ? (sb ^ 1u) : sb];
            }
          } else {
            memcpy(dst + copied, sec + in_sec_off, take);
          }
          copied += (uint32_t)take;
        }
        img_pos += t->data_size;
      }
      chd_frame += ((uint64_t)t->frames + 3u) & ~UINT64_C(3);
    }
  } else if (offset < st.logical_bytes && want_len > 0u) {
    uint32_t hunk_n = (uint32_t)(offset / st.hunk_bytes);
    size_t hunk_off = (size_t)(offset % st.hunk_bytes);
    uint64_t pos = offset;
    for (; hunk_n < st.hunks && pos < st.logical_bytes && (size_t)copied < want_len; hunk_n++) {
      const uint8_t *hdata = chd_get_hunk(&st, hunk_n, 0, err, err_sz);
      if (!hdata) {
        free(cd_tracks);
        chd_free_state(&st);
        return 0;
      }
      uint64_t rem_img = st.logical_bytes - pos;
      size_t avail = st.hunk_bytes - hunk_off;
      if ((uint64_t)avail > rem_img) avail = (size_t)rem_img;
      size_t take = avail;
      if (take > want_len - (size_t)copied) take = want_len - (size_t)copied;
      memcpy(dst + copied, hdata + hunk_off, take);
      copied += (uint32_t)take;
      pos += take;
      hunk_off = 0u;
    }
    sec_sz = detect_raw_sector_size(dst, copied);
  }

  if (out_info) {
    out_info->image_size = total_image_bytes;
    out_info->bytes_read = copied;
    out_info->is_disc = 1;
    snprintf(out_info->format, sizeof out_info->format, "chd");
    out_info->track_count = ntracks > 0 ? ntracks : 1;
    out_info->has_audio_track = has_audio;
    out_info->data_sector_size = sec_sz;
  }
  free(cd_tracks);
  chd_free_state(&st);
  return 1;
}

int dp_copy_read_window(
  const char *path,
  int is_disc,
  uint64_t offset,
  uint8_t *dst,
  size_t want_len,
  dp_disc_window_info *out_info,
  char *error_buf,
  size_t error_size
) {
  if (out_info) memset(out_info, 0, sizeof *out_info);
  if (want_len > (16u * 1024u * 1024u)) want_len = (16u * 1024u * 1024u);
  if (want_len > 0u && !dst) {
    set_err(error_buf, error_size, "Internal error: NULL read buffer.");
    return 0;
  }

  uint64_t fsize = 0;
  if (!file_stat_regular(path, &fsize, error_buf, error_size)) return 0;

  FILE *f = fopen(path, "rb");
  if (!f) {
    set_err(error_buf, error_size, "Can't open copy file.");
    return 0;
  }
  if (fsize == 0u) {
    fclose(f);
    if (out_info) {
      out_info->image_size = 0u;
      out_info->bytes_read = 0u;
      out_info->is_disc = is_disc ? 1 : 0;
      snprintf(out_info->format, sizeof out_info->format, "%s", is_disc ? "disc" : "rom");
    }
    return 1;
  }

  uint8_t head[4096];
  memset(head, 0, sizeof head);
  size_t hlen = fread(head, 1u, fsize < sizeof head ? (size_t)fsize : sizeof head, f);
  if (hlen == 0u) {
    fclose(f);
    set_err(error_buf, error_size, "Can't read copy file.");
    return 0;
  }

  if (is_disc) {
    if (hlen >= 8u && memcmp(head, "MComprHD", 8) == 0) {
      if (fsize < 108u) {
        fclose(f);
        set_err(error_buf, error_size, "Truncated CHD file header.");
        return 0;
      }
      int ok = window_chd(f, head, fsize, offset, dst, want_len, out_info, error_buf, error_size);
      fclose(f);
      return ok;
    }
    if (hlen >= 4u && (memcmp(head, "CISO", 4) == 0 || memcmp(head, "ZISO", 4) == 0)) {
      if (fsize < 24u) {
        fclose(f);
        set_err(error_buf, error_size, "Truncated CSO header.");
        return 0;
      }
      int ok = window_cso(f, head, fsize, offset, dst, want_len, out_info, error_buf, error_size);
      fclose(f);
      return ok;
    }
    if (looks_like_cue_bytes(head, hlen)) {
      char (*tracks)[4096] = (char (*)[4096])calloc(99u, sizeof *tracks);
      if (!tracks) {
        fclose(f);
        set_err(error_buf, error_size, "Out of memory.");
        return 0;
      }
      int ntracks = 0;
      int ok = parse_cue_sheet(path, f, fsize, tracks, 99, &ntracks, error_buf, error_size);
      fclose(f);
      if (!ok) {
        free(tracks);
        return 0;
      }
      uint64_t total = 0u;
      uint64_t t0_size = 0u;
      for (int i = 0; i < ntracks; i++) {
        uint64_t sz = 0u;
        if (!file_stat_regular(tracks[i], &sz, error_buf, error_size)) {
          free(tracks);
          return 0;
        }
        if (i == 0) t0_size = sz;
        total += sz;
      }
      uint32_t copied = 0u;
      if (offset < t0_size && want_len > 0u) {
        FILE *tf = fopen(tracks[0], "rb");
        if (!tf) {
          free(tracks);
          set_err(error_buf, error_size, "Can't open .cue track file.");
          return 0;
        }
        uint64_t rem = t0_size - offset;
        size_t rd = (size_t)(rem < want_len ? rem : want_len);
        if (dp_fseek64(tf, offset) == 0 && fread(dst, 1u, rd, tf) == rd) {
          copied = (uint32_t)rd;
        } else {
          fclose(tf);
          free(tracks);
          set_err(error_buf, error_size, "Can't read .cue track data.");
          return 0;
        }
        fclose(tf);
      }
      free(tracks);
      if (out_info) {
        out_info->image_size = total;
        out_info->bytes_read = copied;
        out_info->is_disc = 1;
        snprintf(out_info->format, sizeof out_info->format, "cue");
        out_info->track_count = ntracks;
        out_info->has_audio_track = ntracks > 1 ? 1 : 0;
        out_info->data_sector_size = detect_raw_sector_size(dst, copied);
      }
      return 1;
    }
  }

  uint32_t copied = 0u;
  if (offset < fsize && want_len > 0u) {
    uint64_t rem = fsize - offset;
    size_t rd = (size_t)(rem < want_len ? rem : want_len);
    if (dp_fseek64(f, offset) != 0 || fread(dst, 1u, rd, f) != rd) {
      fclose(f);
      set_err(error_buf, error_size, "Can't read copy bytes.");
      return 0;
    }
    copied = (uint32_t)rd;
  }
  fclose(f);

  if (out_info) {
    out_info->image_size = fsize;
    out_info->bytes_read = copied;
    out_info->is_disc = is_disc ? 1 : 0;
    snprintf(out_info->format, sizeof out_info->format, "%s", is_disc ? "iso" : "rom");
    out_info->track_count = 1;
    out_info->has_audio_track = 0;
    out_info->data_sector_size = is_disc ? detect_raw_sector_size(dst, copied) : 0u;
  }
  return 1;
}

int dp_disc_read_audio_preview(
  const char *path,
  uint32_t max_frames,
  int16_t **out_pcm_stereo,
  uint32_t *out_frames,
  char *error_buf,
  size_t error_size
) {
  if (out_pcm_stereo) *out_pcm_stereo = NULL;
  if (out_frames) *out_frames = 0u;
  if (!path || !out_pcm_stereo || !out_frames || max_frames == 0u) return 0;
  if (max_frames > 44100u * 5u) max_frames = 44100u * 5u;

  uint64_t fsize = 0u;
  if (!file_stat_regular(path, &fsize, error_buf, error_size) || fsize == 0u) return 0;
  FILE *f = fopen(path, "rb");
  if (!f) return 0;

  uint8_t head[4096];
  memset(head, 0, sizeof head);
  size_t hlen = fread(head, 1u, fsize < sizeof head ? (size_t)fsize : sizeof head, f);
  if (hlen == 0u) {
    fclose(f);
    return 0;
  }

  if (hlen >= 8u && memcmp(head, "MComprHD", 8) == 0 && fsize >= 108u) {
    chd_state st;
    chd_track *cd_tracks = (chd_track *)calloc(99, sizeof *cd_tracks);
    int ntracks = 0;
    uint64_t total_bytes = 0u;
    if (!cd_tracks || !chd_open_all(f, head, fsize, 0u, &st, cd_tracks, &ntracks, &total_bytes, error_buf, error_size)) {
      free(cd_tracks);
      fclose(f);
      return 0;
    }
    int ok = 0;
    if (ntracks > 0 && (st.hunk_bytes % CHD_FRAME) == 0u) {
      uint32_t frames_per_hunk = st.hunk_bytes / CHD_FRAME;
      uint64_t chd_frame = 0u;
      for (int ti = 0; ti < ntracks; ti++) {
        const chd_track *t = &cd_tracks[ti];
        if (t->is_audio && t->frames > 0u) {
          uint64_t avail_frames = ((uint64_t)t->frames * t->data_size) / 4u;
          uint32_t want_frames = avail_frames < max_frames ? (uint32_t)avail_frames : max_frames;
          int16_t *pcm = (int16_t *)malloc((size_t)want_frames * 2u * sizeof(int16_t));
          if (pcm) {
            uint32_t written = 0u;
            uint32_t skip_sec = t->frames > 150u ? 150u : 0u;
            for (uint32_t fr = skip_sec; fr < t->frames && written < want_frames; fr++) {
              uint64_t abs_frame = chd_frame + fr;
              const uint8_t *hdata = chd_get_hunk(&st, (uint32_t)(abs_frame / frames_per_hunk), 0, error_buf, error_size);
              if (!hdata) break;
              const uint8_t *sec = hdata + (size_t)(abs_frame % frames_per_hunk) * CHD_FRAME;
              for (uint32_t b = 0u; b + 3u < t->data_size && written < want_frames; b += 4u) {
                /* CD-DA in CHD is big-endian 16-bit stereo L/R. */
                pcm[written * 2u + 0u] = (int16_t)(((int16_t)(int8_t)sec[b] << 8) | sec[b + 1u]);
                pcm[written * 2u + 1u] = (int16_t)(((int16_t)(int8_t)sec[b + 2u] << 8) | sec[b + 3u]);
                written++;
              }
            }
            if (written > 0u) {
              *out_pcm_stereo = pcm;
              *out_frames = written;
              ok = 1;
            } else {
              free(pcm);
            }
          }
          break;
        }
        chd_frame += ((uint64_t)t->frames + 3u) & ~UINT64_C(3);
      }
    }
    free(cd_tracks);
    chd_free_state(&st);
    fclose(f);
    return ok;
  }

  if (looks_like_cue_bytes(head, hlen)) {
    char (*tracks)[4096] = (char (*)[4096])calloc(99u, sizeof *tracks);
    int ntracks = 0;
    if (tracks && parse_cue_sheet(path, f, fsize, tracks, 99, &ntracks, error_buf, error_size) && ntracks > 1) {
      fclose(f);
      uint64_t tsz = 0u;
      int ok = 0;
      if (file_stat_regular(tracks[1], &tsz, error_buf, error_size) && tsz >= 4u) {
        FILE *af = fopen(tracks[1], "rb");
        if (af) {
          uint64_t avail = tsz / 4u;
          uint32_t want_frames = avail < max_frames ? (uint32_t)avail : max_frames;
          size_t bytes = (size_t)want_frames * 4u;
          uint8_t *raw = (uint8_t *)malloc(bytes);
          int16_t *pcm = raw ? (int16_t *)malloc((size_t)want_frames * 2u * sizeof(int16_t)) : NULL;
          if (raw && pcm && fread(raw, 1u, bytes, af) == bytes) {
            for (uint32_t i = 0u; i < want_frames; i++) {
              pcm[i * 2u + 0u] = (int16_t)(raw[i * 4u + 0u] | ((uint16_t)raw[i * 4u + 1u] << 8));
              pcm[i * 2u + 1u] = (int16_t)(raw[i * 4u + 2u] | ((uint16_t)raw[i * 4u + 3u] << 8));
            }
            *out_pcm_stereo = pcm;
            *out_frames = want_frames;
            ok = 1;
          } else {
            free(pcm);
          }
          free(raw);
          fclose(af);
        }
      }
      free(tracks);
      return ok;
    }
    free(tracks);
  }

  fclose(f);
  return 0;
}
