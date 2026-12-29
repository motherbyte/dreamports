// Twins of four functions of The Sims's boot program, SLUS_205.73, that switching on and the logos run from 0x002FD748
// to 0x00309730 and that call another, already made: how a shape's picture and what's behind it are mixed, a grid made
// from two others, and two objects made ready as the program starts. Each is named by its address in the comment above
// it.

typedef unsigned char u8;
typedef unsigned int u32;
typedef unsigned long long u64;

/** what a shape keeps for each of its layers, as far as 0x002FD748 reaches it: how the colours that go in the graphics
 *  chip's sum are chosen, the number that goes with them, and how the picture and the shape's own colour are mixed */
typedef struct { u32 at_0[4]; u8 first, less, times, plus, fixed, mixed; } layer;

/** a shape's packet, as far as 0x002FD748 reaches it, with room for five layers before the rows 0x002FDBF0 fills */
typedef struct { u32 at_0[4]; layer layers[5]; } packet;

/** what a shape is drawn with, as far as 0x002FD748 reaches it: two of the graphics chip's words, the one that says
 *  where the picture is and the one that says how it's mixed with what's behind it */
typedef struct {
  u32 at_0[8];
  struct { u64 before : 35, mixed : 2, after : 27; } picture;
  u32 at_40[10];
  struct { u64 first : 2, less : 2, times : 2, plus : 2, between : 24, fixed : 8, after : 24; } blend;
} material;

// twins in the version's other files that these call
void set_row_002FDBF0(packet *object, const void *from, int which);
void start_00305D40(int step, int which);
void start_00309700(int step, int which);
void make_grid_0030F6F8(void);

/** 0x002FD748: one of a shape's layers put in what it's drawn with: how its picture is mixed with its own colour, put in
 *  the layer's row of the packet too, and how what comes out is mixed with what's behind it */
void set_layer_002FD748(packet *object, material *with, int which) {
  const layer *at = &object->layers[which];
  with->picture.mixed = at->mixed;
  set_row_002FDBF0(object, &with->picture, which);
  with->blend.first = at->first;
  with->blend.less = at->less;
  with->blend.times = at->times;
  with->blend.plus = at->plus;
  with->blend.fixed = at->fixed;
}

/** 0x002FFD90: the grid at 0x1100C360 made, as 0x0030F6F8 makes it */
void make_grid_002FFD90(void) { make_grid_0030F6F8(); }

/** 0x00305DE8: as the program starts, the object 0x00305D40 makes ready made ready */
void start_00305DE8(void) { start_00305D40(1, 0xFFFF); }

/** 0x00309730: as the program starts, the object 0x00309700 makes ready made ready */
void start_00309730(void) { start_00309700(1, 0xFFFF); }
