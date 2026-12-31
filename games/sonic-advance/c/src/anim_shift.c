// The animation commands no animation of the game's has: one moves the sprite, and two do nothing but go on.
#include "animation.h"

/** The command that moves the sprite, in pixels each way. */
struct ACmd_TranslateSprite {
  /* 0x00 */ s32 cmdId;
  /* 0x04 */ u16 x;
  /* 0x06 */ u16 y;
};

/** 0x08004B20, animCmd_TranslateSprite: the sprite moved as far as the command says, the next command after it. */
s32 animCmd_TranslateSprite(void *cursor, struct Sprite *s) {
  struct ACmd_TranslateSprite *cmd = cursor;

  s->animCursor += 2;
  s->x += cmd->x;
  s->y += cmd->y;
  return 1;
}

/** 0x08004B3C, animCmd_8: a command of three words that does nothing. */
s32 animCmd_8(void *cursor, struct Sprite *s) {
  s->animCursor += 3;
  return 1;
}

/** 0x08004B68, animCmd_10: a command of four words that does nothing. It gives back where it is, as the original has
 *  no answer of its own here. */
s32 animCmd_10(void *cursor, struct Sprite *s) {
  s->animCursor += 4;
  return (s32)cursor;
}
