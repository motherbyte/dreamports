// Secret Base's swing rope: a rope with no sprite of its own that a character catches and swings on.
#include "core.h"
#include "stage_objects.h"
#include "task.h"

// the most characters an act has
#define ROPE_CHARACTERS 2

/** The rope's task: its entity, a number of its own, and for each character what they do with it and two numbers of
 *  their swing. */
struct SwingRope {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ u8 fillerC[0x30];
  /* 0x3C */ u8 unk3C;
  /* 0x3D */ u8 unk3D[ROPE_CHARACTERS];
  /* 0x40 */ s32 unk40[ROPE_CHARACTERS];
  /* 0x48 */ s32 unk48[ROPE_CHARACTERS];
  /* 0x50 */ s32 unk50[ROPE_CHARACTERS];
};

// how fast a character slides along it, in 256ths of a pixel: under this the rope pushes them, by this much a frame,
// up to this, and how fast they leave it, up or down
#define ROPE_SLOW 0xE8
#define ROPE_PUSH 0x10
#define ROPE_FASTEST 0x900
#define ROPE_LET_GO 0x6C0
// the frames before it can catch a character who let go
#define ROPE_WAIT_FRAMES 20

#define MOVESTATE_IN_AIR 0x2
#define MOVESTATE_4 0x4
#define MOVESTATE_FLIP_WITH_MOVE_DIR 0x10
#define MOVESTATE_DEAD 0x80
#define MOVESTATE_100 0x100
#define MOVESTATE_IGNORE_INPUT 0x200000
#define MOVESTATE_IA_OVERRIDE 0x400000
// the character held by an object, which nothing else can then take
#define ITEM_EFFECT_HELD 0x80
#define CHARSTATE_SPINATTACK 5
#define CHARSTATE_ON_ROPE 34
#define DPAD_RIGHT 0x10
#define DPAD_LEFT 0x20
#define DPAD_UP 0x40
#define DPAD_DOWN 0x80
// the buttons the player chose to jump and to attack
#define BUTTON_JUMP gUnknown_030060E0[0]
#define BUTTON_ATTACK gUnknown_030060E0[1]
// the player or the partner, picked field by field as the original does, never through a pointer
#ifdef MATCHING
#define RIDER(i) ((i) != 0 ? gStagePartner : gStagePlayer)
#else
#define RIDER(i) (*((i) != 0 ? &gStagePartner : &gStagePlayer))
#endif
// their body's sprite, which the original does pick through a pointer
#define RIDER_BODY(i) (*((i) != 0 ? &gStagePartner.bodySprite : &gStagePlayer.bodySprite))
// The processor shifts by a register's lowest byte, and a shift of 32 or more leaves nothing, where C's is undefined:
// the loop goes on for as many characters as the act says, past the rope's two when that number is bigger
#ifdef MATCHING
#define SHIFT_RIGHT(value, n) ((value) >> (n))
#define ROPE_BIT(n) (1 << (n))
#else
#define SHIFT_RIGHT(value, n) (((n) & 0xFF) < 32 ? (value) >> ((n) & 0xFF) : 0)
#define ROPE_BIT(n) (((n) & 0xFF) < 32 ? 1 << ((n) & 0xFF) : 0)
#endif
// whether the rope has a character, each a bit of its number
#define ROPE_HAS(rope, i) (SHIFT_RIGHT((rope)->unk3C, (i)) & 1)

s32 Div(s32 num, s32 denom);
s32 Mod(s32 num, s32 denom);
s32 sa2__sub_801F100(s32 y, s32 x, s32 layer, s32 step, s32 (*func)(s32, s32, s32));
s32 sub_803FC64(s32 x, s32 y, s32 layer);
void Player_TransitionCancelFlyingAndBoost(struct StagePlayer *p);
void PlayerSetHeight(struct StagePlayer *p, s32 height);

/** The character as wide and as high from its middle as said. */
#define ROPE_SET_HEIGHT(p, width, height) \
  {                                       \
    PlayerSetHeight((p), (height));       \
    (p)->unkE = (width);                  \
    (p)->unkF = (height);                 \
  }

void Task_SwingRope(void);

/** CreateEntity_SwingRope, 0x08088CF0: the rope's task for its entity on the map, with nobody on it. */
void CreateEntity_SwingRope(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t = TaskCreate(CODE(Task_SwingRope), sizeof(struct SwingRope), 0x2000, 0, NULL);
  struct SwingRope *rope = TASK_DATA(t);
  s32 i;

  rope->base.regionX = regionX;
  rope->base.regionY = regionY;
  rope->base.me = me;
  rope->base.meX = me->x;
  rope->base.id = id;

  rope->unk3C = 0;

  for (i = 0; i < ROPE_CHARACTERS; i++) {
    rope->unk40[i] = 0;
    rope->unk48[i] = 0;
    rope->unk3D[i] = 0;
  }

  SET_MAP_ENTITY_INITIALIZED(me);
}

/** Task_SwingRope, 0x0808852C: the rope carrying each character on it. A character inside the box its entity gives,
 *  in tiles, catches it at half their speed; then they slide along it, faster with right held and slower with left,
 *  until it ends or a wall stops them, and a jump lets go, up or down as the pad or the swing says. It goes once it's
 *  off the screen with nobody on it. */
