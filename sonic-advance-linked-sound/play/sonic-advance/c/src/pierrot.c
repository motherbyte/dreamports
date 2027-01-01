// The Pierrot: a clown balanced on a ball that rolls to and fro along its stretch of ground, turning at each end. Its
// ball hurts a player who runs into it, and throws a player who rolls into it back the way they came.
#include "core.h"
#include "sprite.h"
#include "stage_init.h"
#include "stage_objects.h"
#include "task.h"
#include "pierrot.h"
#include "extra_hooks.h"
#include "time_pierrot.h"

u32 Coll_Player_Enemy_Attack(struct Sprite *s, s16 x, s16 y);
u32 Coll_DamagePlayer(struct StagePlayer *p);
void TaskDestructor_EntityShared(struct Task *t);
s32 EntitySensorCast(s32 pos, s32 other, s32 layer, s32 step, u8 *outRotation,
                     s32 (*func)(s32 pos, s32 other, u32 layer, u8 *outRotation));

// the player's body sprite
extern struct PlayerSpriteInfo gUnknown_03005BE0;

// its sprite and the tiles it takes
#define ANIM_PIERROT 418
#define TILES_PIERROT 36
// its sprite drawn the other way round, as it rolls right
#define SPRITE_FLIP_X 0x400
// how far it rolls a frame, in 256ths of a pixel
#define PIERROT_SPEED 0xA0
// how far above its place on the ground its sprite is, in pixels
#define PIERROT_ABOVE 48
// a player's state: facing left, curled up, and beaten
#define MOVESTATE_FACING_LEFT 0x1
#define MOVESTATE_SPIN_ATTACK 0x4
#define MOVESTATE_DEAD 0x80

// a box's sides from where its sprite is
#define BOX_LEFT(x, box) ((x) + (box).left)
#define BOX_RIGHT(x, box) (BOX_LEFT(x, box) + ((box).right - (box).left))
#define BOX_TOP(y, box) ((y) + (box).top)
#define BOX_BOTTOM(y, box) (BOX_TOP(y, box) + ((box).bottom - (box).top))
// whether two boxes touch: across, then down, each with either one first
#define BOXES_TOUCH(x0, y0, b0, x1, y1, b1)                                                          \
  (((BOX_LEFT(x0, b0) <= BOX_LEFT(x1, b1) && BOX_RIGHT(x0, b0) >= BOX_LEFT(x1, b1))                  \
    || (BOX_LEFT(x0, b0) >= BOX_LEFT(x1, b1) && BOX_RIGHT(x1, b1) >= BOX_LEFT(x0, b0)))              \
   && ((BOX_TOP(y0, b0) <= BOX_TOP(y1, b1) && BOX_BOTTOM(y0, b0) >= BOX_TOP(y1, b1))                 \
       || (BOX_TOP(y0, b0) >= BOX_TOP(y1, b1) && BOX_BOTTOM(y1, b1) >= BOX_TOP(y0, b0))))

/** The Pierrot's task: its entity, its sprite with its ball's box, how far it has rolled from its place, in 256ths
 *  of a pixel, its speed, and how far the ground has moved it up or down. */
struct Pierrot {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct Sprite s;
  /* 0x3C */ struct Hitbox reserved;   // its ball's box, s.hitboxes[1]
  /* 0x44 */ s32 rolled;
  /* 0x48 */ s16 speed;
  /* 0x4A */ s16 groundY;
};

/** CreateEntity_Pierrot, 0x0806D978: the Pierrot's task for its entity, rolling left, and its sprite where it is in
 *  the stage. */
