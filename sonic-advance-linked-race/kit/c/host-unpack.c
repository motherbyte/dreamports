// Undoing what a packed disc's pieces are packed with, on a computer (host-unpack.h): the page's own readers carried
// into C, each as it is in kit/copy/, so the same bytes in give the same bytes out. They differ only where the page's
// would read or write past what it was given, which a page's typed arrays forgive and C doesn't: there these say the
// stream is broken. Built only for a computer.

#include "host-unpack.h"

#include <string.h>

// --- deflate (kit/copy/inflate.js) ---------------------------------------------------------------------------------

static const uint16_t LENGTH_BASE[29] = { 3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258 };
static const uint8_t LENGTH_EXTRA[29] = { 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0 };
static const uint16_t DISTANCE_BASE[30] = { 1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577 };
static const uint8_t DISTANCE_EXTRA[30] = { 0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13 };
static const uint8_t ORDER[19] = { 16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15 };

static const char INFLATE_ENDS[] = "A deflate stream in the copy ends early";
static const char INFLATE_UNSET[] = "A deflate stream in the copy has a code it never set";
static const char INFLATE_MORE[] = "A deflate stream in the copy holds more than it should";
static const char INFLATE_REPEAT[] = "A deflate stream in the copy repeats a length wrongly";
static const char INFLATE_KIND[] = "A deflate stream in the copy has a block of a kind that doesn't exist";
static const char INFLATE_OUTSIDE[] = "A deflate stream in the copy reaches outside what it holds";
static const char INFLATE_SHORT[] = "A deflate stream in the copy holds fewer bytes than were wanted";

// a code from its lengths: a table from the next `bits` bits (lowest first, as deflate reads them) to the symbol and
// its length, the code's own bits reversed into it, -1 where no code is
typedef struct {
  int32_t *lookup;
  int bits;
} code_table;

// `lookup` has room for 1 << 15 words, as no length is longer than 15
static void make_table(code_table *table, const uint8_t *lengths, int count, int32_t *lookup) {
  int bits = 0;
  for (int i = 0; i < count; i++) if (lengths[i] > bits) bits = lengths[i];
  size_t size = (size_t)1 << (bits > 1 ? bits : 1);
  for (size_t i = 0; i < size; i++) lookup[i] = -1;
  uint16_t histogram[16] = { 0 }, next[16] = { 0 };
  for (int i = 0; i < count; i++) histogram[lengths[i]]++;
  histogram[0] = 0;
  uint32_t code = 0;
  for (int length = 1; length < 16; length++) {
    code = (code + histogram[length - 1]) << 1;
    next[length] = (uint16_t)code;
  }
  for (int symbol = 0; symbol < count; symbol++) {
    int length = lengths[symbol];
    if (!length) continue;
    uint32_t each = next[length]++, reversed = 0;
    for (int i = 0; i < length; i++) {
      reversed = (reversed << 1) | (each & 1);
      each >>= 1;
    }
    for (size_t at = reversed; at < size; at += (size_t)1 << length) lookup[at] = symbol << 4 | length;
  }
  table->lookup = lookup;
  table->bits = bits;
}

// the fixed codes, made once, and room for a block's own
static int32_t fixed_literals[1 << 9], fixed_distances[1 << 5], own_literals[1 << 15], own_distances[1 << 15], own_lengths[1 << 7];
static code_table fixed_codes[2];
static int fixed_made;
static void make_fixed(void) {
  if (fixed_made) return;
  uint8_t lengths[288];
  memset(lengths, 8, 144);
  memset(lengths + 144, 9, 112);
  memset(lengths + 256, 7, 24);
  memset(lengths + 280, 8, 8);
  make_table(&fixed_codes[0], lengths, 288, fixed_literals);
  memset(lengths, 5, 30);
  make_table(&fixed_codes[1], lengths, 30, fixed_distances);
  fixed_made = 1;
}

typedef struct {
  const uint8_t *in;
  size_t pos, end;
  uint32_t buffer;
  int count;
} inflating;

// the next `bits` bits, lowest first, at most 13, or -1 when the stream ends before them
static int32_t take(inflating *s, int bits) {
  while (s->count < bits) {
    if (s->pos >= s->end) return -1;
    s->buffer |= (uint32_t)s->in[s->pos++] << s->count;
    s->count += 8;
  }
  int32_t value = (int32_t)(s->buffer & ((1u << bits) - 1));
  s->buffer >>= bits;
  s->count -= bits;
  return value;
}
// the next symbol of a code, or -1 for a code it never set; near the stream's end there may be fewer bits than the
// longest code, and what there is is enough when the code is short
static int symbol(inflating *s, const code_table *table) {
  while (s->count < table->bits && s->pos < s->end) {
    s->buffer |= (uint32_t)s->in[s->pos++] << s->count;
    s->count += 8;
  }
  int32_t entry = table->lookup[s->buffer & ((1u << table->bits) - 1)];
  if (entry < 0 || (entry & 15) > s->count) return -1;
  s->buffer >>= entry & 15;
  s->count -= entry & 15;
  return entry >> 4;
}

