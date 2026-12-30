// Twins of the functions of The Sims's boot program, SLUS_205.73, that making a Sim for Get a Life is the first part to
// run: small ones that call nothing, each named by its address in the comment above it, with every value it uses where
// the console keeps it, as games/the-sims/proof/addresses.json names them.

#include "ps2.h"

typedef unsigned int u32;
typedef unsigned long long u64;
typedef unsigned short u16;
typedef unsigned char u8;
typedef short s16;

// tables and values these twins reach by their addresses, named by where the original has them
extern const float table_0035F180[];
extern const char table_003CCBA8[];
extern u32 value_003CFC30, value_003CFC34;

/** 0x00136C88: an object's word at 8 */
u32 word_at_8_00136C88(const u32 *object) { return object[2]; }

/** 0x00136D10: an object's word at 4 */
u32 word_at_4_00136D10(const u32 *object) { return object[1]; }

/** 0x0023F880: nothing */
void nothing_0023F880(void) {}

/** 0x00253A18: 6 */
int six_00253A18(void) { return 6; }

/** 0x0026AD60: 0 */
int zero_0026AD60(void) { return 0; }

/** 0x0029F2E8: an object's word at 148 */
u32 word_at_148_0029F2E8(const u32 *object) { return object[37]; }

/** 0x002CEC20: an object's word at 4 set */
void set_at_4_002CEC20(u32 *object, u32 value) { object[1] = value; }

/** 0x0031F440: an object's word at 4132 */
u32 word_at_4132_0031F440(const u32 *object) { return object[1033]; }

/** 0x00136D00: an object's word at 4 set, and the value given back */
u32 set_at_4_00136D00(u32 *object, u32 value) {
  object[1] = value;
  return value;
}

/** 0x00141B78: an object's first word cleared, and the object given back */
u32 *clear_first_00141B78(u32 *object) {
  object[0] = 0;
  return object;
}

/** 0x0010BD28: whether an object's byte at 60 is 48 */
int is_48_at_60_0010BD28(const u8 *object) { return object[60] == 48; }

/** 0x00268568: an object's first 64 bits set to 16141, and 1 */
int set_first_00268568(u64 *object) {
  object[0] = 16141;
  return 1;
}

/** 0x002F16E0: half of an object's byte at 8, rounded up */
u32 half_at_8_002F16E0(const u8 *object) { return (object[8] + 1u) >> 1; }

/** 0x0033E680: a packet started: where it is, where it starts, and no tag open */
void start_0033E680(u32 *packet, u32 at) {
  packet[0] = at;
  packet[2] = 0;
  packet[1] = at;
}

/** 0x0033E690: a packet back to where it starts, with no tag open */
void restart_0033E690(u32 *packet) {
  u32 start = packet[1];
  packet[2] = 0;
  packet[0] = start;
}

/** 0x00226600: whether two objects have the same word at 52 */
int same_at_52_00226600(const u32 *object, const u32 *other) { return object[13] == other[13]; }

/** 0x00317910: an object's words at 12, 0 and 4 set, and 1 */
int set_three_00317910(u32 *object, u32 first, u32 second, u32 fourth) {
  object[3] = fourth;
  object[0] = first;
  object[1] = second;
  return 1;
}

/** 0x0033E6F8: a word put where a packet is, and the packet a word on */
void put_word_0033E6F8(u32 **packet, u32 value) {
  u32 *at = *packet;
  *at = value;
  at++;
  *packet = at;
}

/** 0x0033E710: 64 bits put where a packet is, a word at a time, and the packet two words on */
void put_two_words_0033E710(u32 **packet, u64 value) {
  u32 *at = *packet;
  at[0] = (u32)value;
  at[1] = (u32)(value >> 32);
  *packet = at + 2;
}

/** 0x0033E6A0: a packet filled with zeros to the next 16 bytes, its open tag's count raised by what follows it, and the tag closed */
u32 *close_tag_0033E6A0(u32 *packet) {
  u32 *at = (u32 *)packet[0];
  u32 *tag = (u32 *)packet[2];
  while ((u32)at & 12) {
    *at = 0;
    at++;
  }
  if (tag != 0) *tag += (u32)(((int)((u32)at - (u32)tag) >> 4) - 1);
  packet[2] = 0;
  packet[0] = (u32)at;
  return at;
}

/** 0x002DA1D0: one of an object's pairs of numbers from 296 on, the first or the second of the pair */
float number_002DA1D0(const float *object, int pair, int which) { return object[74 + pair * 2 + which]; }

/** 0x00226520: the lowest bit of the word at 4 of what's at 192 of an object's object at 24, or 0 when there's none */
u32 bit_00226520(const u32 *object) {
  const u32 *inner = (const u32 *)((const u32 *)object[6])[48];
  if (inner == 0) return 0;
  return inner[1] & 1;
}

/** 0x003178C0: an object's first two words set to -1 and its word at 16 to the table at 0x003CCBA8, and the object given back */
u32 *start_003178C0(u32 *object) {
  object[0] = 0xFFFFFFFF;
  object[4] = (u32)table_003CCBA8;
  object[1] = 0xFFFFFFFF;
  return object;
}

