// Twins of the functions of The Sims's boot program, SLUS_205.73, that switching on and the logos run from 0x002EFB20
// to 0x0030EF28 and that call another, already made: what's added to a list of commands, objects started, and small
// steps on them. Each is named by its address in the comment above it, with what it reaches where the console keeps it,
// as games/the-sims/c/proof/addresses/logos-packets.json names it.

typedef unsigned int u32;
typedef unsigned long long u64;

/** a list of commands being filled in: where its next word goes, and the first word of the last command if its length
 *  isn't known yet, or 0 */
typedef struct { u32 at_0; u32 *next; u32 *open; u32 at_12; u32 at_16; } commands;

/** three words that are copied together */
typedef struct { u32 first, second, third; } three;

/** an object of two sets of three words, a tree and more sets of three */
typedef struct {
  three at_0, at_12;
  u32 at_24, at_28;
  three tree;
  three at_44[2], at_68[2];
} holder;

/** what a shape is drawn with, and what goes with it, as far as 0x002FCD80 reaches it */
typedef struct {
  u32 material[35];
  u32 table;
  u32 at_144, at_148, at_152;
  u32 at_156[2], at_164[2];
} shape;

/** a row of a shape's packet */
typedef struct { u32 words[4]; } row;

/** a shape's packet, as far as these reach it */
typedef struct { u32 at_0[36]; row *rows; } packet;

/** an object that goes back to one of the values it has kept, as far as 0x00300740 reaches it */
typedef struct {
  u32 at_0[8];
  u32 now;
  u32 kept[10];
  int many;
  u32 at_80[4];
  u32 at_end;
} steps;

/** an object with a run of words and how many there are */
typedef struct { u32 *start; u32 at_4, at_8; int many; } run;

// tables and lists that objects are given, which no twin rewrites yet, each named by where the original has it
extern const u32 list_0039F8C0[], list_003A01A0[], list_003A04B0[], list_003A0520[], list_003A05B0[];
extern const u32 table_003CA000[], table_003CA4F8[];
extern u32 object_003A1070[], object_003A10E0[];

// twins in the version's other files that these call
void *copy_002C72F8(void *to, const void *from, u32 size);
void fill_up_002EFA78(commands *object);
u32 *start_material_002F14E8(shape *object);
void add_list_002F1A88(u32 *object, const u32 *list);
void start_settings_002F1AE8(u32 *object);
void write_past_cache_002FDC50(const packet *object, const row *at);
u32 *ready_00305A68(u32 *object);
u32 *ready_00309230(u32 *object);
void clear_three_0030E778(int step, int which);
void nothing_0030F170(void);
u32 *start_003189A0(u32 *object);
void table_0031AD10(u32 *object);
u32 *start_tree_00320E90(void *tree);
int inner_first_00332810(u32 *object);
void *fill_0034330C(void *start, int byte, u32 count);

/** 0x002EFB20: a list's last command ended and another put after it: its kind and its length in one word, and the word
 *  that goes with it, and where it starts given back. One with a length of 0 has it filled in later */
u32 *add_command_002EFB20(commands *object, int kind, u32 with, u32 length) {
  u32 *at;
  fill_up_002EFA78(object);
  at = object->next;
  if (length) object->open = 0;
  else object->open = at;
  *object->next++ = kind << 28 | length;
  *object->next++ = with;
  return at;
}

/** 0x002EFBA0: bytes copied to the end of a list of commands, which then goes on after their last whole word, and where
 *  they went given back */
u32 *add_bytes_002EFBA0(commands *object, const void *from, u32 size) {
  u32 *at = object->next;
  copy_002C72F8(at, from, size);
  object->next += size / 4;
  return at;
}

/** 0x002EFC18: a list's word at 16 cleared and its last command ended */
void end_002EFC18(commands *object) {
  object->at_16 = 0;
  fill_up_002EFA78(object);
}

/** 0x002F0038: an object started, with three objects inside it, and given back */
u32 *start_002F0038(u32 *object) {
  object[4] = 0;
  object[3] = 0;
  table_0031AD10(object + 5);
  table_0031AD10(object + 7);
  object[9] = 0;
  object[8] = 0;
  start_003189A0(object + 10);
  object[6] = 0;
  object[2] = 0;
  object[1] = 0;
  object[0] = 0;
  return object;
}

