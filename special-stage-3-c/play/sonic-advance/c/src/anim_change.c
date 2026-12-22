// The animation command that moves a sprite on to another animation.
#include "animation.h"

/** The command: the animation, and its variant. */
struct ACmd_ChangeAnim {
  /* 0x00 */ s32 cmdId;
  /* 0x04 */ u16 animId;
  /* 0x06 */ u16 variant;
};

/** 0x08004B48, animCmd_ChangeAnim: the sprite's animation and variant are now the command's, from its start, and the
 *  animation is read again. */
s32 animCmd_ChangeAnim(void *cursor, struct Sprite *s) {
  struct ACmd_ChangeAnim *cmd = cursor;

  s->animCursor += 2;
  s->graphics.anim = cmd->animId;
  s->prevVariant = -1;
  s->variant = cmd->variant;
  return -1;
}
