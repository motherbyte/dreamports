// Twins of five functions of The Sims's boot program, SLUS_205.73, that switching on and the logos run between
// 0x00331BB0 and 0x00338EE0 and that call others, already made: steps of the library that plays its films, which keep
// what each kind of word is answered with, start the picture unit, and say when a picture is shown. Each is named by
// its address in the comment above it, with what it reaches where the console keeps it, as
// games/the-sims/c/proof/addresses/film-times-00331BB0.json names it.

typedef int s32;
typedef unsigned int u32;
typedef unsigned char u8;
typedef long long s64;
typedef unsigned long long u64;

/** a kind of word for the graphics chip: its bits, and which bits of it a value goes in */
typedef struct { u64 word, place; } format;

/** a word looked out for, which bits of it count, and what's called when it comes and what that's given */
typedef struct { u64 word, place; u32 call, given; } answer;

/** the words a film looks out for, 64 at the most, as far as 0x00331BB0 reaches them */
typedef struct { u32 at_0[17]; answer *answers; int many; } answers;

/** a film, as far as 0x00331BB0 reaches it */
typedef struct { u32 at_0[16]; answers *kept; } film_player;

/** a film being decoded, as far as these reach it */
typedef struct {
  u32 at_0[28];
  u32 timed;
  u32 at_116;
  s64 rate;
  s32 start;
  u32 at_132;
  s64 pictures;
  s32 halves;
  u32 at_148[23];
  s64 given;
  s32 how_given;
  u32 at_252[293];
  u32 *from, *to;
  u32 at_1432[78];
  u32 *second_from, *second_to;
  u32 at_1752[78];
  u32 at_2064;
  u32 at_2068[13];
  u32 running;
} film;

/** a picture, as far as 0x00338110 reaches it: the two times read for it, and what was read of its kind */
typedef struct {
  u32 at_0[6];
  s64 shown, decoded;
  u32 at_40;
  s32 at_44, at_48, at_52, at_56, at_60, at_64;
} picture;

/** the bits of a film being read: the next ones at the top of 64, and the bytes they come from, a ring */
typedef struct {
  u64 bits;
  const u8 *from, *next;
  u32 held;
  s32 at_20;
  u64 used;
  const u8 *start, *end;
  u32 size;
} bit_reader;

// what a word of each kind is made of, not const here: the original reads it only after a store it could have changed
extern format formats_003A1820[10];

u64 word_with_00331610(u32 kind, u64 value);
void set_bit_003357E8(u32 bit);
void pass_bits_00338F38(bit_reader *from, int count);

/** 0x00331BB0: what's called when a word of one kind comes, kept in the place of what was there for it or after the
 *  others, and what was called before, or 0. The list's length goes up either way, as in the original */
u32 answer_with_00331BB0(film_player *of, int kind, u64 value, u32 call, u32 given) {
  u32 before = 0;
  answers *kept = of->kept;
  answer *list = kept->answers;
  u64 word = word_with_00331610(kind, value);
  int many = kept->many;
  int i;
  for (i = 0; i < many; i++) {
    if (word == list[i].word) {
      before = list[i].call;
      break;
    }
  }
  if (i < 64) {
    kept->many = many + 1;
    list[i].word = word;
    list[i].place = formats_003A1820[kind].place;
    list[i].call = call;
    list[i].given = given;
  }
  return before;
}

/** 0x00332F70: a film stopped, and the picture unit's bit set */
void stop_00332F70(film *of) {
  of->running = 0;
  set_bit_003357E8(1);
}

/** 0x00333000: the picture unit's bit set, and where a film's blocks go through the console's quick memory */
void start_blocks_00333000(film *of) {
  u32 quick = 0x70000000;
  set_bit_003357E8(1);
  of->from = (u32 *)quick;
  of->to = (u32 *)(quick + 0x1800);
  of->second_from = (u32 *)(quick + 0x1B00);
  of->second_to = (u32 *)(quick + 0x3300);
  of->at_2064 = 0;
}

/** 0x00338110: when a picture is shown and decoded, and what kind it is, put where they're wanted. A picture with no
 *  time of its own gets one worked out from how many came before it */
void times_00338110(film *of, const picture *now, s64 *shown, s64 *decoded, u64 *kind) {
  if (of->timed) {
    if (now->shown < 0 && of->start >= 0) {
      int pictures = of->pictures;
      s64 both = (pictures & 1) * (of->rate & 1);
      int halves = of->halves;
      int half = both * (halves & 1);
      *shown = of->start + ((int)(of->rate * pictures >> 1) + half);
      if ((pictures & 1) * (of->rate & 1)) of->halves = halves + 1;
    } else {
      *shown = now->shown;
    }
  } else {
    *shown = now->shown;
  }
  if (of->how_given == 2 && of->given >= 0) {
    *shown = of->given;
    of->how_given = 0;
    of->given = -1;
  }
  *decoded = now->decoded;
  *kind = (s64)now->at_52 << 8 | (s64)now->at_56 << 7 | (s64)now->at_60 << 6 | (s64)now->at_64 << 5 |
    (s64)now->at_48 << 3 | (s64)now->at_44;
}

/** 0x00338EE0: a film's bits read from a ring of bytes, from one of them on */
void start_bits_00338EE0(bit_reader *from, const u8 *at, const u8 *ring, u32 size) {
  from->size = size;
  from->from = at;
  from->bits = 0;
  from->next = at;
  from->held = 0;
  from->used = 0;
  from->start = ring;
  from->end = ring + size;
  pass_bits_00338F38(from, 0);
}
