// More twins of the functions of The Sims's boot program, SLUS_205.73, that the main menu is the first part to run:
// ones that read bits, bytes and floats out of what an object keeps, sum or blend what it holds, or write out the
// corners of a box, each named by its address in the comment above it.

#include "ps2.h"

typedef unsigned int u32;
typedef unsigned char u8;

// twins in the version's other files that these call
u32 bit_0032BC58(const u32 *object, u32 bit);

/** 0x00283660: a sum of three products an object gives, each divided, kept to no more than its word at 80 */
int sum_at_most_00283660(const u32 *object) {
  const u32 *kind = (const u32 *)object[5];
  int first = (int)(kind[4] * (object[10] + 1));
  int second = (int)(kind[5] * (object[9] + 1));
  int third = (int)(kind[2] * object[391]);
  int sum = third / 100 + (first / 13 + second / 25);
  int most = (int)object[20];
  return most < sum ? most : sum;
}

/** 0x0032C758: a number of bits from a bit on, of the words an object's first word points to, the lowest bit first, or 0 for none */
u32 bits_0032C758(const u32 *object, int bit, u32 width) {
  const u32 *words;
  u32 end, shift, mask;
  int first, last;
  if (width == 0) return 0;
  end = (u32)bit + width;
  first = bit >> 5;
  last = (int)((end - 1) >> 5);
  shift = (u32)bit & 31;
  words = (const u32 *)object[0];
  if (first == last) {
    mask = (1u << (width & 31)) - 1;
    if (mask == 0) return words[first];
    return (words[first] >> shift) & mask;
  }
  mask = (1u << (end & 31)) - 1;
  return ((words[last] & mask) << ((0u - shift) & 31)) | (words[first] >> shift);
}

/** 0x0032C800: the 32 bits from a bit on, of the words an object's first word points to, as a float */
float float_bits_0032C800(const u32 *object, int bit) {
  union { u32 bits; float value; } got;
  got.bits = bits_0032C758(object, bit, 32);
  return got.value;
}

/** 0x0032C820: a number of bits from a bit on, of the words an object's first word points to, as a number with a sign in its last bit, or 0 for none */
int signed_bits_0032C820(const u32 *object, int bit, u32 width) {
  u32 below;
  if (width == 0) return 0;
  below = width - 1;
  if (bit_0032BC58(object, (u32)bit + below) != 0) {
    return (int)((0xFFFFFFFFu << (below & 31)) | bits_0032C758(object, bit, below));
  }
  return (int)bits_0032C758(object, bit, below);
}

/** 0x0034C134: where a byte first is among a number of bytes from a place, looking 16 at a time while the place starts a quadword, or 0 */
u8 *find_byte_0034C134(u8 *at, u32 byte, u32 count) {
  byte &= 0xFF;
  if (count >= 16 && ((u32)at & 15) == 0) {
    for (;;) {
      int found = 0, i;
      for (i = 0; i < 16; i++) found |= at[i] == byte;
      if (found) break;
      count -= 16;
      at += 16;
      if (count < 16) break;
    }
  }
  while (count-- != 0) {
    if (*at == byte) return at;
    at++;
  }
  return 0;
}

/** 0x00318718: three floats, each times 127, as signed bytes, no more than 127 and -127 for any below -127 */
void to_bytes_00318718(const float *from, signed char *to) {
  int left = 2;
  do {
    float value = ee_mul(*from, 127.0f);
    left--;
    from++;
    if (ee_c_le(-127.0f, value)) *to = (signed char)ee_to_int(ee_min(value, 127.0f));
    else *to = -127;
    to++;
  } while (left >= 0);
}

/** 0x002AB038: three floats copied from where a word points, or made from three shorts there when an object's word at 92 isn't 0, and where they went */
float *three_floats_002AB038(float *to, const u8 *object, const u32 *from) {
  if (*(const u32 *)(object + 92) != 0) {
    const short *shorts = (const short *)from[0];
    float z = ee_from_int(shorts[2]);
    float x = ee_from_int(shorts[0]);
    float y = ee_from_int(shorts[1]);
    to[2] = z;
    to[0] = x;
    to[1] = y;
  } else {
    const u32 *words = (const u32 *)from[0];
    u32 *at = (u32 *)to;
    at[0] = words[0];
    at[1] = words[1];
    at[2] = words[2];
  }
  return to;
}

/** 0x00118CD8: a colour drawn over another as its top byte says, out of 255, its three bytes put where a place says and given back as a word */
u32 blend_00118CD8(u32 unused, u32 under, u32 over, u8 *to) {
  u32 alpha = over >> 24;
  u32 rest, red, green, blue;
  (void)unused;
  if (alpha == 0) {
    to[2] = (u8)(under >> 16);
    to[1] = (u8)(under >> 8);
    to[0] = (u8)under;
    return under;
  }
  rest = 255 - alpha;
  red = (alpha * (over & 0xFF) + rest * (under & 0xFF)) / 255;
  to[0] = (u8)red;
  green = (alpha * ((over & 0xFF00) >> 8) + rest * ((under & 0xFF00) >> 8)) / 255;
  to[1] = (u8)green;
  blue = (alpha * ((over & 0xFF0000) >> 16) + rest * ((under & 0xFF0000) >> 16)) / 255;
  to[2] = (u8)blue;
  return (red & 0xFF) + ((green & 0xFF) << 8) + ((blue & 0xFF) << 16);
}

/** 0x0032AE68: the eight corners of a box, its least x, y and z at 0 and its most at 12, one after another, each corner's three read before they're written */
void corners_0032AE68(const u32 *box, u32 *to) {
  u32 x, y, z;
  x = box[0]; y = box[1]; z = box[2];
  to[0] = x; to[1] = y; to[2] = z;
  x = box[0]; y = box[1]; z = box[5];
  to[3] = x; to[5] = z; to[4] = y;
  x = box[3]; y = box[1]; z = box[5];
  to[6] = x; to[8] = z; to[7] = y;
  x = box[3]; y = box[1]; z = box[2];
  to[9] = x; to[11] = z; to[10] = y;
  x = box[0]; y = box[4]; z = box[2];
  to[12] = x; to[14] = z; to[13] = y;
  x = box[0]; y = box[4]; z = box[5];
  to[15] = x; to[17] = z; to[16] = y;
  x = box[3]; y = box[4]; z = box[5];
  to[18] = x; to[20] = z; to[19] = y;
  x = box[3]; y = box[4]; z = box[2];
  to[21] = x; to[23] = z; to[22] = y;
}
