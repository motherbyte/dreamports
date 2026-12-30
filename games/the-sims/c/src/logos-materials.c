// Twins of the functions of The Sims's boot program, SLUS_205.73, that switching on and the logos run and that call no
// other: how textures and what a shape is drawn with start, and what the GS is told at the end of a shape's packet. Each
// is named by its address in the comment above it, with what it reaches where the console keeps it, as
// games/the-sims/c/proof/addresses/logos-materials.json names it.

#include "ps2.h"

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef unsigned long long u64;

// what an object that's in use has in one of its words
#define IN_USE 0x900DBEEF

// tables objects are given as they're made, which no twin rewrites yet, each named by where the original has it
extern const char table_003C8498[], table_003C8598[];

/** a stretch of memory written a word at a time */
typedef struct {
  u32 start, at, unknown, size, kept;
} writer;

/** 0x002EFBF8: a stretch of memory got ready to be written from its start */
void start_writer_002EFBF8(writer *object, u32 start, u32 size) {
  object->unknown = 0;
  object->at = start;
  object->start = start;
  object->size = size;
  object->kept = 1;
}

/** a texture, as far as these reach it */
typedef struct {
  u32 words[4];
  u16 width, height, at_20, at_22;
  u8 at_24, at_25, bits, at_27;
  u32 in_use;
  u32 table;
} texture;

/** 0x002F0BD0: a texture started, 64 by 64 with 32 bits to a pixel, and given back */
texture *start_texture_002F0BD0(texture *object) {
  object->table = (u32)table_003C8498;
  object->words[0] = 0;
  object->words[1] = 0;
  object->words[2] = 0;
  object->height = 64;
  object->width = 64;
  object->at_24 = 1;
  object->at_25 = 0;
  object->bits = 32;
  object->in_use = IN_USE;
  object->at_27 = 0;
  object->at_20 = 0;
  object->at_22 = 0;
  object->words[3] = 0;
  return object;
}

/** seven words that are copied together */
typedef struct {
  u32 words[7];
} seven_words;

/** 0x002F0C70: seven words copied, and 1 */
int copy_002F0C70(seven_words *into, const seven_words *from) {
  *into = *from;
  return 1;
}

/** one of the layers a shape is drawn in */
typedef struct {
  u32 texture;
  int blend;
  int flags;
  float least_alpha;
  u8 at_16, at_17, at_18, at_19, at_20, at_21, at_22;
} layer;

/** a colour, or four floats of any kind, that the console moves at once */
typedef struct {
  float red, green, blue, alpha;
} __attribute__((aligned(16))) four_floats;

// where the console moves sixteen bytes to or from: it leaves out an address's last four bits
#define SIXTEEN_BYTES(at) ((four_floats *)((u32)(at) & ~15u))

/** what a shape is drawn with, the part of it that's copied */
typedef struct {
  int at_0;
  int at_4;
  u8 layers_used, at_9;
  int at_12;
  layer layers[2];
  four_floats colours[3];
} __attribute__((aligned(16))) look;

/** what a shape is drawn with, and what goes with it */
typedef struct {
  look looks;
  u32 in_use;
  u32 flags;
  u32 at_120, at_124, at_128, at_132, at_136;
  u32 table;
} material;

/** 0x002F14E8: what a shape is drawn with started: one layer, two colours white, and given back */
material *start_material_002F14E8(material *object) {
  layer *each;
  four_floats *white;
  int left;
  object->table = (u32)table_003C8598;
  for (each = object->looks.layers, left = 1; left != -1; left--, each++) {
    each->texture = 0;
    each->blend = 8;
    each->flags = 24;
    each->at_16 = 0;
    each->at_17 = 1;
    each->at_18 = 0;
    each->at_19 = 1;
    each->at_20 = 128;
    each->at_21 = 0;
    each->at_22 = 0;
    each->least_alpha = 0.5f;
  }
  white = &object->looks.colours[1];
  white->red = 1.0f;
  white->green = 1.0f;
  white->blue = 1.0f;
  white->alpha = 1.0f;
  object->looks.at_4 = 0x817;
  object->looks.at_0 = 8;
  *SIXTEEN_BYTES(&object->looks.colours[0]) = *SIXTEEN_BYTES(white);
  object->looks.layers_used = 1;
  object->looks.at_9 = 0;
  object->looks.at_12 = 0;
  object->in_use = IN_USE;
  object->flags = 0;
  object->at_124 = 0;
  object->at_120 = 0;
  object->at_132 = 0;
  object->at_136 = 0;
  object->at_128 = 0;
  return object;
}

/** 0x002F1608: what a shape is drawn with copied from another's, with the flags of each layer in use added to its own,
 *  and 1 */
int copy_look_002F1608(material *into, const look *from) {
  u32 i;
  into->looks = *from;
  for (i = 0; i < into->looks.layers_used; i++) into->flags |= from->layers[i].flags;
  return 1;
}

