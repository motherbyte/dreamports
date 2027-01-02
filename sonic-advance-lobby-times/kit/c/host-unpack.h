// Undoing what a packed disc's pieces are packed with, on a computer (host-unpack.c): deflate, LZMA, LZ4, the Huffman
// codes a CHD keeps its map and some of its hunks in, and FLAC frames. They're the page's own readers carried into C
// (kit/copy/inflate.js, lzma.js, huffman.js, flac.js, and cso.js's LZ4), so a CSO, a ZSO or a CHD gives a program for
// a computer the very bytes it gives the page (host-disc.c). A game doesn't include this, and nothing of it is in a
// game's WebAssembly.
//
// What they read is a file a player was given, so every length, place and code is checked against the bytes they were
// handed: a broken stream is said, and nothing is read or written outside the bytes in and the room out. Each returns
// NULL when it worked, or what was wrong, in words.

#ifndef DREAMPORTS_HOST_UNPACK_H
#define DREAMPORTS_HOST_UNPACK_H

#include <stddef.h>
#include <stdint.h>

/** The `size` bytes a raw deflate stream (RFC 1951) in `in`, `length` bytes, holds, into `out`. Bytes after the
 *  stream's end are left alone, as a CSO's padded blocks have them. */
const char *kit_unpack_deflate(const uint8_t *in, size_t length, uint8_t *out, size_t size);

/** The `size` bytes an LZMA stream with no header of its own holds, as a CHD keeps a hunk: lc 3, lp 0 and pb 2. */
const char *kit_unpack_lzma(const uint8_t *in, size_t length, uint8_t *out, size_t size);

/** The `size` bytes an LZ4 block holds, as a ZSO and a CSO of version 2 keep a block. */
const char *kit_unpack_lz4(const uint8_t *in, size_t length, uint8_t *out, size_t size);

/** The `size` bytes a CHD's Huffman hunk holds: its tree, then a code for each byte. */
const char *kit_unpack_huffman(const uint8_t *in, size_t length, uint8_t *out, size_t size);

/**
 * `samples` stereo samples of 16 bits from the FLAC frames in `in` from byte `at`, with no stream header before them,
 * into `out`, 4 bytes a sample, left then right, each big-endian when `big_endian`. `*end` is where the last frame
 * ended, for what a CHD keeps after it.
 */
const char *kit_unpack_flac(const uint8_t *in, size_t length, size_t at, uint32_t samples, uint8_t *out, int big_endian, size_t *end);

/** Bits read from bytes highest first, as a CHD's map and Huffman hunks are; past the end they read as zeros, and
 *  `over` says so. */
typedef struct {
  const uint8_t *bytes;
  size_t at, end;
  uint32_t buffer;
  int count, over;
} kit_bits;
void kit_bits_start(kit_bits *bits, const uint8_t *bytes, size_t length);
/** The next `n` bits, at most 32. */
uint32_t kit_bits_read(kit_bits *bits, int n);

/** A Huffman code of `count` values (at most 256), none longer than `longest` bits (at most 16), its table in
 *  `lookup`, 1 << `longest` words the caller gives it. */
typedef struct {
  int count, longest;
  uint8_t lengths[256];
  uint32_t *lookup;
} kit_huffman;
/** Reads the code's tree as chdman writes a map's: each length in a few bits, with runs. */
const char *kit_huffman_runs(kit_huffman *code, kit_bits *bits);
/** The next value. */
uint32_t kit_huffman_decode(const kit_huffman *code, kit_bits *bits);

#endif
