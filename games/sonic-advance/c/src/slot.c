// The Slot: a slot machine that floats to and fro along its stretch of Casino Paradise, bobbing up and down, and
// drops a shot when the player is just below it. The shot falls, and on the ground or on a player bursts into six
// pieces that bounce away and blink out. Casino Paradise has it only when the game is set to Normal.
#include "core.h"
#include "save.h"
#include "stage_objects.h"
#include "task.h"
#include "slot.h"
#include "time_objects.h"
#include "time_slot.h"

int Div(int num, int denom);
int Mod(int num, int denom);
u32 Coll_Player_Enemy_Attack(struct Sprite *s, s16 x, s16 y);
u32 Coll_Player_Projectile(struct Sprite *s, s16 x, s16 y);
void TaskDestructor_EntityShared(struct Task *t);
s32 EntitySensorCast(s32 pos, s32 other, s32 layer, s32 step, u8 *outRotation,
                     s32 (*func)(s32 pos, s32 other, u32 layer, u8 *outRotation));
extern const s16 gSineTable[];

#define PseudoRandom32() (gPseudoRandom = (gPseudoRandom * 0x196225) + 0x3C6EF35F)

// its sprite and the tiles it takes, and its sprite's animations: closed, and open as it drops a shot
#define ANIM_SLOT 417
#define TILES_SLOT 15
#define SLOT_CLOSED 0
#define SLOT_OPEN 1
// the zone that has it only on Normal
#define ZONE_CASINO_PARADISE 2
#define DIFFICULTY_NORMAL 0
// its sprite drawn mirrored across, for its right half
#define SPRITE_FLIP_X 0x400
// how far it floats a frame, in 256ths of a pixel
#define SLOT_SPEED 0xA0
// how far it bobs, a 800th of the sine table's height, and the steps of its bob, of 16 of the table's 1024
#define SLOT_BOB_SHARE 800
#define SLOT_BOB_STEPS 0x1F
// how near across the player has to be for a shot, in pixels, the frames it waits before it can drop another, how
// long it stays open, and how far above its place the shot starts
#define SLOT_SEES 16
#define SLOT_WAIT 100
#define SLOT_OPEN_FRAMES 19
#define SHOT_ABOVE 6
// the shot's sprite and the pieces', each at its own place in the sprites' video memory
#define ANIM_SLOT_SHOT 420
#define VRAM_SLOT_SHOT ((void *)0x06012600)
#define ANIM_SLOT_PIECE 421
#define VRAM_SLOT_PIECE ((void *)0x06012680)
// how much faster the shot and its pieces fall each frame, in 256ths of a pixel a frame
#define SHOT_GRAVITY 40
// how many pieces it bursts into, the frames they last, and the frame they start to blink from
#define SHOT_PIECES 6
#define PIECE_FRAMES 45
#define PIECE_BLINK 30
// how far past the screen's left side and top, its right side, and below its bottom a shot or piece goes before it's
// gone, in pixels
#define SHOT_MARGIN 20
#define SHOT_MARGIN_RIGHT 16
#define SHOT_MARGIN_BELOW 80

/** The Slot's task: its entity and sprite, how far it has floated from its place, in 256ths of a pixel, its speed, the
 *  frames it has been open, the frames before it can drop another shot, how far up its bob has it, and where in its
 *  bob it is. */
struct Slot {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct Sprite s;
  /* 0x3C */ s16 floated;
  /* 0x3E */ s16 speed;
  /* 0x40 */ s16 openFrames;
  /* 0x42 */ s16 wait;
  /* 0x44 */ u16 bob;
  /* 0x46 */ s16 bobStep;
};

/** The Slot's shot, and the six pieces it bursts into: its sprite, the frames left of the pieces, and for each piece
 *  where it is across, in 256ths of a pixel, its speed down, where it is in the stage, its speed across, and whether
 *  it's still there. The shot itself is the first piece's place and speed, and its sprite's place down. */
struct SlotShot {
  /* 0x00 */ struct Sprite s;
  /* 0x30 */ s16 frames;
  /* 0x32 */ u16 unused;
  /* 0x34 */ s32 x[SHOT_PIECES];
  /* 0x4C */ s16 speedY[SHOT_PIECES];
  /* 0x58 */ s16 pieceX[SHOT_PIECES];
  /* 0x64 */ s16 pieceY[SHOT_PIECES];
  /* 0x70 */ s32 speedX[SHOT_PIECES];
  /* 0x88 */ u8 live[SHOT_PIECES];
};

