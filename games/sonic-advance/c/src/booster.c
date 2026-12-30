// The boosters: arrows on the ground that send a character running past them off at full speed, the way they point.
#include "core.h"
#include "bouncers.h"
#include "stage_objects.h"
#include "task.h"
#include "extra_hooks.h"
#include "time.h"

/** The booster's task: its entity, its sprite, and whether it points left. */
struct Booster {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct Sprite s;
  /* 0x3C */ u8 pointsLeft;
};

/** A box around a place: how far it reaches left, up, right and down. */
struct Box8 {
  /* 0x00 */ s8 left;
  /* 0x01 */ s8 top;
  /* 0x02 */ s8 right;
  /* 0x03 */ s8 bottom;
};

void Player_TransitionCancelFlyingAndBoost(struct StagePlayer *p);
void VramFree(void *addr);

// their sprites, and their sizes in tiles: flat, on a slight slope, on a wall, and on a steep slope either way
#define ANIM_BOOSTER 471
#define ANIM_BOOSTER_WALL 472
#define ANIM_BOOSTER_STEEP 571
#define ANIM_BOOSTER_STEEP_2 570
#define TILES_BOOSTER 8
#define TILES_BOOSTER_SLOPE 12
#define TILES_BOOSTER_WALL 8
#define TILES_BOOSTER_STEEP 12
// the sprite drawn the other way round
#define SPRITE_FLIP_X 0x400
// the sound of a boost
#define SE_BOOSTER 172
#define MOVESTATE_FACING_LEFT 0x1
#define MOVESTATE_IN_AIR 0x2
#define MOVESTATE_DEAD 0x80
// what a character was doing that a boost turns into running, unless it was curled up
#define CHARSTATE_WALK_A 4
#define CHARSTATE_SPINATTACK 5
#define CHARSTATE_SPINDASH 6
#define CHARSTATE_7 7
#define CHARSTATE_BRAKE 9
// below this speed a character is sent off at the boost's, in 256ths of a pixel a frame
#define BOOST_BELOW 0x900
#define BOOST_SPEED 0xC00

/** Whether two boxes, each around its place, touch or overlap. */
#define BOX_LEFT(x, box) ((x) + (box).left)
#define BOX_RIGHT(x, box) (BOX_LEFT(x, box) + ((box).right - (box).left))
#define BOX_TOP(y, box) ((y) + (box).top)
#define BOX_BOTTOM(y, box) (BOX_TOP(y, box) + ((box).bottom - (box).top))
#define BOXES_TOUCH(x0, y0, b0, x1, y1, b1)                                                          \
  (((BOX_LEFT(x0, b0) <= BOX_LEFT(x1, b1) && BOX_RIGHT(x0, b0) >= BOX_LEFT(x1, b1))                  \
    || (BOX_LEFT(x0, b0) >= BOX_LEFT(x1, b1) && BOX_RIGHT(x1, b1) >= BOX_LEFT(x0, b0)))              \
   && ((BOX_TOP(y0, b0) <= BOX_TOP(y1, b1) && BOX_BOTTOM(y0, b0) >= BOX_TOP(y1, b1))                 \
       || (BOX_TOP(y0, b0) >= BOX_TOP(y1, b1) && BOX_BOTTOM(y1, b1) >= BOX_TOP(y0, b0))))

/** The booster's task for the entity a CreateEntity_Booster is given, with the sprite and its variant given, and where
 *  it is in the stage, pointing left when the entity's second number says so. */
#define CREATE_BOOSTER(tiles, animId, spriteVariant)                                                                 \
  {                                                                                                              \
    struct Task *t = TaskCreate(CODE(Task_Booster), sizeof(struct Booster), 0x2000, 0,                           \
                                CODE(TaskDestructor_Booster));                                                   \
    struct Booster *booster = TASK_DATA(t);                                                                      \
    struct Sprite *s = &booster->s;                                                                              \
                                                                                                                 \
    booster->base.regionX = regionX;                                                                             \
    booster->base.regionY = regionY;                                                                             \
    booster->base.me = me;                                                                                       \
    booster->base.meX = me->x;                                                                                   \
    booster->base.id = id;                                                                                       \
                                                                                                                 \
    booster->pointsLeft = me->d[1];                                                                              \
                                                                                                                 \
    s->x = TO_WORLD_POS(me->x, regionX);                                                                         \
    s->y = TO_WORLD_POS(me->y, regionY);                                                                         \
                                                                                                                 \
    SET_MAP_ENTITY_INITIALIZED(me);                                                                              \
                                                                                                                 \
    s->graphics.dest = VramMalloc(tiles);                                                                        \
    s->graphics.anim = animId;                                                                                   \
    s->variant = spriteVariant;                                                                                  \
                                                                                                                 \
    s->oamFlags = SPRITE_OAM_ORDER(18);                                                                          \
    s->graphics.size = 0;                                                                                        \
    s->animCursor = 0;                                                                                           \
    s->qAnimDelay = 0;                                                                                           \
    s->prevVariant = 0xFF;                                                                                       \
    s->animSpeed = SPRITE_ANIM_SPEED_1;                                                                          \
    s->palId = 0;                                                                                                \
    s->hitboxes[0].index = -1;                                                                                   \
    s->frameFlags = SPRITE_PRIORITY(2);                                                                          \
                                                                                                                 \
    if (booster->pointsLeft != 0) {                                                                              \
      s->frameFlags |= SPRITE_FLIP_X;                                                                            \
      s->frameFlags |= SPRITE_PRIORITY(2);                                                                       \
    }                                                                                                            \
  }