void Task_SwingRope(void) {
  struct SwingRope *rope = TASK_DATA(gCurTask);
  s16 x, y;
  struct MapEntity *me = rope->base.me;
  s32 i;

  x = TO_WORLD_POS(rope->base.meX, rope->base.regionX);
  y = TO_WORLD_POS(me->y, rope->base.regionY);

  i = 0;
  do {
    if (!(RIDER(i).moveState & MOVESTATE_DEAD)) {
      if (ROPE_HAS(rope, i)) {
        if (rope->unk40[i] < ROPE_SLOW) {
          rope->unk40[i] += ROPE_PUSH;
        }

        if (rope->unk40[i] > ROPE_FASTEST) {
          rope->unk40[i] = ROPE_FASTEST;
        }

        rope->unk48[i] += rope->unk40[i];

        RIDER(i).y = (y << 8) + 0x100;
        if ((x + (s8)me->d[0] * 8) <= (RIDER(i).x >> 8)
            && (x + (s8)me->d[0] * 8 + me->d[2] * 8) >= (RIDER(i).x >> 8)) {
          s8 res;

          RIDER(i).x += rope->unk40[i];

          if (RIDER(i).unk38 & DPAD_RIGHT) {
            rope->unk40[i] += ROPE_PUSH;
          } else if (RIDER(i).unk38 & DPAD_LEFT) {
            if (rope->unk40[i] > ROPE_SLOW) {
              rope->unk40[i] -= ROPE_PUSH;
            }
          }

          res = sa2__sub_801F100((RIDER(i).x >> 8) - 8, RIDER(i).y >> 8, RIDER(i).unk27, -8, CODE(sub_803FC64));

          if (res < 0) {
            RIDER(i).x -= res << 8;
          }
        }
        RIDER(i).speedAirY = 0;

        if (RIDER(i).unk3A & BUTTON_JUMP) {
          if (rope->unk40[i] < 0) {
            RIDER(i).x = (x + ((s8)me->d[0] * 8) + 2) << 8;
            rope->unk40[i] = 0;
            return;
          }

          Player_TransitionCancelFlyingAndBoost(&RIDER(i));

          RIDER(i).moveState &= ~MOVESTATE_IGNORE_INPUT;
          RIDER(i).unk38 |= BUTTON_JUMP | BUTTON_ATTACK;
          RIDER(i).moveState &= ~MOVESTATE_IA_OVERRIDE;
          RIDER(i).moveState |= MOVESTATE_4;
          RIDER(i).moveState |= MOVESTATE_IN_AIR;
          RIDER(i).moveState &= ~MOVESTATE_FLIP_WITH_MOVE_DIR;
          RIDER(i).moveState &= ~MOVESTATE_100;
          RIDER(i).itemEffect &= ~ITEM_EFFECT_HELD;
          if (RIDER(i).unk38 & (DPAD_UP | DPAD_DOWN)) {
            if (RIDER(i).unk38 & DPAD_UP) {
              RIDER(i).speedAirY = -ROPE_LET_GO;
            } else {
              RIDER(i).speedAirY = +ROPE_LET_GO;
            }
          } else {
            if (Div(rope->unk50[i], 15) != 0) {
              RIDER(i).speedAirY = +ROPE_LET_GO;
            } else {
              RIDER(i).speedAirY = -ROPE_LET_GO;
            }
          }

          RIDER(i).unk40 = CHARSTATE_SPINATTACK;

          ROPE_SET_HEIGHT(&RIDER(i), 6, 9);

          RIDER(i).y = (y << 8) + 0x900;
          RIDER(i).speedGroundX = 0;
          RIDER(i).speedAirX = 0;

          rope->unk3C &= ~ROPE_BIT(i);

          rope->unk50[i] = 0;
          rope->unk3D[i] = ROPE_WAIT_FRAMES;

          RIDER_BODY(i)->s.frameFlags &= ~0x3000;
          RIDER_BODY(i)->s.frameFlags |= 0x2000;
        }

        rope->unk50[i] = Mod(++rope->unk50[i], 30);
      } else {
        if (rope->unk3D[i] > 0) {
          rope->unk3D[i]--;
          continue;
        } else {
          if ((x + (s8)me->d[0] * 8) <= (RIDER(i).x >> 8)
              && (x + (s8)me->d[0] * 8 + me->d[2] * 8) >= (RIDER(i).x >> 8)
              && (y + (s8)me->d[1] * 8) <= (RIDER(i).y >> 8)
              && (y + (s8)me->d[1] * 8 + me->d[3] * 8) >= (RIDER(i).y >> 8)) {
            rope->unk40[i] = RIDER(i).speedGroundX >> 1;

            if (rope->unk40[i] < 0)
              rope->unk40[i] = 0;

            if (RIDER(i).x > (x << 8)) {
              rope->unk48[i] = (RIDER(i).x - (x << 8));
            } else {
              rope->unk48[i] = ((x << 8) - RIDER(i).x);
            }

            Player_TransitionCancelFlyingAndBoost(&RIDER(i));
            RIDER(i).moveState |= MOVESTATE_IA_OVERRIDE;
            RIDER(i).moveState &= ~MOVESTATE_IN_AIR;
            RIDER(i).moveState &= ~MOVESTATE_100;

            rope->unk3C |= ROPE_BIT(i);
            RIDER(i).unk40 = CHARSTATE_ON_ROPE;

            ROPE_SET_HEIGHT(&RIDER(i), 6, 14);

            rope->unk50[i] = 0;

            RIDER(i).itemEffect |= ITEM_EFFECT_HELD;
          }
        }
      }
    } else {
      if (ROPE_HAS(rope, i)) {
        RIDER(i).moveState &= ~MOVESTATE_IA_OVERRIDE;
        rope->unk3C &= ~ROPE_BIT(i);
      }
    }
  } while (++i < (s8)gUnknown_03005088);

  if ((rope->unk3C & 0x3) == 0) {
    x -= gStageCamera.x;
    y -= gStageCamera.y;

    if (IS_OUT_OF_CAM_RANGE(x, y)) {
      SET_MAP_ENTITY_NOT_INITIALIZED(me, rope->base.meX);
      TaskDestroy(gCurTask);
      return;
    }
  }
}
