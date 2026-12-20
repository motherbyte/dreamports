// The animation command that sets where a sprite is drawn among the others.
#include "animation.h"

/** The command: the sprite's place in the order the console draws its sprites in, 0 first. */
struct ACmd_SetOamOrder {
  /* 0x00 */ s32 cmdId;
  /* 0x04 */ s32 orderIndex;
};

/** animCmd_SetOamOrder, 0x08004B8C: the sprite drawn at the command's place in the order, the next command after it. */
s32 animCmd_SetOamOrder(void *cursor, struct Sprite *s) {
  struct ACmd_SetOamOrder *cmd = cursor;

  s->animCursor += 2;
  s->oamFlags = cmd->orderIndex << 6;
  return 1;
}
