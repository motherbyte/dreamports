// The flippers of Casino Paradise: a pinball flipper lying down, which holds a character rolling down it until they
// press jump and are flung up, and one standing up, which kicks a character running into it sideways.
#include "core.h"
#include "stage_objects.h"
#include "task.h"
#include "flippers.h"
#include "time_objects.h"

u32 Coll_Player_Entity_Intersection(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p);
u32 sub_80096B0(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p);
void Player_TransitionCancelFlyingAndBoost(struct StagePlayer *p);
void VramFree(void *addr);
void Task_Flipper_Horizontal_2(void);

/** The flipper's task: its entity, its sprite, a word it clears, the frames it has left raised, and a bit for each
 *  character it holds. */
struct Flipper {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct Sprite s;
  /* 0x3C */ s32 unk3C;
  /* 0x40 */ u8 raisedFrames;
  /* 0x41 */ u8 heldPlayers;
};

// the flippers' sprite, and its variants: lying down at rest and raised, standing up at rest and kicking
#define ANIM_FLIPPER 478
#define VARIANT_HORIZONTAL 0
#define VARIANT_HORIZONTAL_RAISED 1
#define VARIANT_VERTICAL 2
#define VARIANT_VERTICAL_KICKING 3
// the size of each one's sprite, in tiles
#define TILES_FLIPPER_HORIZONTAL 24
#define TILES_FLIPPER_VERTICAL 30
// a sprite drawn the other way round
#define SPRITE_FLAG_X_FLIP 0x400
// how many frames a flipper stays raised
#define RAISED_FRAMES 8
// the sound of a flipper flinging or kicking
#define SE_FLIPPER 183
// what the solid check says of a player standing on it
#define ON_TOP 0x8
// a player's state: facing left, in the air, curled up, standing on an object, turning with its run, dead, and with
// their buttons taken from them
#define MOVESTATE_FACING_LEFT 0x1
#define MOVESTATE_IN_AIR 0x2
#define MOVESTATE_SPIN_ATTACK 0x4
#define MOVESTATE_STOOD_ON_OBJ 0x8
#define MOVESTATE_FLIP_WITH_MOVE_DIR 0x10
#define MOVESTATE_DEAD 0x80
#define MOVESTATE_100 0x100
#define MOVESTATE_IGNORE_INPUT 0x200000
// the poses of a character curled up, and of Knuckles gliding, climbing and falling from a wall
#define CHARSTATE_SPINATTACK 5
#define CHARSTATE_70 70
#define CHARSTATE_71 71
#define CHARSTATE_72 72
#define CHARSTATE_73 73
#define CHARSTATE_74 74
#define CHARSTATE_75 75
#define CHARACTER_KNUCKLES 2
#define DPAD_RIGHT 0x10
#define DPAD_LEFT 0x20
// the buttons that jump and attack, as the player set them
#define BUTTON_JUMP gUnknown_030060E0[0]
#define BUTTON_ATTACK gUnknown_030060E0[1]
// how fast a character held on the flipper slides along it, and leaves its end, in 256ths of a pixel a frame
#define SLIDE_SPEED 0x50
#define LEAVE_SPEED 0x100
// how fast a flung character goes up at the least, and how fast a standing flipper kicks, in 256ths of a pixel
#define FLING_SPEED (-0x7C0)
#define KICK_SPEED 0xA00

/** The character's box as small as a ball's, 6 pixels wide and 9 high from its middle. */
#define CURL_UP(p)            \
  {                           \
    PlayerSetHeight((p), 9);  \
    (p)->unkE = 6;            \
    (p)->unkF = 9;            \
  }

/** CreateEntity_Flipper, 0x0807B9A8: the task of a flipper lying down, for its entity, at rest, pointing left when
 *  its entity's first number is 0. */
void CreateEntity_Flipper(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t = TaskCreate(CODE(Task_Flipper_Horizontal), sizeof(struct Flipper), 0x2000, 0,
                              CODE(TaskDestructor_Flipper));
  struct Flipper *flipper = TASK_DATA(t);
  struct Sprite *s = &flipper->s;

  flipper->base.regionX = regionX;
  flipper->base.regionY = regionY;
  flipper->base.me = me;
  flipper->base.meX = me->x;
  flipper->base.id = id;

  flipper->unk3C = 0;
  flipper->raisedFrames = 0;
  flipper->heldPlayers = 0;

  s->x = TO_WORLD_POS(me->x, regionX);
  s->y = TO_WORLD_POS(me->y, regionY);

  SET_MAP_ENTITY_INITIALIZED(me);

  s->graphics.dest = VramMalloc(TILES_FLIPPER_HORIZONTAL);
  s->oamFlags = SPRITE_OAM_ORDER(18);
  s->graphics.size = 0;
  s->graphics.anim = ANIM_FLIPPER;
  s->variant = VARIANT_HORIZONTAL;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = -1;

  if ((s8)me->d[0] == 0) {
    s->frameFlags = SPRITE_PRIORITY(2) | SPRITE_FLAG_X_FLIP;
  } else {
    s->frameFlags = SPRITE_PRIORITY(2);
  }

  UpdateSpriteAnimation(s);
}