/** CreateEntity_Slot, 0x0806DD6C: the Slot's task for its entity, floating left from its place, and its sprite where
 *  it is in the stage. In Casino Paradise it's made only when the game is set to Normal. */
void CreateEntity_Slot(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  if ((gCurrentLevel >> 1) != ZONE_CASINO_PARADISE || gLoadedSaveGame.difficultyLevel == DIFFICULTY_NORMAL) {
    struct Task *t = TaskCreate(CODE(Task_SlotInit), sizeof(struct Slot), 0x2000, 0, CODE(TaskDestructor_EntityShared));
    struct Slot *slot = TASK_DATA(t);
    struct Sprite *s = &slot->s;

    slot->base.regionX = regionX;
    slot->base.regionY = regionY;
    slot->base.me = me;
    slot->base.meX = me->x;
    slot->base.id = id;

    slot->speed = -SLOT_SPEED;
    slot->floated = 0;
    slot->bob = 0;
    slot->openFrames = 0;
    slot->wait = 0;
    slot->bobStep = 0;

    s->x = TO_WORLD_POS(me->x, regionX);
    s->y = TO_WORLD_POS(me->y, regionY);

    SET_MAP_ENTITY_INITIALIZED(me);

    s->graphics.dest = VramMalloc(TILES_SLOT);
    s->oamFlags = SPRITE_OAM_ORDER(18);
    s->graphics.size = 0;
    s->graphics.anim = ANIM_SLOT;
    s->variant = SLOT_CLOSED;
    s->animCursor = 0;
    s->qAnimDelay = 0;
    s->prevVariant = 0xFF;
    s->animSpeed = SPRITE_ANIM_SPEED_1;
    s->palId = 0;
    s->hitboxes[0].index = -1;
    s->frameFlags = SPRITE_PRIORITY(2);

    UpdateSpriteAnimation(s);
  }
}

// (for the console's time: what each choice of the floating Slot's task came to, `beaten` whether the player beat it)
#define FLOAT_TIME(beaten)                                                                  \
  TIME_WALK(slotFloatRuns, at,                                                                   \
            TIME_PLACE(fromX, fromY, s->x, s->y) | TIME_IF(SLOT_FLOAT_BEATEN, beaten)            \
             | TIME_IF(SLOT_FLOAT_AT_START, (slot->floated >> 8) <= (s8)me->d[0] * 8)            \
             | TIME_IF(SLOT_FLOAT_AT_END, (slot->floated >> 8) >= ((s8)me->d[0] + me->d[2]) * 8) \
             | TIME_IF(SLOT_FLOAT_WAITING, slot->wait != 0)                                      \
             | TIME_IF(SLOT_FLOAT_PAST_RIGHT, (gStagePlayer.x >> 8) > worldX + SLOT_SEES)        \
             | TIME_IF(SLOT_FLOAT_PAST_LEFT, (gStagePlayer.x >> 8) < worldX - SLOT_SEES))

/** Task_SlotInit, 0x0806DE98: the Slot floating along its stretch and bobbing. At either end it turns, and once its
 *  wait is over, a player within 16 pixels across of it makes it open and drop a shot. It goes once its place and its
 *  sprite are both off the screen, and when the player beats it. Its sprite is drawn twice, the second mirrored. */
