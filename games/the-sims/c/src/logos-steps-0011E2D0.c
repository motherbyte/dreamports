// Twins of two functions of The Sims's boot program, SLUS_205.73, that switching on and the logos run to start things:
// a step its start takes once, and an object with a text in it. Each is named by its address in the comment above it,
// with what it reaches where the console keeps it, as
// games/the-sims/c/proof/addresses/logos-steps-0011E2D0.json names it.

typedef unsigned short u16;
typedef unsigned int u32;

/** the object 0x0012D0E0 starts, with room for a text of its own */
typedef struct {
  u32 at_0, at_4, at_8;
  u32 text[2];
  u16 room[1024];
  u32 at_2068[6];
  u32 at_2092;
  u32 at_2096[20];
  const u32 *table;
} speaker;

// what these reach by its address, named by where the original has it
extern const u32 table_003AAA70[];

// twins in the version's other files that these call
void start_members_0011DEF0(int step, int which);
u32 *start_text_00207588(u32 *object, u32 room, u32 size);

/** 0x0011E2D0: the first step for everything of what 0x0011DEF0 starts */
void first_step_0011E2D0(void) { start_members_0011DEF0(1, 0xFFFF); }

/** 0x0012D0E0: an object started, with nothing in its text yet, and given back */
speaker *start_0012D0E0(speaker *object) {
  object->table = table_003AAA70;
  start_text_00207588(object->text, (u32)object->room, 1024);
  object->at_0 = 0;
  object->at_2092 = 0;
  return object;
}