/** 0x001553A8: where 0xF7C00 past the word at 0x003CFC34 is, or 0 when the word at 0x003CFC30 is 0 */
u32 past_001553A8(void) {
  if (value_003CFC30 == 0) return 0;
  return value_003CFC34 + 0xF7C00;
}

/** 0x00135F60: words copied from the last to the first, to where they end, and where the copy starts */
u32 *copy_back_00135F60(const u32 *first, const u32 *last, u32 *to) {
  while (first != last) {
    last--;
    to--;
    *to = *last;
  }
  return to;
}

/** 0x0010FA58: whether what's at 148 of an object has bit 2 of its word at 16 and names the object's own 160 at 60 */
int names_own_0010FA58(const u32 *object) {
  const u32 *other = (const u32 *)object[37];
  if (((other[4] >> 2) & 1) == 0) return 0;
  return other[15] == (u32)(object + 40);
}

/** 0x00118878: six bytes of an object, from 13400 on, put in another's from 16 on */
void copy_six_00118878(const u8 *object, u8 *other) {
  other[18] = object[13401];
  other[19] = object[13403];
  other[20] = object[13405];
  other[16] = object[13400];
  other[17] = object[13409];
  other[22] = object[13407];
}

/** 0x002A0A98: the first thing in a list whose word at 20 is a value, or 0 */
u32 *find_at_20_002A0A98(u32 *const *list, u32 value) {
  const u32 *entry = list[0];
  while (entry != 0) {
    u32 *thing = (u32 *)entry[0];
    if (thing[5] == value) return thing;
    entry = (const u32 *)entry[2];
  }
  return 0;
}

/** 0x001E0F58: an object's text at 62 copied, 16 bits a letter, until its end or 32 letters */
void copy_text_001E0F58(const u8 *object, u16 *to) {
  const u16 *from = (const u16 *)(object + 62);
  int count = 0;
  do {
    count++;
    *to = *from;
    to++;
    if (*from == 0) return;
    from++;
  } while (count < 32);
}

/** 0x0024D538: one of an object's words from its word at 772 to its word at 776, counted from 1, or 0 when there's none */
u32 entry_0024D538(const u32 *object, int number) {
  u32 first;
  if (number <= 0) return 0;
  first = object[193];
  if ((u32)((int)(object[194] - first) >> 2) < (u32)number) return 0;
  return ((const u32 *)first)[number - 1];
}

/** 0x0031E3C8: an object's words at 4108, 4100 and 4104 cleared, and the object given back */
u32 *start_0031E3C8(u32 *object) {
  object[1027] = 0;
  object[1025] = 0;
  object[1026] = 0;
  return object;
}

/** 0x002DE960: three numbers of an object, from 108 on, put in another's from 20 on, each where its bit of the word at 8 is set */
void copy_chosen_002DE960(const u32 *object, u32 *other) {
  int i;
  for (i = 0; i < 3; i++) {
    if (object[2] & (1u << i)) other[5 + i] = object[27 + i];
  }
}

/** 0x00325450: a matrix's three rows of three numbers, each times a scale, and the matrix given back */
float *scale_00325450(float *matrix, float scale) {
  int row, i;
  for (row = 0; row < 3; row++) {
    for (i = 0; i < 3; i++) matrix[row * 4 + i] = ee_mul(matrix[row * 4 + i], scale);
  }
  return matrix;
}

/** 0x003253B8: a matrix's three rows of three numbers, each row times its own scale, and the matrix given back */
float *scale_rows_003253B8(float *matrix, const float *scales) {
  int row, i;
  for (row = 0; row < 3; row++) {
    for (i = 0; i < 3; i++) matrix[row * 4 + i] = ee_mul(matrix[row * 4 + i], scales[row]);
  }
  return matrix;
}

/** 0x00325320: a matrix moved by three numbers along its own rows, and the matrix given back */
float *move_00325320(float *matrix, const float *by) {
  int i;
  for (i = 0; i < 3; i++) {
    float x = ee_mul(by[0], matrix[i]);
    float y = ee_mul(by[1], matrix[4 + i]);
    float z = ee_mul(by[2], matrix[8 + i]);
    matrix[12 + i] = ee_add(matrix[12 + i], ee_add(ee_add(x, y), z));
  }
  return matrix;
}

/** 0x001350D0: whether a value is among the words from an object's first word to its second */
int has_001350D0(const u32 *object, u32 value) {
  int count = (int)(object[1] - object[0]) >> 2;
  int i;
  for (i = 0; i < count; i++) {
    if (((const u32 *)object[0])[i] == value) return 1;
  }
  return 0;
}

/** 0x002C3F80: an entry taken out of an object's list, whose first is at 20, last at 24 and next to look at 28 */
void take_out_002C3F80(u32 *object, u32 *entry) {
  if ((u32)entry == object[7]) object[7] = entry[71];
  if (object[5] == (u32)entry) object[5] = entry[71];
  else ((u32 *)entry[72])[71] = entry[71];
  if (object[6] == (u32)entry) object[6] = entry[72];
  else ((u32 *)entry[71])[72] = entry[72];
}