const char *kit_unpack_deflate(const uint8_t *in, size_t length, uint8_t *out, size_t size) {
  make_fixed();
  inflating s = { in, 0, length, 0, 0 };
  size_t n = 0;
  int last = 0;
  while (!last) {
    int32_t final = take(&s, 1), type = final < 0 ? -1 : take(&s, 2);
    if (type < 0) return INFLATE_ENDS;
    last = final;
    if (type == 0) {
      // kept as it is: what's left of the byte goes, as the page's reader lets it go
      s.buffer = 0;
      s.count = 0;
      if (s.end - s.pos < 4) return INFLATE_ENDS;
      size_t stored = (size_t)in[s.pos] | (size_t)in[s.pos + 1] << 8;
      s.pos += 4;
      if (stored > s.end - s.pos || stored > size - n) return INFLATE_MORE;
      memcpy(out + n, in + s.pos, stored);
      s.pos += stored;
      n += stored;
      continue;
    }
    code_table codes[2];
    if (type == 1) {
      codes[0] = fixed_codes[0];
      codes[1] = fixed_codes[1];
    } else if (type == 2) {
      int32_t literals = take(&s, 5), distances = literals < 0 ? -1 : take(&s, 5), length_codes = distances < 0 ? -1 : take(&s, 4);
      if (length_codes < 0) return INFLATE_ENDS;
      literals += 257;
      distances += 1;
      length_codes += 4;
      uint8_t order[19] = { 0 };
      for (int i = 0; i < length_codes; i++) {
        int32_t value = take(&s, 3);
        if (value < 0) return INFLATE_ENDS;
        order[ORDER[i]] = (uint8_t)value;
      }
      code_table length_table;
      make_table(&length_table, order, 19, own_lengths);
      uint8_t lengths[288 + 32] = { 0 };
      int all = literals + distances;
      for (int i = 0; i < all;) {
        int each = symbol(&s, &length_table);
        if (each < 0) return INFLATE_UNSET;
        if (each < 16) {
          lengths[i++] = (uint8_t)each;
          continue;
        }
        int32_t extra = take(&s, each == 16 ? 2 : each == 17 ? 3 : 7);
        if (extra < 0) return INFLATE_ENDS;
        int repeat = each == 16 ? 3 + extra : each == 17 ? 3 + extra : 11 + extra, value = each == 16 ? (i ? lengths[i - 1] : -1) : 0;
        if (value < 0 || i + repeat > all) return INFLATE_REPEAT;
        memset(lengths + i, value, (size_t)repeat);
        i += repeat;
      }
      make_table(&codes[0], lengths, literals, own_literals);
      make_table(&codes[1], lengths + literals, distances, own_distances);
    } else return INFLATE_KIND;
    for (;;) {
      int each = symbol(&s, &codes[0]);
      if (each < 0) return INFLATE_UNSET;
      if (each < 256) {
        if (n >= size) return INFLATE_MORE;
        out[n++] = (uint8_t)each;
        continue;
      }
      if (each == 256) break;
      // the two lengths and two distances no code means
      int l = each - 257;
      if (l >= 29) return INFLATE_UNSET;
      int32_t extra = take(&s, LENGTH_EXTRA[l]);
      if (extra < 0) return INFLATE_ENDS;
      size_t run = (size_t)LENGTH_BASE[l] + (size_t)extra;
      int d = symbol(&s, &codes[1]);
      if (d < 0 || d >= 30) return INFLATE_UNSET;
      extra = take(&s, DISTANCE_EXTRA[d]);
      if (extra < 0) return INFLATE_ENDS;
      size_t distance = (size_t)DISTANCE_BASE[d] + (size_t)extra;
      if (distance > n || run > size - n) return INFLATE_OUTSIDE;
      for (size_t i = 0; i < run; i++, n++) out[n] = out[n - distance];
    }
  }
  return n == size ? NULL : INFLATE_SHORT;
}

// --- LZMA (kit/copy/lzma.js) ---------------------------------------------------------------------------------------

