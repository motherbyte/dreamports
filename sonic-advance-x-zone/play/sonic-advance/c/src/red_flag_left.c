// The red flag that faces left: whether a character running past it to the left, fast enough, grabs it. The flag
// itself, and the one that faces right, are in red_flag.c.
#include "core.h"
#include "stage_objects.h"
#include "task.h"
#include "red_flag_left.h"

/** A red flag's task, as red_flag.c has it: its entity, its sprite, the entity's second number, which says the flag
 *  faces left, how far through the swing it is, how the character it holds looked as it grabbed it, and which
 *  character that is. */
struct RedFlagPole {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct Sprite s;
  /* 0x3C */ u8 data1;
  /* 0x3D */ u8 step;
  /* 0x3E */ u8 charState;
  /* 0x3F */ u8 tuggingPlayerIndex;
};

void Player_TransitionCancelFlyingAndBoost(struct StagePlayer *p);
u32 Coll_Player_Entity_Intersection(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p);

// the flag standing, and its animation swinging a character round
#define ANIM_RED_FLAG_V 469
#define FLAG_SWINGING 1
// the sound of a pole grabbed
#define SE_POLE 175
#define MOVESTATE_FACING_LEFT 0x1
#define MOVESTATE_IN_AIR 0x2
#define MOVESTATE_4 0x4
#define MOVESTATE_IA_OVERRIDE 0x400000
// the character held by an object, which nothing else can then take
#define ITEM_EFFECT_HELD 0x80
// how a character looks swinging round the flag
#define CHARSTATE_FLAG 30
// what Coll_Player_Entity_Intersection says when a character touches the sprite's box
#define COLL_TOUCHING 0x80000
// how fast a character has to run past it to grab it, and rolling, in 256ths of a pixel a frame
#define FLAG_GRAB_SPEED 0x300
#define FLAG_GRAB_SPEED_ROLLING 0x540
// how far from the flag a character swings round it, in pixels
#define FLAG_REACH 15

/** The flag taking character `p`, which has just grabbed it, 15 pixels to its right: the character stops flying or
 *  boosting, with the pole's sound, and is held by it, swinging, as the flag starts to swing. */
#define GRAB_FLAG(p)                             \
  {                                              \
    Player_TransitionCancelFlyingAndBoost(p);    \
    m4aSongNumStart(SE_POLE);                    \
    (p)->x = (worldX + FLAG_REACH) << 8;         \
                                                 \
    (p)->moveState |= MOVESTATE_IA_OVERRIDE;     \
    gStagePlayer.itemEffect |= ITEM_EFFECT_HELD; \
                                                 \
    s->prevVariant = 0xFF;                       \
    s->graphics.anim = ANIM_RED_FLAG_V;          \
    s->variant = FLAG_SWINGING;                  \
                                                 \
    pole->tuggingPlayerIndex = (p)->playerId;    \
    pole->charState = (p)->unk40;                \
                                                 \
    (p)->unk40 = CHARSTATE_FLAG;                 \
  }

/** sub_8077FA4, 0x08077CAC: whether a character grabs a flag that faces left: each one touching it, on the ground,
 *  facing left and running left faster than 3 pixels a frame, or 5.25 rolling, stops flying or boosting, with the
 *  pole's sound, and is held by it 15 pixels to its right, swinging, as the flag starts to swing. Every character is
 *  looked at, and the last to grab it is the one it holds. */
bool32 sub_8077FA4(struct RedFlagPole *pole, struct Sprite *s, s32 worldX, s32 worldY) {
  bool32 result = FALSE;
  s32 i;

  i = 0;
  do {
    struct StagePlayer *p = PLAYER(i);
    u32 touching;

    touching = Coll_Player_Entity_Intersection(s, worldX, worldY, p);

    if (!(touching & COLL_TOUCHING) || (p->moveState & MOVESTATE_IN_AIR)) {
      continue;
    }

    if (!(p->moveState & MOVESTATE_4)) {
      if (p->speedGroundX < -FLAG_GRAB_SPEED && (p->moveState & MOVESTATE_FACING_LEFT)) {
        GRAB_FLAG(p);
        result = TRUE;
      }
    } else if (p->speedGroundX < -FLAG_GRAB_SPEED_ROLLING && (p->moveState & MOVESTATE_FACING_LEFT)) {
      GRAB_FLAG(p);
      result = TRUE;
    }
  } while (++i < (s8)gUnknown_03005088);

  return result;
}
