// The forced slides: a stretch of ground that sends each character standing on it sliding one way at 4 pixels a frame,
// hurt-looking and with no control, with a splash at their feet, until they leave it or jump off it.
#include "core.h"
#include "bouncers.h"
#include "stage_objects.h"
#include "task.h"
#include "time.h"

struct MP2KPlayerState;
void m4aMPlayFadeOut(struct MP2KPlayerState *mplayInfo, u16 speed);
void m4aSongNumStop(u16 song);
void Player_TransitionCancelFlyingAndBoost(struct StagePlayer *p);
void VramFree(void *addr);
s32 EntitySensorCast(s32 pos, s32 other, s32 layer, s32 step, u8 *outRotation,
                     s32 (*func)(s32 pos, s32 other, u32 layer, u8 *outRotation));

/** The player of the second channel of sounds. */
extern struct MP2KPlayerState gMPlayInfo_SE2;
/** Each level's splash. */
extern const u16 gUnknown_086C8C88[];

/** A slide's task: its entity and its splash, whether it slides left, and whether each character is sliding. */
struct ForcedSlide {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct Sprite s;
  /* 0x3C */ u8 left;
  /* 0x3D */ u8 sliding[2];
};

// the level's zone, and the fifth zone's, whose slides have their sound
#define LEVEL_TO_ZONE(level) ((level) >> 1)
#define ZONE_5 4
// the size of the splash, in tiles
#define TILES_SLIDE_SPLASH 18
// the sprite drawn the other way round, for a slide to the left
#define SPRITE_FLIP_X 0x400
// the sound of the fifth zone's slides, and the steps it fades out in
#define SE_SLIDE 201
#define SOUND_FADE_STEPS 4
#define MOVESTATE_FACING_LEFT 0x1
#define MOVESTATE_IN_AIR 0x2
#define MOVESTATE_4 0x4
#define MOVESTATE_STOOD_ON_OBJ 0x8
#define MOVESTATE_FLIP_WITH_MOVE_DIR 0x10
#define MOVESTATE_DEAD 0x80
#define MOVESTATE_100 0x100
#define MOVESTATE_IGNORE_INPUT 0x200000
// how a sliding character looks
#define CHARSTATE_HIT_AIR 15
// the jump and attack buttons, as the player has set them
#define BUTTON_JUMP gUnknown_030060E0[0]
#define BUTTON_ATTACK gUnknown_030060E0[1]
// a slide's speed, in 256ths of a pixel a frame
#define SLIDE_SPEED 0x400
// how far above the ground a character can be and still start sliding, in pixels
#define SLIDE_REACH 3
// both characters
#define BOTH_CHARACTERS ((1 << 1) | (1 << 0))

/** CreateEntity_ForcedSlide, 0x08078054: the slide's task for its entity, run in the order its entity says, with its
 *  level's splash turned the way it slides. */
void CreateEntity_ForcedSlide(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t = TaskCreate(CODE(Task_ForcedSlide), sizeof(struct ForcedSlide), (s8)me->d[1] + 0x1000, 0,
                              CODE(TaskDestructor_ForcedSlide));
  struct ForcedSlide *slide = TASK_DATA(t);
  struct Sprite *s = &slide->s;

  slide->base.regionX = regionX;
  slide->base.regionY = regionY;
  slide->base.me = me;
  slide->base.meX = me->x;

  slide->left = me->d[0];
  slide->sliding[0] = 0;
  slide->sliding[1] = 0;

  s->x = TO_WORLD_POS(me->x, regionX);
  s->y = TO_WORLD_POS(me->y, regionY);

  SET_MAP_ENTITY_INITIALIZED(me);

  s->graphics.dest = VramMalloc(TILES_SLIDE_SPLASH);
  s->graphics.anim = gUnknown_086C8C88[gCurrentLevel];
  s->variant = 0;
  s->oamFlags = SPRITE_OAM_ORDER(3);
  s->graphics.size = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = -1;

  s->frameFlags = SPRITE_PRIORITY(2);

  if (slide->left != 0) {
    s->frameFlags |= SPRITE_FLIP_X;
  }
}

/** Each character's controls given back, with jump and attack taken as held, so neither acts until let go. */
#define LET_GO(i)                                                     \
  {                                                                   \
    PLAYER_AT(i).moveState &= ~MOVESTATE_IGNORE_INPUT;                \
    PLAYER_AT(i).unk38 |= (BUTTON_JUMP | BUTTON_ATTACK);              \
  }

/** Task_ForcedSlide, 0x08078184: each character alive in the stretch, on the ground and near enough to it, set
 *  sliding, with its splash drawn at their feet; one that leaves the ground or the stretch gets its controls back.
 *  It goes only off the screen, and only when no character is outside it, which with one character never happens. */
