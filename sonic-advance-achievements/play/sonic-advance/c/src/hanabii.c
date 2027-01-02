// The Hanabii: a firework launcher that walks to and fro along its stretch of ground, turning at each end, and when
// the player comes within 100 pixels of it, stops to shoot a firework up, which bursts at the top of its flight.
#include "core.h"
#include "malloc.h"
#include "sprite.h"
#include "stage_init.h"
#include "stage_objects.h"
#include "task.h"
#include "hanabii.h"
#include "extra_hooks.h"

u32 Coll_Player_Enemy_Attack(struct Sprite *s, s16 x, s16 y);
u32 Coll_Player_Projectile(struct Sprite *s, s16 x, s16 y);
void TaskDestructor_EntityShared(struct Task *t);
s32 EntitySensorCast(s32 pos, s32 other, s32 layer, s32 step, u8 *outRotation,
                     s32 (*func)(s32 pos, s32 other, u32 layer, u8 *outRotation));

// its sprite and the tiles it takes
#define ANIM_HANABII 415
#define TILES_HANABII 20
// its sprite's animations: walking, and shooting
#define HANABII_WALKING 0
#define HANABII_SHOOTING 1
// its sprite drawn the other way round, as it walks right, and drawn upside down
#define SPRITE_FLIP_X 0x400
#define SPRITE_FLIP_Y 0x800
// how far it walks a frame, in 256ths of a pixel
#define HANABII_SPEED 0xA0
// how near the player has to be for it to shoot, in pixels, and the frames before it can shoot again
#define HANABII_SEES 100
#define HANABII_RELOAD 100
// the frame of its shot the firework leaves on, and the frame it walks on again
#define HANABII_FIRES 7
#define HANABII_SHOT_ENDS 19
// where the firework leaves from, from its place: across as it faces right or left, and above it, in pixels
#define FIREWORK_RIGHT 4
#define FIREWORK_LEFT 6
#define FIREWORK_ABOVE 20
// the firework's sprite going up and bursting, and the tiles they take
#define ANIM_FIREWORK_RISING 419
#define ANIM_FIREWORK_BURST 416
#define TILES_FIREWORK 16
// how fast the firework is shot up and how much it slows each frame, in 256ths of a pixel a frame, and the speed it
// bursts at, near the top of its flight
#define FIREWORK_SPEED (-0x3B0)
#define FIREWORK_GRAVITY 44
#define FIREWORK_BURSTS (-16)
// the frames a burst lasts
#define BURST_FRAMES 20
// how far past the screen's sides and top, and below its bottom, a firework goes before it's gone, in pixels
#define FIREWORK_MARGIN 60
#define FIREWORK_MARGIN_BELOW 140

/** The Hanabii's task: its entity and sprite, how far it has walked from its place, in 256ths of a pixel, how far the
 *  ground has moved it up or down, its speed, the frames of its shot, and the frames before it can shoot again. */
struct Hanabii {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct Sprite s;
  /* 0x3C */ s32 walked;
  /* 0x40 */ s32 groundY;
  /* 0x44 */ s16 speed;
  /* 0x46 */ s16 shooting;
  /* 0x48 */ s16 reload;
};

/** A firework: its sprite, its place across in the stage, in quarters of a pixel, its speed up or down, in 256ths of
 *  a pixel a frame, and the frames it has burst for. */
struct HanabiiFirework {
  /* 0x00 */ struct Sprite s;
  /* 0x30 */ s32 x;
  /* 0x34 */ s16 speedY;
  /* 0x36 */ u8 burst;
};

/** CreateEntity_Hanabii, 0x0806D1D0: the Hanabii's task for its entity, walking left, and its sprite where it is in
 *  the stage. */
void CreateEntity_Hanabii(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t = TaskCreate(CODE(Task_HanabiiInit), sizeof(struct Hanabii), 0x2000, 0,
                              CODE(TaskDestructor_EntityShared));
  struct Hanabii *hanabii = TASK_DATA(t);
  struct Sprite *s = &hanabii->s;

  hanabii->base.regionX = regionX;
  hanabii->base.regionY = regionY;
  hanabii->base.me = me;
  hanabii->base.meX = me->x;
  hanabii->base.id = id;

  hanabii->speed = -HANABII_SPEED;
  hanabii->walked = 0;
  hanabii->groundY = 0;
  hanabii->shooting = 0;
  hanabii->reload = 0;

  s->x = TO_WORLD_POS(me->x, regionX);
  s->y = TO_WORLD_POS(me->y, regionY);

  SET_MAP_ENTITY_INITIALIZED(me);

  s->graphics.dest = VramMalloc(TILES_HANABII);
  s->oamFlags = SPRITE_OAM_ORDER(18);
  s->graphics.size = 0;
  s->graphics.anim = ANIM_HANABII;
  s->variant = HANABII_WALKING;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = SPRITE_PRIORITY(2);

  UpdateSpriteAnimation(s);
}