/** 0x002F18B0: an object started, with its first 256 words cleared and three trees with nothing in them, and given
 *  back */
u32 *start_002F18B0(u32 *object) {
  start_tree_00320E90(object + 321);
  start_tree_00320E90(object + 324);
  start_tree_00320E90(object + 327);
  fill_0034330C(object, 0, 1024);
  object[320] = 0;
  object[330] = 0;
  object[331] = 0;
  return object;
}

/** 0x002F1968: an object's settings put in their places and five lists added to it, its word at 1324 set to 1, and 1 */
int fill_in_002F1968(u32 *object) {
  start_settings_002F1AE8(object);
  add_list_002F1A88(object, list_0039F8C0);
  add_list_002F1A88(object, list_003A04B0);
  add_list_002F1A88(object, list_003A0520);
  add_list_002F1A88(object, list_003A01A0);
  add_list_002F1A88(object, list_003A05B0);
  object[331] = 1;
  return 1;
}

/** 0x002FCD80: what a shape is drawn with started, with its table and the seven words after it cleared, and given
 *  back */
shape *start_shape_002FCD80(shape *object) {
  int i;
  start_material_002F14E8(object);
  object->at_152 = 0;
  object->at_148 = 0;
  object->table = (u32)table_003CA000;
  object->at_144 = 0;
  for (i = 0; i < 2; i++) {
    object->at_164[i] = 0;
    object->at_156[i] = 0;
  }
  return object;
}

/** 0x002FDBF0: the first eight bytes of a row of a shape's packet set, and the row written past the cache */
void set_row_002FDBF0(packet *object, const u64 *from, int which) {
  row *at = &object->rows[which];
  *(u64 *)at = *from;
  write_past_cache_002FDC50(object, at);
}

/** 0x002FDC20: the last word of a row of a shape's packet set, and the row written past the cache */
void set_last_002FDC20(packet *object, u32 value, int which) {
  row *at = &object->rows[which];
  at->words[3] = value;
  write_past_cache_002FDC50(object, at);
}

/** 0x00300740: an object's value put back to the last it kept, which it keeps no longer, or its word at 96 set to 1 when
 *  it keeps none */
void go_back_00300740(steps *object) {
  if (object->many) {
    object->many--;
    object->now = object->kept[object->many];
  } else object->at_end = 1;
  nothing_0030F170();
}

/** 0x00304EE0: whether 0x00332810 gives anything but 0 for the object 16 bytes into another */
int is_any_00304EE0(u32 *object) { return inner_first_00332810(object + 4) != 0; }

/** 0x00305D40: the object at 0x003A1070 made ready in one step that isn't 0, or given another table in the step that is,
 *  for everything */
void start_00305D40(int step, int which) {
  if (which != 0xFFFF) return;
  if (step) ready_00305A68(object_003A1070);
  else object_003A1070[0] = (u32)table_003CA4F8;
}

/** 0x00309030: an object started, with all it holds cleared but its tree, which has nothing in it, and given back */
holder *start_00309030(holder *object) {
  three none;
  int i;
  none.third = 0;
  none.second = 0;
  none.first = 0;
  object->at_12 = none;
  object->at_0 = object->at_12;
  start_tree_00320E90(&object->tree);
  object->at_28 = 0;
  object->at_24 = 0;
  for (i = 0; i < 2; i++) {
    object->at_44[i].second = 0;
    object->at_44[i].third = 0;
    object->at_44[i].first = 0;
    object->at_68[i].second = 0;
    object->at_68[i].third = 0;
    object->at_68[i].first = 0;
  }
  return object;
}

/** 0x00309700: the object at 0x003A10E0 made ready, in one step that isn't 0, for everything */
void start_00309700(int step, int which) {
  if (which != 0xFFFF || step == 0) return;
  ready_00309230(object_003A10E0);
}

/** 0x0030E7A8: the three words 0x0030E778 clears, cleared */
void clear_three_0030E7A8(void) { clear_three_0030E778(1, 0xFFFF); }

/** 0x0030EF28: an object's run of words cleared */
void clear_run_0030EF28(run *object) { fill_0034330C(object->start, 0, object->many * 4); }
