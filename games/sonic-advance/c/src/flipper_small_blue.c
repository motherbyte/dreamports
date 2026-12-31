// The small blue flipper: a character held by the way up it is on is thrown up from it, slows down and falls back, and
// is let go of after the frames its entity says.
#include "core.h"
#include "malloc.h"
#include "sprite.h"
#include "stage_init.h"
#include "stage_objects.h"
#include "task.h"

u32 Coll_Player_Entity_Intersection(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p);
void Player_TransitionCancelFlyingAndBoost(struct StagePlayer *p);
void PlayerSetHeight(struct StagePlayer *p, s32 height);
void VramFree(void *addr);

// its sprite, and the one of the big flippers, which it takes while a character it threw is on the way up
#define ANIM_BLUE_FLIPPER 0x20A
#define ANIM_FLIPPER 478
#define TILES_BLUE_FLIPPER 16
#define SPRITE_FLAG_X_FLIP 0x400
// the sound of the flipper
#define SE_BUMPER 183
// a player's state: curled up, dead, and held by an object
#define MOVESTATE_SPIN_ATTACK 0x4
#define MOVESTATE_DEAD 0x80
#define MOVESTATE_IA_OVERRIDE 0x400000
// how the character looks thrown
#define CHARSTATE_THROWN 32
// how fast it throws a character up and what they lose each frame, in 256ths of a pixel a frame, and the frames it
// stays up
#define FLIPPER_SPEED 0xC90
#define FLIPPER_FALL 42
#define FLIPPER_UP_FRAMES 24

// The processor shifts by a register's lowest byte, and a shift of 32 or more leaves nothing, where C's is undefined:
// the loop goes on for as many characters as the act says
#ifdef MATCHING
#define SHIFT_RIGHT(value, n) ((value) >> (n))
#define HELD_BIT(n) (1 << (n))
#else
#define SHIFT_RIGHT(value, n) (((n) & 0xFF) < 32 ? (value) >> ((n) & 0xFF) : 0)
#define HELD_BIT(n) (((n) & 0xFF) < 32 ? 1 << ((n) & 0xFF) : 0)
#endif
// whether the launcher holds a character, each a bit of its number
#define GET_BIT(x, n) (SHIFT_RIGHT((x), (n)) & 1)
#define SET_BIT(x, n) ((x) |= HELD_BIT(n))
#define CLEAR_BIT(x, n) ((x) &= ~HELD_BIT(n))
/** The flipper's task: its entity, its sprite, which characters it has thrown, each a bit, how many frames it holds
 *  them, its place on the way up, and for the player and the partner each how fast they go up, where they are, the
 *  frames since they were thrown, and the frames it stays up. */
struct BlueFlipper {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct Sprite s;
  /* 0x3C */ u8 held;
  /* 0x3D */ u8 holdFrames;
  /* 0x3E */ u8 order;
  /* 0x3F */ u8 unk3F;
  /* 0x40 */ s32 qSpeed[2];
  /* 0x48 */ s32 qY[2];
  /* 0x50 */ s32 qX[2];
  /* 0x58 */ u8 frames[2];
  /* 0x5A */ u8 upFrames[2];
};

void Task_Flipper_SmallBlue(void);
void TaskDestructor_Flipper_SmallBlue(struct Task *t);

/** CreateEntity_Flipper_SmallBlue, 0x08084C04: the flipper's task for its entity on the map, turned to the left when
 *  its third number isn't 0, run in the order its second says. */
void CreateEntity_Flipper_SmallBlue(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t = TaskCreate(CODE(Task_Flipper_SmallBlue), sizeof(struct BlueFlipper), 0x2000 + (s8)me->d[1], 0, CODE(TaskDestructor_Flipper_SmallBlue));
  struct BlueFlipper *flipper = TASK_DATA(t);
  struct Sprite *s = &flipper->s;
  s32 i;

  flipper->base.regionX = regionX;
  flipper->base.regionY = regionY;
  flipper->base.me = me;
  flipper->base.meX = me->x;
  flipper->base.id = id;

  flipper->holdFrames = (s8)me->d[0];
  flipper->held = 0;

  i = 0;
  do {
    flipper->frames[i] = 0;
    flipper->qSpeed[i] = 0;
    flipper->qX[i] = 0;
    flipper->qY[i] = 0;
    flipper->upFrames[i] = 0;
  } while (++i < (s8)gUnknown_03005088);

  flipper->order = (s8)me->d[1];

  s->x = TO_WORLD_POS(me->x, regionX);
  s->y = TO_WORLD_POS(me->y, regionY);

  SET_MAP_ENTITY_INITIALIZED(me);

  s->graphics.dest = VramMalloc(TILES_BLUE_FLIPPER);
  s->oamFlags = SPRITE_OAM_ORDER(18);
  s->graphics.size = 0;
  s->graphics.anim = ANIM_BLUE_FLIPPER;
  s->variant = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = -1;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = -1;

  if (me->d[2]) {
    s->frameFlags = SPRITE_PRIORITY(2) | SPRITE_FLAG_X_FLIP;
  } else {
    s->frameFlags = SPRITE_PRIORITY(2);
  }
  UpdateSpriteAnimation(s);
}