void CreateEntity_Pierrot(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t;
  struct Pierrot *pierrot;
  struct Sprite *s;

  t = TaskCreate(CODE(Task_Pierrot), sizeof(struct Pierrot), 0x2000, 0, CODE(TaskDestructor_EntityShared));

  pierrot = TASK_DATA(t);
  s = &pierrot->s;

  pierrot->base.regionX = regionX;
  pierrot->base.regionY = regionY;
  pierrot->base.me = me;
  pierrot->base.meX = me->x;
  pierrot->base.id = id;
  pierrot->speed = -PIERROT_SPEED;
  pierrot->rolled = 0;
  pierrot->groundY = 0;

  s->x = TO_WORLD_POS(me->x, regionX);
  s->y = TO_WORLD_POS(me->y, regionY);

  SET_MAP_ENTITY_INITIALIZED(me);
  s->graphics.dest = VramMalloc(TILES_PIERROT);
  s->oamFlags = SPRITE_OAM_ORDER(18);
  s->graphics.size = 0;
  s->graphics.anim = ANIM_PIERROT;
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

// (for the console's time: what each choice of the Pierrot's task came to, `beaten` whether the player beat it)
#define PIERROT_TIME(beaten)                                                                                                                   \
  TIME_WALK(pierrotRuns, at,                                                                                                                   \
            TIME_PLACE(fromX, fromY, s->x, s->y) | TIME_IF(PIERROT_DEAD, gStagePlayer.moveState & MOVESTATE_DEAD)                              \
             | TIME_IF(PIERROT_HAS_BALL, s->hitboxes[1].index != -1)                                                                           \
             | TIME_IF(PIERROT_X_PAST, BOX_LEFT(worldX, s->hitboxes[1]) > BOX_LEFT(gStagePlayer.x >> 8, gUnknown_03005BE0.s.hitboxes[0]))      \
             | TIME_IF(PIERROT_X_REACHES, BOX_RIGHT(worldX, s->hitboxes[1]) >= BOX_LEFT(gStagePlayer.x >> 8, gUnknown_03005BE0.s.hitboxes[0])) \
             | TIME_IF(PIERROT_X_SHORT, BOX_LEFT(worldX, s->hitboxes[1]) < BOX_LEFT(gStagePlayer.x >> 8, gUnknown_03005BE0.s.hitboxes[0]))     \
             | TIME_IF(PIERROT_X_MISSED, BOX_RIGHT(gStagePlayer.x >> 8, gUnknown_03005BE0.s.hitboxes[0]) < BOX_LEFT(worldX, s->hitboxes[1]))   \
             | TIME_IF(PIERROT_Y_PAST, BOX_TOP(worldY, s->hitboxes[1]) > BOX_TOP(gStagePlayer.y >> 8, gUnknown_03005BE0.s.hitboxes[0]))        \
             | TIME_IF(PIERROT_Y_REACHES, BOX_BOTTOM(worldY, s->hitboxes[1]) >= BOX_TOP(gStagePlayer.y >> 8, gUnknown_03005BE0.s.hitboxes[0])) \
             | TIME_IF(PIERROT_Y_SHORT, BOX_TOP(worldY, s->hitboxes[1]) < BOX_TOP(gStagePlayer.y >> 8, gUnknown_03005BE0.s.hitboxes[0]))       \
             | TIME_IF(PIERROT_Y_MISSED, BOX_BOTTOM(gStagePlayer.y >> 8, gUnknown_03005BE0.s.hitboxes[0]) < BOX_TOP(worldY, s->hitboxes[1]))   \
             | TIME_IF(PIERROT_CURLED, gStagePlayer.moveState & MOVESTATE_SPIN_ATTACK)                                                         \
             | TIME_IF(PIERROT_LEFT, gStagePlayer.moveState & MOVESTATE_FACING_LEFT)                                                           \
             | TIME_IF(PIERROT_RIGHT_SPEED, gStagePlayer.speedGroundX > 0)                                                                     \
             | TIME_IF(PIERROT_LEFT_SPEED, gStagePlayer.speedGroundX < 0) | TIME_IF(PIERROT_BEATEN, beaten)                                    \
             | TIME_IF(PIERROT_AT_START, (pierrot->rolled >> 8) <= (s8)me->d[0] * 8)                                                           \
             | TIME_IF(PIERROT_AT_END, (pierrot->rolled >> 8) >= ((s8)me->d[0] + me->d[2]) * 8))

/** Task_Pierrot, 0x0806DA88: the Pierrot rolling along its stretch, kept on the ground, and turning at either end.
 *  While the player is alive, its ball hurts them when it touches their body, unless they're curled up, which throws
 *  them back the way they came instead, and the player can beat it. It goes once its place and its sprite are both
 *  off the screen, and when the player beats it. */
void Task_Pierrot(void) {
  struct Pierrot *pierrot = TASK_DATA(gCurTask);
  struct Sprite *s = &pierrot->s;
  struct MapEntity *me = pierrot->base.me;
  s32 fromX, fromY;
  s16 worldX, worldY;
  u8 rotation[4];

  worldX = TO_WORLD_POS(pierrot->base.meX, pierrot->base.regionX);
  worldY = TO_WORLD_POS(me->y, pierrot->base.regionY);

  fromX = worldX;
  fromY = worldY;

  pierrot->rolled += pierrot->speed;
  worldX += pierrot->rolled >> 8;
  worldY += pierrot->groundY;
  worldY -= PIERROT_ABOVE;

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  TIME_WALK_FROM(at, 0x0806DA88);
  PIERROT_TIME(FALSE);
  if (IS_OUT_OF_DISPLAY_RANGE(fromX, fromY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, pierrot->base.meX);
    TaskDestroy(gCurTask);
    PIERROT_TIME(FALSE);
    return;
  }

  if (!(gStagePlayer.moveState & MOVESTATE_DEAD)) {
    if (s->hitboxes[1].index != -1) {
      if (BOXES_TOUCH(worldX, worldY, s->hitboxes[1], gStagePlayer.x >> 8, gStagePlayer.y >> 8,
                      gUnknown_03005BE0.s.hitboxes[0])) {
        if (gStagePlayer.moveState & MOVESTATE_SPIN_ATTACK) {
#ifndef MATCHING
          // Bug fixes: the ball throws the player back only while they move into it, out on the side they came
          // from by the faster of their two speeds; the cartridge goes by the way they face and their speed on
          // the ground, every frame they touch it (pierrot.js)
          if (sa_fixes_on()) {
            if ((gStagePlayer.x < (worldX << 8)) == (gStagePlayer.speedAirX > 0)) {
              s32 ground = gStagePlayer.speedGroundX < 0 ? -gStagePlayer.speedGroundX : gStagePlayer.speedGroundX;
              s32 air = gStagePlayer.speedAirX < 0 ? -gStagePlayer.speedAirX : gStagePlayer.speedAirX;
              s32 out = ground > air ? ground : air;
              if (gStagePlayer.speedAirX > 0) {
                gStagePlayer.x -= out;
                gStagePlayer.moveState |= MOVESTATE_FACING_LEFT;
              } else {
                gStagePlayer.x += out;
                gStagePlayer.moveState &= ~MOVESTATE_FACING_LEFT;
              }
              gStagePlayer.speedGroundX = -gStagePlayer.speedGroundX;
              gStagePlayer.speedAirX = -gStagePlayer.speedAirX;
            }
          } else {
#endif
          if (gStagePlayer.moveState & MOVESTATE_FACING_LEFT) {
            if (gStagePlayer.speedGroundX > 0) {
              gStagePlayer.x += gStagePlayer.speedGroundX;
            } else {
              gStagePlayer.x -= gStagePlayer.speedGroundX;
            }

            gStagePlayer.moveState &= ~MOVESTATE_FACING_LEFT;
          } else {
            if (gStagePlayer.speedGroundX < 0) {
              gStagePlayer.x += gStagePlayer.speedGroundX;
            } else {
              gStagePlayer.x -= gStagePlayer.speedGroundX;
            }

            gStagePlayer.moveState |= MOVESTATE_FACING_LEFT;
          }

          {
            s32 speed = gStagePlayer.speedGroundX;
            gStagePlayer.speedGroundX = -speed;
          }
          {
            s32 speed = gStagePlayer.speedAirX;
            gStagePlayer.speedAirX = -speed;
          }
#ifndef MATCHING
          }
#endif
        } else {
          Coll_DamagePlayer(&gStagePlayer);
          PIERROT_TIME(FALSE);
        }
      }
    }

    if (Coll_Player_Enemy_Attack(s, worldX, worldY)) {
      PIERROT_TIME(TRUE);
      TaskDestroy(gCurTask);
      PIERROT_TIME(TRUE);
      return;
    }
    PIERROT_TIME(FALSE);
  }

  pierrot->groundY += EntitySensorCast(worldY, worldX, 1, 8, rotation, CODE(GetTileHeightAndRotation));

  PIERROT_TIME(FALSE);
  if ((pierrot->rolled >> 8) <= (s8)me->d[0] * 8) {
    pierrot->speed = PIERROT_SPEED;
    s->frameFlags |= SPRITE_FLIP_X;
  } else if ((pierrot->rolled >> 8) >= ((s8)me->d[0] + me->d[2]) * 8) {
    pierrot->speed = -PIERROT_SPEED;
    s->frameFlags &= ~SPRITE_FLIP_X;
  }

  UpdateSpriteAnimation(s);
  PIERROT_TIME(FALSE);
  DisplaySprite(s);
  PIERROT_TIME(FALSE);
}
