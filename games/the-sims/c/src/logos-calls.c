// Twins of the functions of The Sims's boot program, SLUS_205.73, that switching on and the logos run from 0x001FBE28
// to 0x002A9648 and that call another, already made: objects started, steps of its start-up, and names looked for in a
// list by halves. Each is named by its address in the comment above it, with what it reaches where the console keeps
// it, as games/the-sims/c/proof/addresses/logos-calls.json names it.

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;

/** a run of things, which its words at 4, 8 and 20 multiplied say the length of, and where what holds it is */
typedef struct { u32 at_0; int across; int down; u8 **start; u32 at_16; int size; } run;

/** a text and what goes with it, in a list kept in the order of its texts */
typedef struct { u32 at_0, at_4; const char *text; u32 at_12, at_16; } named;

/** an object with such a list */
typedef struct { u32 words[5]; const named *list; } names;

/** the object 0x002A1168 makes ready */
typedef struct {
  float at_0, at_4;
  int at_8;
  u32 at_12[16];
  u32 at_76[2][2];
  int at_92, at_96;
  u32 at_100[16];
  u32 at_164[2][2];
  int at_180[16];
  int at_244[2];
  int at_252;
  const u32 *table;
} view;

extern u32 object_003D01D8[];
extern const u32 table_003C3050[];

// twins in the version's other files that these call
u32 *itself_001FB630(u32 *object);
void clear_first_002075E0(u16 **object);
void clear_first_byte_00207F60(u8 **object);
void fill_widths_00215418(int step, int which);
int length_0026A0F0(const u16 *text);
int inner_at_4_00273560(int **object);
void inside_002998B8(float *object);
void ten_nothing_002A39E8(int step, int which);
void *fill_0034330C(void *start, int byte, u32 count);
int compare_texts_003446BC(const char *one, const char *other);
int length_00344914(const char *text);

/** 0x001FBE28: the object at 0x003D01D8 started, in one step that isn't 0, for everything */
void start_001FBE28(int step, int which) {
  if (which != 0xFFFF || step == 0) return;
  itself_001FB630(object_003D01D8);
}

/** 0x00207588: a text of 16 bits a letter with nothing in it yet, in the room it's given, and the object given back */
u32 *start_text_00207588(u32 *object, u32 room, u32 size) {
  object[0] = room;
  object[1] = size;
  clear_first_002075E0((u16 **)object);
  return object;
}

/** 0x002075C0: how many letters of 16 bits the text an object's first word points to has */
int length_of_002075C0(const u16 **object) { return length_0026A0F0(*object); }

/** 0x00207F08: a text with nothing in it yet, in the room it's given, and the object given back */
u32 *start_text_00207F08(u32 *object, u32 room, u32 size) {
  object[0] = room;
  object[1] = size;
  clear_first_byte_00207F60((u8 **)object);
  return object;
}

/** 0x00207F40: how many letters the text an object's first word points to has */
int length_of_00207F40(const char **object) { return length_00344914(*object); }

/** 0x00215728: the start-up's first step for everything, of 0x00215418 */
void first_step_00215728(void) { fill_widths_00215418(1, 0xFFFF); }

/** 0x0024BAA0: every byte of a run filled with one, when it has any across and down */
void fill_run_0024BAA0(const run *all, signed char byte) {
  if (all->down <= 0 || all->across <= 0) return;
  fill_0034330C(*all->start, byte, all->down * all->across * all->size);
}

/** 0x002608C8: an object's 68 bytes cleared, and the object given back */
u32 *clear_002608C8(u32 *object) {
  fill_0034330C(object, 0, 68);
  return object;
}

/** 0x0026F0E8: the first word of what an object's first word points to, or 0 when the one at 4 is 0 */
int inner_first_0026F0E8(int **object) {
  if (inner_at_4_00273560(object)) return object[0][0];
  return 0;
}

/** 0x002999D0: a box's four shares at 96 set, and its corners worked out again */
void set_shares_002999D0(float *object, const float *shares) {
  float *to = object + 24;
  to[0] = shares[0];
  to[1] = shares[1];
  to[2] = shares[2];
  to[3] = shares[3];
  inside_002998B8(object);
}

/** 0x0029CE08: an object started, with nothing in it and the six bytes at 144 set, and given back */
u32 *start_0029CE08(u32 *object) {
  u8 *bytes = (u8 *)object;
  object[0] = 0;
  object[1] = 0;
  fill_0034330C(bytes + 144, 255, 6);
  bytes[145] = 1;
  bytes[144] = 0;
  object[14] = 0;
  object[31] = 0;
  bytes[62] = 0;
  bytes[130] = 0;
  return object;
}

/** 0x002A1168: an object started, with the two floats and the number it's given, and given back */
view *start_002A1168(view *object, float at_0, float at_4, int at_252) {
  int i, j, k;
  object->table = table_003C3050;
  object->at_0 = at_0;
  object->at_4 = at_4;
  object->at_8 = -1;
  object->at_252 = at_252;
  fill_0034330C(object->at_12, 0, sizeof object->at_12);
  fill_0034330C(object->at_100, 0, sizeof object->at_100);
  for (i = 0; i < 2; i++) {
    int pair = i;
    object->at_244[pair] = -1;
    for (j = 0; j < 2; j++) {
      object->at_164[pair][j] = 0;
      object->at_76[pair][j] = 0;
    }
  }
  for (k = 0; k < 16; k++) object->at_180[k] = -1;
  object->at_96 = object->at_92 = -1;
  return object;
}

/** 0x002A3B68: the start-up's first step for everything, of 0x002A39E8 */
void first_step_002A3B68(void) { ten_nothing_002A39E8(1, 0xFFFF); }

// the text at a place in an object's list
#define TEXT_AT(object, place) ({ const named *at = (object)->list; at += (place); at->text; })

/** 0x002A9510: the place of a text in an object's list, between two places, looked for by halves, or -1 */
int find_002A9510(const names *object, int first, int last, const char *text) {
  // how far apart the two places are, and then the two texts
  int apart = last - first, middle;
  if (apart < 0) return -1;
  if (apart == 0) return compare_texts_003446BC(text, TEXT_AT(object, first)) == 0 ? first : -1;
  middle = first + apart / 2;
  apart = compare_texts_003446BC(text, TEXT_AT(object, middle));
  if (apart == 0) return middle;
  if (apart > 0) return find_002A9510(object, middle + 1, last, text);
  return find_002A9510(object, first, middle - 1, text);
}

/** 0x002A9648: the place of a text in a list of them, between two places, looked for by halves, or -1 */
int find_002A9648(int first, int last, const char *text, const char *const *list) {
  int apart = last - first, middle, order;
  if (apart < 0) return -1;
  if (apart == 0) return compare_texts_003446BC(text, list[first]) == 0 ? first : -1;
  middle = first + apart / 2;
  order = compare_texts_003446BC(text, list[middle]);
  if (order == 0) return middle;
  if (order > 0) return find_002A9648(middle + 1, last, text, list);
  return find_002A9648(first, middle - 1, text, list);
}
