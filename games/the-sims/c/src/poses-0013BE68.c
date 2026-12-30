// Twins of the functions of The Sims's boot program, SLUS_205.73, from 0x0013BE68 to 0x0013F938 that call no other and
// that no recording runs: small queries and setters, a step that blends between two vectors, and the steps that keep a
// pose's weights and timers. Each is named by its address in the comment above it, with every value it reaches where
// the console keeps it, as games/the-sims/c/proof/addresses/poses-0013BE68.json names them.

#include "ps2.h"

typedef unsigned int u32;
typedef unsigned long long u64;

// a value the original's compiler was told is with its small ones, which it reaches in one step of its assembler's
#ifdef MATCHING
#define SMALL __attribute__((section(".sdata")))
#define BIG __attribute__((section(".data")))
#else
#define SMALL
#define BIG
#endif

// values these twins reach by their addresses, named by where the original has them
extern u32 *value_0035F338 BIG;
extern float value_003CFB48 SMALL;
extern float value_003D0518 BIG;

/** four floats, as the direction blends and snaps them */
typedef struct { float v[4]; } __attribute__((aligned(16))) four;

// where the console moves sixteen bytes to or from: it leaves out an address's last four bits
#define SIXTEEN_BYTES(at) ((four *)((u32)(at) & ~15u))

/** what 0x0013C138 blends: the four floats it goes from, the four it goes to at 16 and the ones between at 32, with how
 *  long it takes at 52 and how far along it is at 56 */
typedef struct {
  four at_0, at_16, at_32;
  float at_48, at_52, at_56;
} direction;

/** the object these functions change, as the fields they read and write lay out */
typedef struct {
  direction *source;
  u32 at_4;
  u32 at_8, at_12;
  u32 *child;
  u32 at_20, at_24, at_28, at_32;
  float at_36, at_40, at_44;
  u32 at_48;
  float at_52, at_56, at_60;
  u32 at_64, at_68, at_72, at_76;
  u32 at_80, at_84, at_88, at_92;
  u32 at_96, at_100, at_104;
  float at_108;
  u32 at_112;
  float at_116, at_120;
  float at_124, at_128, at_132, at_136, at_140, at_144;
  u32 at_148, at_152;
  float at_156, at_160, at_164;
  float at_168, at_172, at_176;
} pose;

/** an object in 0x0013CBF0's list: what it holds first and the next one at 8 */
typedef struct node {
  pose *object;
  u32 at_4;
  struct node *next;
  u32 at_12;
} node;

// a lower bound kept before an upper one, with a value clamped between them
#define CLAMPED(value, low, high) (ee_c_lt((value), (low)) ? (low) : ee_min((value), (high)))

/** 0x0013BE68: 64 bits put where an object points */
void put_0013BE68(u64 *object, u64 value) { *object = value; }

/** 0x0013BE70: whether an object's child has its word at 64 clear, or 0 when it has no child */
int clear_at_64_0013BE70(const pose *object) {
  const u32 *child = (const u32 *)(uintptr_t)object->child;
  int answer = 0;
  if (child != 0) answer = child[16] < 1;
  return answer;
}

/** 0x0013BE90: whether an object's child has a word at 12 set, or 0 when it has no child */
int set_at_12_0013BE90(const pose *object) {
  const u32 *child = (const u32 *)(uintptr_t)object->child;
  int answer = 0;
  if (child != 0) answer = 0 < child[3];
  return answer;
}

/** 0x0013C120: an object's word at 104 set to 1 and its float at 108 to 10 */
void start_0013C120(pose *object) {
  object->at_104 = 1;
  object->at_108 = 10.0f;
}

/** 0x0013C138: while the word at 104 is set, four floats put between two others, as far along as the float at 56 is of
 *  the one at 52, and made the second ones once their squared lengths are within 0.0001, with the timer at 108 brought
 *  down by a frame. A timer that has run out, or an 8 or 9 at 448 of what 0x0035F338 holds, clears both words. */
void blend_0013C138(pose *object) {
  u32 *counter = (u32 *)(uintptr_t)value_0035F338;
  u32 status = *(u32 *)((char *)counter + 448);
  float ratio, share, one, two;
  direction *of;
  int i;
  if (status - 8 < 2) {
    object->at_104 = 0;
    object->at_108 = 0.0f;
    return;
  }
  if (object->at_104 == 0) return;
  if (ee_c_le(object->at_108, 0.0f)) {
    object->at_104 = 0;
    object->at_108 = 0.0f;
  }
  of = object->source;
  ratio = ee_div(of->at_56, of->at_52);
  share = ee_c_le(0.0f, ratio) ? ee_min(ratio, 1.0f) : 0.0f;
  for (i = 0; i < 4; i++)
    of->at_32.v[i] = ee_add(of->at_0.v[i], ee_mul(ee_sub(of->at_16.v[i], of->at_0.v[i]), share));
  one = ee_add(ee_add(ee_add(ee_mul(of->at_32.v[0], of->at_32.v[0]), ee_mul(of->at_32.v[1], of->at_32.v[1])),
                      ee_mul(of->at_32.v[2], of->at_32.v[2])), ee_mul(of->at_32.v[3], of->at_32.v[3]));
  two = ee_add(ee_add(ee_add(ee_mul(of->at_16.v[0], of->at_16.v[0]), ee_mul(of->at_16.v[1], of->at_16.v[1])),
                      ee_mul(of->at_16.v[2], of->at_16.v[2])), ee_mul(of->at_16.v[3], of->at_16.v[3]));
  if (ee_c_le(ee_abs(ee_sub(one, two)), 0.0001f)) *SIXTEEN_BYTES(&of->at_32) = *SIXTEEN_BYTES(&of->at_16);
  object->at_108 = ee_sub(object->at_108, value_003D0518);
}