/** Task_Flipper_Horizontal, 0x0807BACC to 0x0807C762: a frame of the flipper lying down. Knuckles gliding or on a
 *  wall stands on it as on a platform, and landing on it curls up facing its slope. Any other character coming down on
 *  it, above its pivot, is held curled up on its slope, with their buttons taken, sliding down it; pressing jump
 *  there flings them up and along, the harder the further they are from the pivot, and raises the flipper, with its
 *  sound. One who leaves it rolls off its end. Below it, a character is pushed down out of it. Off the screen it lets
 *  go of everyone and goes. */
void Task_Flipper_Horizontal(void) {
  struct Sprite *s;
  s16 worldX;
  s16 worldY;
  s32 pxHalf;   // half of `px`, how far the slope rises there
  struct MapEntity *me;
  struct Flipper *flipper;
  s16 px;       // how far along the flipper the character is from its pivot, in pixels
  s32 i;

  flipper = TASK_DATA(gCurTask);

  s = &flipper->s;
  me = flipper->base.me;
  worldX = TO_WORLD_POS(flipper->base.meX, flipper->base.regionX);
  worldY = TO_WORLD_POS(me->y, flipper->base.regionY);
  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  i = 0;
  do {
    if (s->frameFlags & SPRITE_FLAG_X_FLIP) {
      px = worldX - (PLAYER_AT(i).x >> 8);
    } else {
      px = (PLAYER_AT(i).x >> 8) - worldX;
    }
    pxHalf = (s32)(u16)(px >> 1);
    if (Coll_Player_Entity_Intersection(s, worldX, worldY, &PLAYER_AT(i))) {
      if ((PLAYER_AT(i).character == CHARACTER_KNUCKLES)
          && (((s8)PLAYER_AT(i).unk40 == CHARSTATE_70) || ((s8)PLAYER_AT(i).unk40 == CHARSTATE_71)
              || ((s8)PLAYER_AT(i).unk40 == CHARSTATE_72) || ((s8)PLAYER_AT(i).unk40 == CHARSTATE_73)
              || ((s8)PLAYER_AT(i).unk40 == CHARSTATE_74) || ((s8)PLAYER_AT(i).unk40 == CHARSTATE_75))) {
        // Knuckles gliding or on a wall: a platform, which curls him up once he lands on it
        if ((s8)PLAYER_AT(i).unk40 != CHARSTATE_73) {
          sub_80096B0(s, worldX, worldY, &PLAYER_AT(i));

          if ((PLAYER_AT(i).moveState & MOVESTATE_STOOD_ON_OBJ) && (PLAYER_AT(i).unk28 == (u32)s)) {
            Player_TransitionCancelFlyingAndBoost(&PLAYER_AT(i));

            PLAYER_AT(i).unk40 = CHARSTATE_SPINATTACK;
            PLAYER_AT(i).moveState &= ~MOVESTATE_STOOD_ON_OBJ;
            PLAYER_AT(i).moveState |= MOVESTATE_SPIN_ATTACK;
            PLAYER_AT(i).moveState |= MOVESTATE_IN_AIR;

            if (s->frameFlags & SPRITE_FLAG_X_FLIP) {
              PLAYER_AT(i).moveState |= MOVESTATE_FACING_LEFT;
            } else {
              PLAYER_AT(i).moveState &= ~MOVESTATE_FACING_LEFT;
            }
          }
        }
      } else {
        if (((PLAYER_AT(i).speedAirY >= 0)
             || ((PLAYER_AT(i).moveState & MOVESTATE_STOOD_ON_OBJ) && (PLAYER_AT(i).unk28 == (u32)s)))
            && (PLAYER_AT(i).y < (worldY << 8) + (19 << 8)) && (PLAYER_AT(i).moveState & MOVESTATE_IN_AIR)) {
          if ((gPressedKeys & BUTTON_JUMP) && ((flipper->heldPlayers >> i) & 1)) {
            // flung: up, the faster the further from the pivot, and along the flipper the same way
            flipper->heldPlayers &= ~(1 << i);
            PLAYER_AT(i).moveState &= ~MOVESTATE_STOOD_ON_OBJ;
            PLAYER_AT(i).moveState |= MOVESTATE_IN_AIR;
            PLAYER_AT(i).moveState &= ~MOVESTATE_100;
            PLAYER_AT(i).moveState |= MOVESTATE_SPIN_ATTACK;
            PLAYER_AT(i).moveState &= ~MOVESTATE_FLIP_WITH_MOVE_DIR;
            if (DPAD_LEFT & gInput) {
              PLAYER_AT(i).moveState |= MOVESTATE_FACING_LEFT;
            } else if (DPAD_RIGHT & gInput) {
              PLAYER_AT(i).moveState &= ~MOVESTATE_FACING_LEFT;
            }
            PLAYER_AT(i).speedAirY = FLING_SPEED - (px * 16);
            if (s->frameFlags & SPRITE_FLAG_X_FLIP) {
              PLAYER_AT(i).speedAirX = -(px * 32);
              PLAYER_AT(i).speedGroundX = -(px * 32);
            } else {
              PLAYER_AT(i).speedAirX = +(px * 32);
              PLAYER_AT(i).speedGroundX = +(px * 32);
            }

            Player_TransitionCancelFlyingAndBoost(&PLAYER_AT(i));
            PLAYER_AT(i).unk40 = CHARSTATE_SPINATTACK;
            flipper->raisedFrames = RAISED_FRAMES;
            flipper->unk3C = 0;
            CURL_UP(&PLAYER_AT(i));
            PLAYER_AT(i).moveState &= ~MOVESTATE_IGNORE_INPUT;
            PLAYER_AT(i).unk38 |= (BUTTON_JUMP | BUTTON_ATTACK);
            s->graphics.anim = ANIM_FLIPPER;
            s->variant = VARIANT_HORIZONTAL_RAISED;
            s->prevVariant = 0xFF;

            m4aSongNumStart(SE_FLIPPER);
            gCurTask->main = CODE(Task_Flipper_Horizontal_2);
          } else {
            if (s->frameFlags & SPRITE_FLAG_X_FLIP) {
              if (PLAYER_AT(i).y > ((worldY + (s16)pxHalf - 17) << 8)) {
                // into the slope: put on it, held, sliding down it
                PLAYER_AT(i).y = ((worldY + (s16)pxHalf - 17) << 8) + 1;
                PLAYER_AT(i).speedAirY = 0;
                PLAYER_AT(i).speedAirX = -SLIDE_SPEED;
                flipper->heldPlayers |= (1 << i);
                PLAYER_AT(i).unk38 = 0;
                PLAYER_AT(i).unk3A = 0;
                PLAYER_AT(i).unk14 = 0;
                Player_TransitionCancelFlyingAndBoost(&PLAYER_AT(i));
                PLAYER_AT(i).moveState |= MOVESTATE_IGNORE_INPUT;
                PLAYER_AT(i).moveState |= MOVESTATE_SPIN_ATTACK;
                CURL_UP(&PLAYER_AT(i));
                PLAYER_AT(i).unk40 = CHARSTATE_SPINATTACK;
              } else {
                if ((flipper->heldPlayers >> i) & 1) {
                  // held already: kept on the slope, sliding down it
                  Player_TransitionCancelFlyingAndBoost(&PLAYER_AT(i));
                  PLAYER_AT(i).moveState |= MOVESTATE_IN_AIR;
                  PLAYER_AT(i).moveState &= ~MOVESTATE_100;
                  PLAYER_AT(i).moveState |= MOVESTATE_SPIN_ATTACK;
                  PLAYER_AT(i).moveState &= ~MOVESTATE_FLIP_WITH_MOVE_DIR;
                  PLAYER_AT(i).unk40 = CHARSTATE_SPINATTACK;
                  CURL_UP(&PLAYER_AT(i));
                  PLAYER_AT(i).y = ((worldY + (s16)pxHalf - 17) << 8) + 1;
                  PLAYER_AT(i).speedAirY = 0;
                  PLAYER_AT(i).speedAirX = -SLIDE_SPEED;
                  PLAYER_AT(i).unk38 = 0;
                  PLAYER_AT(i).unk3A = 0;
                  PLAYER_AT(i).moveState |= MOVESTATE_IGNORE_INPUT;
                } else {
                  PLAYER_AT(i).moveState &= ~MOVESTATE_IGNORE_INPUT;
                  PLAYER_AT(i).unk38 |= (BUTTON_JUMP | BUTTON_ATTACK);
                }
              }
            } else {
              if (PLAYER_AT(i).y > ((worldY + (s16)pxHalf - 17) << 8)) {
                PLAYER_AT(i).y = ((worldY + (s16)pxHalf - 17) << 8) + 1;
                PLAYER_AT(i).speedAirY = 0;
                PLAYER_AT(i).speedAirX = +SLIDE_SPEED;
                flipper->heldPlayers |= (1 << i);
                PLAYER_AT(i).unk38 = 0;
                PLAYER_AT(i).unk3A = 0;
                PLAYER_AT(i).unk14 = 0;
                Player_TransitionCancelFlyingAndBoost(&PLAYER_AT(i));
                PLAYER_AT(i).moveState |= MOVESTATE_IGNORE_INPUT;
                PLAYER_AT(i).moveState |= MOVESTATE_SPIN_ATTACK;
                PLAYER_AT(i).unk40 = CHARSTATE_SPINATTACK;
                CURL_UP(&PLAYER_AT(i));
              } else {
                if ((flipper->heldPlayers >> i) & 1) {
                  PLAYER_AT(i).moveState |= MOVESTATE_IN_AIR;
                  PLAYER_AT(i).moveState &= ~MOVESTATE_100;
                  PLAYER_AT(i).moveState |= MOVESTATE_SPIN_ATTACK;
                  PLAYER_AT(i).moveState &= ~MOVESTATE_FLIP_WITH_MOVE_DIR;
                  Player_TransitionCancelFlyingAndBoost(&PLAYER_AT(i));
                  PLAYER_AT(i).unk40 = CHARSTATE_SPINATTACK;
                  CURL_UP(&PLAYER_AT(i));

                  PLAYER_AT(i).y = (((worldY + (s16)pxHalf) - 17) << 8) + 1;
                  PLAYER_AT(i).speedAirY = 0;
                  PLAYER_AT(i).speedAirX = +SLIDE_SPEED;
                  PLAYER_AT(i).unk38 = 0;
                  PLAYER_AT(i).unk3A = 0;
                  PLAYER_AT(i).moveState |= MOVESTATE_IGNORE_INPUT;
                } else {
                  PLAYER_AT(i).moveState &= ~MOVESTATE_IGNORE_INPUT;
                  PLAYER_AT(i).unk38 |= (BUTTON_JUMP | BUTTON_ATTACK);
                }
              }
            }
          }
        } else {
          // below it: above its pivot the character is in the air, and a little lower pushed down out of it
          if (PLAYER_AT(i).y <= (worldY << 8)) {
            PLAYER_AT(i).moveState |= MOVESTATE_IN_AIR;
          } else if (PLAYER_AT(i).y < (worldY << 8) + (24 << 8)) {
            PLAYER_AT(i).y = (worldY << 8) + (24 << 8);
            PLAYER_AT(i).speedAirY = 10;
            PLAYER_AT(i).speedAirX = 0;
            PLAYER_AT(i).speedGroundX = 0;
          }
        }
      }
    } else {
      // off it: one it held is let go, rolling off its end
      if ((flipper->heldPlayers >> i) & 1) {
        PLAYER_AT(i).moveState &= ~MOVESTATE_IGNORE_INPUT;
        PLAYER_AT(i).unk38 |= (BUTTON_JUMP | BUTTON_ATTACK);
        if (s->frameFlags & SPRITE_FLAG_X_FLIP) {
          PLAYER_AT(i).speedAirX = -LEAVE_SPEED;
        } else {
          PLAYER_AT(i).speedAirX = +LEAVE_SPEED;
        }
      }
      flipper->heldPlayers &= ~(1 << i);
    }
  } while (++i < (s8)gUnknown_03005088);

  if (IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    s32 i = 0;
    do {
      if ((flipper->heldPlayers >> i) & 1) {
        PLAYER_AT(i).moveState &= ~MOVESTATE_IGNORE_INPUT;
        PLAYER_AT(i).unk38 |= (BUTTON_JUMP | BUTTON_ATTACK);
      }
    } while (++i < (s8)gUnknown_03005088);

    SET_MAP_ENTITY_NOT_INITIALIZED(me, flipper->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  DisplaySprite(s);
}

/** Task_Flipper_Horizontal_2, 0x0807C830: a frame of the flipper lying down while it is raised: it counts its frames
 *  down, goes back to rest after the last, and goes once it is off the screen. */
void Task_Flipper_Horizontal_2(void) {
  struct Flipper *flipper = TASK_DATA(gCurTask);
  struct Sprite *s = &flipper->s;
  struct MapEntity *me = flipper->base.me;
  s16 worldX, worldY;

  worldX = TO_WORLD_POS(flipper->base.meX, flipper->base.regionX);
  worldY = TO_WORLD_POS(me->y, flipper->base.regionY);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  if (IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, flipper->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  flipper->raisedFrames--;

  if (flipper->raisedFrames == 0) {
    s->graphics.anim = ANIM_FLIPPER;
    s->variant = VARIANT_HORIZONTAL;
    s->prevVariant = 0xFF;

    gCurTask->main = CODE(Task_Flipper_Horizontal);
  }

  UpdateSpriteAnimation(s);
  DisplaySprite(s);
}

/** CreateEntity_Flipper_Vertical, 0x0807C8FC: the task of a flipper standing up, for its entity, at rest. */
void CreateEntity_Flipper_Vertical(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t = TaskCreate(CODE(Task_Flipper_Vertical), sizeof(struct Flipper), 0x2000, 0,
                              CODE(TaskDestructor_Flipper));
  struct Flipper *flipper = TASK_DATA(t);
  struct Sprite *s = &flipper->s;

  flipper->base.regionX = regionX;
  flipper->base.regionY = regionY;
  flipper->base.me = me;
  flipper->base.meX = me->x;
  flipper->base.id = id;

  flipper->unk3C = 0;
  flipper->raisedFrames = 0;
  flipper->heldPlayers = 0;

  s->x = TO_WORLD_POS(me->x, regionX);
  s->y = TO_WORLD_POS(me->y, regionY);

  SET_MAP_ENTITY_INITIALIZED(me);

  s->graphics.dest = VramMalloc(TILES_FLIPPER_VERTICAL);
  s->oamFlags = SPRITE_OAM_ORDER(18);
  s->graphics.size = 0;
  s->graphics.anim = ANIM_FLIPPER;
  s->variant = VARIANT_VERTICAL;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = SPRITE_PRIORITY(2);
}

/** Task_Flipper_Vertical, 0x0807CA04: a frame of the flipper standing up. A character alive in the air, or one
 *  standing on it, meets it as a platform: standing on it while touching it, and off it once they leave its top. A
 *  character on the ground below its top running into its side is kicked away from it at 10 pixels a frame, and it
 *  kicks, turned their way, with its sound. Off the screen it goes. */
void Task_Flipper_Vertical(void) {
  struct Sprite *s;
  s16 worldX, worldY;
  struct MapEntity *me;
  struct Flipper *flipper;
  s32 i;

  flipper = TASK_DATA(gCurTask);
  s = &flipper->s;
  me = flipper->base.me;

  worldX = TO_WORLD_POS(flipper->base.meX, flipper->base.regionX);
  worldY = TO_WORLD_POS(me->y, flipper->base.regionY);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  i = 0;
  TIME(0x0807CA04, 0x0807CA60, 0x0807CA63u, IW, IW, IW, IW, IW, EW, IW, IW, IW, IW, IW);
  do {
    TIME_EITHER(i, 0x0807CA62, 0x0807CA64, 0x0807CA66, 0x0807CA6A, 0x0807CA80, 0x0807CA82, 0x0807CA85u, IW);
    TIME(0x0807CA84, 0x0807CA8A, (PLAYER_AT(i).moveState & MOVESTATE_DEAD) ? 0x0807CA8Du : 0x0807CA8Fu);
    if (!(PLAYER_AT(i).moveState & MOVESTATE_DEAD)) {
      TIME_EITHER(i, 0x0807CA8E, 0x0807CA90, 0x0807CA92, 0x0807CA96, 0x0807CA9C, 0x0807CA9E, 0x0807CAA1u, IW);
      TIME(0x0807CAA0, 0x0807CAAA, (PLAYER_AT(i).moveState & MOVESTATE_IN_AIR) ? 0x0807CABFu : 0x0807CAADu);
#ifndef MATCHING
      if (!(PLAYER_AT(i).moveState & MOVESTATE_IN_AIR))
        TIME(0x0807CAAC, 0x0807CABC, ((flipper->heldPlayers >> i) & 1) ? 0x0807CABFu : 0x0807CB89u, IW);
#endif
      if ((PLAYER_AT(i).moveState & MOVESTATE_IN_AIR) || ((flipper->heldPlayers >> i) & 1)) {
        TIME_PICK(i, 0x0807CABE, 0x0807CAD0);
        TIME(0x0807CAD4, 0x0807CADC, 0x080096B1u);
        if (sub_80096B0(s, worldX, worldY, &PLAYER_AT(i)) & ON_TOP) {
          flipper->heldPlayers |= (1 << i);

          TIME(0x0807CADE, 0x0807CAE6, 0x0807CAE9u);
          TIME_PICK(i, 0x0807CAE8, 0x0807CAF6, IW, IW);
          TIME(0x0807CAFA, 0x0807CB02, 0x0800CE35u);
          if (!Coll_Player_Entity_Intersection(s, worldX, worldY, &PLAYER_AT(i))) {
#ifndef MATCHING
            int on = (PLAYER_AT(i).moveState & MOVESTATE_STOOD_ON_OBJ) != 0, here = PLAYER_AT(i).unk28 == (u32)s;

            TIME(0x0807CB04, 0x0807CB06, 0x0807CB0Bu);
            TIME(0x0807CB0A, 0x0807CB0C, i == 0 ? 0x0807CB25u : 0x0807CB0Fu);
            if (i == 0) TIME(0x0807CB24, 0x0807CB2E, on ? 0x0807CB33u : 0x0807CB31u, IW);
            else TIME(0x0807CB0E, 0x0807CB18, on ? 0x0807CB33u : 0x0807CB1Bu, IW);
            if (!on) {
              if (i == 0) TIME(0x0807CB30, 0x0807CB30, 0x0807CD4Du);
              else TIME(0x0807CB1A, 0x0807CB1A, 0x0807CD4Du);
            } else {
              TIME(0x0807CB32, 0x0807CB34, i == 0 ? 0x0807CB45u : 0x0807CB37u);
              if (i == 0) TIME(0x0807CB44, 0x0807CB4A, here ? 0x0807CB4Fu : 0x0807CB4Du, IW);
              else TIME(0x0807CB36, 0x0807CB3C, here ? 0x0807CB4Fu : 0x0807CB3Fu, IW);
              if (!here) {
                if (i == 0) TIME(0x0807CB4C, 0x0807CB4C, 0x0807CD4Du);
                else TIME(0x0807CB3E, 0x0807CB3E, 0x0807CD4Du);
              }
            }
#endif
            if ((PLAYER_AT(i).moveState & MOVESTATE_STOOD_ON_OBJ) && PLAYER_AT(i).unk28 == (u32)s) {
              PLAYER_AT(i).moveState &= ~MOVESTATE_STOOD_ON_OBJ;
#ifndef MATCHING
              TIME(0x0807CB4E, 0x0807CB50, i == 0 ? 0x0807CB5Du : 0x0807CB53u);
              if (i == 0) {
                TIME(0x0807CB5C, 0x0807CB5E, 0x0807CD31u);
                TIME(0x0807CD30, 0x0807CD3A, 0x0807CD4Du, IW, IW);
              } else {
                TIME(0x0807CB52, 0x0807CB54, 0x0807CD43u);
                TIME(0x0807CD42, 0x0807CD4A, 0x0807CD4Du, IW, IW);
              }
#endif
              TIME(0x0807CD4C, 0x0807CD58, i + 1 < (s8)gUnknown_03005088 ? 0x0807CD5Bu : 0x0807CD5Du, IW);
#ifndef MATCHING
              if (i + 1 < (s8)gUnknown_03005088) TIME(0x0807CD5A, 0x0807CD5A, 0x0807CA63u);
#endif
              continue;
            }
          }
#ifndef MATCHING
          else {
            TIME(0x0807CB04, 0x0807CB06, 0x0807CB09u);
            TIME(0x0807CB08, 0x0807CB08, 0x0807CD4Du);
          }
#endif
        } else {
          TIME(0x0807CADE, 0x0807CAE6, 0x0807CB61u);
          TIME(0x0807CB60, 0x0807CB6C, ((flipper->heldPlayers >> i) & 1) ? 0x0807CB71u : 0x0807CB6Fu, IW);
          if ((flipper->heldPlayers >> i) & 1) {
            flipper->heldPlayers &= ~(1 << i);
            PLAYER_AT(i).moveState &= ~MOVESTATE_STOOD_ON_OBJ;
#ifndef MATCHING
            TIME(0x0807CB70, 0x0807CB7A, i == 0 ? 0x0807CB85u : 0x0807CB7Du, IW);
            if (i == 0) {
              TIME(0x0807CB84, 0x0807CB86, 0x0807CD31u);
              TIME(0x0807CD30, 0x0807CD3A, 0x0807CD4Du, IW, IW);
            } else {
              TIME(0x0807CB7C, 0x0807CB7E, 0x0807CD43u);
              TIME(0x0807CD42, 0x0807CD4A, 0x0807CD4Du, IW, IW);
            }
#endif
          }
#ifndef MATCHING
          else {
            TIME(0x0807CB6E, 0x0807CB6E, 0x0807CD4Du);
          }
#endif
        }
      } else {
#ifndef MATCHING
        int below = (worldY << 8) < PLAYER_AT(i).y, before = (worldX << 8) > PLAYER_AT(i).x;

        TIME(0x0807CB88, 0x0807CB92, i == 0 ? 0x0807CBA5u : 0x0807CB95u);
        if (i == 0) TIME(0x0807CBA4, 0x0807CBAA, below ? 0x0807CBAFu : 0x0807CBADu, IW);
        else TIME(0x0807CB94, 0x0807CB9A, below ? 0x0807CBAFu : 0x0807CB9Du, IW);
        if (!below) {
          if (i == 0) TIME(0x0807CBAC, 0x0807CBAC, 0x0807CD4Du);
          else TIME(0x0807CB9C, 0x0807CB9C, 0x0807CD4Du);
        } else {
          TIME(0x0807CBAE, 0x0807CBB8, i == 0 ? 0x0807CBD1u : 0x0807CBBBu);
          if (i == 0) TIME(0x0807CBD0, 0x0807CBD8, before ? 0x0807CBDBu : 0x0807CC5Bu, IW);
          else TIME(0x0807CBBA, 0x0807CBC2, before ? 0x0807CBDBu : 0x0807CBC5u, IW);
          if (i != 0 && !before) TIME(0x0807CBC4, 0x0807CBC4, 0x0807CC5Bu);
          if (before) {
            TIME_PICK(i, 0x0807CBDA, 0x0807CBE4);
            TIME(0x0807CBE8, 0x0807CBEC, 0x0800CE35u);
          } else {
            TIME_PICK(i, 0x0807CC5A, 0x0807CC66);
            TIME(0x0807CC6A, 0x0807CC6E, 0x0800CE35u);
          }
        }
#endif
        if ((worldY << 8) < PLAYER_AT(i).y) {
          if ((worldX << 8) > PLAYER_AT(i).x) {
            // from the left: kicked left
            if (Coll_Player_Entity_Intersection(s, worldX - 6, worldY, &PLAYER_AT(i))) {
              PLAYER_AT(i).moveState |= MOVESTATE_FACING_LEFT;
              PLAYER_AT(i).speedAirX = -KICK_SPEED;
              PLAYER_AT(i).speedGroundX = -KICK_SPEED;

              s->frameFlags |= SPRITE_FLAG_X_FLIP;

              flipper->raisedFrames = RAISED_FRAMES;

              s->graphics.anim = ANIM_FLIPPER;
              s->variant = VARIANT_VERTICAL_KICKING;
              s->prevVariant = 0xFF;
              TIME(0x0807CBEE, 0x0807CBF0, 0x0807CBF5u);
              TIME_EITHER(i, 0x0807CBF4, 0x0807CBF6, 0x0807CBF8, 0x0807CC02, 0x0807CC10, 0x0807CC18, 0x0807CC1Bu, IW, IW);
              TIME_EITHER(i, 0x0807CC1A, 0x0807CC1C, 0x0807CC1E, 0x0807CC26, 0x0807CC2C, 0x0807CC32, 0x0807CC35u, IW);
              TIME_EITHER(i, 0x0807CC34, 0x0807CC36, 0x0807CC38, 0x0807CC40, 0x0807CC48, 0x0807CC4E, 0x0807CC51u, IW);
              TIME(0x0807CC50, 0x0807CC58, 0x0807CCD7u, IW);
              TIME(0x0807CCD6, 0x0807CCF8, 0x080977E5u, IW, IW, IW, IW, IW);
              m4aSongNumStart(SE_FLIPPER);

              gCurTask->main = CODE(Task_Flipper_Vertical_2);
              TIME(0x0807CCFA, 0x0807CD02, 0x0807CD4Du, IW, IW);
            }
#ifndef MATCHING
            else {
              TIME(0x0807CBEE, 0x0807CBF0, 0x0807CBF3u);
              TIME(0x0807CBF2, 0x0807CBF2, 0x0807CD4Du);
            }
#endif
          } else {
            // from the right: kicked right
            if (Coll_Player_Entity_Intersection(s, worldX + 7, worldY, &PLAYER_AT(i))) {
              PLAYER_AT(i).moveState &= ~MOVESTATE_FACING_LEFT;
              PLAYER_AT(i).speedAirX = +KICK_SPEED;
              PLAYER_AT(i).speedGroundX = +KICK_SPEED;

              s->frameFlags &= ~SPRITE_FLAG_X_FLIP;

              flipper->raisedFrames = RAISED_FRAMES;

              s->graphics.anim = ANIM_FLIPPER;
              s->variant = VARIANT_VERTICAL_KICKING;
              s->prevVariant = 0xFF;
              TIME(0x0807CC70, 0x0807CC72, 0x0807CC75u);
              TIME_EITHER(i, 0x0807CC74, 0x0807CC76, 0x0807CC78, 0x0807CC84, 0x0807CC8C, 0x0807CC96, 0x0807CC99u, IW, IW);
              TIME_EITHER(i, 0x0807CC98, 0x0807CC9A, 0x0807CC9C, 0x0807CCA4, 0x0807CCAC, 0x0807CCB2, 0x0807CCB5u, IW);
              TIME_EITHER(i, 0x0807CCB4, 0x0807CCB6, 0x0807CCB8, 0x0807CCC0, 0x0807CCC8, 0x0807CCCE, 0x0807CCD1u, IW);
              TIME(0x0807CCD0, 0x0807CCD4, 0x0807CCD7u, IW);
              TIME(0x0807CCD6, 0x0807CCF8, 0x080977E5u, IW, IW, IW, IW, IW);
              m4aSongNumStart(SE_FLIPPER);

              gCurTask->main = CODE(Task_Flipper_Vertical_2);
              TIME(0x0807CCFA, 0x0807CD02, 0x0807CD4Du, IW, IW);
            }
#ifndef MATCHING
            else {
              TIME(0x0807CC70, 0x0807CC72, 0x0807CD4Du);
            }
#endif
          }
        }
      }
    } else {
      TIME(0x0807CA8C, 0x0807CA8C, 0x0807CD11u);
      TIME(0x0807CD10, 0x0807CD20, ((flipper->heldPlayers >> i) & 1) ? 0x0807CD23u : 0x0807CD4Du, IW);
      if ((flipper->heldPlayers >> i) & 1) {
        flipper->heldPlayers &= ~(1 << i);
        PLAYER_AT(i).moveState &= ~MOVESTATE_STOOD_ON_OBJ;
#ifndef MATCHING
        TIME(0x0807CD22, 0x0807CD2C, i == 0 ? 0x0807CD41u : 0x0807CD2Fu, IW);
        if (i == 0) TIME(0x0807CD40, 0x0807CD4A, 0x0807CD4Du, IW, IW);
        else TIME(0x0807CD2E, 0x0807CD3A, 0x0807CD4Du, IW, IW);
#endif
      }
    }
    TIME(0x0807CD4C, 0x0807CD58, i + 1 < (s8)gUnknown_03005088 ? 0x0807CD5Bu : 0x0807CD5Du, IW);
#ifndef MATCHING
    if (i + 1 < (s8)gUnknown_03005088) TIME(0x0807CD5A, 0x0807CD5A, 0x0807CA63u);
#endif
  } while (++i < (s8)gUnknown_03005088);

  TIME(0x0807CD5C, 0x0807CD68, (u16)(s->x + 128) > 240 + 256 ? 0x0807CD81u : 0x0807CD6Bu, IW);
  TIME_RANGE(s->x, s->y, 0x0807CD6A, 0x0807CD72, 1, 0x0807CD74, 0x0807CD7E, 1, 0x0807CD81u, 0x0807CD9Du);
  if (IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, flipper->base.meX);
    TIME(0x0807CD80, 0x0807CD8E, 0x08001621u, IW, EW, IW);
    TaskDestroy(gCurTask);
    TIME(0x0807CD90, 0x0807CD90, 0x0807CDA9u);
    TIME(0x0807CDA8, 0x0807CDB6, BACK);
    return;
  }

  TIME(0x0807CD9C, 0x0807CDA0, 0x080034CDu);
  UpdateSpriteAnimation(s);
  TIME(0x0807CDA2, 0x0807CDA6, 0x08004159u);
  DisplaySprite(s);
  TIME(0x0807CDA8, 0x0807CDB6, BACK);
}

/** Task_Flipper_Vertical_2, 0x0807CDB8: a frame of the standing flipper kicking, for 8 frames, then at rest again.
 *  Off the screen it goes. */
void Task_Flipper_Vertical_2(void) {
  struct Flipper *flipper = TASK_DATA(gCurTask);
  struct Sprite *s = &flipper->s;
  struct MapEntity *me = flipper->base.me;
  s16 worldX, worldY;

  worldX = TO_WORLD_POS(flipper->base.meX, flipper->base.regionX);
  worldY = TO_WORLD_POS(me->y, flipper->base.regionY);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  if (IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, flipper->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  flipper->raisedFrames--;

  if (flipper->raisedFrames == 0) {
    s->graphics.anim = ANIM_FLIPPER;
    s->variant = VARIANT_VERTICAL;
    s->prevVariant = 0xFF;

    gCurTask->main = CODE(Task_Flipper_Vertical);
  }

  UpdateSpriteAnimation(s);
  DisplaySprite(s);
}

/** TaskDestructor_Flipper, 0x0807CE84: a flipper gone, its tiles given back. */
void TaskDestructor_Flipper(struct Task *t) {
  struct Flipper *flipper = TASK_DATA(t);
  VramFree(flipper->s.graphics.dest);
}
