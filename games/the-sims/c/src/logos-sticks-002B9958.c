// Twins of functions of The Sims's boot program, SLUS_205.73, that switching on and the logos run from 0x002B9958 to
// 0x002B9BF8 and that call no other: a controller's sticks, with where each rests, and two objects started. Each is
// named by its address in the comment above it.

#include "ps2.h"

typedef unsigned int u32;

/** two sticks, each with where it rests, where it was last and how many times it has hardly moved, and what goes
 *  before them */
typedef struct {
  u32 before[2784];
  struct { int across, down; } rests[2], last[2];
  int still[2];
} sticks;

/** an object 0x002B9B88 starts */
typedef struct { u32 at_0, at_4; int at_8; u32 at_12, at_16; } numbered;

/** an object 0x002B9BF8 starts */
typedef struct { u32 at_0, at_4; float at_8, at_12, at_16; u32 at_20, at_24; } sized;

/** 0x002B9958: where a stick is, kept from its middle at 127. One within 32 of it that's 8 or less from where it was
 *  is still, and the ninth time in turn that's where it rests, half way from where it was. */
void keep_stick_002B9958(sticks *object, int which, int across, int down) {
  int moved_across, moved_down;
  across -= 127;
  down -= 127;
  moved_across = across - object->last[which].across;
  moved_down = down - object->last[which].down;
  if (across * across + down * down < 1024 && moved_across * moved_across + moved_down * moved_down <= 64) {
    if (++object->still[which] > 8) {
      object->still[which] = 0;
      object->rests[which].across = object->last[which].across + moved_across / 2;
      object->rests[which].down = object->last[which].down + moved_down / 2;
    }
  } else {
    object->still[which] = 0;
  }
  object->last[which].across = across;
  object->last[which].down = down;
}

/** 0x002B9A38: how far a stick is one way, from -1 to 1, with 32 on each side of where it rests as nothing */
float tilt_002B9A38(void *unused, int at, int rest) {
  int far;
  at -= 127;
  if (at < rest) {
    rest -= 32;
    far = rest + 127;
    if (at < -127) at = -127;
    else if (at > rest) at = rest;
  } else {
    rest += 32;
    far = 127 - rest;
    if (at > 127) at = 127;
    else if (at < rest) at = rest;
  }
  return ee_div(ee_from_int(at - rest), ee_from_int(far));
}

/** 0x002B9B88: an object started with two words given, -1 between them and the others cleared, and given back */
numbered *start_002B9B88(numbered *object, u32 first, u32 second) {
  object->at_0 = first;
  object->at_4 = 0;
  object->at_8 = -1;
  object->at_12 = second;
  object->at_16 = 0;
  return object;
}

/** 0x002B9BF8: an object started, with three sizes of 1 and three words cleared */
void start_002B9BF8(sized *object) {
  object->at_0 = 0;
  object->at_16 = 1.0f;
  object->at_12 = 1.0f;
  object->at_20 = 0;
  object->at_8 = 1.0f;
  object->at_24 = 0;
}