#define LZMA_TOP (1u << 24)
#define LZMA_STATES 12
#define LZMA_POS_STATES 16
#define LZMA_END_MODEL 14
#define LZMA_FULL_DISTANCES 128
#define LZMA_ALIGN 4
// where each kind of probability is in the one table of them
enum {
  IS_MATCH = 0, IS_REP = IS_MATCH + LZMA_STATES * LZMA_POS_STATES, IS_REP_G0 = IS_REP + LZMA_STATES, IS_REP_G1 = IS_REP_G0 + LZMA_STATES,
  IS_REP_G2 = IS_REP_G1 + LZMA_STATES, IS_REP0_LONG = IS_REP_G2 + LZMA_STATES, POS_SLOT = IS_REP0_LONG + LZMA_STATES * LZMA_POS_STATES,
  SPEC_POS = POS_SLOT + 4 * 64, ALIGNED = SPEC_POS + 1 + LZMA_FULL_DISTANCES - LZMA_END_MODEL,
  // a length's: its two choices, then its short, middle and long trees
  CHOICE = 0, LOW = 2, MID = LOW + LZMA_POS_STATES * 8, HIGH = MID + LZMA_POS_STATES * 8, LENGTH = HIGH + 256,
  MATCH_LENGTH = ALIGNED + (1 << LZMA_ALIGN), REP_LENGTH = MATCH_LENGTH + LENGTH, LITERAL = REP_LENGTH + LENGTH,
};
// lc 3 and lp 0, as a CHD's hunks are made
#define LZMA_LC 3
#define LZMA_PB 2
static uint16_t lzma_probabilities[LITERAL + (0x300 << LZMA_LC)];

typedef struct {
  const uint8_t *in;
  size_t pos, end;
  uint32_t range, code;
} range_coder;

static void rc_normalize(range_coder *rc) {
  if (rc->range < LZMA_TOP) {
    rc->range <<= 8;
    rc->code = (rc->code << 8) | (rc->pos < rc->end ? rc->in[rc->pos] : 0);
    rc->pos++;
  }
}
static uint32_t rc_bit(range_coder *rc, uint16_t *p) {
  uint32_t bound = (rc->range >> 11) * *p, result;
  if (rc->code < bound) {
    rc->range = bound;
    *p = (uint16_t)(*p + ((2048 - *p) >> 5));
    result = 0;
  } else {
    rc->range -= bound;
    rc->code -= bound;
    *p = (uint16_t)(*p - (*p >> 5));
    result = 1;
  }
  rc_normalize(rc);
  return result;
}
static uint32_t rc_direct(range_coder *rc, int count) {
  uint32_t result = 0;
  for (; count > 0; count--) {
    rc->range >>= 1;
    uint32_t one = 0;
    if (rc->code >= rc->range) {
      rc->code -= rc->range;
      one = 1;
    }
    result = (result << 1) + one;
    rc_normalize(rc);
  }
  return result;
}
static uint32_t rc_tree(range_coder *rc, uint16_t *p, int count) {
  uint32_t m = 1;
  for (int i = 0; i < count; i++) m = (m << 1) | rc_bit(rc, p + m);
  return m - (1u << count);
}
static uint32_t rc_reverse(range_coder *rc, uint16_t *p, int count) {
  uint32_t m = 1, symbol = 0;
  for (int i = 0; i < count; i++) {
    uint32_t b = rc_bit(rc, p + m);
    m = (m << 1) | b;
    symbol |= b << i;
  }
  return symbol;
}
static uint32_t rc_length(range_coder *rc, uint16_t *p, uint32_t pos_state) {
  if (!rc_bit(rc, p + CHOICE)) return rc_tree(rc, p + LOW + pos_state * 8, 3);
  if (!rc_bit(rc, p + CHOICE + 1)) return 8 + rc_tree(rc, p + MID + pos_state * 8, 3);
  return 16 + rc_tree(rc, p + HIGH, 8);
}

