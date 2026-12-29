// The twin of a function of The Sims's boot program, SLUS_205.73, that switching on and the logos run as the program
// starts: it puts an object in the tree kept by the numbers of their texts, and sets four places. It's named by its
// address in the comment above it, with what it reaches where the console keeps it, as
// games/the-sims/c/proof/addresses/logos-places-00154ED8.json names it.

typedef unsigned int u32;
typedef unsigned short u16;

/** an object kept in a tree by the CRC-32 of its text, as logos-helped.c lays it out */
typedef struct node {
  u32 at_0;
  const char *text;
  u32 key;
  u16 at_12, at_14;
  struct node *at_16;
} node;

/** three floats */
typedef struct { float x, y, z; } place;

// what this reaches by its address, named by where the original has it
extern node object_004E09B0, object_004E09F0;
extern const char code_00154FB8[], text_003AC760[];
extern node *kept_003CFC08;
extern place place_0035EDC8, place_0035EDD8, place_0035EDE8, place_0035EDF8;

// the twin in logos-helped.c that this calls
node *start_003187B8(node *object, u32 first, u16 half, const char *text, node *other);

/** 0x00154ED8: as the program starts, the object at 0x004E09B0 put in the tree under the one at 0x004E09F0, and four
 *  places set */
void start_00154ED8(int starting, int order) {
  if (order == 0xFFFF && starting) {
    kept_003CFC08 = start_003187B8(&object_004E09B0, (u32)code_00154FB8, 0, text_003AC760, &object_004E09F0);
    place_0035EDC8.x = 2.0f;
    place_0035EDC8.y = 1.6f;
    place_0035EDC8.z = 0.0f;
    place_0035EDD8.x = 1.6f;
    place_0035EDD8.y = 0.0f;
    place_0035EDD8.z = 0.0f;
    place_0035EDE8.x = 0.65f;
    place_0035EDE8.y = 0.65f;
    place_0035EDE8.z = 2.0f;
    place_0035EDF8.x = 0.8f;
    place_0035EDF8.y = 1.8f;
    place_0035EDF8.z = 0.65f;
  }
}