/** 0x0013C7B0: whether an object's word at 4 is clear */
int clear_at_4_0013C7B0(const pose *object) { return object->at_4 < 1; }

/** 0x0013CBF0: the object in a list whose word at 148 is a given value, or nothing */
pose *found_0013CBF0(node **list, u32 value) {
  node *at = *list;
  while (at != 0) {
    pose *object = at->object;
    if (object->at_148 == value) return object;
    at = at->next;
  }
  return 0;
}

/** 0x0013E518: a pose's point at 140 and 144 put half a unit beside the one at 36 and 44, on the side the word at 48
 *  says, and with the word at 108 set, a move started from there, its clock from 0 to 0.5 */
void start_pose_0013E518(pose *object) {
  float current;
  if (*(u32 *)&object->at_108 == 0) {
    object->at_140 = object->at_36;
    object->at_144 = ee_add(object->at_44, object->at_48 == 0 ? 0.5f : -0.5f);
    return;
  }
  object->at_100 = 1;
  object->at_124 = object->at_36;
  object->at_104 = 0;
  object->at_128 = ee_add(object->at_44, object->at_48 == 0 ? 0.5f : -0.5f);
  object->at_140 = object->at_124;
  object->at_144 = object->at_128;
  object->at_156 = 0.0f;
  object->at_160 = 0.5f;
  object->at_164 = 0.0f;
  current = object->at_164;
  object->at_164 = object->at_156;
  if (!ee_c_lt(current, object->at_156)) object->at_164 = ee_min(current, 0.5f);
}

/** 0x0013E5D8: nothing */
void nothing_0013E5D8(void) {}

/** 0x0013EC10: the pose's clock, weight and current point stepped on a frame */
void step_pose_0013EC10(pose *object) {
  float frame = value_003D0518;
  float clock = ee_add(object->at_120, frame);
  float share = ee_sub(1.0f, ee_mul(ee_sub(0.2f, clock), 5.0f));
  float weight, value, other, smooth, change;
  object->at_120 = clock;
  weight = ee_c_le(0.0f, share) ? ee_min(share, 1.0f) : 0.0f;
  object->at_116 = ee_add(ee_mul(ee_mul(ee_mul(weight, -2.0f), weight), weight),
                          ee_mul(ee_mul(weight, 3.0f), weight));
  if (*(u32 *)&object->at_108 == 0) {
    object->at_140 = object->at_36;
    object->at_144 = object->at_44;
    return;
  }
  value = ee_add(object->at_164, frame);
  object->at_164 = CLAMPED(value, object->at_156, object->at_160);
  object->at_124 = object->at_36;
  object->at_132 = object->at_36;
  if (ee_c_lt(object->at_164, object->at_160)) {
    float top = object->at_36;
    float bottom = object->at_44;
    other = ee_sub(1.0f, ee_div(ee_sub(object->at_160, object->at_164),
                                ee_sub(object->at_160, object->at_156)));
    smooth = ee_add(ee_mul(ee_mul(ee_mul(other, -2.0f), other), other),
                    ee_mul(ee_mul(other, 3.0f), other));
    if (object->at_100 != 0) change = ee_mul(ee_sub(bottom, object->at_128), smooth);
    else change = ee_mul(ee_sub(object->at_136, object->at_128), smooth);
    object->at_140 = top;
    object->at_144 = ee_add(object->at_128, change);
  } else if (object->at_100 != 0) {
    object->at_140 = object->at_36;
    object->at_144 = object->at_44;
  } else {
    object->at_140 = object->at_132;
    object->at_144 = object->at_136;
  }
}

/** 0x0013F1E8: nothing */
void nothing_0013F1E8(void) {}

/** 0x0013F1F0: the gesture's high bound set at 172, its low at 168 and its place at 176 clamped between them */
void start_gesture_0013F1F0(pose *object) {
  float *v = &object->at_168;
  float high = value_003CFB48;
  float current;
  v[2] = 0.0f;
  v[0] = 0.0f;
  v[1] = high;
  current = v[2];
  v[2] = v[0];
  if (!ee_c_lt(current, v[0])) v[2] = ee_min(current, high);
}

/** 0x0013F2E0: nothing */
void nothing_0013F2E0(void) {}

/** 0x0013F2E8: nothing */
void nothing_0013F2E8(void) {}

/** 0x0013F910: nothing */
void nothing_0013F910(void) {}

/** 0x0013F918: nothing */
void nothing_0013F918(void) {}

/** 0x0013F920: nothing */
void nothing_0013F920(void) {}

/** 0x0013F928: nothing */
void nothing_0013F928(void) {}

/** 0x0013F930: nothing */
void nothing_0013F930(void) {}

/** 0x0013F938: nothing */
void nothing_0013F938(void) {}