/** CreateEntity_Booster, 0x08076648: a booster on flat ground. */
void CreateEntity_Booster(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  CREATE_BOOSTER(TILES_BOOSTER, ANIM_BOOSTER, 0);
}

/** CreateEntity_Booster_SlightLeft, 0x08076754: a booster on ground that slopes up a little to the left. */
void CreateEntity_Booster_SlightLeft(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  CREATE_BOOSTER(TILES_BOOSTER_SLOPE, ANIM_BOOSTER, 2);
}

/** CreateEntity_Booster_SlightRight, 0x08076860: a booster on ground that slopes up a little to the right. */
void CreateEntity_Booster_SlightRight(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  CREATE_BOOSTER(TILES_BOOSTER_SLOPE, ANIM_BOOSTER, 1);
}

/** CreateEntity_Booster_Wall, 0x0807696C: a booster on a wall. */
void CreateEntity_Booster_Wall(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  CREATE_BOOSTER(TILES_BOOSTER_WALL, ANIM_BOOSTER_WALL, 0);
}

/** CreateEntity_Booster_Steep, 0x08076A78: a booster on a steep slope. */
void CreateEntity_Booster_Steep(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  CREATE_BOOSTER(TILES_BOOSTER_STEEP, ANIM_BOOSTER_STEEP, 0);
}

/** CreateEntity_Booster_Steep2, 0x08076B84: a booster on a steep slope the other way. */
void CreateEntity_Booster_Steep2(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  CREATE_BOOSTER(TILES_BOOSTER_STEEP, ANIM_BOOSTER_STEEP_2, 0);
}

/** Task_Booster, 0x08076C90: a frame of the booster: each character alive on the ground touching it, with its sound,
 *  is sent running the way it points, at 12 pixels a frame unless already faster than 9, and no longer braking. Off
 *  the screen it goes. */