const char *kit_unpack_lzma(const uint8_t *in, size_t length, uint8_t *out, size_t size) {
  if (!size) return NULL;
  if (length < 5 || in[0] != 0) return "An LZMA stream in the copy doesn't start as one does";
  range_coder rc = { in, 1, length, 0xFFFFFFFFu, 0 };
  for (int i = 0; i < 4; i++) rc.code = (rc.code << 8) | in[rc.pos++];
  uint16_t *p = lzma_probabilities;
  for (size_t i = 0; i < sizeof lzma_probabilities / sizeof *lzma_probabilities; i++) p[i] = 1024;
  const uint32_t pb_mask = (1u << LZMA_PB) - 1;
  uint32_t state = 0, rep0 = 0, rep1 = 0, rep2 = 0, rep3 = 0;
  size_t n = 0;
  while (n < size) {
    uint32_t pos_state = (uint32_t)n & pb_mask;
    if (!rc_bit(&rc, p + IS_MATCH + state * LZMA_POS_STATES + pos_state)) {
      uint32_t previous = n ? out[n - 1] : 0;
      uint16_t *base = p + LITERAL + 0x300 * (previous >> (8 - LZMA_LC));
      uint32_t symbol = 1;
      if (state >= 7) {
        uint32_t match = n > rep0 ? out[n - rep0 - 1] : 0;
        do {
          uint32_t match_bit = (match >> 7) & 1;
          match <<= 1;
          uint32_t b = rc_bit(&rc, base + ((1 + match_bit) << 8) + symbol);
          symbol = (symbol << 1) | b;
          if (match_bit != b) break;
        } while (symbol < 0x100);
      }
      while (symbol < 0x100) symbol = (symbol << 1) | rc_bit(&rc, base + symbol);
      out[n++] = (uint8_t)symbol;
      state = state < 4 ? 0 : state < 10 ? state - 3 : state - 6;
      continue;
    }
    uint32_t len;
    if (rc_bit(&rc, p + IS_REP + state)) {
      if (!n) return "An LZMA stream in the copy repeats bytes before any came out";
      if (!rc_bit(&rc, p + IS_REP_G0 + state)) {
        if (!rc_bit(&rc, p + IS_REP0_LONG + state * LZMA_POS_STATES + pos_state)) {
          state = state < 7 ? 9 : 11;
          if (rep0 >= n) return "An LZMA stream in the copy reaches back before its start";
          out[n] = out[n - rep0 - 1];
          n++;
          continue;
        }
      } else {
        uint32_t distance;
        if (!rc_bit(&rc, p + IS_REP_G1 + state)) distance = rep1;
        else {
          if (!rc_bit(&rc, p + IS_REP_G2 + state)) distance = rep2;
          else {
            distance = rep3;
            rep3 = rep2;
          }
          rep2 = rep1;
        }
        rep1 = rep0;
        rep0 = distance;
      }
      len = rc_length(&rc, p + REP_LENGTH, pos_state);
      state = state < 7 ? 8 : 11;
    } else {
      rep3 = rep2;
      rep2 = rep1;
      rep1 = rep0;
      len = rc_length(&rc, p + MATCH_LENGTH, pos_state);
      state = state < 7 ? 7 : 10;
      uint32_t slot = rc_tree(&rc, p + POS_SLOT + (len < 3 ? len : 3) * 64, 6);
      if (slot < 4) rep0 = slot;
      else {
        int bits = (int)(slot >> 1) - 1;
        uint32_t distance = (2u | (slot & 1)) << bits;
        if (slot < LZMA_END_MODEL) distance += rc_reverse(&rc, p + SPEC_POS + distance - slot, bits);
        else {
          distance += rc_direct(&rc, bits - LZMA_ALIGN) << LZMA_ALIGN;
          distance += rc_reverse(&rc, p + ALIGNED, LZMA_ALIGN);
        }
        rep0 = distance;
        // the mark that ends a stream of unknown size
        if (rep0 == 0xFFFFFFFFu) break;
      }
    }
    len += 2;
    if (rep0 >= n) return "An LZMA stream in the copy reaches back before its start";
    size_t stop = size - n < len ? size : n + len;
    for (size_t from = n - rep0 - 1; n < stop; n++, from++) out[n] = out[from];
  }
  return n < size ? "An LZMA stream in the copy ended early" : NULL;
}

// --- LZ4 (kit/copy/cso.js) -----------------------------------------------------------------------------------------

const char *kit_unpack_lz4(const uint8_t *in, size_t length, uint8_t *out, size_t size) {
  static const char MORE[] = "An LZ4 block in the copy holds more than it should";
  static const char OUTSIDE[] = "An LZ4 block in the copy reaches outside what it holds";
  size_t at = 0, n = 0;
  while (at < length) {
    uint32_t token = in[at++];
    size_t literals = token >> 4;
    if (literals == 15) {
      for (uint32_t more = 255; more == 255;) {
        if (at >= length) return MORE;
        literals += more = in[at++];
      }
    }
    if (literals > size - n || literals > length - at) return MORE;
    memcpy(out + n, in + at, literals);
    at += literals;
    n += literals;
    if (at >= length || n >= size) break;
    if (length - at < 2) return OUTSIDE;
    size_t distance = (size_t)in[at] | (size_t)in[at + 1] << 8, run = token & 15;
    at += 2;
    if (run == 15) {
      for (uint32_t more = 255; more == 255;) {
        if (at >= length) return OUTSIDE;
        run += more = in[at++];
      }
    }
    run += 4;
    if (!distance || distance > n || run > size - n) return OUTSIDE;
    for (size_t i = 0; i < run; i++, n++) out[n] = out[n - distance];
  }
  return n == size ? NULL : "An LZ4 block in the copy holds fewer bytes than were wanted";
}