void Task_SlotInit(void) {
  struct Slot *slot = TASK_DATA(gCurTask);
  struct Sprite *s = &slot->s;
  struct MapEntity *me = slot->base.me;
  s16 worldX, worldY;
  s32 fromX, fromY;

  worldX = TO_WORLD_POS(slot->base.meX, slot->base.regionX);
  worldY = TO_WORLD_POS(me->y, slot->base.regionY);

  fromX = worldX;
  fromY = worldY;

  slot->bobStep = (slot->bobStep + 1) & SLOT_BOB_STEPS;
  TIME_WALK_FROM(at, 0x0806DE98);
  TIME_WALK(slotFloatRuns, at, 0);
  TIME_DIV(gSineTable[slot->bobStep * 16], SLOT_BOB_SHARE);
  slot->bob = Div(gSineTable[slot->bobStep * 16], SLOT_BOB_SHARE);
  slot->floated += slot->speed;

  worldX = fromX + (slot->floated >> 8);
  worldY = fromY - slot->bob;

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  FLOAT_TIME(FALSE);
  if (IS_OUT_OF_DISPLAY_RANGE(fromX, fromY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, slot->base.meX);
    TaskDestroy(gCurTask);
    FLOAT_TIME(FALSE);
    return;
  }

  if (Coll_Player_Enemy_Attack(s, worldX, worldY)) {
    FLOAT_TIME(TRUE);
    TaskDestroy(gCurTask);
    FLOAT_TIME(TRUE);
    return;
  }

  FLOAT_TIME(FALSE);
  if ((slot->floated >> 8) <= (s8)me->d[0] * 8) {
    slot->speed = SLOT_SPEED;
  } else if ((slot->floated >> 8) >= ((s8)me->d[0] + me->d[2]) * 8) {
    slot->speed = -SLOT_SPEED;
  } else if (slot->wait != 0) {
    slot->wait--;
  } else if ((gStagePlayer.x >> 8) <= worldX + SLOT_SEES && (gStagePlayer.x >> 8) >= worldX - SLOT_SEES) {
    slot->wait = SLOT_WAIT;
    s->variant = SLOT_OPEN;

    CreateSlotProjectile(worldX, worldY - SHOT_ABOVE);
    FLOAT_TIME(FALSE);
    gCurTask->main = CODE(sub_806E374);
  }

  UpdateSpriteAnimation(s);
  FLOAT_TIME(FALSE);
  DisplaySprite(s);
  s->frameFlags |= SPRITE_FLIP_X;
  FLOAT_TIME(FALSE);
  DisplaySprite(s);
  s->frameFlags &= ~SPRITE_FLIP_X;
  FLOAT_TIME(FALSE);
}

// (for the console's time: what each choice of the open Slot's task came to, `beaten` whether the player beat it)
#define OPEN_TIME(beaten)                                                            \
  TIME_WALK(slotOpenRuns, at,                                                        \
            TIME_PLACE(fromX, fromY, s->x, s->y) | TIME_IF(SLOT_OPEN_BEATEN, beaten) \
             | TIME_IF(SLOT_OPEN_CLOSING, slot->openFrames + 1 > SLOT_OPEN_FRAMES))

/** sub_806E374, 0x0806E07C: the Slot open where it stopped, for 20 frames, then closed and floating again. It goes as
 *  when floating, off the screen or beaten. */
void sub_806E374(void) {
  struct Slot *slot = TASK_DATA(gCurTask);
  struct Sprite *s = &slot->s;
  struct MapEntity *me = slot->base.me;
  s16 worldX, worldY;
  s32 fromX, fromY;

  worldX = TO_WORLD_POS(slot->base.meX, slot->base.regionX);
  worldY = TO_WORLD_POS(me->y, slot->base.regionY);

  fromX = worldX;
  fromY = worldY;

  worldX = fromX + (slot->floated >> 8);
  worldY = fromY - slot->bob;

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  TIME_WALK_FROM(at, 0x0806E07C);
  OPEN_TIME(FALSE);
  if (IS_OUT_OF_DISPLAY_RANGE(fromX, fromY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, slot->base.meX);
    TaskDestroy(gCurTask);
    OPEN_TIME(FALSE);
    return;
  }

  if (Coll_Player_Enemy_Attack(s, worldX, worldY)) {
    OPEN_TIME(TRUE);
    TaskDestroy(gCurTask);
    OPEN_TIME(TRUE);
    return;
  }

  OPEN_TIME(FALSE);
  if (++slot->openFrames > SLOT_OPEN_FRAMES) {
    slot->openFrames = 0;
    s->variant = SLOT_CLOSED;
    gCurTask->main = CODE(Task_SlotInit);
  }

  UpdateSpriteAnimation(s);
  OPEN_TIME(FALSE);
  DisplaySprite(s);
  s->frameFlags |= SPRITE_FLIP_X;
  OPEN_TIME(FALSE);
  DisplaySprite(s);
  s->frameFlags &= ~SPRITE_FLIP_X;
  OPEN_TIME(FALSE);
}

