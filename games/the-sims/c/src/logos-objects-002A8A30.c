// Twins of seven functions of The Sims's boot program, SLUS_205.73, that switching on and the logos run from 0x002A8A30
// to 0x002CDCB0 and that call another, already made: three objects started, what goes with a text found in two kinds of
// list, an object put last in a list, and a controller's answer read. Each is named by its address in the comment above
// it, with what it reaches where the console keeps it, as games/the-sims/c/proof/addresses/logos-objects-002A8A30.json
// names it.

typedef unsigned char u8;
typedef unsigned int u32;

/** what 0x002B2598 starts, as logos-kept-002B2598.c lays it out */
typedef struct { const u32 *table; u32 inside; u32 at_8, at_12, at_16; } holder;

/** two objects that start as that one does, and have more of their own */
typedef struct { holder first; u32 at_20, at_24, at_28; } longer;
typedef struct { holder first; u32 at_20, at_24; } long_one;

/** a text and what goes with it, and a list of them in the order of their texts, with how many there are */
typedef struct { const char *text; u32 with[4]; } named;
typedef struct { u32 at_0; int many; named all[1]; } names;

/** an object with such a list */
typedef struct { u32 words[5]; const names *list; } owner;

/** things of one size in a row, with a list of their texts, how many there are and the size, where 0 is 1 */
typedef struct { u32 at_0; const char *things; const char *const *texts; int many; int size; } row;

/** an object in a list, with its name and those on each side of it */
typedef struct entry {
  u32 before[9];
  u32 name[6];
  struct entry *back, *next;
} entry;

/** the first and the last of a list, and what has one, with a list of names after it */
typedef struct { entry *first, *last; } chain;
typedef struct { u32 before[9]; chain entries; u32 at_44; u32 names; } keeper;

/** a controller: its flags, its buttons, where its sticks rest, and whether it's there and has just been read */
typedef struct {
  u32 at_0;
  int flags;
  u32 buttons[2782];
  struct { int across, down; } rests[2], last[2];
  int still[2];
  int there;
  int fresh;
} controller;

/** three words, and the object 0x00309030 starts, as logos-packets.c lays it out */
typedef struct { void *first; u32 second, third; } three;
typedef struct { three at_0, at_12; u32 at_24, at_28; three tree; three at_44[2], at_68[2]; } sets;

/** an object with that one in it, which each of its sets is told of */
typedef struct {
  const u32 *table;
  u32 at_4, at_8, at_12, at_16;
  int at_20;
  u32 at_24, at_28, at_32, at_36;
  sets inside;
} pictured;

// tables the objects are given as they're made, which no twin rewrites
extern const u32 table_003C3A60[], table_003C3AF0[], table_003C5F40[];

// twins in the version's other files that these call
int find_002A9510(const owner *object, int first, int last, const char *text);
int find_002A9648(int first, int last, const char *text, const char *const *list);
holder *start_002B2598(holder *object);
const char *found_002B3698(const keeper *object, const void *name);
void keep_stick_002B9958(controller *object, int which, int across, int down);
float tilt_002B9A38(void *unused, int at, int rest);
void keep_002D9DD0(u32 *all, int none_up);
void tell_002D9F68(u32 *all, u32 now);
void move_stick_002DA180(u32 *all, int stick, int which, float number);
void clear_now_002DA6C0(controller *all);
sets *start_00309030(sets *object);

/** 0x002A8A30: an object started as 0x002B2598 starts one, with a table of its own and three more words cleared, and
 *  given back */
longer *start_002A8A30(longer *object) {
  start_002B2598(&object->first);
  object->first.table = table_003C3A60;
  object->at_20 = object->at_24 = object->at_28 = 0;
  return object;
}

/** 0x002A93A8: an object started as 0x002B2598 starts one, with a table of its own and two more words cleared, and given
 *  back */
long_one *start_002A93A8(long_one *object) {
  start_002B2598(&object->first);
  object->first.table = table_003C3AF0;
  object->at_20 = 0;
  object->at_24 = 0;
  return object;
}

/** 0x002A95E0: a text and what goes with it, found in an object's list, or nothing when it isn't there */
const named *found_002A95E0(const owner *object, const char *text) {
  const named *found = 0;
  int place = find_002A9510(object, 0, object->list->many - 1, text);
  if (place >= 0) found = &object->list->all[place];
  return found;
}

/** 0x002A9718: the thing in a row that goes with a text, or nothing when there's no row, no list of texts or no such
 *  text in it */
const char *found_002A9718(void *unused, const row *all, const char *text) {
  const char *found = 0;
  if (all && all->texts) {
    int size = all->size ? all->size : 1;
    int place = find_002A9648(0, all->many - 1, text, all->texts);
    if (place >= 0) found = all->things + place * size;
  }
  return found;
}

/** 0x002B2E80: an object put last in the list of another, and what goes with its name there given back */
const char *add_002B2E80(keeper *object, entry *one) {
  chain *list = &object->entries;
  one->back = list->last;
  if (list->last) list->last->next = one;
  else object->entries.first = one;
  one->next = 0;
  list->last = one;
  return found_002B3698(object, one->name);
}

/** 0x002B97D8: a controller's answer read: what its buttons did starts again if the last answer was taken, and then its
 *  buttons and both sticks are told what it says, with down as less than 0. One that isn't there has them cleared */
void read_002B97D8(controller *object, const u8 *answer) {
  if (object->fresh) {
    keep_002D9DD0(object->buttons, (object->flags >> 1) & 1);
    object->fresh = 0;
  }
  if (object->there) {
    u32 *buttons = object->buttons;
    tell_002D9F68(buttons, ((answer[2] << 8) | answer[3]) ^ 0xFFFF);
    move_stick_002DA180(buttons, 0, 0, tilt_002B9A38(object, answer[6], object->rests[0].across));
    move_stick_002DA180(buttons, 0, 1, -tilt_002B9A38(object, answer[7], object->rests[0].down));
    keep_stick_002B9958(object, 0, answer[6], answer[7]);
    move_stick_002DA180(buttons, 1, 0, tilt_002B9A38(object, answer[4], object->rests[1].across));
    move_stick_002DA180(buttons, 1, 1, -tilt_002B9A38(object, answer[5], object->rests[1].down));
    keep_stick_002B9958(object, 1, answer[4], answer[5]);
  } else {
    clear_now_002DA6C0(object);
  }
}

/** 0x002CDCB0: an object started, with its table, 15 in one word and the others cleared, the one inside it started too
 *  and told of it in four places, and given back */
pictured *start_002CDCB0(pictured *object) {
  int i;
  object->table = table_003C5F40;
  start_00309030(&object->inside);
  object->at_4 = 0;
  object->at_20 = 15;
  object->at_28 = 0;
  object->at_32 = 0;
  object->at_8 = 0;
  object->at_12 = 0;
  object->at_36 = 0;
  object->at_16 = 0;
  object->at_24 = 0;
  for (i = 0; i < 2; i++) {
    object->inside.at_44[i].first = object;
    object->inside.at_68[i].first = object;
  }
  return object;
}