// --- a CHD's bits and Huffman codes (kit/copy/huffman.js) ----------------------------------------------------------

void kit_bits_start(kit_bits *bits, const uint8_t *bytes, size_t length) {
  bits->bytes = bytes;
  bits->at = 0;
  bits->end = length;
  bits->buffer = 0;
  bits->count = 0;
  bits->over = 0;
}
// the next `n` bits, at most 24, without reading them
static uint32_t bits_peek(kit_bits *bits, int n) {
  if (!n) return 0;
  while (bits->count < n) {
    uint32_t byte = bits->at < bits->end ? bits->bytes[bits->at] : 0;
    bits->at++;
    bits->buffer |= byte << (24 - bits->count);
    bits->count += 8;
  }
  return bits->buffer >> (32 - n);
}
// leaves out `n` bits already peeked
static void bits_skip(kit_bits *bits, int n) {
  bits->buffer = n < 32 ? bits->buffer << n : 0;
  bits->count -= n;
  if ((uint64_t)bits->at * 8 - (uint64_t)bits->count > (uint64_t)bits->end * 8) bits->over = 1;
}
uint32_t kit_bits_read(kit_bits *bits, int n) {
  if (n > 32) n = 32;
  if (n > 24) {
    uint32_t high = kit_bits_read(bits, n - 16);
    return (high << 16) | kit_bits_read(bits, 16);
  }
  uint32_t value = bits_peek(bits, n);
  bits_skip(bits, n);
  return value;
}

// each length's codes in order, the longest first, then a table from `longest` bits to the value and its length
static const char *huffman_build(kit_huffman *code) {
  uint32_t histogram[33] = { 0 };
  for (int value = 0; value < code->count; value++) {
    if (code->lengths[value] > code->longest) return "A Huffman code in the CHD is longer than it can be";
    histogram[code->lengths[value]]++;
  }
  uint32_t start = 0;
  for (int length = 32; length > 0; length--) {
    uint32_t next = (start + histogram[length]) >> 1;
    if (length != 1 && next * 2 != start + histogram[length]) return "A Huffman tree in the CHD doesn't add up";
    histogram[length] = start;
    start = next;
  }
  uint64_t size = (uint64_t)1 << code->longest;
  memset(code->lookup, 0, (size_t)size * sizeof *code->lookup);
  for (int value = 0; value < code->count; value++) {
    uint32_t length = code->lengths[value];
    if (!length) continue;
    uint64_t each = histogram[length]++, shift = (uint64_t)(code->longest - (int)length);
    // a code past the table's end, which a tree that adds up never has but at length 1, takes nothing
    uint64_t from = each << shift, to = (each + 1) << shift;
    if (from > size) from = size;
    if (to > size) to = size;
    for (uint64_t at = from; at < to; at++) code->lookup[at] = (uint32_t)value << 5 | length;
  }
  return NULL;
}

const char *kit_huffman_runs(kit_huffman *code, kit_bits *bits) {
  int width = code->longest >= 16 ? 5 : code->longest >= 8 ? 4 : 3;
  for (int n = 0; n < code->count;) {
    uint32_t length = kit_bits_read(bits, width);
    if (length != 1) {
      code->lengths[n++] = (uint8_t)length;
      continue;
    }
    length = kit_bits_read(bits, width);
    if (length == 1) {
      code->lengths[n++] = 1;
      continue;
    }
    uint32_t repeat = kit_bits_read(bits, width) + 3;
    if (n + repeat > (uint32_t)code->count) return "A Huffman tree in the CHD runs past its values";
    memset(code->lengths + n, (int)length, repeat);
    n += (int)repeat;
  }
  return huffman_build(code);
}

uint32_t kit_huffman_decode(const kit_huffman *code, kit_bits *bits) {
  uint32_t entry = code->lookup[bits_peek(bits, code->longest)];
  bits_skip(bits, (int)(entry & 0x1F));
  return entry >> 5;
}

