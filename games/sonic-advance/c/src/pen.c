// Pen: a penguin on Ice Mountain that walks to and fro and slides snowballs along the floor at the player,
// which break into pieces when they land hard, hit, or reach a steep slope.
#include "core.h"
#include "sprite.h"
#include "stage_init.h"
#include "stage_objects.h"
#include "task.h"
#include "pen.h"
#include "extra_hooks.h"
#include "time.h"

u32 Coll_Player_Projectile(struct Sprite *s, s16 x, s16 y);
u32 Coll_Player_Enemy_Attack(struct Sprite *s, s16 x, s16 y);
void TaskDestructor_EntityShared(struct Task *t);
s32 EntitySensorCast(s32 pos, s32 other, s32 layer, s32 step, u8 *outRotation,
                     s32 (*func)(s32 pos, s32 other, u32 layer, u8 *outRotation));
s32 Div(s32 num, s32 denom);
extern const s16 gSineTable[];

// the snowball's sprite, in the fixed slot its tiles are loaded into
#define SNOWBALL_DEST ((void *)0x060125A0)
#define ANIM_PEN_SNOWBALL 428
// how fast Pen slides its snowball, in 256ths of a pixel a frame, and how long it lasts
#define PEN_SNOWBALL_SPEED 512
#define PEN_SNOWBALL_LIFE 800
// falling, anything faster than this when it lands breaks the snowball, in 256ths of a pixel a frame
#define PEN_SNOWBALL_LANDS_HARD 0x400
// how much faster down it falls a frame, in 256ths of a pixel a frame
#define SNOWBALL_GRAVITY 60

/** A snowball Pen slides along the floor: its sprite, how fast across and down it goes, where it is against
 *  where it started in 256ths of a pixel, where it started, how long it lasts, the floor's angle and whether
 *  it is off the floor. */
struct PenSnowball {
  /* 0x00 */ struct Sprite s;
  /* 0x30 */ s16 velX;
  /* 0x32 */ s16 velY;
  /* 0x34 */ s32 qX;
  /* 0x38 */ s32 qY;
  /* 0x3C */ s32 originX;
  /* 0x40 */ s32 unk40;
  /* 0x44 */ s32 originY;
  /* 0x48 */ u16 life;
  /* 0x4A */ u8 angle;
  /* 0x4B */ u8 air;
};

/** CreatePenMk1Snowball, 0x08073B9C: a snowball Pen slides along the floor from a place in the stage, in
 *  pixels, to the right when `right` isn't 0: its sprite in its fixed slot in video memory, drawn ninth with
 *  priority 2, at first kept on the floor it starts on. */