/** 0x00156F30: the five numbers of one of the twelve signs' rows at 0x0035F180, counted from 1, as hundredths rounded */
void sign_numbers_00156F30(s16 *to, s16 sign) {
  const float *from;
  int i;
  if ((u16)sign >= 13) return;
  from = table_0035F180 + (sign - 1) * 5;
  for (i = 0; i < 5; i++) to[i] = (s16)ee_to_int(ee_add(ee_mul(from[i], 100.0f), 0.5f));
}

/** 0x00156DC0: which of the twelve signs' rows at 0x0035F180, counted from 1, five numbers are nearest to */
s16 nearest_sign_00156DC0(const s16 *numbers) {
  s16 kept[5];
  float nearest = 7736.0f;
  int found = -1, sign, i;
  kept[0] = numbers[1];
  kept[1] = numbers[4];
  kept[2] = numbers[3];
  kept[3] = numbers[0];
  kept[4] = numbers[2];
  for (sign = 1; sign < 13; sign++) {
    const float *row = table_0035F180 + (sign - 1) * 5;
    float sum = 0.0f;
    for (i = 0; i < 5; i++) {
      float away = ee_sub(ee_from_int(kept[i]), row[i]);
      sum = ee_add(sum, ee_mul(away, away));
    }
    if (ee_c_lt(sum, nearest)) {
      nearest = sum;
      found = sign;
    }
  }
  if ((u32)(found - 1) >= 12) found = 1;
  return (s16)found;
}

/** 0x002FEFA0: two whole numbers made the two ends of a stretch, eight times each of them either side of 32768 */
void ends_002FEFA0(const int *size, float *ends) {
  ends[0] = ee_from_int(0x8000 - (int)((u32)size[0] << 3));
  ends[1] = ee_from_int(0x8000 - (int)((u32)size[1] << 3));
  ends[2] = ee_from_int((int)((u32)size[0] << 3) + 0x8000);
  ends[3] = ee_from_int((int)((u32)size[1] << 3) + 0x8000);
}

/** 0x00321B50: the matrix of a turn kept as four numbers */
void turn_matrix_00321B50(const float *turn, float *matrix) {
  float x = turn[0], y = turn[1], z = turn[2], w = turn[3];
  float x2 = ee_add(x, x), y2 = ee_add(y, y), z2 = ee_add(z, z);
  float xx = ee_mul(x2, x), yy = ee_mul(y2, y), zz = ee_mul(z2, z);
  float wz = ee_mul(z2, w), wx = ee_mul(x2, w), wy = ee_mul(y2, w);
  float xz = ee_mul(z2, x), yz = ee_mul(z2, y), xy = ee_mul(y2, x);
  float xxyy = ee_add(xx, yy), xxzz = ee_add(xx, zz), yyzz = ee_add(yy, zz);
  matrix[3] = 0.0f;
  matrix[15] = 1.0f;
  matrix[7] = 0.0f;
  matrix[11] = 0.0f;
  matrix[12] = 0.0f;
  matrix[13] = 0.0f;
  matrix[14] = 0.0f;
  matrix[8] = ee_add(xz, wy);
  matrix[4] = ee_sub(xy, wz);
  matrix[9] = ee_sub(yz, wx);
  matrix[0] = ee_sub(1.0f, yyzz);
  matrix[5] = ee_sub(1.0f, xxzz);
  matrix[10] = ee_sub(1.0f, xxyy);
  matrix[1] = ee_add(xy, wz);
  matrix[2] = ee_sub(xz, wy);
  matrix[6] = ee_add(yz, wx);
}

/** 0x002C1878: whether a triangle's three corners, put through an object's matrix at 288, turn the way that's seen */
int faces_002C1878(const float *object, const float *corners) {
  const float *matrix = object + 72;
  float seen[12];
  float a, b, c, d;
  int corner, i;
  for (corner = 0; corner < 3; corner++) {
    float x = corners[corner * 3], y = corners[corner * 3 + 1], z = corners[corner * 3 + 2];
    float *to = seen + corner * 4;
    float over;
    for (i = 0; i < 4; i++) {
      float sum = ee_add(ee_mul(x, matrix[i]), ee_mul(y, matrix[4 + i]));
      sum = ee_add(sum, ee_mul(z, matrix[8 + i]));
      to[i] = ee_add(sum, matrix[12 + i]);
    }
    over = ee_div(1.0f, to[3]);
    to[0] = ee_mul(to[0], over);
    to[2] = ee_mul(to[2], over);
    to[1] = ee_mul(to[1], over);
  }
  a = ee_sub(seen[4], seen[0]);
  b = ee_sub(seen[5], seen[1]);
  c = ee_sub(seen[8], seen[4]);
  d = ee_sub(seen[9], seen[5]);
  return ee_c_le(0.0f, ee_sub(ee_mul(a, d), ee_mul(b, c)));
}
