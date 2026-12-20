// What Secret Base act 1's enemies and objects do when their tasks end: their sprites' tiles given back to video
// memory. Each task keeps the place of its entity on the stage's map first, and its sprites after.
#include "core.h"
#include "sprite.h"
#include "task.h"

void VramFree(void *addr);

/** An enemy's shots: their sprite first. */
struct ObjectSpriteFirst {
  /* 0x00 */ struct Sprite s;
};

/** An object with one sprite, after its entity's place. */
struct ObjectOneSprite {
  /* 0x00 */ u8 base[0x0C];
  /* 0x0C */ struct Sprite s;
  /* 0x3C */ u8 sharesTiles;   // its tiles are another's, so not its own to give back
};

/** An object with three sprites, after its entity's place. */
struct ObjectThreeSprites {
  /* 0x00 */ u8 base[0x0C];
  /* 0x0C */ struct Sprite s[3];
};

/** 0x080749F0, sub_8074CE8: the Tentou's shots gone, their tiles given back. */
void sub_8074CE8(struct Task *t) {
  struct ObjectSpriteFirst *object = TASK_DATA(t);
  VramFree(object->s.graphics.dest);
}

/** 0x08087380, sub_8087678: an object of one sprite gone, its tiles given back. */
void sub_8087678(struct Task *t) {
  struct ObjectOneSprite *object = TASK_DATA(t);
  VramFree(object->s.graphics.dest);
}

/** 0x08088070, sub_8088368: an object of three sprites gone, the tiles of each given back. */
void sub_8088368(struct Task *t) {
  struct ObjectThreeSprites *object = TASK_DATA(t);
  VramFree(object->s[0].graphics.dest);
  VramFree(object->s[1].graphics.dest);
  VramFree(object->s[2].graphics.dest);
}

/** 0x0808AF38, sub_808B230: another object of three sprites gone, the tiles of each given back. */
void sub_808B230(struct Task *t) {
  struct ObjectThreeSprites *object = TASK_DATA(t);
  VramFree(object->s[0].graphics.dest);
  VramFree(object->s[1].graphics.dest);
  VramFree(object->s[2].graphics.dest);
}

/** 0x08095E0C, sub_8096104: a pipe's object gone, its tiles given back unless they were another's. */
void sub_8096104(struct Task *t) {
  struct ObjectOneSprite *object = TASK_DATA(t);
  if (!object->sharesTiles) VramFree(object->s.graphics.dest);
}

/** 0x08096598, sub_8096890: another pipe's object gone, its tiles given back unless they were another's. */
void sub_8096890(struct Task *t) {
  struct ObjectOneSprite *object = TASK_DATA(t);
  if (!object->sharesTiles) VramFree(object->s.graphics.dest);
}
