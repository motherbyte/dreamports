// The hits that aren't an enemy's: by another console's player, by a box with no sprite, and Super Sonic's on the Moon.
#include "core.h"
#include "multiplayer.h"
#include "stage_init.h"
#include "time.h"

#define MOVESTATE_FACING_LEFT 0x1
#define MOVESTATE_IN_AIR 0x2
#define MOVESTATE_SPIN_ATTACK 0x4
#define MOVESTATE_STOOD_ON_OBJ 0x8
#define MOVESTATE_FLIP_WITH_MOVE_DIR 0x10
#define MOVESTATE_20 0x20
#define MOVESTATE_IN_WATER 0x40
#define MOVESTATE_DEAD 0x80
#define MOVESTATE_100 0x100
#define MOVESTATE_SPINDASH 0x400
// how the character looks hurt, hit from behind, and as Super Sonic
#define CHARSTATE_HURT 15
#define CHARSTATE_HURT_BEHIND 41
#define CHARSTATE_4 4
#define HURT_SAFE_FRAMES 120
#define MOON_SAFE_FRAMES 30
#define SE_LIFE_LOST 119
// the multiplayer race for rings, where a hit takes 10 at most, or 5
#define GAME_MODE_RING_RACE 6
#define HIT_NONE 0
#define HIT_PLAYER 2

/** What a console tells the others of the rings its player lost. */
struct RoomEventRings {
  /* 0x00 */ u8 type;
  /* 0x01 */ u8 ringCount;
};

// the player's rings
#define gRingCount gUnknown_03004FEC
extern u16 gUnknown_03004FEC;

void InitScatteringRings(s32 x, s32 y, s32 rings);
u32 Coll_DamagePlayer(struct StagePlayer *p);

// whether two boxes touch along one way: each one's place, its first side and its last
#define TOUCH(at0, near0, far0, at1, near1, far1)                                                                      \
  ((((at0) + (near0) <= (at1) + (near1)) && ((at0) + (near0) + ((far0) - (near0)) >= (at1) + (near1)))                 \
   || (((at0) + (near0) >= (at1) + (near1)) && ((at1) + (near1) + ((far1) - (near1)) >= (at0) + (near0))))

#ifdef MATCHING
// the original's compiler writes these two zeros its own way only when told each instruction
#define CLEAR_MOVES(p)                                                                                                 \
  {                                                                                                                    \
    u8 *ptr = &(p)->unk3D;                                                                                             \
    u32 zero = 0;                                                                                                      \
    asm("strb %0, [%1]" ::"r"(zero), "r"(ptr));                                                                        \
    asm("add %0, #1" : "=r"(ptr));                                                                                     \
    asm("strb %0, [%1]" ::"r"(zero), "r"(ptr));                                                                        \
  }
#define RINGS_REGISTER register u32 rings asm("r4")
#else
#define CLEAR_MOVES(p) (p)->unk3D = 0, (p)->unk3E = 0;
#define RINGS_REGISTER u32 rings
#endif

/** Coll_Player_Box, 0x0800C1E8: a box at a place against a character alive: whether it hurt them. */
u32 Coll_Player_Box(struct Hitbox hb, s16 x, s16 y, struct StagePlayer *p) {
  struct PlayerSpriteInfo *psi = p->bodySprite;
  struct PlayerSprite2 *body = &psi->s;

  if (!(p->moveState & MOVESTATE_DEAD) && body->hitboxes[0].index != -1) {
    if (TOUCH(x, hb.left, hb.right, p->x >> 8, body->hitboxes[0].left, body->hitboxes[0].right)
        && TOUCH(y, hb.top, hb.bottom, p->y >> 8, body->hitboxes[0].top, body->hitboxes[0].bottom)) {
      Coll_DamagePlayer(p);
      return HIT_PLAYER;
    }
  }

  return HIT_NONE;
}

/** Coll_DamagePlayer_Moon, 0x0800C714: Super Sonic hit on the Moon: thrown back, and safe for half a second. */
u32 Coll_DamagePlayer_Moon(struct StagePlayer *p) {
  if ((s16)p->unk1E > 0 || (s16)p->unk1C > 0) return 0;

#ifndef MATCHING
  {
    extern void sa_ach_moon_hit(void);
    sa_ach_moon_hit();
  }
#endif
  p->unk1C = MOON_SAFE_FRAMES;
  p->speedAirX = -0x300;
  p->speedGroundX = -0x300;
  p->speedAirY = 0;
  p->unk1A = 24;
  p->unk40 = CHARSTATE_4;
  p->unk3D = 0;
  p->unk3E = 0;
  m4aSongNumStart(SE_LIFE_LOST);
  return 1;
}

/** sa2__sub_800DD54, 0x0800C760: this console's player hit by another's from the front: thrown back the way they
 *  came, and in the race for rings 10 of them lost. */
