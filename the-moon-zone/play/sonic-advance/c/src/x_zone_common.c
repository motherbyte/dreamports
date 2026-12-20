// Shared helpers used by X Zone: background animation hitbox command, boss touch check, background setup and scroll,
// music starter, and BIOS square root.
#include "core.h"
#include "sprite.h"
#include "stage_init.h"
#include "x_zone_common.h"
#include "time.h"
// (for the console's time: a division by the BIOS's stub at 0x080997E4, its swi and its way back)
#ifdef MATCHING
u16 Sqrt(u32 n) __attribute__((naked));
#define DIV_TIME(num, denom)
#else
#include "stack.h"
#define DIV_TIME(num, denom)                                                                                      \
  do {                                                                                                            \
    if (gba_clock_swi(0x080997E4, 6, (u32)(num), (u32)(denom), 0, NULL) == 0) TIME(0x080997E6, 0x080997E6, BACK); \
  } while (0)
#endif

void m4aSongNumStart(u16 n);
s32 Div(s32 num, s32 denom);

struct ACmd_Hitbox_BG {
  /* 0x00 */ s32 cmdId;
  /* 0x04 */ struct Hitbox hitbox;
};

/** animCmd_AddHitbox_BG, 0x080027E4: copies a background animation's hitbox into the sprite, clears it if all four
 *  bounds are zero, and swaps vertical or horizontal bounds when flipped. */
s32 animCmd_AddHitbox_BG(void *cursor, struct Sprite *s) {
  struct ACmd_Hitbox_BG *cmd = cursor;
  s32 index = cmd->hitbox.index & 0xF;

  s->animCursor += 3;
  DMA3_COPY32(&cmd->hitbox, &s->hitboxes[index], 8);

  if (cmd->hitbox.left == 0 && cmd->hitbox.top == 0 && cmd->hitbox.right == 0 && cmd->hitbox.bottom == 0) {
    s->hitboxes[index].index = -1;
  } else {
    if (s->frameFlags & 0x800) {
      s->hitboxes[index].top ^= s->hitboxes[index].bottom;
      s->hitboxes[index].bottom ^= s->hitboxes[index].top;
      s->hitboxes[index].top ^= s->hitboxes[index].bottom;
    }
    if (s->frameFlags & 0x400) {
      s->hitboxes[index].left ^= s->hitboxes[index].right;
      s->hitboxes[index].right ^= s->hitboxes[index].left;
      s->hitboxes[index].left ^= s->hitboxes[index].right;
    }
  }
  return 1;
}

#define MOVESTATE_DEAD 0x80
#define HIT_NONE 0
#define HIT_PLAYER 2

#define BOX_LEFT(x, box) ((x) + (box).left)
#define BOX_RIGHT(x, box) (BOX_LEFT(x, box) + ((box).right - (box).left))
#define BOX_TOP(y, box) ((y) + (box).top)
#define BOX_BOTTOM(y, box) (BOX_TOP(y, box) + ((box).bottom - (box).top))
#define BOXES_TOUCH(x0, y0, b0, x1, y1, b1)                                                          \
  (((BOX_LEFT(x0, b0) <= BOX_LEFT(x1, b1) && BOX_RIGHT(x0, b0) >= BOX_LEFT(x1, b1))                  \
    || (BOX_LEFT(x0, b0) >= BOX_LEFT(x1, b1) && BOX_RIGHT(x1, b1) >= BOX_LEFT(x0, b0)))              \
   && ((BOX_TOP(y0, b0) <= BOX_TOP(y1, b1) && BOX_BOTTOM(y0, b0) >= BOX_TOP(y1, b1))                 \
       || (BOX_TOP(y0, b0) >= BOX_TOP(y1, b1) && BOX_BOTTOM(y1, b1) >= BOX_TOP(y0, b0))))

/** sub_800C2B8, 0x0800C2B8: checks whether a sprite's first hitbox touches a living, vulnerable player's body hitbox
 *  without dealing damage, returning 2 on overlap and 0 otherwise. */
u32 sub_800C2B8(struct Sprite *s, s16 sx, s16 sy, struct StagePlayer *p) {
  struct PlayerSpriteInfo *psi = p->bodySprite;
  struct PlayerSprite2 *sprPlayer = &psi->s;

  if (s->hitboxes[0].index != -1 && !(p->moveState & MOVESTATE_DEAD) && *(u32 *)&p->unk1C == 0
      && sprPlayer->hitboxes[0].index != -1) {
    if (BOXES_TOUCH(sx, sy, s->hitboxes[0], p->x >> 8, p->y >> 8, sprPlayer->hitboxes[0])) {
      return HIT_PLAYER;
    }
  }

  return HIT_NONE;
}

/** sub_803DF30, 0x0803DF30: starts song 26. */
void sub_803DF30(void) {
  m4aSongNumStart(26);
}

/** StageBgUpdate_Zone7, 0x0803F774: updates X Zone's background 3 scroll proportionally to the camera's position in
 *  the act. */
void StageBgUpdate_Zone7(s32 x, s32 y) {
  struct StageCamera *cam = &gStageCamera;
  const struct Collision *col;

  x -= cam->unk10;
  y -= cam->unk12;

  col = gRefCollision;

  TIME(0x0803F774, 0x0803F7A0, 0x080997E5, IW, IW, IW, (u32)col);
  DIV_TIME((x << 6) - (x << 3), col->pxWidth - 240);
  gBgScrollRegs[3][0] = cam->unk28 = Div((x << 6) - (x << 3), col->pxWidth - 240);
  TIME(0x0803F7A2, 0x0803F7B6, 0x080997E5, IW, IW, (u32)col);
  DIV_TIME((y << 4) + (y << 3), col->pxHeight - 160);
  gBgScrollRegs[3][1] = cam->unk2A = Div((y << 4) + (y << 3), col->pxHeight - 160);
  TIME(0x0803F7B8, 0x0803F7C4, BACK, IW, IW);
}

/** CreateStageBg_Zone7, 0x0803F7D4: clears background 2's tiles and tilemap in video memory and sets its control
 *  register for X Zone. */
void CreateStageBg_Zone7(void) {
  DMA3_FILL32(0, VRAM + 0x4000, 0x4000);
  DMA3_FILL32(0, VRAM + 0xE000, 0x800);
  gBgCntRegs[2] = 0x5C85;
}

/** Sqrt, 0x08099818: the whole part of the square root of `n` (SWI 8). */
u16 Sqrt(u32 n) {
#ifdef MATCHING
  asm("swi 8\n\tbx lr");
#else
  gba_stack_swi(8, GBA_STACK_NONE);
  return gba_sqrt(n);
#endif
}
