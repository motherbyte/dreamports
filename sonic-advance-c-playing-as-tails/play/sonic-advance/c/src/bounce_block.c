// The bounce blocks: a block that throws a character landing on it up, and wobbles for half a second after.
#include "core.h"
#include "bouncers.h"
#include "stage_objects.h"
#include "task.h"

/** The bounce block's task: its entity, its sprite, how far it is through its wobble, and the frames it has left to
 *  wobble. */
struct BounceBlock {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct Sprite s;
  /* 0x3C */ s32 bounceOffset;
  /* 0x40 */ u8 wobbleFrames;
};

u32 sub_80096B0(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p);
void Player_TransitionCancelFlyingAndBoost(struct StagePlayer *p);
void VramFree(void *addr);
s32 Div(s32 num, s32 denom);

extern const s16 gSineTable[];
// each level's bounce block sprite
extern const u16 gUnknown_086C8C20[];

// the size of its sprite, in tiles
#define TILES_BOUNCE_BLOCK 12
// the sound of a bounce
#define SE_SPRING 170
// what the solid check says of a player standing on it
#define ON_TOP 0x8
#define MOVESTATE_FACING_LEFT 0x1
#define MOVESTATE_IN_AIR 0x2
#define MOVESTATE_SPIN_ATTACK 0x4
#define MOVESTATE_STOOD_ON_OBJ 0x8
#define MOVESTATE_FLIP_WITH_MOVE_DIR 0x10
#define MOVESTATE_DEAD 0x80
#define MOVESTATE_100 0x100
#define MOVESTATE_2000000 0x2000000
// the character thrown up by a bounce
#define CHARSTATE_BOUNCE 23
#define CHARACTER_AMY 3
// the games of two or more players, where a bounce keeps a character safe for half a second
#define GAME_MODE_MULTI_PLAYER 3
#define GAME_MODE_TEAM_PLAY 5
#define DPAD_RIGHT 0x10
#define DPAD_LEFT 0x20
// how fast it throws a character up, in 256ths of a pixel a frame
#define BOUNCE_SPEED (-0x500)
// a whole turn of the sine table, how far its wobble goes each frame, and for how many frames
#define SIN_PERIOD 1024
#define WOBBLE_STEP 90
#define WOBBLE_FRAMES 30

/** CreateEntity_BounceBlock, 0x08074DC8: the bounce block's task for its entity, still, with its level's sprite
 *  where it is in the stage. */
void CreateEntity_BounceBlock(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t = TaskCreate(CODE(Task_BounceBlock), sizeof(struct BounceBlock), 0x2000, 0,
                              CODE(TaskDestructor_BounceBlock));
  struct BounceBlock *block = TASK_DATA(t);
  struct Sprite *s = &block->s;

  block->base.regionX = regionX;
  block->base.regionY = regionY;
  block->base.me = me;
  block->base.meX = me->x;
  block->base.id = id;

  block->bounceOffset = 0;
  block->wobbleFrames = 0;

  s->x = TO_WORLD_POS(me->x, regionX);
  s->y = TO_WORLD_POS(me->y, regionY);

  SET_MAP_ENTITY_INITIALIZED(me);

  s->graphics.dest = VramMalloc(TILES_BOUNCE_BLOCK);
  s->oamFlags = SPRITE_OAM_ORDER(18);
  s->graphics.size = 0;
  s->graphics.anim = gUnknown_086C8C20[gCurrentLevel];
  s->variant = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = SPRITE_PRIORITY(2);
  UpdateSpriteAnimation(s);
}

/** Task_BounceBlock, 0x08074EE0: a frame of the block at rest: a character landing on it bounces, with its sound, and
 *  it starts to wobble. Off the screen it goes. */
void Task_BounceBlock(void) {
  struct BounceBlock *block = TASK_DATA(gCurTask);
  struct Sprite *s = &block->s;
  struct MapEntity *me = block->base.me;
  s16 worldX, worldY;

  worldX = TO_WORLD_POS(block->base.meX, block->base.regionX);
  worldY = TO_WORLD_POS(me->y, block->base.regionY);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  if (sub_80753D0(s, worldX, worldY)) {
    block->wobbleFrames = WOBBLE_FRAMES;
    block->bounceOffset = 0;
    s->variant = 0;

    gCurTask->main = CODE(Task_80752A4);
    m4aSongNumStart(SE_SPRING);
  }

  if (IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, block->base.meX);
    TaskDestroy(gCurTask);
    return;
  } else {
    DisplaySprite(s);
  }
}