bool32 sa2__sub_800DD54(struct StagePlayer *p) {
  TIME(0x0800C760, 0x0800C76A, (s16)p->unk1E > 0 ? 0x0800C775u : 0x0800C76Du, IW);
#ifndef MATCHING
  if ((s16)p->unk1E <= 0) TIME(0x0800C76C, 0x0800C772, (s16)p->unk1C <= 0 ? 0x0800C779u : 0x0800C775u, IW);
#endif
  if ((s16)p->unk1E > 0 || (s16)p->unk1C > 0) {
    TIME(0x0800C774, 0x0800C776, 0x0800C82Fu);
    TIME(0x0800C82E, 0x0800C832, BACK);
    return FALSE;
  }

  p->unk1C = HURT_SAFE_FRAMES;

#ifndef MATCHING
  TIME(0x0800C778, 0x0800C784, !(p->moveState & MOVESTATE_FACING_LEFT) ? 0x0800C78Du : 0x0800C787u, IW, IW);
  if (p->moveState & MOVESTATE_FACING_LEFT) TIME(0x0800C786, 0x0800C78A, 0x0800C78Fu);
  else TIME(0x0800C78C, 0x0800C78C, 0x0800C78Fu);
#endif
  if (p->moveState & MOVESTATE_FACING_LEFT) {
    p->speedAirX = +0x180;
  } else {
    p->speedAirX = -0x180;
  }
  p->speedAirY = -0x300;

  TIME(0x0800C78E, 0x0800C79C, !(p->moveState & MOVESTATE_IN_WATER) ? 0x0800C7ADu : 0x0800C79Fu, IW, IW);
  if (p->moveState & MOVESTATE_IN_WATER) {
    TIME(0x0800C79E, 0x0800C7AA, 0x0800C7ADu, IW, IW, IW);
    p->speedAirY = p->speedAirY >> 1;
    p->speedAirX = p->speedAirX >> 1;
  }

  p->moveState &= ~MOVESTATE_STOOD_ON_OBJ;
  p->moveState &= ~MOVESTATE_20;
  p->moveState &= ~MOVESTATE_SPIN_ATTACK;
  p->moveState &= ~MOVESTATE_FLIP_WITH_MOVE_DIR;
  p->moveState |= MOVESTATE_IN_AIR;
  p->moveState &= ~MOVESTATE_SPINDASH;
  p->moveState &= ~MOVESTATE_100;

  p->unk40 = CHARSTATE_HURT;
  TIME(0x0800C7AC, 0x0800C7E0, 0x08045139u, IW, IW);
  STAND_UP(p);
  CLEAR_MOVES(p);

  TIME(0x0800C7E2, 0x0800C7FC, gGameMode != GAME_MODE_RING_RACE ? 0x0800C827u : 0x0800C7FFu, IW, IW, IW, IW, IW);
  if (gGameMode == GAME_MODE_RING_RACE) {
    struct RoomEventRings *event;
    RINGS_REGISTER = gRingCount;

#ifndef MATCHING
    TIME(0x0800C7FE, 0x0800C804, rings <= 10 ? 0x0800C809u : 0x0800C807u, IW);
    if (rings > 10) TIME(0x0800C806, 0x0800C806, 0x0800C809u);
#endif
    if (rings > 10) rings = 10;
    TIME(0x0800C808, 0x0800C814, 0x08040ADDu, IW, IW);
    InitScatteringRings(p->x >> 8, p->y >> 8, rings);
    gRingCount -= rings;

    TIME(0x0800C816, 0x0800C81E, 0x080182B1u, IW, IW);
    event = CreateRoomEvent();
    event->type = ROOM_EVENT_RING_LOSS;
    event->ringCount = rings;
    TIME(0x0800C820, 0x0800C824, 0x0800C827u, IW, IW);
  }

  TIME(0x0800C826, 0x0800C82A, 0x080977E5u);
  m4aSongNumStart(SE_LIFE_LOST);
  TIME(0x0800C82C, 0x0800C82C, 0x0800C82Fu);
  TIME(0x0800C82E, 0x0800C832, BACK);
  return TRUE;
}

/** sa2__sub_800DE44, 0x0800C848: this console's player hit by another's from behind: thrown forward, and in the
 *  race for rings 5 of them lost. */
bool32 sa2__sub_800DE44(struct StagePlayer *p) {
  if ((s16)p->unk1E > 0 || (s16)p->unk1C > 0) return FALSE;

  p->unk1C = HURT_SAFE_FRAMES;

  if (p->moveState & MOVESTATE_FACING_LEFT) {
    p->speedAirX = -0x180;
  } else {
    p->speedAirX = +0x180;
  }
  p->speedAirY = -0x300;

  if (p->moveState & MOVESTATE_IN_WATER) {
    p->speedAirY = p->speedAirY >> 1;
    p->speedAirX = p->speedAirX >> 1;
  }

  p->moveState &= ~MOVESTATE_STOOD_ON_OBJ;
  p->moveState &= ~MOVESTATE_20;
  p->moveState &= ~MOVESTATE_SPIN_ATTACK;
  p->moveState &= ~MOVESTATE_FLIP_WITH_MOVE_DIR;
  p->moveState |= MOVESTATE_IN_AIR;
  p->moveState &= ~MOVESTATE_SPINDASH;
  p->moveState &= ~MOVESTATE_100;

  p->unk40 = CHARSTATE_HURT_BEHIND;
  STAND_UP(p);
  CLEAR_MOVES(p);

  if (gGameMode == GAME_MODE_RING_RACE) {
    struct RoomEventRings *event;
    RINGS_REGISTER = gRingCount;

    if (rings > 5) rings = 5;
    InitScatteringRings(p->x >> 8, p->y >> 8, rings);
    gRingCount -= rings;

    event = CreateRoomEvent();
    event->type = ROOM_EVENT_RING_LOSS;
    event->ringCount = rings;
  }

  m4aSongNumStart(SE_LIFE_LOST);
  return TRUE;
}
