// Casino Paradise's round bumper that goes around in a circle: it throws a character straight away from it for 10
// points, and shakes for a moment. The one that swings along a line is in bumpers_a.c.
#include "core.h"
#include "sprite.h"
#include "stage.h"
#include "stage_init.h"
#include "stage_objects.h"
#include "task.h"
#include "extra_hooks.h"

u32 Coll_Player_Entity_Intersection(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p);
void Player_TransitionCancelFlyingAndBoost(struct StagePlayer *p);
s16 sa2__sub_8004418(s16 x, s16 y);
s32 Div(s32 num, s32 denom);

#define ANIM_BUMPER_ROUND 485
#define TILES_BUMPER_ROUND ((void *)(OBJ_VRAM0 + 0x2E20))
#define SE_BUMPER 183
#define SPRITE_FLAG_X_FLIP 0x400
// a player's state: in the air, curled up, standing on an object, turning with its run, dead, and held by an object
#define MOVESTATE_IN_AIR 0x2
#define MOVESTATE_SPIN_ATTACK 0x4
#define MOVESTATE_STOOD_ON_OBJ 0x8
#define MOVESTATE_FLIP_WITH_MOVE_DIR 0x10
#define MOVESTATE_DEAD 0x80
#define MOVESTATE_100 0x100
#define MOVESTATE_IA_OVERRIDE 0x400000
// the characters that fly or glide, and the pose of a character curled up
#define CHARACTER_TAILS 1
#define CHARACTER_KNUCKLES 2
#define CHARSTATE_SPINATTACK 5
// the speed the throw is divided down by, and the smallest it leaves across
#define ROUND_DIVISOR 15
#define ROUND_LEAST_X 8
// the points it gives, the points a life is given for, and the jingle of a life
#define ROUND_SCORE 10
#define SCORE_PER_LIFE 50000
#define MUSIC_REQUEST_LIFE 0x10
#define gStageTime gUnknown_03005120

extern const s16 gSineTable[];
#define SIN(angle) (gSineTable[(angle)])
#define COS(angle) (gSineTable[(angle) + 256])

/** The character's box as small as a ball's, 6 pixels wide and 9 high from its middle. */
#define CURL_UP(p)  \
  {                 \
    (p)->unkE = 6;  \
    (p)->unkF = 9;  \
  }

/** The bumper's task: its entity, its sprite, where on its way it starts, how far it is from its place each way, in
 *  256ths of a pixel, which way round it goes, how wide, how fast, and the frames since it was hit. */
struct BumperB {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct Sprite s;
  /* 0x3C */ u16 phase;
  /* 0x40 */ s32 qOffsetX;
  /* 0x44 */ s32 qOffsetY;
  /* 0x48 */ s16 unk48;
  /* 0x4A */ s16 unk4A;
  /* 0x4C */ u16 unk4C;
  /* 0x4E */ u8 clockwise;
  /* 0x4F */ u8 radius;
  /* 0x50 */ u8 speed;
  /* 0x51 */ u8 shakeFrames;
};

void Task_BumperRound_CircularMov(void);
void Task_BumperRound_CircularMov2(void);
bool32 BumperCheckCollAndPosB(struct BumperB *bumper, struct Sprite *s, s32 worldX, s32 worldY);

/** CreateEntity_BumperRound_CircularMov, 0x08079650: the task of a round bumper that goes around its entity: its
 *  fourth and third numbers say how wide and which way round, its second how fast, and its first where it starts. */