/** Task_Flipper_SmallBlue, 0x08084D40: a frame of the flipper: a character held on the way up, whose last flipper was
 *  a lower one, is thrown from it with its sound, and one it threw goes on up, slower each frame, until its frames
 *  are over. It goes when far off and holding nobody. */
void Task_Flipper_SmallBlue(void) {
  s16 worldX, worldY;
  struct BlueFlipper *flipper = TASK_DATA(gCurTask);
  struct Sprite *s = &flipper->s;
  struct MapEntity *me = flipper->base.me;
  s32 i;

  worldX = TO_WORLD_POS(flipper->base.meX, flipper->base.regionX);
  worldY = TO_WORLD_POS(me->y, flipper->base.regionY);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  i = 0;
  do {
    if (!(PLAYER_AT(i).moveState & MOVESTATE_DEAD)) {
      if (GET_BIT(flipper->held, i)) {
        if ((flipper->upFrames[i] != 0) && (--flipper->upFrames[i] == 0)) {
          s->graphics.anim = ANIM_FLIPPER;
#ifndef MATCHING
          // with the bugs fixed it keeps its own picture, where the cartridge gives it the big flippers' (flippers.js)
          extern int sa_fixes_on(void);
          if (sa_fixes_on()) s->graphics.anim = ANIM_BLUE_FLIPPER;
#endif
          s->variant = 0;
          s->prevVariant = -1;
        }

        flipper->qSpeed[i] += FLIPPER_FALL;
        flipper->qY[i] += flipper->qSpeed[i];
        PLAYER_AT(i).y = flipper->qY[i];
        PLAYER_AT(i).x = flipper->qX[i];
        PLAYER_AT(i).speedAirY = flipper->qSpeed[i];
        PLAYER_AT(i).speedAirX = 0;
        PLAYER_AT(i).speedGroundX = 0;

        if (++flipper->frames[i] >= flipper->holdFrames) {
          if ((s8)PLAYER_AT(i).unk6D[0] == flipper->order) {
            PLAYER_AT(i).moveState &= ~MOVESTATE_IA_OVERRIDE;
          }

          PLAYER_AT(i).speedAirY = flipper->qSpeed[i];
          CLEAR_BIT(flipper->held, i);
          flipper->upFrames[i] = 0;
        } else {
          Player_TransitionCancelFlyingAndBoost(&PLAYER_AT(i));
          PLAYER_AT(i).moveState |= MOVESTATE_IA_OVERRIDE;
          PLAYER_AT(i).speedAirX = 0;
          PLAYER_AT(i).speedGroundX = 0;
          PLAYER_AT(i).unk40 = CHARSTATE_THROWN;
          STAND_UP(&PLAYER_AT(i));

          SET_BIT(flipper->held, i);
        }
      } else {
        if (flipper->upFrames[i] != 0) {
          if (--flipper->upFrames[i] == 0) {
            s->graphics.anim = ANIM_BLUE_FLIPPER;
            s->variant = 0;
            s->prevVariant = -1;
          }
        } else if (PLAYER_AT(i).moveState & MOVESTATE_IA_OVERRIDE) {
          if ((s8)PLAYER_AT(i).unk6D[0] < flipper->order) {
            if (Coll_Player_Entity_Intersection(s, worldX, worldY, &PLAYER_AT(i))) {
              flipper->frames[i] = 0;
              Player_TransitionCancelFlyingAndBoost(&PLAYER_AT(i));
              PLAYER_AT(i).moveState |= MOVESTATE_SPIN_ATTACK;
              PLAYER_AT(i).moveState |= MOVESTATE_IA_OVERRIDE;
              PLAYER_AT(i).unk6D[0] = flipper->order;
              flipper->qY[i] = PLAYER_AT(i).y;
              flipper->qX[i] = PLAYER_AT(i).x;
              flipper->qSpeed[i] = -FLIPPER_SPEED;
              PLAYER_AT(i).speedAirY = 0;
              PLAYER_AT(i).speedAirX = 0;
              PLAYER_AT(i).speedGroundX = 0;
              PLAYER_AT(i).unk40 = CHARSTATE_THROWN;
              STAND_UP(&PLAYER_AT(i));

              m4aSongNumStart(SE_BUMPER);

              SET_BIT(flipper->held, i);
              flipper->upFrames[i] = FLIPPER_UP_FRAMES;

              s->graphics.anim = ANIM_BLUE_FLIPPER;
              s->variant = 1;
              s->prevVariant = -1;
            }
          }
        }
      }
    }
  } while (++i < (s8)gUnknown_03005088);

  if (((flipper->held & 0x3) == 0) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    s32 i = 0;
    do {
      if (GET_BIT(flipper->held, i) & 0x1) {
        PLAYER_AT(i).moveState &= ~MOVESTATE_IA_OVERRIDE;
      }
    } while (++i < (s8)gUnknown_03005088);

    SET_MAP_ENTITY_NOT_INITIALIZED(me, flipper->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  UpdateSpriteAnimation(s);
  DisplaySprite(s);
}

/** TaskDestructor_Flipper_SmallBlue, 0x0808525C: the flipper gone, its tiles given back. */
void TaskDestructor_Flipper_SmallBlue(struct Task *t) {
  struct BlueFlipper *flipper = TASK_DATA(t);
  VramFree(flipper->s.graphics.dest);
}