void CreatePenMk1Snowball(s16 x, s16 y, u8 right) {
  struct Task *t = TaskCreate(CODE(Task_PenMk1Snowball), sizeof(struct PenSnowball), 0x3000, 0, NULL);
  struct PenSnowball *snowball = TASK_DATA(t);
  struct Sprite *s = &snowball->s;
  u8 rotation;

  snowball->angle = 0;
  snowball->velX = right != 0 ? PEN_SNOWBALL_SPEED : -PEN_SNOWBALL_SPEED;
  snowball->velY = 0;
  snowball->qX = 0;
  snowball->qY = 0;
  snowball->originX = x;
  snowball->originY = y;
  snowball->air = 0;
  snowball->life = PEN_SNOWBALL_LIFE;
  snowball->qY += EntitySensorCast(y, x, 1, 8, &rotation, CODE(GetTileHeightAndRotation));

  s->x = x;
  s->y = y;

  s->graphics.dest = SNOWBALL_DEST;
  s->oamFlags = SPRITE_OAM_ORDER(9);
  s->graphics.size = 0;
  s->graphics.anim = ANIM_PEN_SNOWBALL;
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

/** Task_PenMk1Snowball, 0x08073C8C: a snowball Pen slides along the floor. It gathers speed on slopes,
 *  falls where the floor drops away and lands as many times as it was left to, and breaks into pieces when
 *  it lands too hard, when its life runs out, when something hits it, or when it reaches a steep slope.
 *  Off the screen it simply goes. */
void Task_PenMk1Snowball(void) {
  struct PenSnowball *snowball = TASK_DATA(gCurTask);
  struct Sprite *s = &snowball->s;
  s16 worldX, worldY;
  s32 d;
  u8 rotation;

  TIME(0x08073C8C, 0x08073CAE, snowball->air ? 0x08073CB1u : 0x08073CB7u, IW, IW, IW);
  if (snowball->air) {
    snowball->velY += SNOWBALL_GRAVITY;
    TIME(0x08073CB0, 0x08073CB4, 0x08073CB7u, IW, IW);
  }

  snowball->qX += snowball->velX;
  snowball->qY += snowball->velY;
  s->x = snowball->originX + (snowball->qX >> 8);
  s->y = snowball->originY + (snowball->qY >> 8);
  worldX = s->x;
  worldY = s->y;

  {
    const s16 *sine = gSineTable;
    s32 mask = 0x3FF;
    s16 slope;
    TIME(0x08073CB6, 0x08073CFC, 0x080997E5u, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, ROM);
#ifndef MATCHING
    if (gba_clock_swi(0x080997E4, 6, (u32)sine[(snowball->angle << 2) & mask], 1000, 0, NULL) == 0)
      TIME(0x080997E6, 0x080997E6, 0x08073CFFu);
#endif
    slope = Div(sine[(snowball->angle << 2) & mask], 1000);
    TIME(0x08073CFE, 0x08073D04, slope < 0 ? 0x08073D07u : 0x08073D35u);

    if (slope < 0 && snowball->velX + slope > 0xFFFE) {
      snowball->velX = -1;
    } else {
#ifndef MATCHING
      if (slope >= 0) {
        TIME(0x08073D34, 0x08073D48, 0x080997E5u, IW, ROM);
        if (gba_clock_swi(0x080997E4, 6, (u32)sine[(snowball->angle << 2) & mask], 1000, 0, NULL) == 0)
          TIME(0x080997E6, 0x080997E6, 0x08073D4Bu);
      }
#endif
      snowball->velX += Div(sine[(snowball->angle << 2) & mask], 1000);
    }
  }
  TIME(0x08073D4A, 0x08073D6C, 0x080997E5u, IW, IW, IW, ROM);
#ifndef MATCHING
  if (gba_clock_swi(0x080997E4, 6, (u32)gSineTable[((snowball->angle << 2) & 0x3FF) + 256], 1000, 0, NULL) == 0)
    TIME(0x080997E6, 0x080997E6, 0x08073D6Fu);
#endif
  snowball->qY += Div(gSineTable[((snowball->angle << 2) & 0x3FF) + 256], 1000);

  TIME(0x08073D6E, 0x08073D80, snowball->life ? 0x08073D83u : 0x08073D87u, IW, IW, IW);
  if (snowball->life) {
    snowball->life--;
    TIME(0x08073D82, 0x08073D84, 0x08073D87u, IW);
  }

  TIME(0x08073D86, 0x08073D9C, 0x0800B799u);
  if (Coll_Player_Projectile(s, worldX, worldY) || snowball->life == 0) {
    goto burst;
  }
  TIME(0x08073D9E, 0x08073DA6, 0x08073DB9u, IW);

  s->x -= gStageCamera.x;
  s->y -= gStageCamera.y;

  TIME(0x08073DB8, 0x08073DDC, 0x08040165u, IW, IW, IW, IW, IW, IW);
  d = EntitySensorCast(worldY, worldX, 1, 8, &rotation, CODE(GetTileHeightAndRotation));

  TIME(0x08073DDE, 0x08073DE2, d > 0 ? 0x08073DE5u : 0x08073E01u);
  if (d > 0) {
    TIME(0x08073DE4, 0x08073DEE, snowball->air ? 0x08073DF5u : 0x08073DF1u, IW);
    if (!snowball->air) snowball->velY = 0;
    snowball->air = 1;
    TIME(0x08073DF4, 0x08073DF6, 0x08073E27u);
    TIME(0x08073E26, 0x08073E2C, 0x08073E7Du, IW, IW);
  } else {
    if (snowball->air) {
      snowball->angle = 0;
      if (snowball->velY > PEN_SNOWBALL_LANDS_HARD) goto burst;
    }

    if (d < 0) snowball->air = 0;

    if (!snowball->air) {
      // a signed byte all through, as the original keeps it: a half turn, 128, is -128 both ways round
      s8 turn;

      if (d < 0) {
        snowball->qY += d << 8;
        snowball->velY = 0;
      } else {
        snowball->velY += d << 6;
      }

      turn = snowball->angle - rotation;
      if (turn < 0) turn = -turn;
      if (turn > 0x3F) goto burst2;

      snowball->angle = rotation;
    }
  }

  if (d >= -5 && d <= 0) {
    if ((u8)(rotation + 0x3F) <= 0x1C || (u8)(rotation + 0x5D) <= 0x1C) {
      goto burst2;
    }
  } else {
#ifndef MATCHING
    TIME(0x08073E7C, 0x08073E80, 0x08073EA1u);
    TIME(0x08073EA0, 0x08073EAC, (u16)(s->x + 60) > 360 ? 0x08073EC5u : 0x08073EAFu, IW);
    if ((u16)(s->x + 60) <= 360) {
      TIME(0x08073EAE, 0x08073EB6, s->y + 60 < 0 ? 0x08073EC5u : 0x08073EB9u, IW);
      if (s->y + 60 >= 0) {
        TIME(0x08073EB8, 0x08073EC2, s->y <= 300 ? 0x08073ED5u : 0x08073EC5u, IW);
      }
    }
#endif
    if ((u16)(s->x + 60) > 360 || s->y + 60 < 0 || s->y > 300) {
      TaskDestroy(gCurTask);
      return;
    }
  }

  TIME(0x08073ED4, 0x08073ED8, 0x080034CDu);
  UpdateSpriteAnimation(s);
  TIME(0x08073EDA, 0x08073EDE, 0x08004159u);
  DisplaySprite(s);
  TIME(0x08073EE0, 0x08073EEE, BACK);
  return;

burst:
  CreatePenMk1SnowballDebris(worldX, worldY);
  TaskDestroy(gCurTask);
  return;

burst2:
  CreatePenMk1SnowballDebris(worldX, worldY);
  TaskDestroy(gCurTask);
}

// the pieces' sprite, in the fixed slot its tiles are loaded into
#define PIECES_DEST ((void *)0x06012620)
#define ANIM_PEN_SNOWBALL_PIECES 429
// how fast a piece is thrown up, and how much gravity slows it a frame, in 256ths of a pixel a frame
#define PIECES_THROW_UP (-960)
#define PIECES_GRAVITY 60

/** The pieces a snowball breaks into: its sprite, how fast up it was thrown, where the two pieces are in
 *  256ths of a pixel, and the floor distance it started with, kept but never used. */
struct PenSnowballPieces {
  /* 0x00 */ struct Sprite s;
  /* 0x30 */ s16 velX;
  /* 0x32 */ s16 velY;
  /* 0x34 */ s32 unk34;
  /* 0x38 */ s32 unk38;
  /* 0x3C */ s32 qLeft;
  /* 0x40 */ s32 qRight;
  /* 0x44 */ s32 qY;
  /* 0x48 */ u8 filler48[3];
  /* 0x4B */ u8 unk4B;
};

/** CreatePenMk1SnowballDebris, 0x08073EF0: the two pieces a snowball breaks into at a place in the stage, in
 *  pixels: thrown up at 3.75 pixels a frame, one moving a pixel a frame left and the other as far right, their
 *  sprite in its fixed slot in video memory, drawn ninth with priority 2. */
void CreatePenMk1SnowballDebris(s16 x, s16 y) {
  struct Task *t = TaskCreate(CODE(Task_SnowballDebris), sizeof(struct PenSnowballPieces), 0x3000, 0, NULL);
  struct PenSnowballPieces *pieces = TASK_DATA(t);
  struct Sprite *s = &pieces->s;

  pieces->velX = -256;
  pieces->velY = PIECES_THROW_UP;
  pieces->unk34 = 0;
  pieces->unk38 = 0;
  pieces->qLeft = x << 8;
  pieces->qRight = x << 8;
  pieces->qY = y << 8;
  pieces->unk4B = 0;
  pieces->unk38 += EntitySensorCast(y, x, 1, 8, NULL, CODE(GetTileHeightAndRotation));

  s->x = x;
  s->y = y;

  s->graphics.dest = PIECES_DEST;
  s->oamFlags = SPRITE_OAM_ORDER(9);
  s->graphics.size = 0;
  s->graphics.anim = ANIM_PEN_SNOWBALL_PIECES;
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

/** Task_SnowballDebris, 0x08073FE8: the pieces of a broken snowball, falling and spreading a pixel a frame
 *  either way, drawn the same way round twice. Gone once well below the screen. */
void Task_SnowballDebris(void) {
  struct PenSnowballPieces *pieces = TASK_DATA(gCurTask);
  struct Sprite *s = &pieces->s;

  pieces->qLeft += pieces->velX;
  pieces->qRight -= pieces->velX;
  s->x = pieces->qLeft >> 8;
  pieces->velY += PIECES_GRAVITY;
  pieces->qY += pieces->velY;
  s->y = pieces->qY >> 8;

  s->x -= gStageCamera.x;
  s->y -= gStageCamera.y;

  if (s->y > 240) {
    TaskDestroy(gCurTask);
    return;
  }

  UpdateSpriteAnimation(s);
  DisplaySprite(s);
  s->x = (pieces->qRight >> 8) - gStageCamera.x;
  DisplaySprite(s);
}

// Pen's sprite and the tiles it takes
#define ANIM_PEN 426
#define TILES_PEN 6
// its sprite's animations: walking, and throwing
#define PEN_WALKING 0
#define PEN_THROWING 1
// its sprite drawn the other way round, as it walks right
#define SPRITE_FLIP_X 0x400
// how far it walks a frame, in 256ths of a pixel, and the frames before it can throw again. It is not made on Easy.
#define PEN_SPEED 0xA0
#define PEN_RELOAD 60
// how near the player has to be for it to throw, in pixels
#define PEN_SEES 80
// where its snowball leaves from, in pixels from it, and its throw's frames: the snowball on the thirteenth,
// walking on after the sixteenth
#define SNOWBALL_RIGHT 4
#define SNOWBALL_LEFT 6
#define THROW_SPAWNS 13
#define THROW_ENDS 16

/** Pen: its entity and sprite, how far it has walked from its place, how far the ground has moved it up or
 *  down, its speed, the frames of its throw, and the frames before it can throw again. */
struct Pen {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct Sprite s;
  /* 0x3C */ s32 walked;
  /* 0x40 */ s32 groundY;
  /* 0x44 */ s16 speed;
  /* 0x46 */ s16 shooting;
  /* 0x48 */ s16 reload;
};

/** CreateEntity_PenMk1, 0x080736A0: Pen's task for its entity, walking left, and its sprite where it is in the
 *  stage. It is not made in Ice Mountain on Easy. */
void CreateEntity_PenMk1(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t;
  struct Pen *pen;
  struct Sprite *s;

  if ((gCurrentLevel >> 1) == 3 && gLoadedSaveGame.difficultyLevel != 0) return;

  t = TaskCreate(CODE(Task_PenMk1Main), sizeof(struct Pen), 0x2000, 0, CODE(TaskDestructor_EntityShared));
  pen = TASK_DATA(t);
  s = &pen->s;

  pen->base.regionX = regionX;
  pen->base.regionY = regionY;
  pen->base.me = me;
  pen->base.meX = me->x;
  pen->base.id = id;

  pen->speed = -PEN_SPEED;
  pen->walked = 0;
  pen->groundY = 0;
  pen->shooting = 0;
  pen->reload = 0;

  s->x = TO_WORLD_POS(me->x, regionX);
  s->y = TO_WORLD_POS(me->y, regionY);
  SET_MAP_ENTITY_INITIALIZED(me);

  s->graphics.dest = VramMalloc(TILES_PEN);
  s->oamFlags = SPRITE_OAM_ORDER(18);
  s->graphics.size = 0;
  s->graphics.anim = ANIM_PEN;
  s->variant = PEN_WALKING;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = SPRITE_PRIORITY(2);
  UpdateSpriteAnimation(s);
}

/** Task_PenMk1Main, 0x080737C8: Pen walking along its stretch, kept on the ground. At either end it turns, and
 *  in between, once it can throw again, the player within 80 pixels of it makes it stop to throw a snowball.
 *  It goes once its place and its sprite are both off the screen, and when the player beats it. */
void Task_PenMk1Main(void) {
  struct Pen *pen = TASK_DATA(gCurTask);
  struct Sprite *s = &pen->s;
  struct MapEntity *me = pen->base.me;
  s16 placeX, placeY;
  s32 fromX, fromY;
  s16 worldX, worldY;
  s32 dx, dy;

  placeX = TO_WORLD_POS(pen->base.meX, pen->base.regionX);
  placeY = TO_WORLD_POS(me->y, pen->base.regionY);

  fromX = placeX;
  fromY = placeY;

  pen->walked += pen->speed;

  worldX = fromX + (pen->walked >> 8);
  worldY = fromY + pen->groundY;

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  if (IS_OUT_OF_DISPLAY_RANGE(fromX, fromY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, pen->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  if (Coll_Player_Enemy_Attack(s, worldX, worldY)) {
    TaskDestroy(gCurTask);
    return;
  }

  pen->groundY += EntitySensorCast(worldY, worldX, 1, 8, NULL, CODE(GetTileHeightAndRotation));

  dx = (gStagePlayer.x >> 8) - worldX;
  dx = dx * dx;
  dy = (gStagePlayer.y >> 8) - worldY;
  dy = dy * dy;

  if ((pen->walked >> 8) <= ((s8)me->d[0] + 1) * 8) {
    if (~s->frameFlags & SPRITE_FLIP_X) {
      s->frameFlags |= SPRITE_FLIP_X;
      pen->speed = PEN_SPEED;
    }
  } else if ((pen->walked >> 8) >= ((s8)me->d[0] + me->d[2]) * 8) {
    if (s->frameFlags & SPRITE_FLIP_X) {
      s->frameFlags &= ~SPRITE_FLIP_X;
      pen->speed = -PEN_SPEED;
    }
  } else if (pen->reload != 0) {
    pen->reload--;
  } else if (dx + dy < PEN_SEES * PEN_SEES) {
    pen->shooting = 0;
    pen->reload = PEN_RELOAD;
    s->variant = PEN_THROWING;
    s->prevVariant = 0xFF;
    gCurTask->main = CODE(Task_PenMk1Throw);
  }

  UpdateSpriteAnimation(s);
  DisplaySprite(s);
}

/** Task_PenMk1Throw, 0x080739CC: Pen throwing where it stopped, kept on the ground twice a frame from the same
 *  place, its snowball sliding off on the thirteenth frame the way it faces, and walking on after the
 *  sixteenth. It goes as when walking, off the screen or beaten. */
void Task_PenMk1Throw(void) {
  struct Pen *pen = TASK_DATA(gCurTask);
  struct Sprite *s = &pen->s;
  struct MapEntity *me = pen->base.me;
  s16 placeX, placeY;
  s32 fromX, fromY;
  u8 rotation;
  s16 worldY, worldX;

  placeX = TO_WORLD_POS(pen->base.meX, pen->base.regionX);
  placeY = TO_WORLD_POS(me->y, pen->base.regionY);

  fromX = placeX;
  fromY = placeY;

  worldX = fromX + (pen->walked >> 8);
  worldY = fromY + pen->groundY;

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  pen->groundY += EntitySensorCast(worldY, worldX, 1, 8, &rotation, CODE(GetTileHeightAndRotation));

  pen->shooting++;

  if (IS_OUT_OF_DISPLAY_RANGE(fromX, fromY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, pen->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  if (Coll_Player_Enemy_Attack(s, worldX, worldY)) {
    TaskDestroy(gCurTask);
    return;
  }

  if (pen->shooting == THROW_SPAWNS) {
    if (s->frameFlags & SPRITE_FLIP_X) {
      CreatePenMk1Snowball(worldX + SNOWBALL_RIGHT, worldY, 1);
    } else {
      CreatePenMk1Snowball(worldX - SNOWBALL_LEFT, worldY, 0);
    }
  }

#ifndef MATCHING
  // Bug fixes: throwing, it is kept on the ground once a frame, where the cartridge does it a second time from the
  // same place (pen.js)
  if (!sa_fixes_on())
#endif
  pen->groundY += EntitySensorCast(worldY, worldX, 1, 8, &rotation, CODE(GetTileHeightAndRotation));

  if (pen->shooting > THROW_ENDS) {
    pen->shooting = 0;
    s->prevVariant = 0xFF;
    s->variant = PEN_WALKING;
    gCurTask->main = CODE(Task_PenMk1Main);
  }

  UpdateSpriteAnimation(s);
  DisplaySprite(s);
}
