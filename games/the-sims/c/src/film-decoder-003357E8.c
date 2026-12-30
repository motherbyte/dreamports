// Twins of ten functions of The Sims's boot program, SLUS_205.73, that switching on and the logos run between
// 0x003357E8 and 0x00339BF8: the small steps of the library that decodes its films, from the bits it reads to the
// pictures it keeps. Each is named by its address in the comment above it, with what it reaches where the console
// keeps it, as games/the-sims/c/proof/addresses/film-decoder-003357E8.json names it.

typedef int s32;
typedef unsigned int u32;
typedef unsigned char u8;
typedef long long s64;
typedef unsigned long long u64;

/** a picture, as far as these twins reach it: whether it's ready to be used, and what was read of it */
typedef struct {
  s32 at_0[6];
  u64 at_24, at_32;
  s32 ready, kind, part, at_52, at_56, at_60, at_64, at_68, at_72, at_76, at_80, at_84, at_88, at_92, at_96;
} picture;

/** the pictures of one sort: whole ones, or those of the upper lines or of the lower ones */
typedef struct { picture *before, *after, *now, *between; } pictures;

/** a film being decoded, as far as these twins reach it */
typedef struct {
  s32 at_0[2];
  s32 state;
  s32 at_12[37];
  s32 at_160, at_164, at_168, at_172;
  s32 at_176[14];
  s32 at_232;
  s32 at_236[11];
  s32 at_280;
  s32 at_284[8];
  s32 at_316, at_320, at_324, at_328, at_332;
  s32 kind;
  s32 at_340[8];
  s32 part;
  s32 at_376, at_380, at_384, at_388, at_392, at_396, at_400, at_404, at_408, at_412, at_416, at_420, at_424;
  s32 number;
  s32 at_432[2];
  pictures whole, upper, lower;
  s32 at_488[396];
  s32 at_2072, at_2076, at_2080, at_2084;
  u64 at_2088, at_2096;
  s32 at_2104[5];
  s32 first, last, at_2132;
} film;

/** the bits of a film being read: the next ones at the top of 64, and the bytes they come from, a ring */
typedef struct {
  u64 bits;
  s32 at_8;
  const u8 *next;
  u32 held;
  s32 at_20;
  u64 used;
  const u8 *start, *end;
} bit_reader;

/** a ring of bytes, as 0x003390C0 reads it */
typedef struct { s32 at_0[2]; u32 place; s32 at_12[6]; u32 end, size; } ring;

// an empty asm writes no instruction: it keeps the two halves of a step apart, as the original has them
#define HELD(value) __asm__("" : "=r"(value) : "0"(value))

// the picture unit's registers: what it's told to do, and how
#define IPU_COMMAND (*(volatile u32 *)0x10002000)
#define IPU_CONTROL (*(u32 *)0x10002010)

// what these twins reach by its address, named by where the original has it
extern s32 table_003A19C0[];
extern u32 *value_004D8728, *value_004D872C, *value_004D8730;

/** 0x003357E8: a bit of the picture unit's control, the 23rd, set to the one given */
void set_bit_003357E8(u32 bit) { IPU_CONTROL = (IPU_CONTROL & 0xFF7FFFFF) | (bit << 23); }

/** 0x00336658: how far a block moved, worked out from how far the one before did and what was read, and kept within
 *  its range */
void move_on_00336658(s32 *moved, int size, int code, int rest, int half) {
  int range = 16 << size;
  int now = half ? *moved >> 1 : *moved;
  if (code > 0) {
    now += ((code - 1) << size) + rest + 1;
    if (now >= range) now -= range + range;
  } else if (code < 0) {
    now -= ((-code - 1) << size) + rest + 1;
    if (now < -range) now += range + range;
  }
  *moved = half ? now << 1 : now;
}

/** 0x003369D0: the picture unit told what to do, and what the table says of that kind of work kept */
void tell_003369D0(film *object, u32 command) {
  IPU_COMMAND = command;
  object->at_2072 = table_003A19C0[command >> 28];
}

/** 0x00337638: a picture's number in the film worked out from its number in its group, 1,024 further on where the
 *  count started again, and the last one so far kept */
void number_00337638(film *object, int in_group) {
  int again = 0, seen = 0;
  if (object->kind != 3) {
    if (in_group != 0) {
      if (in_group < 0) again = object->at_2132 == 0;
      object->at_2132 = 0;
      seen = in_group;
    }
  }
  object->number = object->first + in_group;
  if (again && seen >= in_group) object->number += 1024;
  object->last = object->last < object->number ? object->number : object->last;
}