void CreateEntity_BumperRound_CircularMov(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t = TaskCreate(CODE(Task_BumperRound_CircularMov), sizeof(struct BumperB), 0x2000, 0, NULL);
  struct BumperB *bumper = TASK_DATA(t);
  struct Sprite *s = &bumper->s;

  bumper->base.regionX = regionX;
  bumper->base.regionY = regionY;
  bumper->base.me = me;
  bumper->base.meX = me->x;
  bumper->base.id = id;

  bumper->qOffsetX = 0;
  bumper->qOffsetY = 0;
  bumper->unk48 = 0;
  bumper->unk4A = 0;

  { // Circ
    bumper->phase = (((s8)me->d[0] & 0x7) << 8);
    bumper->speed = (s8)me->d[1];
    bumper->shakeFrames = 0;
    bumper->unk4C = 0;

    if (me->d[2] > me->d[3]) {
      bumper->radius = me->d[2];
      bumper->clockwise = 1;
    } else {
      bumper->radius = me->d[3];
      bumper->clockwise = 0;
    }

    if ((s8)me->d[0] == 0) {
      bumper->unk48 = 0;
    }
  }

  s->x = TO_WORLD_POS(me->x, regionX);
  s->y = TO_WORLD_POS(me->y, regionY);

  SET_MAP_ENTITY_INITIALIZED(me);

  s->graphics.dest = TILES_BUMPER_ROUND;
  s->oamFlags = SPRITE_OAM_ORDER(18);
  s->graphics.size = 0;
  s->graphics.anim = ANIM_BUMPER_ROUND;
  s->variant = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = -1;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = SPRITE_PRIORITY(2);
  UpdateSpriteAnimation(s);
}

/** Task_BumperRound_CircularMov, 0x080797A0: a frame of the round bumper on its way around: a character touching it
 *  is thrown, and it starts to shake. Off the screen it goes. */