void Task_ForcedSlide(void) {
  struct ForcedSlide *slide;
  struct Sprite *s;
  s16 x;
  s16 y;
  struct MapEntity *me;
  u32 outside;
  s32 i;
#ifndef MATCHING
  int timed = 0;
#endif

  outside = BOTH_CHARACTERS;
  slide = TASK_DATA(gCurTask);
  s = &slide->s;
  me = slide->base.me;

  x = TO_WORLD_POS(slide->base.meX, slide->base.regionX);
  y = TO_WORLD_POS(me->y, slide->base.regionY);

  i = 0;
  do {
#ifndef MATCHING
    if (i != 0 && timed) {
      TIME(0x080781D4, 0x080781D6, 0x080781D9);
      TIME(0x080781D8, 0x080781DA, 0x080781EF, IW);
      TIME(0x080781EE, 0x080781F4, (gStagePartner.moveState & MOVESTATE_DEAD) ? 0x080781F7 : 0x080781F9);
      if (gStagePartner.moveState & MOVESTATE_DEAD) {
        TIME(0x080781F6, 0x080781F6, 0x080785B9);
        TIME(0x080785B8, 0x080785C4, 0x080785C9, IW);
      }
    }
#endif
    if (i != 0) {
      if (gStagePartner.moveState & MOVESTATE_DEAD) continue;
    } else {
      if (gStagePlayer.moveState & MOVESTATE_DEAD) continue;
    }

    if ((x <= (PLAYER_AT(i).x >> 8)) && (x + me->d[2] * 8 >= (PLAYER_AT(i).x >> 8)) && (y <= (PLAYER_AT(i).y >> 8))
        && (y + me->d[3] * 8 >= (PLAYER_AT(i).y >> 8))) {
      if (slide->sliding[i] == 0) {
        s32 ground;

        ground = EntitySensorCast(PLAYER_AT(i).y >> 8, PLAYER_AT(i).x >> 8, PLAYER_AT(i).unk27, 8, NULL,
                                  CODE(GetTileHeightAndRotation));

        if (ground > SLIDE_REACH) {
          goto inside;
        }
      }

      if (!(PLAYER_AT(i).moveState & MOVESTATE_STOOD_ON_OBJ)) {
        if (!(PLAYER_AT(i).moveState & MOVESTATE_IN_AIR)) {
          if (slide->sliding[i] == 0 && LEVEL_TO_ZONE(gCurrentLevel) == ZONE_5) {
            m4aSongNumStart(SE_SLIDE);
          }

          slide->sliding[i] = 1;
          Player_TransitionCancelFlyingAndBoost(&PLAYER_AT(i));
          PLAYER_AT(i).moveState &= ~MOVESTATE_STOOD_ON_OBJ;
          PLAYER_AT(i).moveState &= ~MOVESTATE_100;
          PLAYER_AT(i).moveState &= ~MOVESTATE_4;
          PLAYER_AT(i).moveState &= ~MOVESTATE_FLIP_WITH_MOVE_DIR;
          PLAYER_AT(i).moveState |= MOVESTATE_IGNORE_INPUT;
          PLAYER_AT(i).unk38 = 0;
          PLAYER_AT(i).unk3A = 0;

          if (slide->left != 0) {
            PLAYER_AT(i).moveState |= MOVESTATE_FACING_LEFT;
            PLAYER_AT(i).speedGroundX = -SLIDE_SPEED;
            PLAYER_AT(i).speedAirX = -SLIDE_SPEED;
          } else {
            PLAYER_AT(i).moveState &= ~MOVESTATE_FACING_LEFT;
            PLAYER_AT(i).speedGroundX = +SLIDE_SPEED;
            PLAYER_AT(i).speedAirX = +SLIDE_SPEED;
          }

          PLAYER_AT(i).speedAirY = 0;
          PLAYER_AT(i).unk40 = CHARSTATE_HIT_AIR;
          STAND_UP(&PLAYER_AT(i));

          s->x = (PLAYER_AT(i).x >> 8) - gStageCamera.x;
          s->y = (PLAYER_AT(i).y >> 8) - gStageCamera.y;

          UpdateSpriteAnimation(s);
          DisplaySprite(s);
        } else {
          if ((slide->sliding[i] != 0) && (--slide->sliding[i] == 0)) {
            LET_GO(i);
          }
        }
      }
    inside:

      outside &= ~(1 << i);
    } else {
#ifndef MATCHING
      if (i == 0 && slide->sliding[0] == 0) {
        s32 px = gStagePlayer.x >> 8;
        s32 py = gStagePlayer.y >> 8;
        TIME(0x08078184, 0x080781D2, 0x080781D5, IW, IW, IW, IW, IW, (u32)me, IW);
        TIME(0x080781D4, 0x080781D6, 0x080781ED);
        TIME(0x080781EC, 0x080781F4, 0x080781F9, IW);
        TIME(0x080781F8, 0x08078202, 0x0807820F);
        TIME(0x0807820E, 0x08078214, x > px ? 0x08078217 : 0x08078219, IW);
        if (x > px) {
          TIME(0x08078216, 0x08078216, 0x08078553);
        } else {
          TIME(0x08078218, 0x08078224, 0x08078231, (u32)me);
          TIME(0x08078230, 0x08078236, x + me->d[2] * 8 < px ? 0x08078239 : 0x0807823B, IW);
          if (x + me->d[2] * 8 < px) {
            TIME(0x08078238, 0x08078238, 0x08078553);
          } else {
            TIME(0x0807823A, 0x08078244, 0x08078251);
            TIME(0x08078250, 0x08078256, y > py ? 0x08078259 : 0x0807825B, IW);
            if (y > py) {
              TIME(0x08078258, 0x08078258, 0x08078553);
            } else {
              TIME(0x0807825A, 0x08078266, 0x08078273, (u32)me);
              TIME(0x08078272, 0x08078278, 0x0807827B, IW);
              TIME(0x0807827A, 0x0807827A, 0x08078553);
            }
          }
        }
        TIME(0x08078552, 0x0807855E, 0x080785B1, IW);
        TIME(0x080785B0, 0x080785B2, 0x080785B9);
        TIME(0x080785B8, 0x080785C4, (s8)gUnknown_03005088 > 1 ? 0x080785C7 : 0x080785C9, IW);
        if ((s8)gUnknown_03005088 > 1) TIME(0x080785C6, 0x080785C6, 0x080781D5);
        timed = 1;
      } else if (i != 0 && timed && slide->sliding[1] == 0) {
        s32 px = gStagePartner.x >> 8;
        s32 py = gStagePartner.y >> 8;
        TIME(0x080781F8, 0x08078202, 0x08078205);
        TIME(0x08078204, 0x0807820A, x > px ? 0x0807820D : 0x08078219, IW);
        if (x > px) {
          TIME(0x0807820C, 0x0807820C, 0x08078553);
        } else {
          TIME(0x08078218, 0x08078224, 0x08078227, (u32)me);
          TIME(0x08078226, 0x0807822C, x + me->d[2] * 8 < px ? 0x0807822F : 0x0807823B, IW);
          if (x + me->d[2] * 8 < px) {
            TIME(0x0807822E, 0x0807822E, 0x08078553);
          } else {
            TIME(0x0807823A, 0x08078244, 0x08078247);
            TIME(0x08078246, 0x0807824C, y > py ? 0x0807824F : 0x0807825B, IW);
            if (y > py) {
              TIME(0x0807824E, 0x0807824E, 0x08078553);
            } else {
              TIME(0x0807825A, 0x08078266, 0x08078269, (u32)me);
              TIME(0x08078268, 0x0807826E, 0x08078271, IW);
              TIME(0x08078270, 0x08078270, 0x08078553);
            }
          }
        }
        TIME(0x08078552, 0x0807855E, 0x080785B1, IW);
        TIME(0x080785B0, 0x080785B2, 0x080785B9);
        TIME(0x080785B8, 0x080785C4, 0x080785C9, IW);
      }
#endif
      if (slide->sliding[i] == 1) {
        m4aMPlayFadeOut(&gMPlayInfo_SE2, SOUND_FADE_STEPS);
        slide->sliding[i] = 0;

        LET_GO(i);
      } else if (slide->sliding[i] > 0) {
        slide->sliding[i]--;
      }
    }

  } while (++i < (s8)gUnknown_03005088);

  if (outside & BOTH_CHARACTERS) {
#ifndef MATCHING
    if (timed) {
      TIME(0x080785C8, 0x080785D0, 0x0807869F);
      TIME(0x0807869E, 0x080786AC, BACK);
    }
#endif
    return;
  }

  x = x - gStageCamera.x;
  y = y - gStageCamera.y;

  if (IS_OUT_OF_CAM_RANGE(x, y)) {
    s32 i = 0;
    do {
      if (slide->sliding[i] != 0) {
        m4aSongNumStop(SE_SLIDE);

        slide->sliding[i] = 0;

        LET_GO(i);
      }
    } while (++i < (s8)gUnknown_03005088);

    SET_MAP_ENTITY_NOT_INITIALIZED(me, slide->base.meX);
    TaskDestroy(gCurTask);
    return;
  }
}

/** TaskDestructor_ForcedSlide, 0x080786B8: the slide gone, its splash's tiles given back. */
void TaskDestructor_ForcedSlide(struct Task *t) {
  struct ForcedSlide *slide = TASK_DATA(t);
  TIME(0x080786B8, 0x080786C6, 0x08006C35, IW, IW);
  VramFree(slide->s.graphics.dest);
  TIME(0x080786C8, 0x080786CA, BACK);
}
