/*
 * Pure-C11 in-memory PNG decoder and real capture clip loader for the
 * Dreamports native launcher. Zero SDL3 dependencies.
 *
 * SPDX-License-Identifier: MIT
 */

#if defined(__APPLE__)
#define _DARWIN_C_SOURCE 1
#elif !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#define _FILE_OFFSET_BITS 64
#endif

#include "media.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <io.h>
#include <windows.h>
#else
#include <fcntl.h>
#include <unistd.h>
#endif

#define DP_MEDIA_MAX_RAW_BYTES (64u * 1024u * 1024u)

static void set_err(char *buf, size_t sz, const char *msg) {
  if (!buf || !sz) return;
  snprintf(buf, sz, "%s", msg ? msg : "");
}

static uint32_t rd32be(const uint8_t *p) {
  return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

static uint16_t rd16le(const uint8_t *p) {
  return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static uint32_t rgba_pack(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
  return ((uint32_t)a << 24) | ((uint32_t)b << 16) | ((uint32_t)g << 8) | (uint32_t)r;
}

static const uint32_t CRC32_TABLE[256] = {
  0x00000000u, 0x77073096u, 0xee0e612cu, 0x990951bau, 0x076dc419u, 0x706af48fu, 0xe963a535u, 0x9e6495a3u,
  0x0edb8832u, 0x79dcb8a4u, 0xe0d5e91eu, 0x97d2d988u, 0x09b64c2bu, 0x7eb17cbdu, 0xe7b82d07u, 0x90bf1d91u,
  0x1db71064u, 0x6ab020f2u, 0xf3b97148u, 0x84be41deu, 0x1adad47du, 0x6ddde4ebu, 0xf4d4b551u, 0x83d385c7u,
  0x136c9856u, 0x646ba8c0u, 0xfd62f97au, 0x8a65c9ecu, 0x14015c4fu, 0x63066cd9u, 0xfa0f3d63u, 0x8d080df5u,
  0x3b6e20c8u, 0x4c69105eu, 0xd56041e4u, 0xa2677172u, 0x3c03e4d1u, 0x4b04d447u, 0xd20d85fdu, 0xa50ab56bu,
  0x35b5a8fau, 0x42b2986cu, 0xdbbbc9d6u, 0xacbcf940u, 0x32d86ce3u, 0x45df5c75u, 0xdcd60dcfu, 0xabd13d59u,
  0x26d930acu, 0x51de003au, 0xc8d75180u, 0xbfd06116u, 0x21b4f4b5u, 0x56b3c423u, 0xcfba9599u, 0xb8bda50fu,
  0x2802b89eu, 0x5f058808u, 0xc60cd9b2u, 0xb10be924u, 0x2f6f7c87u, 0x58684c11u, 0xc1611dabu, 0xb6662d3du,
  0x76dc4190u, 0x01db7106u, 0x98d220bcu, 0xefd5102au, 0x71b18589u, 0x06b6b51fu, 0x9fbfe4a5u, 0xe8b8d433u,
  0x7807c9a2u, 0x0f00f934u, 0x9609a88eu, 0xe10e9818u, 0x7f6a0dbbu, 0x086d3d2du, 0x91646c97u, 0xe6635c01u,
  0x6b6b51f4u, 0x1c6c6162u, 0x856530d8u, 0xf262004eu, 0x6c0695edu, 0x1b01a57bu, 0x8208f4c1u, 0xf50fc457u,
  0x65b0d9c6u, 0x12b7e950u, 0x8bbeb8eau, 0xfcb9887cu, 0x62dd1ddfu, 0x15da2d49u, 0x8cd37cf3u, 0xfbd44c65u,
  0x4db26158u, 0x3ab551ceu, 0xa3bc0074u, 0xd4bb30e2u, 0x4adfa541u, 0x3dd895d7u, 0xa4d1c46du, 0xd3d6f4fbu,
  0x4369e96au, 0x346ed9fcu, 0xad678846u, 0xda60b8d0u, 0x44042d73u, 0x33031de5u, 0xaa0a4c5fu, 0xdd0d7cc9u,
  0x5005713cu, 0x270241aau, 0xbe0b1010u, 0xc90c2086u, 0x5768b525u, 0x206f85b3u, 0xb966d409u, 0xce61e49fu,
  0x5edef90eu, 0x29d9c998u, 0xb0d09822u, 0xc7d7a8b4u, 0x59b33d17u, 0x2eb40d81u, 0xb7bd5c3bu, 0xc0ba6cadu,
  0xedb88320u, 0x9abfb3b6u, 0x03b6e20cu, 0x74b1d29au, 0xead54739u, 0x9dd277afu, 0x04db2615u, 0x73dc1683u,
  0xe3630b12u, 0x94643b84u, 0x0d6d6a3eu, 0x7a6a5aa8u, 0xe40ecf0bu, 0x9309ff9du, 0x0a00ae27u, 0x7d079eb1u,
  0xf00f9344u, 0x8708a3d2u, 0x1e01f268u, 0x6906c2feu, 0xf762575du, 0x806567cbu, 0x196c3671u, 0x6e6b06e7u,
  0xfed41b76u, 0x89d32be0u, 0x10da7a5au, 0x67dd4accu, 0xf9b9df6fu, 0x8ebeeff9u, 0x17b7be43u, 0x60b08ed5u,
  0xd6d6a3e8u, 0xa1d1937eu, 0x38d8c2c4u, 0x4fdff252u, 0xd1bb67f1u, 0xa6bc5767u, 0x3fb506ddu, 0x48b2364bu,
  0xd80d2bdau, 0xaf0a1b4cu, 0x36034af6u, 0x41047a60u, 0xdf60efc3u, 0xa867df55u, 0x316e8eefu, 0x4669be79u,
  0xcb61b38cu, 0xbc66831au, 0x256fd2a0u, 0x5268e236u, 0xcc0c7795u, 0xbb0b4703u, 0x220216b9u, 0x5505262fu,
  0xc5ba3bbeu, 0xb2bd0b28u, 0x2bb45a92u, 0x5cb36a04u, 0xc2d7ffa7u, 0xb5d0cf31u, 0x2cd99e8bu, 0x5bdeae1du,
  0x9b64c2b0u, 0xec63f226u, 0x756aa39cu, 0x026d930au, 0x9c0906a9u, 0xeb0e363fu, 0x72076785u, 0x05005713u,
  0x95bf4a82u, 0xe2b87a14u, 0x7bb12baeu, 0x0cb61b38u, 0x92d28e9bu, 0xe5d5be0du, 0x7cdcefb7u, 0x0bdbdf21u,
  0x86d3d2d4u, 0xf1d4e242u, 0x68ddb3f8u, 0x1fda836eu, 0x81be16cdu, 0xf6b9265bu, 0x6fb077e1u, 0x18b74777u,
  0x88085ae6u, 0xff0f6a70u, 0x66063bcau, 0x11010b5cu, 0x8f659effu, 0xf862ae69u, 0x616bffd3u, 0x166ccf45u,
  0xa00ae278u, 0xd70dd2eeu, 0x4e048354u, 0x3903b3c2u, 0xa7672661u, 0xd06016f7u, 0x4969474du, 0x3e6e77dbu,
  0xaed16a4au, 0xd9d65adcu, 0x40df0b66u, 0x37d83bf0u, 0xa9bcae53u, 0xdebb9ec5u, 0x47b2cf7fu, 0x30b5ffe9u,
  0xbdbdf21cu, 0xcabac28au, 0x53b39330u, 0x24b4a3a6u, 0xbad03605u, 0xcdd70693u, 0x54de5729u, 0x23d967bfu,
  0xb3667a2eu, 0xc4614ab8u, 0x5d681b02u, 0x2a6f2b94u, 0xb40bbe37u, 0xc30c8ea1u, 0x5a05df1bu, 0x2d02ef8du,
};

static uint32_t crc32_update(uint32_t crc, const uint8_t *buf, size_t len) {
  uint32_t c = crc ^ 0xFFFFFFFFu;
  for (size_t i = 0u; i < len; i++) {
    c = CRC32_TABLE[(c ^ buf[i]) & 0xFFu] ^ (c >> 8);
  }
  return c ^ 0xFFFFFFFFu;
}

static uint32_t bitrev_n(uint32_t v, int bits) {
  uint32_t r = 0u;
  for (int i = 0; i < bits; i++) {
    r = (r << 1) | (v & 1u);
    v >>= 1;
  }
  return r;
}

static uint32_t adler32_compute(const uint8_t *buf, size_t len) {
  uint32_t a = 1u;
  uint32_t b = 0u;
  for (size_t i = 0u; i < len; i++) {
    a += buf[i];
    if (a >= 65521u) a -= 65521u;
    b += a;
    if (b >= 65521u) b -= 65521u;
  }
  return (b << 16) | a;
}

/* --- Bounded Pure-C11 RFC 1951 Inflate ---------------------------------------------------- */

typedef struct inf_br {
  const uint8_t *data;
  size_t size;
  size_t byte_pos;
  uint32_t bit_buf;
  int bit_cnt;
} inf_br;

static void br_fill_avail(inf_br *br, int n) {
  while (br->bit_cnt < n && br->byte_pos < br->size) {
    br->bit_buf |= (uint32_t)br->data[br->byte_pos++] << br->bit_cnt;
    br->bit_cnt += 8;
  }
}

static int br_fill(inf_br *br, int n) {
  br_fill_avail(br, n);
  return br->bit_cnt >= n;
}

static int br_read(inf_br *br, int n, uint32_t *out) {
  if (n == 0) {
    *out = 0u;
    return 1;
  }
  if (!br_fill(br, n)) return 0;
  *out = br->bit_buf & ((1u << n) - 1u);
  br->bit_buf >>= n;
  br->bit_cnt -= n;
  return 1;
}

static void br_align_byte(inf_br *br) {
  int drop = br->bit_cnt & 7;
  if (drop > 0) {
    br->bit_buf >>= drop;
    br->bit_cnt -= drop;
  }
  /* Push whole prefetched bytes back to byte_pos before raw stored-block reads. */
  while (br->bit_cnt >= 8) {
    br->byte_pos--;
    br->bit_cnt -= 8;
  }
  br->bit_buf = 0u;
}

#define INF_HUFF_FAST_BITS 9
#define INF_HUFF_FAST_SIZE (1u << INF_HUFF_FAST_BITS)
#define INF_HUFF_FAST_MASK (INF_HUFF_FAST_SIZE - 1u)

typedef struct inf_huff {
  uint16_t counts[16];
  uint16_t symbols[320];
  uint16_t num_syms;
  uint16_t fast[INF_HUFF_FAST_SIZE]; /* (len << 10) | sym, 0 if len > 9 or invalid */
} inf_huff;

static int huff_build(inf_huff *h, const uint8_t *lengths, int count) {
  if (count <= 0 || count > 320) return 0;
  memset(h, 0, sizeof *h);
  for (int i = 0; i < count; i++) {
    if (lengths[i] > 15u) return 0;
    h->counts[lengths[i]]++;
  }
  if (h->counts[0] == (uint16_t)count) return 1;

  int left = 1;
  for (int len = 1; len <= 15; len++) {
    left <<= 1;
    left -= h->counts[len];
    if (left < 0) return 0;
  }

  uint16_t offs[16];
  offs[0] = 0u;
  offs[1] = 0u;
  for (int len = 1; len < 15; len++) {
    offs[len + 1] = (uint16_t)(offs[len] + h->counts[len]);
  }
  h->num_syms = (uint16_t)count;
  for (int sym = 0; sym < count; sym++) {
    uint8_t l = lengths[sym];
    if (l != 0u) h->symbols[offs[l]++] = (uint16_t)sym;
  }

  /* Populate 9-bit LSB-first fast lookup table for RFC 1951 canonical codes. */
  uint32_t first_code = 0u;
  int idx = 0;
  for (int len = 1; len <= INF_HUFF_FAST_BITS; len++) {
    uint32_t cnt = (uint32_t)h->counts[len];
    uint32_t step = 1u << len;
    for (uint32_t k = 0u; k < cnt; k++) {
      uint32_t rev = bitrev_n(first_code + k, len);
      uint16_t entry = (uint16_t)(((uint32_t)len << 10) | (uint32_t)h->symbols[idx + (int)k]);
      for (uint32_t fill = rev; fill < INF_HUFF_FAST_SIZE; fill += step) {
        h->fast[fill] = entry;
      }
    }
    idx += (int)cnt;
    first_code = (first_code + cnt) << 1;
  }
  return 1;
}

static int huff_decode(inf_br *br, const inf_huff *h, uint16_t *out_sym) {
  br_fill_avail(br, INF_HUFF_FAST_BITS);
  if (br->bit_cnt > 0) {
    uint16_t entry = h->fast[br->bit_buf & INF_HUFF_FAST_MASK];
    if (entry != 0u) {
      int len = (int)(entry >> 10);
      if (len <= br->bit_cnt) {
        br->bit_buf >>= len;
        br->bit_cnt -= len;
        *out_sym = (uint16_t)(entry & 0x3FFu);
        return 1;
      }
    }
  }
  int code = 0;
  int first = 0;
  int index = 0;
  for (int len = 1; len <= 15; len++) {
    uint32_t bit = 0u;
    if (!br_read(br, 1, &bit)) return 0;
    code |= (int)bit;
    int count = (int)h->counts[len];
    if (code - count < first) {
      int pos = index + (code - first);
      if (pos < 0 || pos >= 320) return 0;
      *out_sym = h->symbols[pos];
      return 1;
    }
    index += count;
    first += count;
    first <<= 1;
    code <<= 1;
  }
  return 0;
}

static int inflate_zlib(
  const uint8_t *src,
  size_t src_len,
  uint8_t *dst,
  size_t expected_len
) {
  static const uint16_t LEN_BASE[29] = {
    3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258
  };
  static const uint8_t LEN_EXTRA[29] = {
    0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0
  };
  static const uint16_t DIST_BASE[30] = {
    1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,
    1025,1537,2049,3073,4097,6145,8193,12289,16385,24577
  };
  static const uint8_t DIST_EXTRA[30] = {
    0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13
  };
  static const uint8_t CL_ORDER[19] = {
    16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15
  };

  if (!src || src_len < 6u || !dst) return 0;
  uint8_t cmf = src[0];
  uint8_t flg = src[1];
  if ((cmf & 0x0Fu) != 8u) return 0;
  if ((cmf >> 4) > 7u) return 0;
  if ((((uint16_t)cmf << 8) | flg) % 31u != 0u) return 0;
  if ((flg & 0x20u) != 0u) return 0;

  inf_huff *lit_h = (inf_huff *)calloc(1u, sizeof *lit_h);
  inf_huff *dist_h = (inf_huff *)calloc(1u, sizeof *dist_h);
  inf_huff *cl_h = (inf_huff *)calloc(1u, sizeof *cl_h);
  uint8_t *lens = (uint8_t *)calloc(320u, 1u);
  if (!lit_h || !dist_h || !cl_h || !lens) {
    free(lens); free(cl_h); free(dist_h); free(lit_h);
    return 0;
  }

  inf_br br;
  br.data = src + 2u;
  br.size = src_len - 6u; /* reserve 4-byte Adler-32 trailer */
  br.byte_pos = 0u;
  br.bit_buf = 0u;
  br.bit_cnt = 0;

  size_t out_pos = 0u;
  int ok = 1;
  uint32_t bfinal = 0u;

  do {
    uint32_t btype = 0u;
    if (!br_read(&br, 1, &bfinal) || !br_read(&br, 2, &btype)) {
      ok = 0;
      break;
    }

    if (btype == 0u) {
      br_align_byte(&br);
      if (br.byte_pos + 4u > br.size) {
        ok = 0;
        break;
      }
      uint16_t len = rd16le(br.data + br.byte_pos);
      uint16_t nlen = rd16le(br.data + br.byte_pos + 2u);
      br.byte_pos += 4u;
      if ((uint16_t)(len ^ 0xFFFFu) != nlen ||
          br.byte_pos + (size_t)len > br.size ||
          out_pos + (size_t)len > expected_len) {
        ok = 0;
        break;
      }
      if (len > 0u) {
        memcpy(dst + out_pos, br.data + br.byte_pos, len);
        out_pos += len;
        br.byte_pos += len;
      }
    } else if (btype == 1u || btype == 2u) {
      if (btype == 1u) {
        int idx = 0;
        while (idx < 144) lens[idx++] = 8u;
        while (idx < 256) lens[idx++] = 9u;
        while (idx < 280) lens[idx++] = 7u;
        while (idx < 288) lens[idx++] = 8u;
        if (!huff_build(lit_h, lens, 288)) { ok = 0; break; }
        for (int i = 0; i < 32; i++) lens[i] = 5u;
        if (!huff_build(dist_h, lens, 32)) { ok = 0; break; }
      } else {
        uint32_t hlit = 0u, hdist = 0u, hclen = 0u;
        if (!br_read(&br, 5, &hlit) || !br_read(&br, 5, &hdist) || !br_read(&br, 4, &hclen)) {
          ok = 0;
          break;
        }
        int nlit = (int)hlit + 257;
        int ndist = (int)hdist + 1;
        int ncl = (int)hclen + 4;
        if (nlit > 286 || ndist > 30 || ncl > 19) {
          ok = 0;
          break;
        }
        uint8_t cl_lens[19];
        memset(cl_lens, 0, sizeof cl_lens);
        for (int i = 0; i < ncl; i++) {
          uint32_t v = 0u;
          if (!br_read(&br, 3, &v)) { ok = 0; break; }
          cl_lens[CL_ORDER[i]] = (uint8_t)v;
        }
        if (!ok || !huff_build(cl_h, cl_lens, 19)) { ok = 0; break; }

        int total = nlit + ndist;
        memset(lens, 0, (size_t)total);
        int i = 0;
        while (i < total) {
          uint16_t sym = 0u;
          if (!huff_decode(&br, cl_h, &sym)) { ok = 0; break; }
          if (sym < 16u) {
            lens[i++] = (uint8_t)sym;
          } else {
            uint32_t rep = 0u;
            uint8_t val = 0u;
            if (sym == 16u) {
              if (i == 0 || !br_read(&br, 2, &rep)) { ok = 0; break; }
              rep += 3u;
              val = lens[i - 1];
            } else if (sym == 17u) {
              if (!br_read(&br, 3, &rep)) { ok = 0; break; }
              rep += 3u;
            } else if (sym == 18u) {
              if (!br_read(&br, 7, &rep)) { ok = 0; break; }
              rep += 11u;
            } else {
              ok = 0;
              break;
            }
            if (i + (int)rep > total) { ok = 0; break; }
            while (rep--) lens[i++] = val;
          }
        }
        if (!ok || !huff_build(lit_h, lens, nlit) || !huff_build(dist_h, lens + nlit, ndist)) {
          ok = 0;
          break;
        }
      }

      for (;;) {
        uint16_t sym = 0u;
        if (!huff_decode(&br, lit_h, &sym)) { ok = 0; break; }
        if (sym < 256u) {
          if (out_pos >= expected_len) { ok = 0; break; }
          dst[out_pos++] = (uint8_t)sym;
        } else if (sym == 256u) {
          break;
        } else {
          int lidx = (int)sym - 257;
          if (lidx < 0 || lidx >= 29) { ok = 0; break; }
          uint32_t lextra = 0u;
          if (!br_read(&br, LEN_EXTRA[lidx], &lextra)) { ok = 0; break; }
          uint32_t len = (uint32_t)LEN_BASE[lidx] + lextra;

          uint16_t dsym = 0u;
          if (!huff_decode(&br, dist_h, &dsym) || dsym >= 30u) { ok = 0; break; }
          uint32_t dextra = 0u;
          if (!br_read(&br, DIST_EXTRA[dsym], &dextra)) { ok = 0; break; }
          uint32_t dist = (uint32_t)DIST_BASE[dsym] + dextra;
          if (dist == 0u || (size_t)dist > out_pos || out_pos + (size_t)len > expected_len) {
            ok = 0;
            break;
          }
          for (uint32_t k = 0u; k < len; k++) {
            dst[out_pos] = dst[out_pos - dist];
            out_pos++;
          }
        }
      }
    } else {
      ok = 0;
      break;
    }
  } while (ok && !bfinal);

  if (ok && out_pos != expected_len) ok = 0;
  if (ok) {
    uint32_t expect_adler = rd32be(src + src_len - 4u);
    uint32_t actual_adler = adler32_compute(dst, expected_len);
    if (expect_adler != actual_adler) ok = 0;
  }

  free(lens);
  free(cl_h);
  free(dist_h);
  free(lit_h);
  return ok;
}

static uint8_t paeth_predictor(int a, int b, int c) {
  int p = a + b - c;
  int pa = p > a ? p - a : a - p;
  int pb = p > b ? p - b : b - p;
  int pc = p > c ? p - c : c - p;
  if (pa <= pb && pa <= pc) return (uint8_t)a;
  if (pb <= pc) return (uint8_t)b;
  return (uint8_t)c;
}

int dp_media_decode_png(
  const uint8_t *data,
  size_t size,
  dp_media_frame *out,
  char *err,
  size_t err_size
) {
  static const uint8_t SIG[8] = { 0x89u, 0x50u, 0x4Eu, 0x47u, 0x0Du, 0x0Au, 0x1Au, 0x0Au };
  if (out) memset(out, 0, sizeof *out);
  if (!data || !out || size < 33u || size > DP_MEDIA_MAX_PNG_BYTES) {
    set_err(err, err_size, "Invalid or oversized PNG input.");
    return 0;
  }
  if (memcmp(data, SIG, 8u) != 0) {
    set_err(err, err_size, "Not a valid PNG signature.");
    return 0;
  }

  uint32_t width = 0u, height = 0u;
  uint8_t bit_depth = 0u, color_type = 0u, interlace = 0u;
  int have_ihdr = 0, have_iend = 0;
  uint8_t palette[256][4];
  for (int i = 0; i < 256; i++) {
    palette[i][0] = 0u; palette[i][1] = 0u; palette[i][2] = 0u; palette[i][3] = 255u;
  }
  uint32_t pal_count = 0u;

  int has_trns_key = 0;
  uint8_t trns_r = 0u, trns_g = 0u, trns_b = 0u;

  uint8_t *idat = NULL;
  size_t idat_len = 0u;
  size_t idat_cap = 0u;

  size_t pos = 8u;
  while (pos + 12u <= size) {
    uint32_t clen = rd32be(data + pos);
    const uint8_t *ctype = data + pos + 4u;
    if ((size_t)clen > size - pos - 12u) {
      free(idat);
      set_err(err, err_size, "Truncated PNG chunk.");
      return 0;
    }
    const uint8_t *cdata = data + pos + 8u;
    uint32_t expect_crc = rd32be(cdata + clen);
    uint32_t actual_crc = crc32_update(0u, ctype, 4u + (size_t)clen);
    if (expect_crc != actual_crc) {
      free(idat);
      set_err(err, err_size, "Corrupt PNG chunk CRC.");
      return 0;
    }
    pos += 12u + (size_t)clen;

    if (memcmp(ctype, "IHDR", 4u) == 0) {
      if (have_ihdr || clen != 13u) {
        free(idat);
        set_err(err, err_size, "Invalid PNG IHDR chunk.");
        return 0;
      }
      width = rd32be(cdata);
      height = rd32be(cdata + 4u);
      bit_depth = cdata[8];
      color_type = cdata[9];
      uint8_t comp = cdata[10];
      uint8_t filt = cdata[11];
      interlace = cdata[12];
      if (width == 0u || height == 0u || width > DP_MEDIA_MAX_DIM || height > DP_MEDIA_MAX_DIM ||
          bit_depth != 8u || comp != 0u || filt != 0u || interlace != 0u ||
          (color_type != 0u && color_type != 2u && color_type != 3u && color_type != 4u && color_type != 6u)) {
        free(idat);
        set_err(err, err_size, "Unsupported PNG format.");
        return 0;
      }
      have_ihdr = 1;
    } else if (memcmp(ctype, "PLTE", 4u) == 0) {
      if (!have_ihdr || clen == 0u || (clen % 3u) != 0u || (clen / 3u) > 256u) {
        free(idat);
        set_err(err, err_size, "Invalid PNG PLTE chunk.");
        return 0;
      }
      pal_count = clen / 3u;
      for (uint32_t i = 0u; i < pal_count; i++) {
        palette[i][0] = cdata[i * 3u + 0u];
        palette[i][1] = cdata[i * 3u + 1u];
        palette[i][2] = cdata[i * 3u + 2u];
        palette[i][3] = 255u;
      }
    } else if (memcmp(ctype, "tRNS", 4u) == 0) {
      if (color_type == 3u) {
        for (uint32_t i = 0u; i < clen && i < 256u; i++) palette[i][3] = cdata[i];
      } else if (color_type == 0u && clen == 2u) {
        has_trns_key = 1;
        trns_r = cdata[1];
      } else if (color_type == 2u && clen == 6u) {
        has_trns_key = 1;
        trns_r = cdata[1];
        trns_g = cdata[3];
        trns_b = cdata[5];
      }
    } else if (memcmp(ctype, "IDAT", 4u) == 0) {
      if (!have_ihdr) {
        free(idat);
        set_err(err, err_size, "PNG IDAT before IHDR.");
        return 0;
      }
      if (clen > 0u) {
        if (idat_len > DP_MEDIA_MAX_PNG_BYTES - (size_t)clen) {
          free(idat);
          set_err(err, err_size, "Oversized PNG IDAT stream.");
          return 0;
        }
        if (idat_len + (size_t)clen > idat_cap) {
          size_t ncap = idat_cap ? idat_cap * 2u : 16384u;
          while (ncap < idat_len + (size_t)clen) ncap *= 2u;
          uint8_t *grown = (uint8_t *)realloc(idat, ncap);
          if (!grown) {
            free(idat);
            set_err(err, err_size, "Out of memory decoding PNG.");
            return 0;
          }
          idat = grown;
          idat_cap = ncap;
        }
        memcpy(idat + idat_len, cdata, clen);
        idat_len += (size_t)clen;
      }
    } else if (memcmp(ctype, "IEND", 4u) == 0) {
      have_iend = 1;
      break;
    }
  }

  if (!have_ihdr || !have_iend || !idat || idat_len < 6u ||
      (color_type == 3u && pal_count == 0u)) {
    free(idat);
    set_err(err, err_size, "Incomplete PNG structure.");
    return 0;
  }

  uint32_t bpp = (color_type == 0u || color_type == 3u) ? 1u
    : (color_type == 4u ? 2u : (color_type == 2u ? 3u : 4u));
  uint64_t row_bytes64 = (uint64_t)width * (uint64_t)bpp;
  uint64_t raw_bytes64 = (row_bytes64 + 1u) * (uint64_t)height;
  uint64_t px_bytes64 = (uint64_t)width * (uint64_t)height * 4u;
  if (raw_bytes64 > DP_MEDIA_MAX_RAW_BYTES || px_bytes64 > DP_MEDIA_MAX_RAW_BYTES) {
    free(idat);
    set_err(err, err_size, "PNG pixel buffer exceeds limits.");
    return 0;
  }

  uint8_t *raw = (uint8_t *)malloc((size_t)raw_bytes64);
  uint32_t *pixels = (uint32_t *)malloc((size_t)px_bytes64);
  if (!raw || !pixels) {
    free(pixels);
    free(raw);
    free(idat);
    set_err(err, err_size, "Out of memory unpacking PNG.");
    return 0;
  }

  if (!inflate_zlib(idat, idat_len, raw, (size_t)raw_bytes64)) {
    free(pixels);
    free(raw);
    free(idat);
    set_err(err, err_size, "Corrupt PNG zlib data.");
    return 0;
  }
  free(idat);

  size_t stride = (size_t)row_bytes64;
  uint8_t *prev = (uint8_t *)calloc(stride, 1u);
  if (!prev) {
    free(pixels);
    free(raw);
    set_err(err, err_size, "Out of memory filtering PNG.");
    return 0;
  }

  for (uint32_t y = 0u; y < height; y++) {
    uint8_t *row_in = raw + (size_t)y * (stride + 1u);
    uint8_t ftype = row_in[0];
    uint8_t *cur = row_in + 1u;
    if (ftype > 4u) {
      free(prev);
      free(pixels);
      free(raw);
      set_err(err, err_size, "Invalid PNG scanline filter.");
      return 0;
    }
    for (size_t x = 0u; x < stride; x++) {
      uint8_t a = (x >= (size_t)bpp) ? cur[x - bpp] : 0u;
      uint8_t b = prev[x];
      uint8_t c = (x >= (size_t)bpp) ? prev[x - bpp] : 0u;
      if (ftype == 1u) cur[x] = (uint8_t)(cur[x] + a);
      else if (ftype == 2u) cur[x] = (uint8_t)(cur[x] + b);
      else if (ftype == 3u) cur[x] = (uint8_t)(cur[x] + (uint8_t)(((unsigned)a + (unsigned)b) >> 1));
      else if (ftype == 4u) cur[x] = (uint8_t)(cur[x] + paeth_predictor((int)a, (int)b, (int)c));
    }
    memcpy(prev, cur, stride);

    uint32_t *dst_row = pixels + (size_t)y * (size_t)width;
    for (uint32_t x = 0u; x < width; x++) {
      const uint8_t *p = cur + (size_t)x * (size_t)bpp;
      if (color_type == 0u) {
        uint8_t g = p[0];
        uint8_t al = (has_trns_key && g == trns_r) ? 0u : 255u;
        dst_row[x] = rgba_pack(g, g, g, al);
      } else if (color_type == 2u) {
        uint8_t al = (has_trns_key && p[0] == trns_r && p[1] == trns_g && p[2] == trns_b) ? 0u : 255u;
        dst_row[x] = rgba_pack(p[0], p[1], p[2], al);
      } else if (color_type == 3u) {
        uint8_t idx = p[0];
        if ((uint32_t)idx >= pal_count) dst_row[x] = rgba_pack(0u, 0u, 0u, 255u);
        else dst_row[x] = rgba_pack(palette[idx][0], palette[idx][1], palette[idx][2], palette[idx][3]);
      } else if (color_type == 4u) {
        dst_row[x] = rgba_pack(p[0], p[0], p[0], p[1]);
      } else {
        dst_row[x] = rgba_pack(p[0], p[1], p[2], p[3]);
      }
    }
  }

  free(prev);
  free(raw);
  out->pixels = pixels;
  out->width = (int)width;
  out->height = (int)height;
  return 1;
}

static int read_bounded_image_file(
  const char *path,
  uint8_t **out_buf,
  size_t *out_sz,
  char *err,
  size_t err_size
) {
  *out_buf = NULL;
  *out_sz = 0u;
  if (!path || !path[0]) {
    set_err(err, err_size, "Missing image path.");
    return 0;
  }
  FILE *f = fopen(path, "rb");
  if (!f) {
    set_err(err, err_size, "Can't open image file.");
    return 0;
  }
  if (fseek(f, 0, SEEK_END) != 0) {
    fclose(f);
    set_err(err, err_size, "Can't seek image file.");
    return 0;
  }
  long sz = ftell(f);
  if (sz <= 0 || (unsigned long)sz > DP_MEDIA_MAX_PNG_BYTES || fseek(f, 0, SEEK_SET) != 0) {
    fclose(f);
    set_err(err, err_size, "Invalid or oversized image file.");
    return 0;
  }
  uint8_t *buf = (uint8_t *)malloc((size_t)sz);
  if (!buf) {
    fclose(f);
    set_err(err, err_size, "Out of memory reading image.");
    return 0;
  }
  size_t got = fread(buf, 1u, (size_t)sz, f);
  fclose(f);
  if (got != (size_t)sz) {
    free(buf);
    set_err(err, err_size, "Failed reading image file.");
    return 0;
  }
  *out_buf = buf;
  *out_sz = (size_t)sz;
  return 1;
}

int dp_media_load_png_file(
  const char *path,
  dp_media_frame *out,
  char *err,
  size_t err_size
) {
  if (out) memset(out, 0, sizeof *out);
  uint8_t *buf = NULL;
  size_t sz = 0u;
  if (!read_bounded_image_file(path, &buf, &sz, err, err_size)) return 0;
  int ok = dp_media_decode_png(buf, sz, out, err, err_size);
  free(buf);
  return ok;
}

static void wr32be(uint8_t *p, uint32_t v) {
  p[0] = (uint8_t)((v >> 24) & 0xFFu);
  p[1] = (uint8_t)((v >> 16) & 0xFFu);
  p[2] = (uint8_t)((v >> 8) & 0xFFu);
  p[3] = (uint8_t)(v & 0xFFu);
}

static int png_write_all(FILE *f, const uint8_t *data, size_t len) {
  return len == 0u || fwrite(data, 1u, len, f) == len;
}

static int png_flush_stored_block(
  FILE *f,
  const uint8_t *blk,
  size_t len,
  int is_final,
  uint32_t *io_crc
) {
  uint8_t hdr[5];
  uint16_t l16 = (uint16_t)len;
  uint16_t nl16 = (uint16_t)(~l16);
  hdr[0] = is_final ? 0x01u : 0x00u;
  hdr[1] = (uint8_t)(l16 & 0xFFu);
  hdr[2] = (uint8_t)((l16 >> 8) & 0xFFu);
  hdr[3] = (uint8_t)(nl16 & 0xFFu);
  hdr[4] = (uint8_t)((nl16 >> 8) & 0xFFu);
  if (!png_write_all(f, hdr, sizeof hdr) || !png_write_all(f, blk, len)) return 0;
  *io_crc = crc32_update(*io_crc, hdr, sizeof hdr);
  if (len > 0u) *io_crc = crc32_update(*io_crc, blk, len);
  return 1;
}

static int media_flush_and_replace(FILE *f, const char *tmp_path, const char *dst_path) {
  int ok = (fflush(f) == 0);
#ifdef _WIN32
  if (ok && _commit(_fileno(f)) != 0) ok = 0;
#else
  if (ok && fsync(fileno(f)) != 0) ok = 0;
#endif
  if (fclose(f) != 0) ok = 0;
  if (!ok) {
    remove(tmp_path);
    return 0;
  }
#ifdef _WIN32
  if (!MoveFileExA(tmp_path, dst_path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
    remove(tmp_path);
    return 0;
  }
#else
  if (rename(tmp_path, dst_path) != 0) {
    remove(tmp_path);
    return 0;
  }
  const char *slash = strrchr(dst_path, '/');
  size_t dlen = slash ? (slash == dst_path ? 1u : (size_t)(slash - dst_path)) : 1u;
  char *dir = (char *)malloc(dlen + 1u);
  if (dir) {
    if (!slash) {
      dir[0] = '.';
      dir[1] = '\0';
    } else {
      memcpy(dir, dst_path, dlen);
      dir[dlen] = '\0';
    }
    int dfd = open(dir, O_RDONLY);
    if (dfd >= 0) {
      (void)fsync(dfd);
      close(dfd);
    }
    free(dir);
  }
#endif
  return 1;
}

int dp_media_write_png(
  const char *path,
  const uint32_t *rgba,
  int width,
  int height,
  int stride_px,
  char *err,
  size_t err_size
) {
  if (err && err_size > 0u) err[0] = '\0';
  if (!path || !path[0] || !rgba) {
    set_err(err, err_size, "Missing PNG destination path or pixel buffer.");
    return 0;
  }
  if (width <= 0 || height <= 0 ||
      (uint32_t)width > DP_MEDIA_MAX_DIM || (uint32_t)height > DP_MEDIA_MAX_DIM) {
    set_err(err, err_size, "Invalid PNG dimensions.");
    return 0;
  }
  if (stride_px <= 0) stride_px = width;
  if (stride_px < width) {
    set_err(err, err_size, "Invalid PNG row stride.");
    return 0;
  }

  uint64_t row_bytes = 1ULL + (uint64_t)width * 4ULL;
  uint64_t raw_len = row_bytes * (uint64_t)height;
  uint64_t num_blocks = (raw_len + 65534ULL) / 65535ULL;
  uint64_t idat_len = 2ULL + num_blocks * 5ULL + raw_len + 4ULL;
  if (raw_len == 0ULL || idat_len > 0x7FFFFFFFULL) {
    set_err(err, err_size, "PNG image is too large to encode.");
    return 0;
  }

  size_t plen = strlen(path);
  char *tmp_path = (char *)malloc(plen + 32u);
  uint8_t *blk = (uint8_t *)malloc(65535u);
  if (!tmp_path || !blk) {
    free(blk);
    free(tmp_path);
    set_err(err, err_size, "Out of memory encoding PNG.");
    return 0;
  }
#ifdef _WIN32
  unsigned long pid = (unsigned long)GetCurrentProcessId();
#else
  unsigned long pid = (unsigned long)getpid();
#endif
  snprintf(tmp_path, plen + 32u, "%s.tmp.%lu", path, pid);

  FILE *f = fopen(tmp_path, "wb");
  if (!f) {
    free(blk);
    free(tmp_path);
    set_err(err, err_size, "Can't create temporary PNG file.");
    return 0;
  }

  static const uint8_t SIG[8] = { 0x89u, 0x50u, 0x4Eu, 0x47u, 0x0Du, 0x0Au, 0x1Au, 0x0Au };
  uint8_t ihdr_chunk[25];
  wr32be(ihdr_chunk, 13u);
  memcpy(ihdr_chunk + 4, "IHDR", 4u);
  wr32be(ihdr_chunk + 8, (uint32_t)width);
  wr32be(ihdr_chunk + 12, (uint32_t)height);
  ihdr_chunk[16] = 8u; /* 8-bit depth */
  ihdr_chunk[17] = 6u; /* RGBA */
  ihdr_chunk[18] = 0u; /* deflate */
  ihdr_chunk[19] = 0u; /* standard filtering */
  ihdr_chunk[20] = 0u; /* non-interlaced */
  wr32be(ihdr_chunk + 21, crc32_update(0u, ihdr_chunk + 4, 17u));

  uint8_t idat_hdr[10];
  wr32be(idat_hdr, (uint32_t)idat_len);
  memcpy(idat_hdr + 4, "IDAT", 4u);
  idat_hdr[8] = 0x78u; /* zlib CMF: deflate 32K window */
  idat_hdr[9] = 0x01u; /* zlib FLG: no dict, check bits valid (0x7801 % 31 == 0) */

  int ok = png_write_all(f, SIG, sizeof SIG) &&
           png_write_all(f, ihdr_chunk, sizeof ihdr_chunk) &&
           png_write_all(f, idat_hdr, sizeof idat_hdr);
  uint32_t idat_crc = crc32_update(0u, idat_hdr + 4, 6u);
  uint32_t s1 = 1u;
  uint32_t s2 = 0u;
  uint64_t remaining = raw_len;
  size_t blk_fill = 0u;

  for (int y = 0; ok && y < height; y++) {
    const uint32_t *row = rgba + (size_t)y * (size_t)stride_px;
    /* Filter byte 0 (None) */
    blk[blk_fill++] = 0u;
    s2 += s1;
    if (s2 >= 65521u) s2 -= 65521u;
    remaining--;
    if (blk_fill == 65535u || remaining == 0ULL) {
      if (!png_flush_stored_block(f, blk, blk_fill, remaining == 0ULL, &idat_crc)) { ok = 0; break; }
      blk_fill = 0u;
    }

    for (int x = 0; x < width; x++) {
      uint32_t px = row[x];
      uint8_t ch[4];
      ch[0] = (uint8_t)(px & 0xFFu);
      ch[1] = (uint8_t)((px >> 8) & 0xFFu);
      ch[2] = (uint8_t)((px >> 16) & 0xFFu);
      ch[3] = (uint8_t)((px >> 24) & 0xFFu);
      for (int c = 0; c < 4; c++) {
        uint8_t b = ch[c];
        blk[blk_fill++] = b;
        s1 += b;
        if (s1 >= 65521u) s1 -= 65521u;
        s2 += s1;
        if (s2 >= 65521u) s2 -= 65521u;
        remaining--;
        if (blk_fill == 65535u || remaining == 0ULL) {
          if (!png_flush_stored_block(f, blk, blk_fill, remaining == 0ULL, &idat_crc)) { ok = 0; break; }
          blk_fill = 0u;
        }
      }
      if (!ok) break;
    }
  }

  if (ok) {
    uint8_t trailer[20];
    uint32_t adler = (s2 << 16) | s1;
    wr32be(trailer, adler);
    idat_crc = crc32_update(idat_crc, trailer, 4u);
    wr32be(trailer + 4, idat_crc);
    static const uint8_t IEND[12] = {
      0x00u, 0x00u, 0x00u, 0x00u, 0x49u, 0x45u, 0x4Eu, 0x44u, 0xAEu, 0x42u, 0x60u, 0x82u
    };
    memcpy(trailer + 8, IEND, sizeof IEND);
    ok = png_write_all(f, trailer, sizeof trailer);
  }

  free(blk);
  if (!ok) {
    fclose(f);
    remove(tmp_path);
    free(tmp_path);
    set_err(err, err_size, "Failed writing PNG data.");
    return 0;
  }
  if (!media_flush_and_replace(f, tmp_path, path)) {
    free(tmp_path);
    set_err(err, err_size, "Failed committing PNG file to disk.");
    return 0;
  }
  free(tmp_path);
  return 1;
}

/* --- Pure-C11 Lossless WebP (RIFF WEBPVP8L, RFC 9649) Decoder ---------------------------- */

typedef struct vp8l_br {
  const uint8_t *data;
  size_t size;
  size_t byte_pos;
  uint64_t bit_buf;
  int bit_cnt;
} vp8l_br;

static void vp8l_fill(vp8l_br *br, int n) {
  while (br->bit_cnt < n && br->byte_pos < br->size) {
    br->bit_buf |= (uint64_t)br->data[br->byte_pos++] << br->bit_cnt;
    br->bit_cnt += 8;
  }
}

static int vp8l_read(vp8l_br *br, int n, uint32_t *out) {
  if (n == 0) {
    *out = 0u;
    return 1;
  }
  vp8l_fill(br, n);
  if (br->bit_cnt < n) return 0;
  *out = (uint32_t)(br->bit_buf & ((1ULL << n) - 1ULL));
  br->bit_buf >>= n;
  br->bit_cnt -= n;
  return 1;
}

typedef struct vp8l_htree {
  int is_single;
  uint16_t single_sym;
  uint16_t counts[16];
  uint16_t *syms;
  uint32_t fast[256];
} vp8l_htree;

static void vp8l_htree_free(vp8l_htree *h) {
  if (!h) return;
  free(h->syms);
  h->syms = NULL;
}

static int vp8l_htree_build(vp8l_htree *h, const uint8_t *lens, int nsyms) {
  memset(h, 0, sizeof *h);
  int nz = 0;
  int last_sym = 0;
  for (int i = 0; i < nsyms; i++) {
    if (lens[i] > 15u) return 0;
    if (lens[i] > 0u) {
      h->counts[lens[i]]++;
      nz++;
      last_sym = i;
    }
  }
  if (nz == 0) return 0;
  if (nz == 1 && lens[last_sym] == 0u) return 0;

  h->syms = (uint16_t *)malloc((size_t)nz * sizeof(uint16_t));
  if (!h->syms) return 0;

  uint16_t offs[16];
  offs[0] = 0u;
  int left = 1;
  for (int b = 1; b <= 15; b++) {
    left <<= 1;
    left -= (int)h->counts[b];
    if (left < 0) {
      vp8l_htree_free(h);
      return 0;
    }
    offs[b] = (uint16_t)(offs[b - 1] + h->counts[b - 1]);
  }
  /* Allow single-symbol trees in VP8L, reject multi-symbol incomplete trees only if invalid. */
  uint16_t write_offs[16];
  memcpy(write_offs, offs, sizeof write_offs);
  for (int i = 0; i < nsyms; i++) {
    uint8_t l = lens[i];
    if (l > 0u) h->syms[write_offs[l]++] = (uint16_t)i;
  }

  /* Populate 8-bit LSB-first fast table cleanly. */
  uint32_t first_code = 0u;
  int idx = 0;
  for (int len = 1; len <= 8; len++) {
    uint32_t cnt = h->counts[len];
    uint32_t step = 1u << len;
    for (uint32_t k = 0u; k < cnt; k++) {
      uint32_t rev = bitrev_n(first_code + k, len);
      uint32_t entry = ((uint32_t)len << 16) | (uint32_t)h->syms[idx + (int)k];
      for (uint32_t fill = rev; fill < 256u; fill += step) {
        h->fast[fill] = entry;
      }
    }
    idx += (int)cnt;
    first_code = (first_code + cnt) << 1;
  }
  return 1;
}

static int vp8l_decode_sym(vp8l_br *br, const vp8l_htree *h, uint16_t *out) {
  if (h->is_single) {
    *out = h->single_sym;
    return 1;
  }
  vp8l_fill(br, 8);
  if (br->bit_cnt > 0) {
    uint32_t entry = h->fast[(uint32_t)(br->bit_buf & 0xFFu)];
    if (entry != 0u) {
      int len = (int)(entry >> 16);
      if (len <= br->bit_cnt) {
        br->bit_buf >>= len;
        br->bit_cnt -= len;
        *out = (uint16_t)(entry & 0xFFFFu);
        return 1;
      }
    }
  }
  uint32_t code = 0u;
  int first = 0;
  int index = 0;
  for (int len = 1; len <= 15; len++) {
    uint32_t b = 0u;
    if (!vp8l_read(br, 1, &b)) return 0;
    code |= b;
    int cnt = (int)h->counts[len];
    if ((int)code - cnt < first) {
      *out = h->syms[index + ((int)code - first)];
      return 1;
    }
    index += cnt;
    first = (first + cnt) << 1;
    code <<= 1;
  }
  return 0;
}

static int vp8l_read_htree(vp8l_br *br, int alphabet_size, vp8l_htree *h) {
  static const uint8_t CL_ORDER[19] = {
    17, 18, 0, 1, 2, 3, 4, 5, 16, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15
  };
  memset(h, 0, sizeof *h);
  if (alphabet_size <= 0) return 0;

  uint32_t simple = 0u;
  if (!vp8l_read(br, 1, &simple)) return 0;
  if (simple) {
    uint32_t nsyms_m1 = 0u, first_8 = 0u, sym0 = 0u;
    if (!vp8l_read(br, 1, &nsyms_m1) || !vp8l_read(br, 1, &first_8)) return 0;
    if (!vp8l_read(br, first_8 ? 8 : 1, &sym0)) return 0;
    if ((int)sym0 >= alphabet_size) return 0;
    if (nsyms_m1 == 0u) {
      h->is_single = 1;
      h->single_sym = (uint16_t)sym0;
      return 1;
    }
    uint32_t sym1 = 0u;
    if (!vp8l_read(br, 8, &sym1) || (int)sym1 >= alphabet_size) return 0;
    uint8_t *lens = (uint8_t *)calloc((size_t)alphabet_size, 1u);
    if (!lens) return 0;
    lens[sym0] = 1u;
    lens[sym1] = 1u;
    if (sym0 == sym1) {
      free(lens);
      return 0;
    }
    int ok = vp8l_htree_build(h, lens, alphabet_size);
    free(lens);
    return ok;
  }

  uint32_t ncl_m4 = 0u;
  if (!vp8l_read(br, 4, &ncl_m4)) return 0;
  int ncl = (int)ncl_m4 + 4;
  if (ncl > 19) return 0;
  uint8_t cl_lens[19];
  memset(cl_lens, 0, sizeof cl_lens);
  int cl_nz = 0, cl_only = 0;
  for (int i = 0; i < ncl; i++) {
    uint32_t v = 0u;
    if (!vp8l_read(br, 3, &v)) return 0;
    cl_lens[CL_ORDER[i]] = (uint8_t)v;
    if (v > 0u) {
      cl_nz++;
      cl_only = (int)CL_ORDER[i];
    }
  }
  if (cl_nz == 0) return 0;

  vp8l_htree cl_tree;
  if (cl_nz == 1) {
    memset(&cl_tree, 0, sizeof cl_tree);
    cl_tree.is_single = 1;
    cl_tree.single_sym = (uint16_t)cl_only;
  } else if (!vp8l_htree_build(&cl_tree, cl_lens, 19)) {
    return 0;
  }

  uint32_t use_max = 0u;
  if (!vp8l_read(br, 1, &use_max)) {
    vp8l_htree_free(&cl_tree);
    return 0;
  }
  int max_sym = alphabet_size;
  if (use_max) {
    uint32_t nb = 0u, ms = 0u;
    if (!vp8l_read(br, 3, &nb) || !vp8l_read(br, 2 + 2 * (int)nb, &ms)) {
      vp8l_htree_free(&cl_tree);
      return 0;
    }
    max_sym = (int)ms + 2;
    if (max_sym > alphabet_size) {
      vp8l_htree_free(&cl_tree);
      return 0;
    }
  }

  uint8_t *lens = (uint8_t *)calloc((size_t)alphabet_size, 1u);
  if (!lens) {
    vp8l_htree_free(&cl_tree);
    return 0;
  }

  int sym_idx = 0;
  uint8_t prev_len = 8u;
  int ok = 1;
  while (sym_idx < alphabet_size && max_sym > 0) {
    uint16_t cs = 0u;
    if (!vp8l_decode_sym(br, &cl_tree, &cs)) {
      ok = 0;
      break;
    }
    max_sym--;
    if (cs < 16u) {
      lens[sym_idx++] = (uint8_t)cs;
      if (cs != 0u) prev_len = (uint8_t)cs;
    } else {
      uint32_t extra = 0u;
      int rep = 0;
      uint8_t val = 0u;
      if (cs == 16u) {
        if (!vp8l_read(br, 2, &extra)) { ok = 0; break; }
        rep = 3 + (int)extra;
        val = prev_len;
      } else if (cs == 17u) {
        if (!vp8l_read(br, 3, &extra)) { ok = 0; break; }
        rep = 3 + (int)extra;
      } else {
        if (!vp8l_read(br, 7, &extra)) { ok = 0; break; }
        rep = 11 + (int)extra;
      }
      if (sym_idx + rep > alphabet_size) {
        ok = 0;
        break;
      }
      for (int r = 0; r < rep; r++) lens[sym_idx++] = val;
    }
  }
  vp8l_htree_free(&cl_tree);
  if (ok) ok = vp8l_htree_build(h, lens, alphabet_size);
  free(lens);
  return ok;
}

typedef struct vp8l_htree_group {
  vp8l_htree trees[5];
} vp8l_htree_group;

static int vp8l_read_copy_dist(vp8l_br *br, int prefix_code, uint32_t *out) {
  if (prefix_code < 4) {
    *out = (uint32_t)(prefix_code + 1);
    return 1;
  }
  int extra_bits = (prefix_code - 2) >> 1;
  if (extra_bits > 24) return 0;
  uint32_t extra = 0u;
  if (!vp8l_read(br, extra_bits, &extra)) return 0;
  uint32_t offset = (2u + (uint32_t)(prefix_code & 1)) << extra_bits;
  *out = offset + extra + 1u;
  return 1;
}

static size_t vp8l_plane_dist(uint32_t dist_code, int width) {
  static const int8_t DIST_MAP[120][2] = {
    {0,1}, {1,0}, {1,1}, {-1,1}, {0,2}, {2,0}, {1,2}, {-1,2},
    {2,1}, {-2,1}, {2,2}, {-2,2}, {0,3}, {3,0}, {1,3}, {-1,3},
    {3,1}, {-3,1}, {2,3}, {-2,3}, {3,2}, {-3,2}, {0,4}, {4,0},
    {1,4}, {-1,4}, {4,1}, {-4,1}, {3,3}, {-3,3}, {2,4}, {-2,4},
    {4,2}, {-4,2}, {0,5}, {3,4}, {-3,4}, {4,3}, {-4,3}, {5,0},
    {1,5}, {-1,5}, {5,1}, {-5,1}, {2,5}, {-2,5}, {5,2}, {-5,2},
    {4,4}, {-4,4}, {3,5}, {-3,5}, {5,3}, {-5,3}, {0,6}, {6,0},
    {1,6}, {-1,6}, {6,1}, {-6,1}, {2,6}, {-2,6}, {6,2}, {-6,2},
    {4,5}, {-4,5}, {5,4}, {-5,4}, {3,6}, {-3,6}, {6,3}, {-6,3},
    {0,7}, {7,0}, {1,7}, {-1,7}, {5,5}, {-5,5}, {7,1}, {-7,1},
    {4,6}, {-4,6}, {6,4}, {-6,4}, {2,7}, {-2,7}, {7,2}, {-7,2},
    {3,7}, {-3,7}, {7,3}, {-7,3}, {5,6}, {-5,6}, {6,5}, {-6,5},
    {8,0}, {4,7}, {-4,7}, {7,4}, {-7,4}, {8,1}, {8,2}, {6,6},
    {-6,6}, {8,3}, {5,7}, {-5,7}, {7,5}, {-7,5}, {8,4}, {6,7},
    {-6,7}, {7,6}, {-7,6}, {8,5}, {7,7}, {-7,7}, {8,6}, {8,7}
  };
  if (dist_code > 120u) return (size_t)(dist_code - 120u);
  int dx = (int)DIST_MAP[dist_code - 1u][0];
  int dy = (int)DIST_MAP[dist_code - 1u][1];
  int d = dy * width + dx;
  return d < 1 ? 1u : (size_t)d;
}

static int vp8l_decode_image_data(vp8l_br *br, int width, int height, int allow_meta, uint32_t **out_argb) {
  *out_argb = NULL;
  if (width <= 0 || height <= 0 || (uint32_t)width > DP_MEDIA_MAX_DIM || (uint32_t)height > DP_MEDIA_MAX_DIM) {
    return 0;
  }
  size_t npixels = (size_t)width * (size_t)height;

  uint32_t has_cache = 0u;
  if (!vp8l_read(br, 1, &has_cache)) return 0;
  int cache_bits = 0;
  uint32_t *cache = NULL;
  if (has_cache) {
    uint32_t cb = 0u;
    if (!vp8l_read(br, 4, &cb) || cb < 1u || cb > 11u) return 0;
    cache_bits = (int)cb;
    cache = (uint32_t *)calloc((size_t)1u << cache_bits, sizeof(uint32_t));
    if (!cache) return 0;
  }

  int huff_bits = 0;
  int meta_w = 0;
  uint32_t *meta_img = NULL;
  size_t num_groups = 1u;
  if (allow_meta) {
    uint32_t use_meta = 0u;
    if (!vp8l_read(br, 1, &use_meta)) { free(cache); return 0; }
    if (use_meta) {
      uint32_t hb = 0u;
      if (!vp8l_read(br, 3, &hb)) { free(cache); return 0; }
      huff_bits = (int)hb + 2;
      int blk = 1 << huff_bits;
      meta_w = (width + blk - 1) >> huff_bits;
      int meta_h = (height + blk - 1) >> huff_bits;
      if (!vp8l_decode_image_data(br, meta_w, meta_h, 0, &meta_img)) {
        free(cache);
        return 0;
      }
      size_t meta_n = (size_t)meta_w * (size_t)meta_h;
      uint32_t max_id = 0u;
      for (size_t i = 0u; i < meta_n; i++) {
        uint32_t id = (meta_img[i] >> 8) & 0xFFFFu;
        if (id > max_id) max_id = id;
      }
      num_groups = (size_t)max_id + 1u;
      if (num_groups > meta_n + 1u || num_groups > 16384u) {
        free(meta_img);
        free(cache);
        return 0;
      }
    }
  }

  vp8l_htree_group *groups = (vp8l_htree_group *)calloc(num_groups, sizeof *groups);
  if (!groups) {
    free(meta_img);
    free(cache);
    return 0;
  }

  int green_alpha = 256 + 24 + (cache_bits > 0 ? (1 << cache_bits) : 0);
  int alphas[5] = { green_alpha, 256, 256, 256, 40 };
  for (size_t g = 0u; g < num_groups; g++) {
    for (int t = 0; t < 5; t++) {
      if (!vp8l_read_htree(br, alphas[t], &groups[g].trees[t])) {
        for (size_t gg = 0u; gg <= g; gg++) {
          for (int tt = 0; tt < 5; tt++) vp8l_htree_free(&groups[gg].trees[tt]);
        }
        free(groups);
        free(meta_img);
        free(cache);
        return 0;
      }
    }
  }

  uint32_t *argb = (uint32_t *)malloc(npixels * sizeof(uint32_t));
  if (!argb) {
    for (size_t g = 0u; g < num_groups; g++) {
      for (int t = 0; t < 5; t++) vp8l_htree_free(&groups[g].trees[t]);
    }
    free(groups);
    free(meta_img);
    free(cache);
    return 0;
  }

  size_t pos = 0u;
  int x = 0, y = 0;
  int ok = 1;
  while (pos < npixels) {
    size_t gidx = 0u;
    if (meta_img) {
      gidx = (meta_img[(size_t)(y >> huff_bits) * (size_t)meta_w + (size_t)(x >> huff_bits)] >> 8) & 0xFFFFu;
    }
    const vp8l_htree_group *grp = &groups[gidx];
    uint16_t sym_g = 0u;
    if (!vp8l_decode_sym(br, &grp->trees[0], &sym_g)) { ok = 0; break; }

    if (sym_g < 256u) {
      uint16_t sym_r = 0u, sym_b = 0u, sym_a = 0u;
      if (!vp8l_decode_sym(br, &grp->trees[1], &sym_r) ||
          !vp8l_decode_sym(br, &grp->trees[2], &sym_b) ||
          !vp8l_decode_sym(br, &grp->trees[3], &sym_a)) {
        ok = 0;
        break;
      }
      uint32_t px = ((uint32_t)sym_a << 24) | ((uint32_t)sym_r << 16) |
                    ((uint32_t)sym_g << 8) | (uint32_t)sym_b;
      argb[pos++] = px;
      if (cache) cache[(0x1e35a7bdu * px) >> (32 - cache_bits)] = px;
      if (++x == width) { x = 0; y++; }
    } else if (sym_g < 280u) {
      uint32_t len = 0u, dist_sym_val = 0u;
      uint16_t dist_code = 0u;
      if (!vp8l_read_copy_dist(br, (int)sym_g - 256, &len) ||
          !vp8l_decode_sym(br, &grp->trees[4], &dist_code) ||
          !vp8l_read_copy_dist(br, (int)dist_code, &dist_sym_val)) {
        ok = 0;
        break;
      }
      size_t dist = vp8l_plane_dist(dist_sym_val, width);
      if (dist > pos || pos + (size_t)len > npixels) {
        ok = 0;
        break;
      }
      for (uint32_t k = 0u; k < len; k++) {
        uint32_t px = argb[pos - dist];
        argb[pos++] = px;
        if (cache) cache[(0x1e35a7bdu * px) >> (32 - cache_bits)] = px;
        if (++x == width) { x = 0; y++; }
      }
    } else {
      int cidx = (int)sym_g - 280;
      if (!cache || cidx >= (1 << cache_bits)) { ok = 0; break; }
      uint32_t px = cache[cidx];
      argb[pos++] = px;
      if (++x == width) { x = 0; y++; }
    }
  }

  for (size_t g = 0u; g < num_groups; g++) {
    for (int t = 0; t < 5; t++) vp8l_htree_free(&groups[g].trees[t]);
  }
  free(groups);
  free(meta_img);
  free(cache);
  if (!ok) {
    free(argb);
    return 0;
  }
  *out_argb = argb;
  return 1;
}

typedef struct vp8l_transform {
  int type;
  int size_bits;
  int bw;
  int orig_w;
  int width_bits;
  int palette_size;
  uint32_t *data;
} vp8l_transform;

static uint32_t vp8l_add_argb(uint32_t a, uint32_t b) {
  uint32_t c0 = ((a & 0xFFu) + (b & 0xFFu)) & 0xFFu;
  uint32_t c1 = (((a >> 8) & 0xFFu) + ((b >> 8) & 0xFFu)) & 0xFFu;
  uint32_t c2 = (((a >> 16) & 0xFFu) + ((b >> 16) & 0xFFu)) & 0xFFu;
  uint32_t c3 = (((a >> 24) & 0xFFu) + ((b >> 24) & 0xFFu)) & 0xFFu;
  return (c3 << 24) | (c2 << 16) | (c1 << 8) | c0;
}

static uint32_t vp8l_avg2(uint32_t a, uint32_t b) {
  return (a & b) + (((a ^ b) & 0xFEFEFEFEu) >> 1);
}

static uint8_t vp8l_clamp255(int v) {
  return v < 0 ? 0u : (v > 255 ? 255u : (uint8_t)v);
}

static uint32_t vp8l_select(uint32_t a, uint32_t b, uint32_t c) {
  int pa = 0, pb = 0;
  for (int sh = 0; sh < 32; sh += 8) {
    int ca = (int)((a >> sh) & 0xFFu);
    int cb = (int)((b >> sh) & 0xFFu);
    int cc = (int)((c >> sh) & 0xFFu);
    int pc = ca + cb - cc;
    int da = pc - ca; if (da < 0) da = -da;
    int db = pc - cb; if (db < 0) db = -db;
    pa += da;
    pb += db;
  }
  return pa < pb ? a : b;
}

static uint32_t vp8l_clamp_add_sub_full(uint32_t a, uint32_t b, uint32_t c) {
  uint32_t out = 0u;
  for (int sh = 0; sh < 32; sh += 8) {
    int v = (int)((a >> sh) & 0xFFu) + (int)((b >> sh) & 0xFFu) - (int)((c >> sh) & 0xFFu);
    out |= (uint32_t)vp8l_clamp255(v) << sh;
  }
  return out;
}

static uint32_t vp8l_clamp_add_sub_half(uint32_t a, uint32_t b) {
  uint32_t out = 0u;
  for (int sh = 0; sh < 32; sh += 8) {
    int va = (int)((a >> sh) & 0xFFu);
    int vb = (int)((b >> sh) & 0xFFu);
    out |= (uint32_t)vp8l_clamp255(va + (va - vb) / 2) << sh;
  }
  return out;
}

static int vp8l_apply_inverse_transforms(
  const vp8l_transform *tfs,
  int n_tfs,
  int height,
  uint32_t **argb_io,
  int *width_io
) {
  uint32_t *px = *argb_io;
  int w = *width_io;

  for (int ti = n_tfs - 1; ti >= 0; ti--) {
    const vp8l_transform *tf = &tfs[ti];
    if (tf->type == 2) {
      size_t n = (size_t)w * (size_t)height;
      for (size_t i = 0u; i < n; i++) {
        uint32_t c = px[i];
        uint32_t g = (c >> 8) & 0xFFu;
        uint32_t r = (((c >> 16) & 0xFFu) + g) & 0xFFu;
        uint32_t b = ((c & 0xFFu) + g) & 0xFFu;
        px[i] = (c & 0xFF00FF00u) | (r << 16) | b;
      }
    } else if (tf->type == 1) {
      for (int y = 0; y < height; y++) {
        const uint32_t *trow = tf->data + (size_t)(y >> tf->size_bits) * (size_t)tf->bw;
        uint32_t *row = px + (size_t)y * (size_t)w;
        for (int x = 0; x < w; x++) {
          uint32_t m = trow[x >> tf->size_bits];
          int8_t g_to_r = (int8_t)(m & 0xFFu);
          int8_t g_to_b = (int8_t)((m >> 8) & 0xFFu);
          int8_t r_to_b = (int8_t)((m >> 16) & 0xFFu);
          uint32_t c = row[x];
          uint32_t a = (c >> 24) & 0xFFu;
          int8_t sg = (int8_t)((c >> 8) & 0xFFu);
          uint32_t r = (((c >> 16) & 0xFFu) + (uint32_t)(((int)g_to_r * (int)sg) >> 5)) & 0xFFu;
          int8_t sr = (int8_t)r;
          int db = (((int)g_to_b * (int)sg) >> 5) + (((int)r_to_b * (int)sr) >> 5);
          uint32_t b = ((c & 0xFFu) + (uint32_t)db) & 0xFFu;
          row[x] = (a << 24) | (r << 16) | (((c >> 8) & 0xFFu) << 8) | b;
        }
      }
    } else if (tf->type == 0) {
      if (w <= 0 || height <= 0) return 0;
      px[0] = vp8l_add_argb(px[0], 0xFF000000u);
      for (int x = 1; x < w; x++) {
        px[x] = vp8l_add_argb(px[x], px[x - 1]);
      }
      for (int y = 1; y < height; y++) {
        const uint32_t *trow = tf->data + (size_t)(y >> tf->size_bits) * (size_t)tf->bw;
        uint32_t *row = px + (size_t)y * (size_t)w;
        uint32_t *prev = px + (size_t)(y - 1) * (size_t)w;
        row[0] = vp8l_add_argb(row[0], prev[0]);
        for (int x = 1; x < w; x++) {
          uint32_t mode = (trow[x >> tf->size_bits] >> 8) & 0xFFu;
          uint32_t L = row[x - 1];
          uint32_t T = prev[x];
          uint32_t TL = prev[x - 1];
          uint32_t TR = (x + 1 < w) ? prev[x + 1] : row[0];
          uint32_t pred = 0xFF000000u;
          switch (mode) {
            case 0: pred = 0xFF000000u; break;
            case 1: pred = L; break;
            case 2: pred = T; break;
            case 3: pred = TR; break;
            case 4: pred = TL; break;
            case 5: pred = vp8l_avg2(vp8l_avg2(L, TR), T); break;
            case 6: pred = vp8l_avg2(L, TL); break;
            case 7: pred = vp8l_avg2(L, T); break;
            case 8: pred = vp8l_avg2(TL, T); break;
            case 9: pred = vp8l_avg2(T, TR); break;
            case 10: pred = vp8l_avg2(vp8l_avg2(L, TL), vp8l_avg2(T, TR)); break;
            case 11: pred = vp8l_select(L, T, TL); break;
            case 12: pred = vp8l_clamp_add_sub_full(L, T, TL); break;
            case 13: pred = vp8l_clamp_add_sub_half(vp8l_avg2(L, T), TL); break;
            default: return 0;
          }
          row[x] = vp8l_add_argb(row[x], pred);
        }
      }
    } else if (tf->type == 3) {
      int ow = tf->orig_w;
      int bits = 8 >> tf->width_bits;
      uint32_t mask = (1u << bits) - 1u;
      uint32_t *out_px = (uint32_t *)malloc((size_t)ow * (size_t)height * sizeof(uint32_t));
      if (!out_px) return 0;
      for (int y = 0; y < height; y++) {
        const uint32_t *srow = px + (size_t)y * (size_t)w;
        uint32_t *drow = out_px + (size_t)y * (size_t)ow;
        if (tf->width_bits == 0) {
          for (int x = 0; x < ow; x++) {
            uint32_t idx = (srow[x] >> 8) & 0xFFu;
            drow[x] = idx < (uint32_t)tf->palette_size ? tf->data[idx] : 0u;
          }
        } else {
          int ppw = 1 << tf->width_bits;
          for (int x = 0; x < ow; x++) {
            uint32_t packed = (srow[x >> tf->width_bits] >> 8) & 0xFFu;
            uint32_t idx = (packed >> ((x & (ppw - 1)) * bits)) & mask;
            drow[x] = idx < (uint32_t)tf->palette_size ? tf->data[idx] : 0u;
          }
        }
      }
      free(px);
      px = out_px;
      w = ow;
    }
  }

  *argb_io = px;
  *width_io = w;
  return 1;
}

static uint32_t rd32le(const uint8_t *p) {
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

int dp_media_decode_webp_lossless(
  const uint8_t *data,
  size_t size,
  dp_media_frame *out,
  char *err,
  size_t err_size
) {
  if (out) memset(out, 0, sizeof *out);
  if (!data || !out || size < 20u || size > DP_MEDIA_MAX_PNG_BYTES) {
    set_err(err, err_size, "Invalid WebP buffer.");
    return 0;
  }
  if (memcmp(data, "RIFF", 4u) != 0 || memcmp(data + 8u, "WEBP", 4u) != 0) {
    set_err(err, err_size, "Not a RIFF/WEBP stream.");
    return 0;
  }

  const uint8_t *vp8l = NULL;
  size_t vp8l_len = 0u;
  size_t pos = 12u;
  while (pos + 8u <= size) {
    const uint8_t *tag = data + pos;
    uint32_t csize = rd32le(data + pos + 4u);
    pos += 8u;
    if ((size_t)csize > size - pos) {
      set_err(err, err_size, "Truncated WEBP chunk.");
      return 0;
    }
    if (memcmp(tag, "VP8 ", 4u) == 0) {
      set_err(err, err_size, "Lossy VP8 WebP is unsupported.");
      return 0;
    }
    if (memcmp(tag, "VP8L", 4u) == 0) {
      vp8l = data + pos;
      vp8l_len = (size_t)csize;
      break;
    }
    pos += (size_t)csize + ((size_t)csize & 1u);
  }
  if (!vp8l || vp8l_len < 5u || vp8l[0] != 0x2Fu) {
    set_err(err, err_size, "Missing valid VP8L bitstream.");
    return 0;
  }

  uint32_t hdr = rd32le(vp8l + 1u);
  int width = (int)(hdr & 0x3FFFu) + 1;
  int height = (int)((hdr >> 14) & 0x3FFFu) + 1;
  int version = (int)((hdr >> 29) & 7u);
  if (version != 0 || width <= 0 || height <= 0 ||
      (uint32_t)width > DP_MEDIA_MAX_DIM || (uint32_t)height > DP_MEDIA_MAX_DIM) {
    set_err(err, err_size, "Invalid VP8L header dimensions or version.");
    return 0;
  }

  vp8l_br br = { vp8l + 5u, vp8l_len - 5u, 0u, 0u, 0 };
  vp8l_transform tfs[4];
  memset(tfs, 0, sizeof tfs);
  int n_tfs = 0;
  int cur_w = width;
  int seen_mask = 0;
  int ok = 1;

  for (;;) {
    uint32_t has_tf = 0u;
    if (!vp8l_read(&br, 1, &has_tf)) { ok = 0; break; }
    if (!has_tf) break;
    if (n_tfs >= 4) { ok = 0; break; }
    uint32_t ttype = 0u;
    if (!vp8l_read(&br, 2, &ttype) || (seen_mask & (1 << (int)ttype)) != 0) { ok = 0; break; }
    seen_mask |= (1 << (int)ttype);
    vp8l_transform *tf = &tfs[n_tfs++];
    tf->type = (int)ttype;
    tf->orig_w = cur_w;
    if (ttype == 0u || ttype == 1u) {
      uint32_t sb = 0u;
      if (!vp8l_read(&br, 3, &sb)) { ok = 0; break; }
      tf->size_bits = (int)sb + 2;
      int blk = 1 << tf->size_bits;
      tf->bw = (cur_w + blk - 1) >> tf->size_bits;
      int bh = (height + blk - 1) >> tf->size_bits;
      if (!vp8l_decode_image_data(&br, tf->bw, bh, 0, &tf->data)) { ok = 0; break; }
    } else if (ttype == 3u) {
      uint32_t psm1 = 0u;
      if (!vp8l_read(&br, 8, &psm1)) { ok = 0; break; }
      tf->palette_size = (int)psm1 + 1;
      if (!vp8l_decode_image_data(&br, tf->palette_size, 1, 0, &tf->data)) { ok = 0; break; }
      for (int i = 1; i < tf->palette_size; i++) {
        tf->data[i] = vp8l_add_argb(tf->data[i - 1], tf->data[i]);
      }
      tf->width_bits = tf->palette_size <= 2 ? 3 : (tf->palette_size <= 4 ? 2 : (tf->palette_size <= 16 ? 1 : 0));
      int ppw = 1 << tf->width_bits;
      cur_w = (cur_w + ppw - 1) >> tf->width_bits;
    }
  }

  uint32_t *argb = NULL;
  if (ok) ok = vp8l_decode_image_data(&br, cur_w, height, 1, &argb);
  if (ok) ok = vp8l_apply_inverse_transforms(tfs, n_tfs, height, &argb, &cur_w);
  for (int i = 0; i < n_tfs; i++) free(tfs[i].data);

  if (!ok || !argb || cur_w != width) {
    free(argb);
    set_err(err, err_size, "Malformed VP8L pixel stream.");
    return 0;
  }

  size_t total = (size_t)width * (size_t)height;
  for (size_t i = 0u; i < total; i++) {
    uint32_t c = argb[i];
    uint8_t a = (uint8_t)((c >> 24) & 0xFFu);
    uint8_t r = (uint8_t)((c >> 16) & 0xFFu);
    uint8_t g = (uint8_t)((c >> 8) & 0xFFu);
    uint8_t b = (uint8_t)(c & 0xFFu);
    argb[i] = rgba_pack(r, g, b, a);
  }
  out->pixels = argb;
  out->width = width;
  out->height = height;
  return 1;
}

int dp_media_load_image_file(
  const char *path,
  dp_media_frame *out,
  char *err,
  size_t err_size
) {
  if (out) memset(out, 0, sizeof *out);
  uint8_t *buf = NULL;
  size_t sz = 0u;
  if (!read_bounded_image_file(path, &buf, &sz, err, err_size)) return 0;
  int ok = 0;
  if (sz >= 12u && memcmp(buf, "RIFF", 4u) == 0 && memcmp(buf + 8, "WEBP", 4u) == 0) {
    ok = dp_media_decode_webp_lossless(buf, sz, out, err, err_size);
  } else {
    ok = dp_media_decode_png(buf, sz, out, err, err_size);
  }
  free(buf);
  return ok;
}

int dp_media_downscale_fit(
  const dp_media_frame *src,
  int max_w,
  int max_h,
  dp_media_frame *dst
) {
  if (!dst) return 0;
  memset(dst, 0, sizeof *dst);
  if (!src || !src->pixels || src->width <= 0 || src->height <= 0 || max_w <= 0 || max_h <= 0) return 0;

  int dw = src->width;
  int dh = src->height;
  if (dw > max_w || dh > max_h) {
    double sx = (double)max_w / (double)dw;
    double sy = (double)max_h / (double)dh;
    double s = sx < sy ? sx : sy;
    dw = (int)((double)dw * s + 0.5);
    dh = (int)((double)dh * s + 0.5);
    if (dw < 1) dw = 1;
    if (dh < 1) dh = 1;
  }

  uint32_t *px = (uint32_t *)malloc((size_t)dw * (size_t)dh * sizeof(uint32_t));
  if (!px) return 0;

  if (dw == src->width && dh == src->height) {
    memcpy(px, src->pixels, (size_t)dw * (size_t)dh * sizeof(uint32_t));
  } else {
    for (int y = 0; y < dh; y++) {
      int y0 = (int)(((int64_t)y * src->height) / dh);
      int y1 = (int)(((int64_t)(y + 1) * src->height) / dh);
      if (y1 <= y0) y1 = y0 + 1;
      if (y1 > src->height) y1 = src->height;
      for (int x = 0; x < dw; x++) {
        int x0 = (int)(((int64_t)x * src->width) / dw);
        int x1 = (int)(((int64_t)(x + 1) * src->width) / dw);
        if (x1 <= x0) x1 = x0 + 1;
        if (x1 > src->width) x1 = src->width;
        uint64_t sr = 0u, sg = 0u, sb = 0u, sa = 0u, cnt = 0u;
        for (int yy = y0; yy < y1; yy++) {
          const uint32_t *srow = src->pixels + (size_t)yy * (size_t)src->width;
          for (int xx = x0; xx < x1; xx++) {
            uint32_t c = srow[xx];
            sr += c & 0xFFu;
            sg += (c >> 8) & 0xFFu;
            sb += (c >> 16) & 0xFFu;
            sa += (c >> 24) & 0xFFu;
            cnt++;
          }
        }
        px[y * dw + x] = rgba_pack((uint8_t)(sr / cnt), (uint8_t)(sg / cnt),
                                   (uint8_t)(sb / cnt), (uint8_t)(sa / cnt));
      }
    }
  }

  dst->pixels = px;
  dst->width = dw;
  dst->height = dh;
  return 1;
}

static int is_safe_game_id(const char *s) {
  if (!s || !s[0] || strcmp(s, ".") == 0 || strcmp(s, "..") == 0) return 0;
  for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
    if (*p == '/' || *p == '\\' || (*p == '.' && p[1] == '.')) return 0;
  }
  return 1;
}

static void dir_of_path(const char *path, char *out, size_t out_sz) {
  if (!out || out_sz == 0u) return;
  out[0] = '\0';
  if (!path || !path[0]) return;
  const char *sep = NULL;
  for (const char *p = path; *p; p++) {
    if (*p == '/' || *p == '\\') sep = p;
  }
  if (!sep) return;
  size_t len = (size_t)(sep - path);
  if (len >= out_sz) len = out_sz - 1u;
  if (len > 0u) memcpy(out, path, len);
  out[len] = '\0';
}

static int try_append_frame(dp_media_clip *out, const dp_media_frame *raw) {
  if (!out || !raw || out->frame_count >= DP_MEDIA_MAX_CLIP_FRAMES) return 0;
  dp_media_frame scaled;
  if (!dp_media_downscale_fit(raw, DP_MEDIA_PREVIEW_MAX_W, DP_MEDIA_PREVIEW_MAX_H, &scaled)) return 0;
  out->frames[out->frame_count++] = scaled;
  return 1;
}

static void try_slice_strip(dp_media_clip *out, const dp_media_frame *strip) {
  if (!strip || !strip->pixels || strip->width <= 0 || strip->height <= 0) return;
  int fw = 0, fh = 0, count = 0, horiz = 1;
  if (strip->width >= strip->height * 2) {
    int cands[3] = { (strip->height * 3) / 2, (strip->height * 4) / 3, strip->height };
    for (int k = 0; k < 3; k++) {
      if (cands[k] > 0 && (strip->width % cands[k]) == 0) {
        int n = strip->width / cands[k];
        if (n >= 2 && n <= (int)DP_MEDIA_MAX_CLIP_FRAMES) {
          fw = cands[k];
          fh = strip->height;
          count = n;
          break;
        }
      }
    }
  } else if (strip->height >= strip->width * 2) {
    int cands[3] = { (strip->width * 2) / 3, (strip->width * 3) / 4, strip->width };
    for (int k = 0; k < 3; k++) {
      if (cands[k] > 0 && (strip->height % cands[k]) == 0) {
        int n = strip->height / cands[k];
        if (n >= 2 && n <= (int)DP_MEDIA_MAX_CLIP_FRAMES) {
          fw = strip->width;
          fh = cands[k];
          count = n;
          horiz = 0;
          break;
        }
      }
    }
  }

  if (count < 2) {
    (void)try_append_frame(out, strip);
    return;
  }

  for (int f = 0; f < count; f++) {
    uint32_t *sub = (uint32_t *)malloc((size_t)fw * (size_t)fh * sizeof(uint32_t));
    if (!sub) break;
    for (int y = 0; y < fh; y++) {
      int sx = horiz ? (f * fw) : 0;
      int sy = horiz ? y : (f * fh + y);
      memcpy(sub + (size_t)y * (size_t)fw, strip->pixels + (size_t)sy * (size_t)strip->width + (size_t)sx,
             (size_t)fw * sizeof(uint32_t));
    }
    dp_media_frame frm = { sub, fw, fh };
    (void)try_append_frame(out, &frm);
    free(sub);
  }
}

int dp_media_load_clip(
  const char *game_id,
  const char *module_path,
  const char *entries_dir,
  const char *media_dir,
  dp_media_clip *out
) {
  if (!out) return 0;
  memset(out, 0, sizeof *out);
  out->frame_delay_ms = 110u;
  if (!is_safe_game_id(game_id)) return 0;

  char mod_dir[2048];
  dir_of_path(module_path, mod_dir, sizeof mod_dir);

  char path[4096];
  if (mod_dir[0]) {
    /* 1. Numbered clip frames: <mod_dir>/<game_id>-clip/000.png..031.png */
    for (int idx = 0; idx < (int)DP_MEDIA_MAX_CLIP_FRAMES; idx++) {
      snprintf(path, sizeof path, "%s/%s-clip/%03d.png", mod_dir, game_id, idx);
      dp_media_frame raw;
      if (!dp_media_load_png_file(path, &raw, NULL, 0u)) break;
      (void)try_append_frame(out, &raw);
      dp_media_frame_free(&raw);
    }
    if (out->frame_count > 0u) return 1;

    /* 2. Capture strip: <mod_dir>/<game_id>-clip.png */
    snprintf(path, sizeof path, "%s/%s-clip.png", mod_dir, game_id);
    dp_media_frame strip;
    if (dp_media_load_png_file(path, &strip, NULL, 0u)) {
      try_slice_strip(out, &strip);
      dp_media_frame_free(&strip);
      if (out->frame_count > 0u) return 1;
    }

    /* 3. Co-located real capture still: <mod_dir>/<game_id>.webp or .png */
    static const char *const mod_exts[2] = { "webp", "png" };
    for (int e = 0; e < 2; e++) {
      snprintf(path, sizeof path, "%s/%s.%s", mod_dir, game_id, mod_exts[e]);
      if (dp_media_load_image_file(path, &strip, NULL, 0u)) {
        (void)try_append_frame(out, &strip);
        dp_media_frame_free(&strip);
        if (out->frame_count > 0u) return 1;
      }
    }
  }

  /* 4. Public media real capture stills (WebP stills prioritized ahead of share PNGs). */
  const char *cand_dirs[4];
  int n_cands = 0;
  char ent_parent[2048];
  char ent_media[2100];
  if (media_dir && media_dir[0]) cand_dirs[n_cands++] = media_dir;
  if (entries_dir && entries_dir[0]) {
    dir_of_path(entries_dir, ent_parent, sizeof ent_parent);
    if (ent_parent[0]) {
      snprintf(ent_media, sizeof ent_media, "%s/public/media", ent_parent);
      cand_dirs[n_cands++] = ent_media;
    }
  }
  cand_dirs[n_cands++] = "public/media";

  static const char *const suffixes[5] = {
    "-dreamport-still.webp",
    "-still.webp",
    ".webp",
    "-dreamport-share.png",
    ".png"
  };

  for (int i = 0; i < n_cands; i++) {
    for (int s = 0; s < 5; s++) {
      dp_media_frame still;
      snprintf(path, sizeof path, "%s/%s%s", cand_dirs[i], game_id, suffixes[s]);
      if (dp_media_load_image_file(path, &still, NULL, 0u)) {
        (void)try_append_frame(out, &still);
        dp_media_frame_free(&still);
        if (out->frame_count > 0u) return 1;
      }
    }
  }
  return 0;
}

int dp_media_load_preview(
  const char *game_id,
  const char *module_path,
  const char *entries_dir,
  const char *media_dir,
  dp_media_clip *out
) {
  return dp_media_load_clip(game_id, module_path, entries_dir, media_dir, out);
}

void dp_media_blit_scaled(
  uint32_t *dst,
  int dst_w,
  int dst_h,
  int dx,
  int dy,
  int dw,
  int dh,
  const dp_media_frame *src,
  int corner_radius
) {
  if (!dst || !src || !src->pixels || src->width <= 0 || src->height <= 0 || dw <= 0 || dh <= 0) return;
  int x0 = dx < 0 ? 0 : dx;
  int y0 = dy < 0 ? 0 : dy;
  int x1 = dx + dw > dst_w ? dst_w : dx + dw;
  int y1 = dy + dh > dst_h ? dst_h : dy + dh;

  for (int y = y0; y < y1; y++) {
    int ry = y - dy;
    int sy = (ry * src->height) / dh;
    if (sy >= src->height) sy = src->height - 1;
    const uint32_t *srow = src->pixels + (size_t)sy * (size_t)src->width;
    uint32_t *drow = dst + (size_t)y * (size_t)dst_w;

    for (int x = x0; x < x1; x++) {
      int rx = x - dx;
      if (corner_radius > 0) {
        int cx = rx < corner_radius ? (corner_radius - 1 - rx)
          : (rx >= dw - corner_radius ? (rx - (dw - corner_radius)) : -1);
        int cy = ry < corner_radius ? (corner_radius - 1 - ry)
          : (ry >= dh - corner_radius ? (ry - (dh - corner_radius)) : -1);
        if (cx >= 0 && cy >= 0 && cx * cx + cy * cy > corner_radius * corner_radius) continue;
      }
      int sx = (rx * src->width) / dw;
      if (sx >= src->width) sx = src->width - 1;
      uint32_t sp = srow[sx];
      uint32_t a = sp >> 24;
      if (a == 0u) continue;
      if (a == 255u) {
        drow[x] = sp;
      } else {
        uint32_t dp = drow[x];
        uint32_t inv = 255u - a;
        uint32_t rr = (((sp & 0xFFu) * a) + ((dp & 0xFFu) * inv)) / 255u;
        uint32_t gg = ((((sp >> 8) & 0xFFu) * a) + (((dp >> 8) & 0xFFu) * inv)) / 255u;
        uint32_t bb = ((((sp >> 16) & 0xFFu) * a) + (((dp >> 16) & 0xFFu) * inv)) / 255u;
        drow[x] = rgba_pack((uint8_t)rr, (uint8_t)gg, (uint8_t)bb, 255u);
      }
    }
  }
}

void dp_media_frame_free(dp_media_frame *frame) {
  if (!frame) return;
  free(frame->pixels);
  frame->pixels = NULL;
  frame->width = 0;
  frame->height = 0;
}

void dp_media_clip_free(dp_media_clip *clip) {
  if (!clip) return;
  for (uint32_t i = 0u; i < DP_MEDIA_MAX_CLIP_FRAMES; i++) {
    dp_media_frame_free(&clip->frames[i]);
  }
  clip->frame_count = 0u;
}