void Task_BumperRound_CircularMov(void) {
  struct BumperB *bumper = TASK_DATA(gCurTask);
  struct Sprite *s = &bumper->s;
  struct MapEntity *me = bumper->base.me;
  s16 worldX, worldY;

  if (bumper->clockwise != 0) {
    bumper->qOffsetX = (SIN((((+(s8)me->d[1] * gStageTime) + bumper->phase) & 0x7FF) >> 1)) * bumper->radius;
    bumper->qOffsetY = (COS((((+((s8)me->d[1]) * gStageTime) + bumper->phase) & 0x7FF) >> 1)) * bumper->radius;
  } else {
    bumper->qOffsetX = (SIN((((-(s8)me->d[1] * gStageTime) + bumper->phase) & 0x7FF) >> 1)) * bumper->radius;
    bumper->qOffsetY = (COS((((-((s8)me->d[1]) * gStageTime) + bumper->phase) & 0x7FF) >> 1)) * bumper->radius;
  }

  worldX = TO_WORLD_POS(bumper->base.meX, bumper->base.regionX);
  worldY = TO_WORLD_POS(me->y, bumper->base.regionY);

  s->x = worldX - gStageCamera.x + ((bumper->qOffsetX >> 8) >> 3);
  s->y = worldY - gStageCamera.y + ((bumper->qOffsetY >> 8) >> 3);

  if (BumperCheckCollAndPosB(bumper, s, worldX, worldY)) {
    gCurTask->main = CODE(Task_BumperRound_CircularMov2);
  }

  if (IS_OUT_OF_DISPLAY_RANGE(worldX, worldY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, bumper->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  s->y += SIN(bumper->unk4C) >> 12;

  DisplaySprite(s);
}

/** Task_BumperRound_CircularMov2, 0x0807996C: a frame of the round bumper shaking, for 8 frames after a throw, still
 *  on its way around. */
void Task_BumperRound_CircularMov2(void) {
  struct BumperB *bumper = TASK_DATA(gCurTask);
  struct Sprite *s = &bumper->s;
  struct MapEntity *me = bumper->base.me;
  s16 worldX, worldY;

  if (++bumper->shakeFrames > 8) {
    gCurTask->main = CODE(Task_BumperRound_CircularMov);
  }

  if (bumper->clockwise != 0) {
    bumper->qOffsetX = (SIN((((+(s8)me->d[1] * gStageTime) + bumper->phase) & 0x7FF) >> 1)) * bumper->radius;
    bumper->qOffsetY = (COS((((+((s8)me->d[1]) * gStageTime) + bumper->phase) & 0x7FF) >> 1)) * bumper->radius;
  } else {
    bumper->qOffsetX = (SIN((((-(s8)me->d[1] * gStageTime) + bumper->phase) & 0x7FF) >> 1)) * bumper->radius;
    bumper->qOffsetY = (COS((((-((s8)me->d[1]) * gStageTime) + bumper->phase) & 0x7FF) >> 1)) * bumper->radius;
  }

  worldX = TO_WORLD_POS(bumper->base.meX, bumper->base.regionX);
  worldY = TO_WORLD_POS(me->y, bumper->base.regionY);

  s->x = worldX - gStageCamera.x + ((bumper->qOffsetX >> 3) >> 8) - (COS(bumper->shakeFrames * 128) >> 12);
  s->y = worldY - gStageCamera.y + ((bumper->qOffsetY >> 3) >> 8) + (SIN(bumper->shakeFrames * 128) >> 12);

  BumperCheckCollAndPosB(bumper, s, worldX, worldY);

  if (IS_OUT_OF_DISPLAY_RANGE(worldX, worldY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, bumper->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  s->y += SIN(bumper->unk4C) >> 12;

  DisplaySprite(s);
}

/** BumperCheckCollAndPosB, 0x08079B80: each character alive touching the round bumper where it is: curled up in the
 *  air, off any object, and thrown straight away from its place for 10 points. */
bool32 BumperCheckCollAndPosB(struct BumperB *bumper, struct Sprite *s, s32 worldX, s32 worldY) {
  s32 i;
  bool32 result = FALSE;
  s32 rot;

  i = 0;
  do {
    if (!(PLAYER_AT(i).moveState & MOVESTATE_DEAD)) {
      if (Coll_Player_Entity_Intersection(s, worldX + ((bumper->qOffsetX >> 3) >> 8), worldY + ((bumper->qOffsetY >> 3) >> 8), &PLAYER_AT(i))) {
        if (((PLAYER_AT(i).character == CHARACTER_TAILS) || (PLAYER_AT(i).character == CHARACTER_KNUCKLES))
          && (s8)PLAYER_AT(i).unk3D != 0) {
          Player_TransitionCancelFlyingAndBoost(&PLAYER_AT(i));
          PLAYER_AT(i).unk40 = CHARSTATE_SPINATTACK;
        }

        PLAYER_AT(i).moveState &= ~MOVESTATE_STOOD_ON_OBJ;
        PLAYER_AT(i).moveState |= MOVESTATE_IN_AIR;
        PLAYER_AT(i).moveState &= ~MOVESTATE_100;
        PLAYER_AT(i).moveState |= MOVESTATE_SPIN_ATTACK;
        PLAYER_AT(i).moveState &= ~MOVESTATE_FLIP_WITH_MOVE_DIR;

        CURL_UP(&PLAYER_AT(i));

        rot = sa2__sub_8004418(
          ((PLAYER_AT(i).y) >> 8) - worldY - (bumper->qOffsetY >> 8),
          ((PLAYER_AT(i).x) >> 8) - worldX - (bumper->qOffsetX >> 8));

        PLAYER_AT(i).speedAirX = Div(COS(rot), ROUND_DIVISOR);
        PLAYER_AT(i).speedGroundX = Div(COS(rot), ROUND_DIVISOR);
        PLAYER_AT(i).speedAirY = Div(SIN(rot), ROUND_DIVISOR);

        if (PLAYER_AT(i).speedAirX == 0) {
          PLAYER_AT(i).speedAirX = ROUND_LEAST_X;
        }

        {
          s32 before = gUnknown_03005030;
          gUnknown_03005030 += ROUND_SCORE;
          if (Div(gUnknown_03005030, SCORE_PER_LIFE) != Div(before, SCORE_PER_LIFE) && gGameMode == 0) {
#ifndef MATCHING
            // with the bugs fixed the lives stop at 255, where the cartridge's go round to 0
            if (sa_fixes_on()) gUnknown_03005024 = sa_fixes_life_more(gUnknown_03005024); else
#endif
            gUnknown_03005024++;
            gUnknown_03005040[3] = MUSIC_REQUEST_LIFE;
          }
        }

        m4aSongNumStart(SE_BUMPER);

        bumper->shakeFrames = 0;
        result = TRUE;
      }
    }
  } while (++i < (s8)gUnknown_03005088);

  return result;
}