void Task_Booster(void) {
  s16 worldX, worldY;
  struct Sprite *s;
  struct MapEntity *me;
  struct Booster *booster;
  s32 i;

  booster = TASK_DATA(gCurTask);
  s = &booster->s;
  me = booster->base.me;

  worldX = TO_WORLD_POS(booster->base.meX, booster->base.regionX);
  worldY = TO_WORLD_POS(me->y, booster->base.regionY);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  TIME(0x08076C90, 0x08076CF8, 0x08076D15u, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  i = 0;
  do {
#ifndef MATCHING
    if (i == 0) {
      TIME(0x08076D14, 0x08076D1C, (PLAYER_AT(0).moveState & MOVESTATE_DEAD) ? 0x08076D1Fu : 0x08076D21u, IW);
      if (PLAYER_AT(0).moveState & MOVESTATE_DEAD) TIME(0x08076D1E, 0x08076D1E, 0x080771D1u);
    }
#endif
    if (!(PLAYER_AT(i).moveState & MOVESTATE_DEAD)) {
      // the character's own box: left, top, right and bottom of where it is
      s8 box[4] = { -(PLAYER_AT(i).unkE + 5), (1 - PLAYER_AT(i).unkF), +(PLAYER_AT(i).unkE + 5),
                    (PLAYER_AT(i).unkF - 1) };
#ifndef MATCHING
      if (i == 0) {
        TIME(0x08076D20, 0x08076D24, 0x08076D2Bu);
        TIME(0x08076D2A, 0x08076D38, 0x08076D3Fu, IW, IW);
        TIME(0x08076D3E, 0x08076D4C, 0x08076D53u, IW, IW);
        TIME(0x08076D52, 0x08076D5E, 0x08076D65u, IW, IW);
        TIME(0x08076D64, 0x08076D76, 0x0809B2C5u, IW, IW);
        TIME(0x0809B2C4, 0x0809B2CE, 0x0809B305u);
        TIME(0x0809B304, 0x0809B30C, 0x0809B30Fu);
        TIME(0x0809B30E, 0x0809B30E, 0x0809B311u);
        TIME(0x0809B310, 0x0809B31C, 0x0809B311u, IW, IW);
        TIME(0x0809B310, 0x0809B31C, 0x0809B311u, IW, IW);
        TIME(0x0809B310, 0x0809B31C, 0x0809B311u, IW, IW);
        TIME(0x0809B310, 0x0809B31C, 0x0809B31Fu, IW, IW);
        TIME(0x0809B31E, 0x0809B320, 0x08076D79u);
        TIME(0x08076D78, 0x08076D94, 0x08076DA3u, IW, IW);
        {
          struct Box8 *b = (struct Box8 *)&box;
          s32 px = PLAYER_AT(0).x >> 8;
          if (worldX + s->hitboxes[0].left <= px + b->left) {
            TIME(0x08076DA2, 0x08076DAA, 0x08076DADu, IW);
            TIME(0x08076DAC, 0x08076DC4, 0x08076DCBu, IW, IW);
            if (worldX + s->hitboxes[0].right < px + b->left) {
              TIME(0x08076DCA, 0x08076DD2, 0x08076DD5u, IW);
              TIME(0x08076DD4, 0x08076DE8, 0x08076DF7u, IW, IW);
              if (worldX + s->hitboxes[0].left >= px + b->left) {
                TIME(0x08076DF6, 0x08076DFE, 0x08076E03u, IW);
              } else {
                TIME(0x08076DF6, 0x08076E00, 0x080771D1u, IW);
              }
            }
          } else {
            TIME(0x08076DA2, 0x08076DAA, 0x08076DD5u, IW);
            TIME(0x08076DD4, 0x08076DE8, 0x08076DF7u, IW, IW);
            if (worldX + s->hitboxes[0].left >= px + b->left) {
              TIME(0x08076DF6, 0x08076DFE, 0x08076E03u, IW);
            } else {
              TIME(0x08076DF6, 0x08076E00, 0x080771D1u, IW);
            }
          }
        }
      }
#endif

      if (BOXES_TOUCH(worldX, worldY, s->hitboxes[0], PLAYER_AT(i).x >> 8, PLAYER_AT(i).y >> 8,
                      (*((struct Box8 *)&box)))) {
        if (!(PLAYER_AT(i).moveState & MOVESTATE_IN_AIR)) {
          Player_TransitionCancelFlyingAndBoost(&PLAYER_AT(i));

          m4aSongNumStart(SE_BOOSTER);

          if (s->frameFlags & SPRITE_FLIP_X) {
            if ((s8)PLAYER_AT(i).unk40 == CHARSTATE_BRAKE) {
              PLAYER_AT(i).unk40 = CHARSTATE_WALK_A;
            }

            if (((s8)PLAYER_AT(i).unk40 != CHARSTATE_SPINATTACK) && ((s8)PLAYER_AT(i).unk40 != CHARSTATE_SPINDASH)
                && ((s8)PLAYER_AT(i).unk40 != CHARSTATE_7)) {
              PLAYER_AT(i).unk40 = CHARSTATE_WALK_A;
            }
            PLAYER_AT(i).moveState |= MOVESTATE_FACING_LEFT;
            if (PLAYER_AT(i).speedGroundX > -BOOST_BELOW) {
              PLAYER_AT(i).speedGroundX = -BOOST_SPEED;
              PLAYER_AT(i).speedAirX = -BOOST_SPEED;
            }

            PLAYER_AT(i).unk3E = 0;
          } else {
            if ((s8)PLAYER_AT(i).unk40 == CHARSTATE_BRAKE) {
              PLAYER_AT(i).unk40 = CHARSTATE_WALK_A;
            }

            if (((s8)PLAYER_AT(i).unk40 != CHARSTATE_SPINATTACK) && ((s8)PLAYER_AT(i).unk40 != CHARSTATE_SPINDASH)
                && ((s8)PLAYER_AT(i).unk40 != CHARSTATE_7)) {
              PLAYER_AT(i).unk40 = CHARSTATE_WALK_A;
            }

            PLAYER_AT(i).moveState &= ~MOVESTATE_FACING_LEFT;

            if (PLAYER_AT(i).speedGroundX < +BOOST_BELOW) {
              PLAYER_AT(i).speedGroundX = +BOOST_SPEED;
              PLAYER_AT(i).speedAirX = +BOOST_SPEED;
            }

            PLAYER_AT(i).unk3E = 0;
          }
#ifndef MATCHING
          sa_boost_enter(&PLAYER_AT(i));
#endif
        }
      }
    }
  } while (++i < (s8)gUnknown_03005088);
  TIME(0x080771D0, 0x080771DC, 0x080771E1u, IW);

  TIME(0x080771E0, 0x080771EE, (u16)(s->x + 128) > 496 ? 0x08077209u : 0x080771F1u, IW);
#ifndef MATCHING
  if ((u16)(s->x + 128) <= 496) {
    TIME(0x080771F0, 0x080771FA, s->y + 128 < 0 ? 0x08077209u : 0x080771FDu, IW);
    if (s->y + 128 >= 0) {
      TIME(0x080771FC, 0x08077206, s->y <= 288 ? 0x08077229u : 0x08077209u, IW);
    }
  }
#endif
  if (IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, booster->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  TIME(0x08077228, 0x0807722C, 0x080034CDu);
  UpdateSpriteAnimation(s);
  TIME(0x0807722E, 0x08077232, 0x08004159u);
  DisplaySprite(s);
  TIME(0x08077234, 0x08077242, BACK);
}

/** TaskDestructor_Booster, 0x08077244: the booster gone, its tiles given back. */
void TaskDestructor_Booster(struct Task *t) {
  struct Booster *booster = TASK_DATA(t);
  VramFree(booster->s.graphics.dest);
}
