// Twins of functions of The Sims's boot program, SLUS_205.73, that switching on and the logos run from 0x00296208 to
// 0x002A22F0 and that call the functions of an object's own: something played taken up and left, and boxes with others
// in them, moved, marked and asked about together. Each is named by its address in the comment above it.

#include "ps2.h"

typedef unsigned int u32;
typedef unsigned char u8;

// The original's assembler made the loop of 0x002A0A00 seven instructions long, with one that does nothing. The one
// `match` runs is GNU's, which leaves a loop with a call in it as it is, so this puts the same one in there. A
// Dreamport's own build has none.
#ifdef MATCHING
#define AS_LONG(value) asm("nop" : : "r"(value))
#else
#define AS_LONG(value)
#endif

/** one of the functions of an object's own, in the table the object names: how far on from the object the part it's of
 *  starts, and where it is */
typedef struct { short move, unused; void *code; } own;
#define OWN(object, table, n, gives) ((gives (*)(void *))(table)[n].code)((char *)(object) + (table)[n].move)
#define OWN_GIVEN(object, table, n, gives, takes, given) ((gives (*)(void *, takes))(table)[n].code)((char *)(object) + (table)[n].move, given)

typedef struct { float x, y, z; } triple;

/** something that can be played: where its next part is kept and whether there's one */
typedef struct { int before[11], first; int between; u8 more; } piece;
/** what plays it */
typedef struct { own *table; } playing;
/** what is known of how it's kept: how much there is of it at a time, and what tells how many times */
typedef struct { int before[3], bytes, between, *times; } kept;
typedef struct { kept *kept; playing *playing; int on; struct { int before[2], many; } *of; int first, stopped, at_24, held; } player;

/** 0x00296208: a piece taken up to be played, unless another is on or it's held; 1 when it was */
int take_up_00296208(player *object, piece *of) {
  if (object->held || object->on) return 0;
  object->of = (void *)of;
  object->at_24 = 0;
  if (of->more) object->first = of->first;
  object->on = 1;
  return 1;
}

/** 0x00296330: what is on stopped and left, with what plays it done with; 0 when there's nothing */
int leave_00296330(player *object) {
  if (!object->of) return 0;
  if (object->stopped) object->stopped = 0;
  if (object->playing) {
    OWN(object->playing, object->playing->table, 10, int);
    OWN(object->playing, object->playing->table, 3, int);
    object->playing = 0;
  }
  object->of = 0;
  object->at_24 = 0;
  object->on = 0;
  return 1;
}

/** 0x002963B8: whether what plays it has room for it all, in kilobytes; 1 when nothing plays it */
int room_002963B8(player *object) {
  playing *by = object->playing;
  if (by) {
    kept *how = object->kept;
    int all = object->of->many * how->bytes;
    all = all / 1024 * *how->times;
    return OWN_GIVEN(by, by->table, 12, int, int, all / 1024);
  } else {
    return 1;
  }
}

/** a box, and the list of those in it: its marks at 16, how wide and high it is at 24, where it is at 36 and its own
 *  functions at 56, with the gap between those in it at 160 and where they end at 164 */
typedef struct box box;
typedef struct within { box *box; struct within *before, *next; } within;
struct box {
  within *first;
  int at_4[3];
  u32 marks;
  int at_20;
  float wide, at_28, high;
  triple place;
  int at_48[2];
  own *table;
  int at_60[25];
  float gap;
  triple end;
};

/** 0x002A0288: the boxes in one put side by side from its left, the gap between them, and where they end kept */
void side_by_side_002A0288(box *object) {
  within *each = object->first;
  float wide = 0.0f, at = ee_sub(object->place.x, object->gap);
  while (each) {
    triple place;
    box *one = each->box;
    OWN_GIVEN(one, one->table, 4, int, triple *, (place.x = ee_add(ee_add(at, wide), object->gap), place.y = 0.0f, place.z = object->place.z, &place));
    at = *OWN(one, one->table, 11, float *);
    each = each->next;
    wide = one->wide;
  }
  object->end.x = ee_add(ee_add(at, wide), object->gap);
  object->end.z = ee_add(object->place.z, ee_mul(object->high, 0.5f));
}

/** 0x002A0998: each box in one that's marked 2 given something */
void give_each_002A0998(box *object, void *what) {
  within *each;
  for (each = object->first; each; each = each->next) {
    box *one = each->box;
    if ((int)one->marks >> 1 & 1) OWN_GIVEN(one, one->table, 3, void, void *, what);
  }
}

/** 0x002A0A00: a mark put on a box and on all in it, or taken off */
void mark_002A0A00(box *object, u32 mark, int on) {
  within *each;
  OWN(object, object->table, 8, void);
  if (on) object->marks |= mark;
  else object->marks &= ~mark;
  each = object->first;
  while (each) {
    mark_002A0A00(each->box, mark, on);
    each = each->next;
    AS_LONG(each);
  }
}

/** 0x002A0AD0: a box moved, and each in it by as much */
void move_002A0AD0(box *object, triple *to) {
  triple *place = &object->place;
  triple was, there, by, given;
  within *each;
  was.x = object->place.x;
  was.y = place->y;
  was.z = place->z;
  given = *to; // all of it first, as it may lie over the place itself
  object->place = given;
  for (each = object->first; each; each = each->next) {
    box *one = each->box;
    triple *its = &one->place;
    by.x = ee_sub(its->x, was.x);
    by.y = ee_sub(its->y, was.y);
    by.z = ee_sub(its->z, was.z);
    there.x = ee_add(object->place.x, by.x);
    there.y = ee_add(place->y, by.y);
    there.z = ee_add(place->z, by.z);
    OWN_GIVEN(one, one->table, 4, int, triple *, &there);
  }
}

/** 0x002A0C50: a box told of each in it, in turn */
void tell_each_002A0C50(box *object) {
  within *each = object->first;
  while (each) {
    box *one = each->box;
    OWN_GIVEN(object, object->table, 13, void, box *, (each = each->next, one));
  }
}

/** 0x002A0D08: a box told of each in it that's marked 32, with that mark taken off, and its own mark 64 taken off */
void tell_marked_002A0D08(box *object) {
  within *each, *next;
  for (each = object->first; each; each = next) {
    box *one = each->box;
    next = each->next;
    if (one->marks & 32) {
      one->marks &= ~32u;
      OWN_GIVEN(object, object->table, 13, void, box *, one);
    }
  }
  object->marks &= ~64u;
}

/** 0x002A22F0: a box given how wide and high it is, and told so */
void size_002A22F0(box *object, float *size) {
  object->wide = size[0];
  object->high = size[1];
  OWN(object, object->table, 17, void);
}
