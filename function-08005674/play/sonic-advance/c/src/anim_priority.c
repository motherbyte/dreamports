// The animation command that sets a sprite's priority against the layers.
#include "animation.h"

/** The command: the priority, 0 in front of every layer to 3 behind them. */
struct ACmd_SetSpritePriority {
  /* 0x00 */ s32 cmdId;
  /* 0x04 */ s32 priority;
};

/** 0x08004B70, animCmd_SetSpritePriority: the sprite drawn at the command's priority, the next command after it. */
s32 animCmd_SetSpritePriority(void *cursor, struct Sprite *s) {
  struct ACmd_SetSpritePriority *cmd = cursor;

  s->animCursor += 2;
  s->frameFlags = (s->frameFlags & ~0x3000) | (cmd->priority << 12);
  return 1;
}