/** Task_80752A4, 0x08074FAC: a frame of the block wobbling up and down along a sine, as far as 16 pixels, where another bounce
 *  starts its wobble over, until its frames are up and it is at rest again. Off the screen it goes. */
void Task_80752A4(void) {
  struct BounceBlock *block = TASK_DATA(gCurTask);
  struct Sprite *s = &block->s;
  struct MapEntity *me = block->base.me;
  s16 worldX, worldY;
  s32 newBounceOffset;

  worldX = TO_WORLD_POS(block->base.meX, block->base.regionX);
  worldY = TO_WORLD_POS(me->y, block->base.regionY);

  s->x = worldX - gStageCamera.x;
  newBounceOffset = Div(gSineTable[block->bounceOffset & (SIN_PERIOD - 1)], SIN_PERIOD);
  s->y = worldY - gStageCamera.y + newBounceOffset;

  if (sub_80753D0(s, worldX, worldY)) {
    block->wobbleFrames = WOBBLE_FRAMES;
    block->bounceOffset = 0;
    s->variant = 0;

    m4aSongNumStart(SE_SPRING);
  }

  if (IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, block->base.meX);
    TaskDestroy(gCurTask);
    return;
  } else {
    block->bounceOffset += WOBBLE_STEP;

    if (--block->wobbleFrames == 0) {
      gCurTask->main = CODE(Task_BounceBlock);
    }

    UpdateSpriteAnimation(s);
    DisplaySprite(s);
  }
}

/** sub_80753D0, 0x080750D8: each character alive landing on the block thrown up in the air at 5 pixels a frame,
 *  uncurled and facing the way they hold, if any. It says whether anyone bounced. */
bool32 sub_80753D0(struct Sprite *s, s32 worldX, s32 worldY) {
  bool32 result = FALSE;
  s32 i;

  i = 0;
  do {
    if (!(PLAYER_AT(i).moveState & MOVESTATE_DEAD)) {
      if ((sub_80096B0(s, worldX, worldY, &PLAYER_AT(i)) & ON_TOP)) {
        if (gGameMode == GAME_MODE_MULTI_PLAYER || gGameMode == GAME_MODE_TEAM_PLAY) {
          PLAYER_AT(i).unk1C = 30;
        }

        Player_TransitionCancelFlyingAndBoost(&PLAYER_AT(i));
        PLAYER_AT(i).moveState &= ~MOVESTATE_STOOD_ON_OBJ;
        PLAYER_AT(i).moveState |= MOVESTATE_IN_AIR;
        PLAYER_AT(i).moveState &= ~MOVESTATE_100;
        PLAYER_AT(i).moveState &= ~MOVESTATE_SPIN_ATTACK;
        PLAYER_AT(i).moveState &= ~MOVESTATE_FLIP_WITH_MOVE_DIR;

        if (gSelectedCharacter == CHARACTER_AMY) {
          PLAYER_AT(i).moveState |= MOVESTATE_2000000;
        }

        if (PLAYER_AT(i).unk38 & DPAD_LEFT) {
          PLAYER_AT(i).moveState |= MOVESTATE_FACING_LEFT;
        } else if (PLAYER_AT(i).unk38 & DPAD_RIGHT) {
          PLAYER_AT(i).moveState &= ~MOVESTATE_FACING_LEFT;
        }

        PLAYER_AT(i).speedAirY = BOUNCE_SPEED;
        PLAYER_AT(i).unk40 = CHARSTATE_BOUNCE;

        STAND_UP(&PLAYER_AT(i));

        result = TRUE;
      }
    }

  } while (++i < (s8)gUnknown_03005088);

  return result;
}

/** TaskDestructor_BounceBlock, 0x08075310: the block gone, its tiles given back. */
void TaskDestructor_BounceBlock(struct Task *t) {
  struct BounceBlock *block = TASK_DATA(t);
  VramFree(block->s.graphics.dest);
}
