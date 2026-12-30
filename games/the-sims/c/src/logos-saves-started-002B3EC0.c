// A twin of a function of The Sims's boot program, SLUS_205.73, that switching on and the logos run and that calls
// another, already made: what keeps the saves on a memory card, started. It's named by its address in the comment above
// it, with what it reaches where the console keeps it, as
// games/the-sims/c/proof/addresses/logos-saves-started-002B3EC0.json names it. The original reaches one value by its
// distance from the console's global pointer, so this file is built the way
// games/the-sims/proof/stretches/002B3EC0.json says.

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;

/** a save, one of the eleven kept, with what the console's browser reads of it as logos-saves-002B40F0.c lays it out */
typedef struct {
  int number;
  u32 at_4, at_8;
  u32 given[6];
  struct { char mark[4]; u16 at_4, line_break; u8 rest[956]; } shown;
} save;

/** the saves, and what goes with them */
typedef struct {
  const u32 *table;
  u32 at_4;
  u8 at_8;
  u32 unknown[3];
  save saves[11];
  int chosen;
  u32 at_11028;
} saves;

// a table the object is given as it's made, which no twin rewrites, and where the saves are
extern const u32 table_003C4680[];
extern saves *saves_003D0418;

// a twin in another of the version's files that this calls
void *fill_0034330C(void *start, int byte, u32 count);

/** 0x002B3EC0: the eleven saves started, each with its number and nothing else in it, none of them chosen, and given
 *  back */
saves *start_saves_002B3EC0(saves *object) {
  int i;
  object->table = table_003C4680;
  saves_003D0418 = object;
  object->at_4 = 0;
  object->at_11028 = 0;
  object->at_8 = 0;
  for (i = 0; i < 11; i++) {
    object->saves[i].number = i;
    object->saves[i].at_4 = 0;
    object->saves[i].at_8 = 0;
    fill_0034330C(object->saves[i].given, 0, sizeof object->saves[i].given);
    fill_0034330C(&object->saves[i].shown, 0, sizeof object->saves[i].shown);
    object->saves[i].shown.line_break = 32;
  }
  object->chosen = -1;
  return object;
}