// the tree as chdman writes a hunk's: each length coded by a small tree of its own, with runs
static const char *huffman_tree(kit_huffman *code, kit_bits *bits) {
  uint32_t small_lookup[1 << 6];
  kit_huffman small = { 24, 6, { 0 }, small_lookup };
  small.lengths[0] = (uint8_t)kit_bits_read(bits, 3);
  uint32_t start = kit_bits_read(bits, 3) + 1, count = 0;
  for (uint32_t i = 1; i < 24; i++) {
    if (i < start || count == 7) small.lengths[i] = 0;
    else {
      count = kit_bits_read(bits, 3);
      small.lengths[i] = (uint8_t)(count == 7 ? 0 : count);
    }
  }
  const char *wrong = huffman_build(&small);
  if (wrong) return wrong;
  int full = 0;
  for (uint32_t rest = (uint32_t)code->count - 9; rest; rest >>= 1) full++;
  uint8_t last = 0;
  for (int n = 0; n < code->count;) {
    uint32_t value = kit_huffman_decode(&small, bits);
    if (value) {
      code->lengths[n++] = last = (uint8_t)(value - 1);
      continue;
    }
    uint32_t repeat = kit_bits_read(bits, 3) + 2;
    if (repeat == 9) repeat += kit_bits_read(bits, full);
    for (; repeat && n < code->count; repeat--) code->lengths[n++] = last;
  }
  return huffman_build(code);
}

const char *kit_unpack_huffman(const uint8_t *in, size_t length, uint8_t *out, size_t size) {
  static uint32_t lookup[1 << 16];
  static kit_huffman code = { 256, 16, { 0 }, lookup };
  kit_bits bits;
  kit_bits_start(&bits, in, length);
  const char *wrong = huffman_tree(&code, &bits);
  if (wrong) return wrong;
  for (size_t i = 0; i < size; i++) out[i] = (uint8_t)kit_huffman_decode(&code, &bits);
  return bits.over ? "A Huffman hunk in the CHD ends early" : NULL;
}

// --- FLAC (kit/copy/flac.js) ---------------------------------------------------------------------------------------

static const int32_t FLAC_BLOCK[16] = { 0, 192, 576, 1152, 2304, 4608, -1, -2, 256, 512, 1024, 2048, 4096, 8192, 16384, 32768 };
static const int FLAC_SAMPLE_BITS[8] = { 0, 8, 12, 0, 16, 20, 24, 32 };
// a sample a frame of 16-bit sound can't hold, past which a broken frame is said rather than added up
#define FLAC_MOST ((int64_t)1 << 40)
#define FLAC_MOST_SAMPLES 65536

static const char FLAC_ENDS[] = "A FLAC frame in the copy ends early";
static const char FLAC_TOO_BIG[] = "A FLAC frame in the copy holds a sample no sound has";

typedef struct {
  const uint8_t *bytes;
  size_t at, end;
  int bit;   // how many bits of bytes[at] are read
  const char *wrong;
} flac_bits;

static uint64_t flac_read(flac_bits *b, int n) {
  uint64_t value = 0;
  while (n > 0) {
    if (b->at >= b->end) {
      if (!b->wrong) b->wrong = FLAC_ENDS;
      return 0;
    }
    int left = 8 - b->bit, take = left < n ? left : n;
    uint32_t byte = b->bytes[b->at];
    value = (value << take) | ((byte >> (left - take)) & ((1u << take) - 1));
    b->bit += take;
    n -= take;
    if (b->bit == 8) {
      b->bit = 0;
      b->at++;
    }
  }
  return value;
}
static int64_t flac_signed(flac_bits *b, int n) {
  if (n <= 0) return 0;
  uint64_t value = flac_read(b, n);
  return value >= (uint64_t)1 << (n - 1) ? (int64_t)value - ((int64_t)1 << n) : (int64_t)value;
}
// how many zeros before the next one, the one read too
static uint64_t flac_unary(flac_bits *b) {
  uint64_t count = 0;
  for (;;) {
    if (b->at >= b->end) {
      if (!b->wrong) b->wrong = FLAC_ENDS;
      return 0;
    }
    uint32_t rest = ((uint32_t)b->bytes[b->at] << b->bit) & 0xFF;
    if (rest) {
      int zeros = 0;
      while (!(rest & 0x80)) rest <<= 1, zeros++;
      count += (uint64_t)zeros;
      b->bit += zeros + 1;
      if (b->bit == 8) {
        b->bit = 0;
        b->at++;
      }
      return count;
    }
    count += (uint64_t)(8 - b->bit);
    b->bit = 0;
    b->at++;
  }
}

