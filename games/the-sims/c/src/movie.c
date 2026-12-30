// Twins of the functions of The Sims's boot program, SLUS_205.73, that play its movies: the library that takes a movie
// apart, built by Sony's compiler and not by SN Systems' as most of the program is. They keep what a movie's pictures
// go through, and say which blocks of an earlier picture a new one is made of. Each is named by its address in the
// comment above it, with what it reaches where the console keeps it, as
// games/the-sims/c/proof/addresses/movie.json names it.

typedef unsigned char u8;
typedef unsigned int u32;
typedef unsigned long long u64;

/** a kind of word for the graphics chip: its bits, and which bits of it a value goes in */
typedef struct {
  u64 word;
  u64 place;
} format;

extern const format formats_003A1820[10];

/** 0x00331610: a word for the graphics chip of one of ten kinds, with a value in its place */
u64 word_with_00331610(u32 kind, u64 value) {
  u64 word = 0;
  if (kind < 10) {
    int up = 0;
    switch (formats_003A1820[kind].place) {
      case 0xFFFF000000ull: up = 24; break;
      case 0xFF00000000ull: up = 32; break;
      default: up = 0; break;
    }
    word = formats_003A1820[kind].word | (value << up);
  }
  return word;
}

/** what's called back as a movie goes on, and what it's given */
typedef struct {
  int call;
  int given;
} callback;

/** a stretch of a movie that waits its turn, as far as these reach it */
typedef struct {
  int unknown[10];
  int length;
} stretch;

/** what a movie keeps for itself */
typedef struct {
  int unknown[3];
  callback callbacks[53];
  int more;
  struct { stretch *first, *second; int unknown[2]; } kept[3];
} movie_work;

/** a movie, as the game holds it */
typedef struct {
  int unknown[16];
  movie_work *work;
} movie;

/** 0x00332880: every stretch a movie keeps emptied, the first of each pair and then the second */
int empty_00332880(movie *of) {
  movie_work *work = of->work;
  if (work->kept[0].first) work->kept[0].first->length = 0;
  if (work->kept[1].first) work->kept[1].first->length = 0;
  if (work->kept[2].first) work->kept[2].first->length = 0;
  if (work->kept[0].second) work->kept[0].second->length = 0;
  if (work->kept[1].second) work->kept[1].second->length = 0;
  if (work->kept[2].second) work->kept[2].second->length = 0;
  return 1;
}

/** 0x003328D8: what a movie calls back for one of its events, and what that's given, set; the one before is given back */
int call_back_003328D8(movie *of, int event, int call, int given) {
  movie_work *work = of->work;
  int before;
  work->callbacks[event].given = given;
  before = work->callbacks[event].call;
  work->callbacks[event].call = call;
  return before;
}

/** 0x003332C8: a picture's size, in dots and in blocks of 16 */
int size_003332C8(int *picture, int width, int height) {
  picture[1] = width;
  picture[2] = height;
  picture[3] = width >> 4;
  picture[4] = height >> 4;
  return 1;
}

// an address as the processor writes it past its cache, several words at once
#define PAST_CACHE(at) (((at) & 0x0FFFFFFF) | 0x20000000)
// the bytes the blocks of a picture take
#define BLOCKS(width, height) ((width) * (height) / 512 * 384)

/** 0x003336B8: where three pictures begin and end, for a movie that goes through them in turns */
void three_pictures_003336B8(int *first, int *second, int *third, int *first_again, int *second_again, int *third_again,
                             int *first_end, int *second_end, int *third_end, int a, int b, int c, int width, int height) {
  *first = PAST_CACHE(a);
  *second = PAST_CACHE(b);
  *third = PAST_CACHE(c);
  *first_again = PAST_CACHE(a);
  *second_again = PAST_CACHE(b);
  *third_again = PAST_CACHE(c);
  *first_end = PAST_CACHE(a + BLOCKS(width, height));
  *second_end = PAST_CACHE(b + BLOCKS(width, height));
  *third_end = PAST_CACHE(c + BLOCKS(width, height));
}

/** how a block is copied out of the pictures before: to where, how far in, how many rows before and after its edge */
typedef struct {
  int to;
  int across;
  int rows;
  int rows_after;
  int apart;
  int from;
  int from_next;
} copying;