/** CreateSlotProjectile, 0x0806E1E8: the Slot's shot at its place in the stage, still. */
void CreateSlotProjectile(s16 worldX, s16 worldY) {
  struct Task *t = TaskCreate(CODE(Task_SlotProjectileMain), sizeof(struct SlotShot), 0x3000, 0, NULL);
  struct SlotShot *shot = TASK_DATA(t);
  struct Sprite *s = &shot->s;

  shot->x[0] = worldX << 8;
  shot->speedY[0] = 0;

  s->x = worldX;
  s->y = worldY;

  s->graphics.dest = VRAM_SLOT_SHOT;
  s->oamFlags = SPRITE_OAM_ORDER(9);
  s->graphics.size = 0;
  s->graphics.anim = ANIM_SLOT_SHOT;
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

// (for the console's time: what each choice of the shot's task came to, by the ground below it, whether it `hit` a player and the
// piece `i` it throws, and what it multiplies)
#define SHOT_TIME(ground, hit, i, ...)                                                                  \
  TIME_WALK(slotShotRuns, at,                                                                           \
            TIME_IF(TIME_OFF_ACROSS, (u16)(s->x + SHOT_MARGIN) > 240 + SHOT_MARGIN + SHOT_MARGIN_RIGHT) \
             | TIME_IF(TIME_OFF_UP, s->y + SHOT_MARGIN < 0)                                             \
             | TIME_IF(TIME_OFF_DOWN, s->y > DISPLAY_HEIGHT + SHOT_MARGIN_BELOW)                        \
             | TIME_IF(SLOT_SHOT_LANDED, (ground) <= 0) | TIME_IF(SLOT_SHOT_HIT, hit)                   \
             | TIME_IF(SLOT_SHOT_MORE_PIECES, (i) + 1 < SHOT_PIECES), ##__VA_ARGS__)
// (and what the draw of a piece's share multiplies)
#define SHOT_RANDOM 0x196225

/** Task_SlotProjectileMain, 0x0806E298: the Slot's shot falling, faster each frame, hurting a player it touches, and
 *  gone once it's off the screen. On the ground, or on a player, it bursts: six pieces from where it is, each thrown
 *  up by how fast it fell, by a random share and the ground's slope, and each across its own way, fanned around the
 *  ground's slope. Its sprite keeps its place in the stage between frames. */
void Task_SlotProjectileMain(void) {
  struct SlotShot *shot = TASK_DATA(gCurTask);
  struct Sprite *s = &shot->s;
  s16 worldX, worldY;
  u8 rotation;
  s32 ground;
  u32 touched;
  bool32 hit;
  u8 i;

  TIME_WALK_FROM(at, 0x0806E298);
  TIME_WALK(slotShotRuns, at, 0);
  TIME_DIV(shot->x[0], 0x100);
  s->x = Div(shot->x[0], 0x100);
  shot->speedY[0] += SHOT_GRAVITY;
  s->y += shot->speedY[0] >> 8;
  worldX = shot->s.x;
  worldY = shot->s.y;

  // whether it touched a player: anything but 0, worked out with the sign bit as the original's code does
  TIME_WALK(slotShotRuns, at, 0);
  touched = Coll_Player_Projectile(s, worldX, worldY);
  hit = (-touched | touched) >> 31;

  s->x -= gStageCamera.x;
  s->y -= gStageCamera.y;

  SHOT_TIME(1, FALSE, 0);
  if ((u16)(s->x + SHOT_MARGIN) > 240 + SHOT_MARGIN + SHOT_MARGIN_RIGHT || s->y + SHOT_MARGIN < 0
      || s->y > DISPLAY_HEIGHT + SHOT_MARGIN_BELOW) {
    TaskDestroy(gCurTask);
    SHOT_TIME(1, FALSE, 0);
    return;
  }

  ground = EntitySensorCast(worldY, worldX, 1, 8, &rotation, CODE(GetTileHeightAndRotation));

  SHOT_TIME(ground, hit, 0, SHOT_RANDOM);
  if (ground <= 0 || hit) {
    s32 x;
    s16 speedY;

    if (hit) {
      rotation = 0;
    }

    speedY = shot->speedY[0];
    x = shot->x[0];
    shot->frames = PIECE_FRAMES;

    for (i = 0; i < SHOT_PIECES; i++) {
      s32 thrown = speedY * 10;
      s32 share = Mod(PseudoRandom32(), 4) + 16;
      s32 up = Div(-thrown, share);

      TIME_MOD(gPseudoRandom, 4);
      SHOT_TIME(ground, hit, i);
      TIME_DIV(-thrown, share);
      SHOT_TIME(ground, hit, i, up);
#ifndef MATCHING
      gba_clock_divsi3(0x08099880, up * gSineTable[((rotation * 4) & 0x7F) + 0x100], 20000, BACK);
#endif
      shot->speedY[i] = (up * gSineTable[((rotation * 4) & 0x7F) + 0x100]) / 20000;
      shot->pieceX[i] = worldX;
      shot->pieceY[i] = worldY + ground;
      shot->x[i] = x;
      SHOT_TIME(ground, hit, i);
      TIME_DIV(gSineTable[((rotation - 24 + i * 8) * 4) & 0x3FF], 30);
      shot->speedX[i] = Div(gSineTable[((rotation - 24 + i * 8) * 4) & 0x3FF], 30);
      shot->live[i] = 1;
      SHOT_TIME(ground, hit, i, SHOT_RANDOM);
    }

    s->prevVariant = 0xFF;
    s->graphics.dest = VRAM_SLOT_PIECE;
    s->graphics.anim = ANIM_SLOT_PIECE;
    s->variant = 0;
    gCurTask->main = CODE(sub_806E7E0);
  }

  UpdateSpriteAnimation(s);
  TIME_WALK(slotShotRuns, at, 0);
  DisplaySprite(s);

  s->x = worldX;
  s->y = worldY;
  TIME_WALK(slotShotRuns, at, 0);
}

/** sub_806E7E0, 0x0806E4E8: the shot's six pieces bouncing away, falling faster each frame and slowed by the air more
 *  as their 45 frames run out. Each bounces off the ground up by less than half its speed down and across along its
 *  slope, and goes once it's off the screen. In their last 30 frames they blink, and then they're gone. */
void sub_806E7E0(void) {
  struct SlotShot *shot = TASK_DATA(gCurTask);
  struct Sprite *s = &shot->s;
  s32 ground;
  u8 rotation;
  u8 i;

  UpdateSpriteAnimation(s);

  if (--shot->frames == 0) {
    TaskDestroy(gCurTask);
    return;
  }

  for (i = 0; i < SHOT_PIECES; i++) {
    if (shot->live[i] != 0) {
      s16 worldX, worldY;

      shot->speedY[i] = Div(shot->speedY[i] * 1000, 1045 - shot->frames);
      shot->x[i] += shot->speedX[i];
      shot->pieceX[i] = shot->x[i] >> 8;
      shot->speedY[i] += SHOT_GRAVITY;
      shot->pieceY[i] += shot->speedY[i] >> 8;

      s->x = shot->pieceX[i];
      s->y = shot->pieceY[i];

      worldX = s->x;
      worldY = s->y;

      s->x -= gStageCamera.x;
      s->y -= gStageCamera.y;

      if ((u16)(s->x + SHOT_MARGIN) > 240 + SHOT_MARGIN + SHOT_MARGIN_RIGHT || s->y + SHOT_MARGIN < 0
          || s->y > DISPLAY_HEIGHT + SHOT_MARGIN_BELOW) {
        shot->live[i] = 0;
        continue;
      }

      ground = EntitySensorCast(worldY, worldX, 1, 8, &rotation, CODE(GetTileHeightAndRotation));

      if (ground <= 0) {
        shot->pieceY[i] += ground;
        shot->speedY[i] = Div(-(shot->speedY[i] * 10), 21);
        shot->speedX[i] += Div(gSineTable[rotation * 4], 30);
      }

      if (shot->frames < PIECE_BLINK) {
        if (shot->frames & 2) {
          DisplaySprite(s);
        }
      } else {
        DisplaySprite(s);
      }

      s->x = worldX;
      s->y = worldY;
    }
  }
}