static void flac_residual(flac_bits *b, int64_t *out, int count, int order) {
  uint64_t method = flac_read(b, 2);
  if (method > 1) {
    if (!b->wrong) b->wrong = "A FLAC frame in the copy uses a residual coding that doesn't exist";
    return;
  }
  int param_bits = method ? 5 : 4;
  uint64_t escape = method ? 31 : 15, partition_order = flac_read(b, 4);
  int partitions = 1 << partition_order, each = count >> partition_order, n = order;
  for (int part = 0; part < partitions && !b->wrong; part++) {
    int samples = part ? each : each - order;
    uint64_t param = flac_read(b, param_bits);
    // what a partition holds stays inside the frame, as the page's typed array would drop what didn't
    if (samples > 0 && samples > count - n) {
      b->wrong = "A FLAC frame in the copy holds more samples than it says";
      return;
    }
    if (param == escape) {
      int width = (int)flac_read(b, 5);
      for (int i = 0; i < samples; i++) out[n++] = flac_signed(b, width);
    } else {
      for (int i = 0; i < samples && !b->wrong; i++) {
        uint64_t zeros = flac_unary(b);
        if (zeros >= (uint64_t)1 << 32) {
          b->wrong = FLAC_TOO_BIG;
          return;
        }
        uint64_t value = (zeros << param) + flac_read(b, (int)param);
        out[n++] = value % 2 ? -(int64_t)((value + 1) / 2) : (int64_t)(value / 2);
      }
    }
  }
}

static const int FLAC_FIXED[5][4] = { { 0 }, { 1 }, { 2, -1 }, { 3, -3, 1 }, { 4, -6, 4, -1 } };

// whether every sample of `count` stays within what can be added up without overflowing
static int within(const int64_t *out, int count) {
  for (int i = 0; i < count; i++) if (out[i] >= FLAC_MOST || out[i] <= -FLAC_MOST) return 0;
  return 1;
}
// a sum divided by 2 ** `shift`, rounded down, as Math.floor does it
static int64_t floor_shift(int64_t sum, int shift) {
  return sum >= 0 ? sum >> shift : -((-sum + ((int64_t)1 << shift) - 1) >> shift);
}

static void flac_subframe(flac_bits *b, int64_t *out, int count, int sample_bits) {
  if (flac_read(b, 1)) {
    if (!b->wrong) b->wrong = "A FLAC subframe in the copy starts wrongly";
    return;
  }
  int type = (int)flac_read(b, 6), wasted = 0;
  if (flac_read(b, 1)) {
    uint64_t zeros = flac_unary(b);
    if (zeros >= 32) {
      if (!b->wrong) b->wrong = FLAC_TOO_BIG;
      return;
    }
    wasted = (int)zeros + 1;
  }
  int width = sample_bits - wasted;
  if (type == 0) {
    int64_t value = flac_signed(b, width);
    for (int i = 0; i < count; i++) out[i] = value;
  } else if (type == 1) {
    for (int i = 0; i < count; i++) out[i] = flac_signed(b, width);
  } else if (type >= 8 && type <= 12) {
    int order = type - 8;
    if (order > count) {
      b->wrong = "A FLAC subframe in the copy predicts from more samples than it has";
      return;
    }
    for (int i = 0; i < order; i++) out[i] = flac_signed(b, width);
    flac_residual(b, out, count, order);
    if (b->wrong) return;
    if (!within(out, count)) {
      b->wrong = FLAC_TOO_BIG;
      return;
    }
    const int *c = FLAC_FIXED[order];
    for (int i = order; i < count; i++) {
      int64_t sum = 0;
      for (int j = 0; j < order; j++) sum += c[j] * out[i - j - 1];
      out[i] += sum;
      if (out[i] >= FLAC_MOST || out[i] <= -FLAC_MOST) {
        b->wrong = FLAC_TOO_BIG;
        return;
      }
    }
  } else if (type >= 32) {
    int order = type - 31;
    if (order > count) {
      b->wrong = "A FLAC subframe in the copy predicts from more samples than it has";
      return;
    }
    for (int i = 0; i < order; i++) out[i] = flac_signed(b, width);
    int precision = (int)flac_read(b, 4) + 1;
    if (precision == 16) {
      if (!b->wrong) b->wrong = "A FLAC subframe in the copy has no precision";
      return;
    }
    int64_t shift = flac_signed(b, 5), coefficients[32];
    if (shift < 0) {
      if (!b->wrong) b->wrong = "A FLAC subframe in the copy shifts the wrong way";
      return;
    }
    for (int i = 0; i < order; i++) coefficients[i] = flac_signed(b, precision);
    flac_residual(b, out, count, order);
    if (b->wrong) return;
    if (!within(out, count)) {
      b->wrong = FLAC_TOO_BIG;
      return;
    }
    for (int i = order; i < count; i++) {
      int64_t sum = 0;
      for (int j = 0; j < order; j++) sum += coefficients[j] * out[i - j - 1];
      out[i] += floor_shift(sum, (int)shift);
      if (out[i] >= FLAC_MOST || out[i] <= -FLAC_MOST) {
        b->wrong = FLAC_TOO_BIG;
        return;
      }
    }
  } else {
    if (!b->wrong) b->wrong = "A FLAC subframe in the copy is of a kind that doesn't exist";
    return;
  }
  if (b->wrong || !wasted) return;
  for (int i = 0; i < count; i++) {
    if (out[i] >= FLAC_MOST >> wasted || out[i] <= -(FLAC_MOST >> wasted)) {
      b->wrong = FLAC_TOO_BIG;
      return;
    }
    out[i] *= (int64_t)1 << wasted;
  }
}