/** the copies a block of 16 by 16 is made of, four at most, for its light and for its colours */
typedef struct {
  int brought;
  int unknown;
  int light_at[4];
  int colour_at[4];
  int light_way[4];
  int colour_way[4];
  copying light[4];
  copying colour[4];
  int unknown_after;
  int count;
  int rest[4];
} block;

/** what the movie's pictures are made with, as far as this reaches it */
typedef struct {
  int unknown[356];
  block blocks[2];
  int turn;
  int between[2];
  int made;
} maker;

/** a picture made before */
typedef struct {
  int at;
  int unknown[3];
  int across;
} picture;

extern const int ways_003A1980[8], both_ways_003A19A0[8];

/** 0x003343F8: one copy a block is made of, from a picture before, moved by halves of a dot */
void add_copy_003343F8(maker *of, picture *from, int line, int to, int down, int rows, int x, int y, int move_x, int move_y,
                       int by_two, int adding) {
  int made = of->made;
  int count = of->blocks[of->turn].count;
  copying *light = &of->blocks[of->turn].light[count];
  copying *colour = &of->blocks[of->turn].colour[count];
  int at_x, at_y, block_x, block_y, in_y, half_x, half_y, which, brought, way, first, at, apart, copies;
  block *now;

  at_x = (move_x >> 1) + x;
  if (by_two) at_y = ((move_y >> 1) << 1) + y + (down + line);
  else at_y = (move_y >> 1) + y + (down + line);
  block_x = at_x >> 4;
  block_y = at_y >> 4;
  which = block_x * from->across + block_y;
  light->across = at_x - (block_x << 4);
  light->to = made + ((to + down) << 5);
  in_y = at_y - (block_y << 4);
  half_x = move_x & 1;
  half_y = move_y & 1;
  if (half_y) {
    if (in_y + (rows << by_two) < 16) {
      light->rows = rows;
      light->rows_after = 0;
    } else {
      light->rows = (16 >> by_two) - (in_y >> by_two) - 1;
      light->rows_after = rows - light->rows;
    }
  } else {
    if (in_y + (rows << by_two) < 17) {
      light->rows = rows;
      light->rows_after = 0;
    } else {
      light->rows = (16 >> by_two) - (in_y >> by_two);
      light->rows_after = rows - light->rows;
    }
  }
  brought = of->blocks[of->turn].brought + count * 1536;
  light->apart = 16 << by_two;
  light->from = brought + (in_y << 4);
  light->from_next = brought + ((in_y << 4) + 768);
  way = (adding << 2) | (half_x << 1) | half_y;

  move_x /= 2;
  move_y /= 2;
  x >>= 1;
  y >>= 1;
  down >>= 1;
  rows >>= 1;
  at_x = (move_x >> 1) + x;
  if (by_two) at_y = ((move_y >> 1) << 1) + y + (down + line);
  else at_y = (move_y >> 1) + y + (down + line);
  colour->across = at_x - ((at_x >> 3) << 3);
  colour->to = made + (((to + down) << 4) + 512);
  in_y = at_y - ((at_y >> 3) << 3);
  half_x = move_x & 1;
  half_y = move_y & 1;
  if (half_y) {
    if (in_y + (rows << by_two) < 8) {
      colour->rows = rows;
      colour->rows_after = 0;
    } else {
      colour->rows = (8 >> by_two) - (in_y >> by_two) - 1;
      colour->rows_after = rows - colour->rows;
    }
  } else {
    if (in_y + (rows << by_two) < 9) {
      colour->rows = rows;
      colour->rows_after = 0;
    } else {
      colour->rows = (8 >> by_two) - (in_y >> by_two);
      colour->rows_after = rows - colour->rows;
    }
  }
  colour->apart = 8 << by_two;
  first = brought + (((at_x >> 3) - block_x) * 2 + ((at_y >> 3) - block_y)) * 384;
  now = &of->blocks[of->turn];
  apart = from->across;
  now->light_way[count] = ways_003A1980[way];
  at = from->at;
  colour->from = first + ((in_y << 3) + 256);
  colour->from_next = first + ((in_y << 3) + 1024);
  copies = now->count;
  way = both_ways_003A19A0[(adding << 2) | (half_x << 1) | half_y];
  now->light_at[count] = at + which * 384;
  now->colour_way[count] = way;
  now->colour_at[count] = at + (which + apart) * 384;
  now->count = copies + 1;
}