/** 0x00337B00: the places for a picture chosen, the two others it's made from changed over when it's one others are made
 *  from, what was read of it kept in it, and whether those it needs are ready */
int choose_00337B00(film *object, int second) {
  picture *now = 0;
  int ready = 0;
  int least = object->part == 3 ? 2 : 4;
  if (object->kind == 3) {
    object->whole.now = object->whole.between;
    object->upper.now = object->upper.between;
    object->lower.now = object->lower.between;
    if (object->at_160 + object->at_164 >= least) {
      object->at_232 = 0;
      object->at_424 = 0;
      object->at_420 = 0;
    }
    if ((object->at_232 || object->at_424) && !object->at_420) {
      object->whole.before->ready = 0;
      object->upper.before->ready = 0;
      object->lower.before->ready = 0;
    }
    object->at_232 = 0;
    object->at_424 = 0;
    if (object->part == 3) {
      if (object->whole.before->ready == 1 || object->at_420) {
        if (object->whole.after->ready == 1) ready = 1;
      }
    } else {
      if ((object->upper.before->ready == 1 && object->lower.before->ready == 1) || object->at_420) {
        if (object->upper.after->ready == 1 && object->lower.after->ready == 1) ready = 1;
      }
    }
  } else {
    if (!second) {
      picture *kept;
      kept = object->whole.before;
      object->whole.before = object->whole.after;
      object->whole.after = kept;
      kept = object->upper.before;
      object->upper.before = object->upper.after;
      object->upper.after = kept;
      kept = object->lower.before;
      object->lower.before = object->lower.after;
      object->lower.after = kept;
    }
    object->whole.now = object->whole.after;
    object->upper.now = object->upper.after;
    object->lower.now = object->lower.after;
    if (object->part == 3) {
      if (object->kind != 2 || object->whole.before->ready == 1) ready = 1;
    } else {
      picture *other = object->part == 1 ? object->lower.now : object->upper.now;
      if (object->kind != 2 || (second && other->ready == 1) ||
          (object->upper.before->ready == 1 && object->lower.before->ready == 1))
        ready = 1;
    }
  }
  switch (object->part) {
  case 3: now = object->whole.now; break;
  case 1: now = object->upper.now; break;
  case 2: now = object->lower.now; break;
  }
  now->ready = 0;
  now->at_24 = object->at_2088;
  now->kind = object->kind;
  now->at_32 = object->at_2096;
  now->part = object->part;
  now->at_52 = object->at_316;
  now->at_56 = object->at_392;
  now->at_60 = object->at_376;
  now->at_64 = object->at_388;
  now->at_68 = object->at_396;
  now->at_72 = object->at_400;
  now->at_76 = object->at_404;
  now->at_80 = object->at_408;
  now->at_84 = object->at_412;
  now->at_88 = object->at_416;
  now->at_92 = object->at_328;
  now->at_96 = object->at_332;
  return ready;
}

/** 0x003380E8: a film put in its second state, with a value of its own started again, unless it's in it already */
void second_state_003380E8(film *object) {
  if (object->state != 2) {
    object->state = 2;
    object->at_172 = object->at_280;
  }
  object->at_2080 = 1;
}

/** 0x00338F18: the next so many bits of those being read, which stay, as a number with its sign */
s64 next_bits_00338F18(const bit_reader *from, int count) {
  s64 next = from->bits >> (64 - count);
  next <<= 32;
  HELD(next);
  return next >> 32;
}

/** 0x00338F38: so many bits passed, and bytes read until there are more than 56 bits again, from the ring's start after
 *  its end */
void pass_bits_00338F38(bit_reader *from, int count) {
  from->bits <<= count;
  from->held -= count;
  while (from->held <= 56) {
    from->bits |= (u64)*from->next++ << (56 - from->held);
    if (from->next >= from->end) from->next = from->start;
    from->held += 8;
  }
  from->used += count;
}

/** 0x003390C0: where a ring's place is after so many bits, back round from its end */
u32 further_003390C0(const ring *object, int bits) {
  u32 place = object->place + (bits >> 3);
  if (place >= object->end) place -= object->size;
  return place;
}

/** 0x00339BF8: three values of a film's, read past the cache, put where each is wanted, if anywhere */
void hand_over_00339BF8(u32 from) {
  const u32 *values = (const u32 *)(from | 0x20000000);
  if (value_004D8728) *value_004D8728 = values[0];
  if (value_004D872C) *value_004D872C = values[1];
  if (value_004D8730) *value_004D8730 = values[36];
}