// each sample's 16 bits, as the page's DataView keeps a number's lowest 16
static void put16(uint8_t *at, int64_t value, int big_endian) {
  uint16_t bits = (uint16_t)(uint64_t)value;
  at[big_endian ? 0 : 1] = (uint8_t)(bits >> 8);
  at[big_endian ? 1 : 0] = (uint8_t)bits;
}

const char *kit_unpack_flac(const uint8_t *in, size_t length, size_t at, uint32_t samples, uint8_t *out, int big_endian, size_t *end) {
  static int64_t left[FLAC_MOST_SAMPLES], right[FLAC_MOST_SAMPLES];
  uint32_t done = 0;
  while (done < samples) {
    flac_bits b = { in, at, length, 0, NULL };
    if (flac_read(&b, 14) != 0x3FFE) return b.wrong ? b.wrong : "A FLAC frame in the copy has no sync";
    flac_read(&b, 2);
    int block_code = (int)flac_read(&b, 4), rate_code = (int)flac_read(&b, 4), channels = (int)flac_read(&b, 4), size_code = (int)flac_read(&b, 3);
    flac_read(&b, 1);
    // the frame's number, coded as UTF-8 codes characters
    uint32_t first = (uint32_t)flac_read(&b, 8);
    int ones = 0;
    while (ones < 8 && (first & (0x80u >> ones))) ones++;
    for (int extra = ones - 1; extra > 0; extra--) flac_read(&b, 8);
    int count = FLAC_BLOCK[block_code];
    if (count == -1) count = (int)flac_read(&b, 8) + 1;
    else if (count == -2) count = (int)flac_read(&b, 16) + 1;
    if (rate_code == 12) flac_read(&b, 8);
    else if (rate_code == 13 || rate_code == 14) flac_read(&b, 16);
    flac_read(&b, 8);   // the header's CRC
    if (b.wrong) return b.wrong;
    int sample_bits = FLAC_SAMPLE_BITS[size_code] ? FLAC_SAMPLE_BITS[size_code] : 16;
    if (!count) return "A FLAC frame in the copy has no samples";
    if (channels == 1) {
      flac_subframe(&b, left, count, sample_bits);
      if (!b.wrong) flac_subframe(&b, right, count, sample_bits);
    } else if (channels >= 8 && channels <= 10) {
      int64_t *a = left, *c = right;
      flac_subframe(&b, a, count, sample_bits + (channels == 9 ? 1 : 0));
      if (!b.wrong) flac_subframe(&b, c, count, sample_bits + (channels == 9 ? 0 : 1));
      if (!b.wrong) {
        for (int i = 0; i < count; i++) {
          if (channels == 8) c[i] = a[i] - c[i];
          else if (channels == 9) a[i] = a[i] + c[i];
          else {
            int64_t mid = a[i] * 2 + (c[i] & 1), side = c[i];
            a[i] = (mid + side) / 2;
            c[i] = (mid - side) / 2;
          }
        }
      }
    } else return "A FLAC frame in the copy has other than two channels";
    if (b.wrong) return b.wrong;
    if (b.bit) {
      b.bit = 0;
      b.at++;
    }
    flac_read(&b, 16);   // the frame's CRC
    if (b.wrong) return b.wrong;
    uint32_t take = (uint32_t)count < samples - done ? (uint32_t)count : samples - done;
    for (uint32_t i = 0; i < take; i++) {
      put16(out + (size_t)(done + i) * 4, left[i], big_endian);
      put16(out + (size_t)(done + i) * 4 + 2, right[i], big_endian);
    }
    done += take;
    at = b.at;
  }
  *end = at;
  return NULL;
}