/** Task_HanabiiInit, 0x0806D2F0: the Hanabii walking along its stretch, kept on the ground. At either end it turns,
 *  and in between, once it can shoot again, the player within 100 pixels of it makes it stop to shoot. It goes once
 *  its place and its sprite are both off the screen, and when the player beats it. */
void Task_HanabiiInit(void) {
  struct Hanabii *hanabii = TASK_DATA(gCurTask);
  struct Sprite *s = &hanabii->s;
  struct MapEntity *me = hanabii->base.me;
  s16 placeX, placeY;
  s32 fromX, fromY;
  s16 worldX, worldY;
  s16 dx, dy;

  placeX = TO_WORLD_POS(hanabii->base.meX, hanabii->base.regionX);
  placeY = TO_WORLD_POS(me->y, hanabii->base.regionY);

  fromX = placeX;
  fromY = placeY;

  hanabii->walked += hanabii->speed;

  worldX = fromX + (hanabii->walked >> 8);
  worldY = fromY + hanabii->groundY;

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  if (IS_OUT_OF_DISPLAY_RANGE(fromX, fromY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, hanabii->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  if (Coll_Player_Enemy_Attack(s, worldX, worldY)) {
    TaskDestroy(gCurTask);
    return;
  }

  hanabii->groundY += EntitySensorCast(worldY, worldX, 1, 8, NULL, CODE(GetTileHeightAndRotation));

  dx = (gStagePlayer.x >> 8) - worldX;
  dx = dx * dx;
  dy = (gStagePlayer.y >> 8) - worldY;
  dy = dy * dy;

  if ((hanabii->walked >> 8) <= ((s8)me->d[0] + 1) * 8) {
    if (~s->frameFlags & SPRITE_FLIP_X) {
      s->frameFlags |= SPRITE_FLIP_X;
      hanabii->speed = HANABII_SPEED;
    }
  } else if ((hanabii->walked >> 8) >= ((s8)me->d[0] + me->d[2]) * 8) {
    if (s->frameFlags & SPRITE_FLIP_X) {
      s->frameFlags &= ~SPRITE_FLIP_X;
      hanabii->speed = -HANABII_SPEED;
    }
  } else if (hanabii->reload != 0) {
    hanabii->reload--;
#ifndef MATCHING
    // with the bugs fixed the distance is squared in full, where the cartridge keeps each square in 16 bits, which
    // wrap from 182 pixels off and let a player far away set it shooting (hanabii.js)
  } else if (sa_fixes_on() ? ((gStagePlayer.x >> 8) - worldX) * ((gStagePlayer.x >> 8) - worldX)
                               + ((gStagePlayer.y >> 8) - worldY) * ((gStagePlayer.y >> 8) - worldY)
                               < HANABII_SEES * HANABII_SEES
                           : dx + dy < HANABII_SEES * HANABII_SEES) {
#else
  } else if (dx + dy < HANABII_SEES * HANABII_SEES) {
#endif
    hanabii->shooting = 0;
    hanabii->reload = HANABII_RELOAD;
    s->variant = HANABII_SHOOTING;
    s->prevVariant = 0xFF;
    gCurTask->main = CODE(Task_806D804);
  }

  UpdateSpriteAnimation(s);
  DisplaySprite(s);
}

/** Task_806D804, 0x0806D50C: the Hanabii shooting where it stopped, kept on the ground, its firework leaving on the
 *  seventh frame from the side it faces, and walking on after the nineteenth. It goes as when walking, off the
 *  screen or beaten. */
void Task_806D804(void) {
  struct Hanabii *hanabii = TASK_DATA(gCurTask);
  struct Sprite *s = &hanabii->s;
  struct MapEntity *me = hanabii->base.me;
  s16 placeX, placeY;
  s32 fromX, fromY;
  u8 rotation;
  s16 worldX, worldY;

  placeX = TO_WORLD_POS(hanabii->base.meX, hanabii->base.regionX);
  placeY = TO_WORLD_POS(me->y, hanabii->base.regionY);

  fromX = placeX;
  fromY = placeY;

  worldX = fromX + (hanabii->walked >> 8);
  worldY = fromY + hanabii->groundY;

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  if (IS_OUT_OF_DISPLAY_RANGE(fromX, fromY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, hanabii->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  if (Coll_Player_Enemy_Attack(s, worldX, worldY)) {
    TaskDestroy(gCurTask);
    return;
  }

  hanabii->groundY += EntitySensorCast(worldY, worldX, 1, 8, &rotation, CODE(GetTileHeightAndRotation));

  if (++hanabii->shooting == HANABII_FIRES) {
    if (s->frameFlags & SPRITE_FLIP_X) {
      CreateHanabiiProjectile(worldX + FIREWORK_RIGHT, worldY - FIREWORK_ABOVE);
    } else {
      CreateHanabiiProjectile(worldX - FIREWORK_LEFT, worldY - FIREWORK_ABOVE);
    }
  }

  if (hanabii->shooting == HANABII_SHOT_ENDS) {
    hanabii->shooting = 0;
    s->prevVariant = 0xFF;
    s->variant = HANABII_WALKING;
    gCurTask->main = CODE(Task_HanabiiInit);
  }

  UpdateSpriteAnimation(s);
  DisplaySprite(s);
}

/** CreateHanabiiProjectile, 0x0806D6B4: a firework from a place in the stage, shot straight up. */
void CreateHanabiiProjectile(s16 worldX, s16 worldY) {
  struct Task *t = TaskCreate(CODE(Task_HanabiiProjectile), sizeof(struct HanabiiFirework), 0x3000, 0,
                              CODE(TaskDestructor_HanabiiProjectile));
  struct HanabiiFirework *firework = TASK_DATA(t);
  struct Sprite *s = &firework->s;

  firework->x = worldX * 4;
  firework->speedY = FIREWORK_SPEED;
  firework->burst = 0;

  s->x = worldX;
  s->y = worldY;

  s->graphics.dest = VramMalloc(TILES_FIREWORK);
  s->oamFlags = SPRITE_OAM_ORDER(9);
  s->graphics.size = 0;
  s->graphics.anim = ANIM_FIREWORK_RISING;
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

/** Task_HanabiiProjectile, 0x0806D788: a firework going up and slowing, hurting a player it touches, and bursting
 *  once it has nearly stopped. It's gone once it's well off the screen. Its sprite keeps its place in the stage
 *  between frames, and is put on the screen only to be drawn. */
void Task_HanabiiProjectile(void) {
  struct HanabiiFirework *firework = TASK_DATA(gCurTask);
  struct Sprite *s = &firework->s;
  s16 worldX, worldY;

  s->x = firework->x / 4;

  firework->speedY += FIREWORK_GRAVITY;
  s->y += firework->speedY >> 8;

  worldX = firework->s.x;
  worldY = firework->s.y;

  Coll_Player_Projectile(s, worldX, worldY);

  firework->s.x -= gStageCamera.x;
  firework->s.y -= gStageCamera.y;

  if ((u16)(s->x + FIREWORK_MARGIN) > 240 + FIREWORK_MARGIN * 2 || s->y + FIREWORK_MARGIN < 0
      || s->y > 160 + FIREWORK_MARGIN_BELOW) {
    TaskDestroy(gCurTask);
    return;
  }

  UpdateSpriteAnimation(s);
  DisplaySprite(s);

  if (firework->speedY > FIREWORK_BURSTS) {
    s->graphics.anim = ANIM_FIREWORK_BURST;
    s->variant = 0;
    s->prevVariant = 0xFF;
    gCurTask->main = CODE(Task_HanabiiProjectile2);
  }

  s->x = worldX;
  s->y = worldY;
}

/** Task_HanabiiProjectile2, 0x0806D868: a firework bursting where it stopped, drawn four times, mirrored each way
 *  round, and still hurting a player it touches. It's gone after 20 frames, or once it's well off the screen. */
void Task_HanabiiProjectile2(void) {
  struct HanabiiFirework *firework = TASK_DATA(gCurTask);
  struct Sprite *s = &firework->s;
  s16 worldX, worldY;
  u32 burst;

  s->x = firework->x / 4;

  s->y += firework->speedY >> 8;

  worldX = firework->s.x;
  worldY = firework->s.y;

  Coll_Player_Projectile(s, worldX, worldY);

  firework->s.x -= gStageCamera.x;
  firework->s.y -= gStageCamera.y;

  burst = firework->burst + 1;
  firework->burst = burst;

  if ((u16)(s->x + FIREWORK_MARGIN) > 240 + FIREWORK_MARGIN * 2 || s->y + FIREWORK_MARGIN < 0
      || s->y > 160 + FIREWORK_MARGIN_BELOW || (u8)burst > BURST_FRAMES) {
    TaskDestroy(gCurTask);
    return;
  }

  UpdateSpriteAnimation(s);
  DisplaySprite(s);
  s->frameFlags |= SPRITE_FLIP_Y;
  DisplaySprite(s);
  s->frameFlags |= SPRITE_FLIP_X;
  DisplaySprite(s);
  s->frameFlags &= ~SPRITE_FLIP_Y;
  DisplaySprite(s);
  s->frameFlags &= ~SPRITE_FLIP_X;

  s->x = worldX;
  s->y = worldY;
}

/** TaskDestructor_HanabiiProjectile, 0x0806D964: a firework gone, its tiles given back. */
void TaskDestructor_HanabiiProjectile(struct Task *t) {
  struct HanabiiFirework *firework = TASK_DATA(t);
  VramFree(firework->s.graphics.dest);
}