/** a row of a list that ends at a row whose first word is 0 */
typedef struct {
  u32 first;
  u32 unknown[3];
} list_row;

/** the lists an object holds, and how many rows each has */
typedef struct {
  u32 unknown[256];
  const list_row *lists[32];
  int rows[32];
  int used;
} list_holder;

/** 0x002F1A88: a list counted and put after the ones an object holds */
void add_list_002F1A88(list_holder *object, const list_row *list) {
  int rows = 0;
  const list_row *row;
  for (row = list; row->first != 0; row++) rows++;
  object->lists[object->used] = list;
  object->rows[object->used] = rows;
  object->used++;
}

/** a setting: its name, which it is and what it starts as */
typedef struct {
  u32 name;
  signed char which;
  u32 value;
} setting;

/** where an object keeps its settings, 128 at most, as the table numbers them */
typedef struct {
  u32 values[128];
} settings;

extern const setting settings_003A0140[];

/** 0x002F1AE8: every setting of the table at 0x003A0140 put in its place */
void start_settings_002F1AE8(settings *object) {
  const setting *each;
  for (each = settings_003A0140; each->name != 0; each++) object->values[each->which] = each->value;
}

/** a register of the GS and what it's sent, or a packet's tag, as the bits of each */
typedef struct {
  union {
    u64 whole;
    struct { u64 rows : 15; } tag;
    struct { u64 alpha_on : 1, alpha_way : 3, alpha_least : 8, alpha_else : 2, there_on : 1, there_way : 1, depth_on : 1, depth_way : 2; } test;
    struct { u64 page : 9, unused : 15, format : 4, unused_too : 4, kept : 1; } depth;
  } sent;
  u64 reg;
} packet_row;

/** the screen, as far as these reach it */
typedef struct {
  u32 unknown[342];
  u32 depth_page;
  int depth_format;
} screen;

extern screen screen_003903B0;

/** what's drawing a shape, as far as these reach it */
typedef struct {
  look looks;
  u32 unknown[13];
  int rows[2];
} drawing;

/** 0x002FD5E0: a packet for one of a shape's layers ended: how many rows it has in its tag, and in its last three how
 *  depth and see-through dots are tested, and the GS's signal */
void end_packet_002FD5E0(const drawing *object, packet_row *packet, int which) {
  const layer *of = &object->looks.layers[which];
  int rows = object->rows[which];
  packet_row *last;
  float least;
  int alpha_on;
  packet[0].sent.tag.rows = rows - 1;
  last = &packet[rows - 3];
  last[1].sent.whole = 0;
  last[0].sent.whole = 0;
  last[1].sent.depth.kept = !((of->flags >> 4) & 1);
  last[1].sent.depth.page = screen_003903B0.depth_page;
  last[1].sent.depth.format = screen_003903B0.depth_format;
  last[0].sent.test.depth_on = (of->flags >> 3) & 1;
  last[0].sent.test.depth_way = 2;
  least = ee_mul(of->least_alpha, 64.0f);
  least = ee_c_le(0.0f, least) ? ee_min(least, 255.0f) : 0.0f;
  alpha_on = (of->flags >> 2) & 1;
  last[0].sent.test.alpha_least = ee_to_int(least);
  last[0].sent.test.alpha_way = 5;
  last[0].sent.test.alpha_on = alpha_on;
  last[0].sent.test.alpha_else = 0;
  last[0].sent.test.there_on = 0;
  last[0].reg = (u64)which + GS_TEST_1;
  last[1].reg = (u64)which + GS_ZBUF_1;
  last[2].sent.whole = 0;
  last[2].reg = GS_SIGNAL;
}

/** 0x002FDC50: sixteen bytes written again where they are, past the cache */
void write_past_cache_002FDC50(const void *object, const u64 *at) {
  u64 *past = (u64 *)((u32)at | 0x20000000);
  past[0] = at[0];
  past[1] = at[1];
}

/** a packet that waits in a list, as far as these reach it */
typedef struct waiting {
  u32 unknown[2];
  u32 at;
  u32 more;
  struct waiting *before, *after;
} waiting;

/** the first and the last of a list */
typedef struct {
  waiting *first, *last;
} waiting_list;

/** the list packets wait in, and the one that's being sent */
typedef struct {
  u32 unknown[23];
  waiting_list list;
  u32 unknown_too[14];
  u32 busy;
  u32 count, from, until;
  u32 unknown_last;
  waiting *sent;
  u32 counted;
} sender;

/** 0x002FE660: a packet taken out of the list it waits in to be sent, and 1, or 0 when another is being sent */
int take_002FE660(sender *object, waiting *packet) {
  waiting_list *list;
  if (object->busy || object->sent) return 0;
  object->sent = packet;
  list = &object->list;
  if (list->first == packet) list->first = packet->after;
  else packet->before->after = packet->after;
  if (list->last == packet) list->last = packet->before;
  else packet->after->before = packet->before;
  object->from = packet->at;
  if (object->counted) object->until = object->count;
  else object->until = object->count + 1;
  return 1;
}
