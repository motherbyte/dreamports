// Twins of six functions of The Sims's boot program, SLUS_205.73, that switching on and the logos run from 0x0033C818
// to 0x0033E580: steps of the console's own libraries, which say how much room a depth buffer takes, stop how memory is
// moved and set it again, read a word of a vector unit's memory and start pieces of a list of commands. Each is named
// by its address in the comment above it, with what it reaches where the console keeps it, as
// games/the-sims/c/proof/addresses/logos-packets-0033C818.json names it.

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef unsigned long long u64;

/** how the console moves memory by itself, as it's asked for */
typedef struct {
  u8 from, to, fifo, pause;
  u16 on, told;
  u16 skip, take;
  u32 *ring;
  u32 ring_size;
} moves;

/** the hardware's registers of one of the ten ways memory is moved */
typedef struct {
  volatile u32 control, at_4[3], place, at_20[3], count, at_36[3], next, at_52[3], kept[8], at_96[8], inside;
} channel;

/** a list of commands being filled in: where its next word goes, its first word, and the word that says how long the
 *  piece now open is, or 0 */
typedef struct { u32 *next, *start, *open; } commands;

// which of the ten ways are the program's to stop, and where the registers of each are
extern const int mine_003CDD08[];
extern channel *const channels_003A3E30[];

// the hardware's registers these reach
#define MOVES_CONTROL (*(volatile u32 *)0x1000E000)
#define MOVES_STATUS (*(volatile u32 *)0x1000E010)

// twins in the version's other files that these call
u32 where_0033BC28(void);
void clear_0033CBE0(u8 *at, int many);
int set_moves_0033CD20(const moves *asked);
u32 *read_unit_0033D788(u32 *to, u16 from);
u32 *close_0033E3A8(commands *list);

/** 0x0033C818: how much room a depth buffer of a kind takes for a picture so wide and high, in pieces of 8,192 bytes */
short depth_room_0033C818(short kind, short wide, short high) {
  // how the picture is sent to the screen, as last set, four values of 16 bits: whether by every other line, its kind,
  // whether each half is a picture of its own, and the console's version
  const u64 *now = (const u64 *)where_0033BC28();
  int across = (wide + 63) / 64, down;
  if (kind & 2) down = (high + 63) / 64;
  else down = (high + 31) / 32;
  // the first is 1 and the third 0
  if ((*now & 0xFFFF0000FFFFULL) == 1) return across * down;
  return across * down * 2;
}

/** 0x0033CC40: every way memory is moved that's the program's stopped and cleared, how it's moved set to nothing, and
 *  moving let on again when asked with 1. It gives back whether it was on */
int stop_moves_0033CC40(int on) {
  moves none;
  int was = MOVES_CONTROL & 1;
  int i;
  for (i = 0; i < 10; i++) {
    if (mine_003CDD08[i] != 0) {
      channel *way = channels_003A3E30[i];
      way->inside = 0;
      way->control = 0;
      way->next = 0;
      way->place = 0;
      way->kept[4] = 0;
      way->kept[0] = 0;
    }
  }
  MOVES_STATUS = 0xFF1F;
  *(u32 *)0x1000E010 = MOVES_STATUS & 0xFF1F0000;
  clear_0033CBE0((u8 *)&none, sizeof none);
  set_moves_0033CD20(&none);
  if (on == 1) MOVES_CONTROL |= 1;
  return was;
}

/** 0x0033D970: the low half of the word at 0x43A0 of vector unit 0's memory, where its registers show */
u32 unit_half_0033D970(void) {
  u32 words[4];
  read_unit_0033D788(words, 0x43A);
  return words[0] & 0xFFFF;
}

/** 0x0033E400: a piece of a list started that the next one follows, with two words that go with it, and left open */
void start_piece_0033E400(commands *list, u32 first, u32 second, u32 flags) {
  u32 *next;
  list->open = close_0033E3A8(list);
  next = list->next;
  *next++ = flags | 0x10000000;
  next[0] = 0;
  next[1] = first;
  next[2] = second;
  list->next = next + 3;
}

/** 0x0033E478: a piece added to a list that's somewhere else in memory, so many times sixteen bytes long, with the two
 *  words that go with it */
void add_far_0033E478(commands *list, u32 place, u32 many, u32 first, u32 second, u32 flags) {
  u32 *next;
  close_0033E3A8(list);
  next = list->next;
  many |= 0x30000000;
  flags |= many;
  *next++ = flags;
  next[0] = place & 0x9FFFFFFF;
  next[1] = first;
  next[2] = second;
  list->next = next + 3;
}

/** 0x0033E510: the last piece of a list started, with two words that go with it, and left open */
void start_last_0033E510(commands *list, u32 first, u32 second, u32 flags) {
  u32 *next;
  list->open = close_0033E3A8(list);
  next = list->next;
  *next++ = flags | 0x70000000;
  next[0] = 0;
  next[1] = first;
  next[2] = second;
  list->next = next + 3;
}
