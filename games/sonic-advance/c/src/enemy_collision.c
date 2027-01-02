// An enemy meeting the characters: beaten by an attack, or by a body that's invincible, and hurting any other.
#include "core.h"
#include "sprite.h"
#include "stage_objects.h"
#include "task.h"
#include "extra_hooks.h"
#include "time_objects.h"

#define MOVESTATE_DEAD 0x80
#define ITEM_EFFECT_INVINCIBLE 0x02
// Amy, among the characters
#define CHARACTER_AMY 3
// an entity another console in the link has beaten already
#define MAP_ENTITY_BEATEN_ELSEWHERE -3
// what tells the other consoles an enemy was beaten
#define ROOMEVENT_ENEMY_DESTROYED 3

/** What a console tells the others of an enemy it beat: which region its entity is in, and which entity. */
struct RoomEventEnemy {
  /* 0x00 */ u8 type;
  /* 0x01 */ u8 x;
  /* 0x02 */ u8 y;
  /* 0x03 */ u8 id;
};

extern u8 gGameMode;

void *CreateRoomEvent(void);
void CreateDustCloud(s16 x, s16 y);
void CreateTrappedAnimal(s16 x, s16 y);
void CreateEnemyDefeatScoreAndManageLives(s16 x, s16 y);
u32 Coll_DamagePlayer(struct StagePlayer *p);
void PlayerSetHeight(struct StagePlayer *p, s32 height);
s32 PlayerCastCeilingSensor(u8 angle, struct StagePlayer *p);
void InitScatteringRings(s32 x, s32 y, s32 rings);

extern u16 gStageFlags;
// the player's rings
#define gRingCount gUnknown_03004FEC
extern u16 gUnknown_03004FEC;

#define MOVESTATE_FACING_LEFT 0x1
#define MOVESTATE_IN_AIR 0x2
#define MOVESTATE_4 0x4
#define MOVESTATE_STOOD_ON_OBJ 0x8
#define MOVESTATE_FLIP_WITH_MOVE_DIR 0x10
#define MOVESTATE_20 0x20
#define MOVESTATE_IN_WATER 0x40
#define MOVESTATE_100 0x100
#define MOVESTATE_SPINDASH 0x400
#define MOVESTATE_1000000 0x1000000
#define ITEM_EFFECT_SHIELD 0x01
#define ITEM_EFFECT_MAGNET_SHIELD 0x08
// the character held by an object, which nothing else can then take
#define ITEM_EFFECT_HELD 0x80
// how the character looks hurt, and the frames nothing can hurt them again
#define CHARSTATE_HURT 15
#define HURT_SAFE_FRAMES 120
#define SE_SHIELD_LOST 119
// the multiplayer race for rings, where a hit takes 10 at most
#define GAME_MODE_RING_RACE 6
// the stage playing a demo
#define STAGE_FLAG_DEMO 0x40
// what tells the other consoles this player lost rings
#define ROOMEVENT_RING_LOSS 4

/** What a console tells the others of the rings its player lost. */
struct RoomEventRings {
  /* 0x00 */ u8 type;
  /* 0x01 */ u8 ringCount;
};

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
#ifndef MATCHING
// the console's time for Coll_Player_Enemy_Attack's test of two boxes, its code from `at`: across and then down, each
// its first side against the other's, going on to `miss` or to the code past the test, at `at` + 0x96
#define BOXES_TOUCH_TIME(at, miss, x0, y0, b0, x1, y1, b1)                                                       \
  do {                                                                                                           \
    s32 l0_ = BOX_LEFT(x0, b0), r0_ = BOX_RIGHT(x0, b0), t0_ = BOX_TOP(y0, b0), d0_ = BOX_BOTTOM(y0, b0);       \
    s32 l1_ = BOX_LEFT(x1, b1), r1_ = BOX_RIGHT(x1, b1), t1_ = BOX_TOP(y1, b1), d1_ = BOX_BOTTOM(y1, b1);       \
    int meet_;                                                                                                   \
    TIME((at), (at) + 0x22, l0_ > l1_ ? (at) + 0x3Bu : (at) + 0x25u, IW, IW, IW);                                \
    if (l0_ <= l1_) {                                                                                            \
      TIME((at) + 0x24, (at) + 0x34, r0_ >= l1_ ? (at) + 0x4Du : (at) + 0x37u, IW);                              \
      meet_ = r0_ >= l1_ ? 1 : l0_ < l1_ ? 0 : 2;                                                               \
      if (r0_ < l1_) TIME((at) + 0x36, (at) + 0x38, l0_ < l1_ ? (miss) : (at) + 0x3Bu);                          \
    } else {                                                                                                     \
      meet_ = 2;                                                                                                 \
    }                                                                                                            \
    if (meet_ == 2) {                                                                                            \
      TIME((at) + 0x3A, (at) + 0x4A, r1_ < l0_ ? (miss) : (at) + 0x4Du, IW);                                     \
      meet_ = r1_ >= l0_;                                                                                        \
    }                                                                                                            \
    if (meet_) {                                                                                                 \
      TIME((at) + 0x4C, (at) + 0x6C, t0_ > t1_ ? (at) + 0x85u : (at) + 0x6Fu, IW, IW, IW);                       \
      if (t0_ <= t1_) {                                                                                          \
        TIME((at) + 0x6E, (at) + 0x7E, d0_ >= t1_ ? (at) + 0x97u : (at) + 0x81u, IW);                            \
        meet_ = d0_ >= t1_ ? 1 : t0_ < t1_ ? 0 : 2;                                                             \
        if (d0_ < t1_) TIME((at) + 0x80, (at) + 0x82, t0_ < t1_ ? (miss) : (at) + 0x85u);                        \
      } else {                                                                                                   \
        meet_ = 2;                                                                                               \
      }                                                                                                          \
      if (meet_ == 2) TIME((at) + 0x84, (at) + 0x94, d1_ < t0_ ? (miss) : (at) + 0x97u, IW);                     \
    }                                                                                                            \
  } while (0)
#else
#define BOXES_TOUCH_TIME(at, miss, x0, y0, b0, x1, y1, b1)
#endif

/** Coll_Player_Enemy_Attack, 0x0800B4F8: an enemy's sprite at a place meeting each character alive, and whether it
 *  was beaten. A character's attack box beats it, and sends them back up if they were falling; their body beats it
 *  when they're invincible, and is hurt when not. Beaten, it leaves a dust cloud, an animal and its score, and in a
 *  multiplayer game the other consoles are told, as this one is when another beat it. */
u32 Coll_Player_Enemy_Attack(struct Sprite *s, s16 sx, s16 sy) {
  struct StagePlayer *player;
  struct PlayerSprite2 *sprPlayer;
  struct SpriteBase *eb;
  s32 i;

  i = 0;
  TIME(0x0800B4F8, 0x0800B51C, s->hitboxes[0].index == -1 ? 0x0800B51Fu : 0x0800B541u, IW);
  if (s->hitboxes[0].index == -1) {
    TIME(0x0800B51E, 0x0800B51E, 0x0800B783u);
    TIME(0x0800B782, 0x0800B792, BACK);
    return 0;
  }

  i = 0;
  eb = TASK_DATA(gCurTask);
  TIME(0x0800B540, 0x0800B55C, 0x0800B55Fu, IW, IW);
  do {
    player = PLAYER(i);
    sprPlayer = &player->bodySprite->s;
    TIME(0x0800B55E, 0x0800B564, i == 0 ? 0x0800B569u : 0x0800B567u);
#ifndef MATCHING
    if (i != 0) TIME(0x0800B566, 0x0800B566, 0x0800B569u);
#endif
    TIME(0x0800B568, 0x0800B578, (player->moveState & MOVESTATE_DEAD) ? 0x0800B57Bu : 0x0800B57Du, IW, IW);
#ifndef MATCHING
    if (player->moveState & MOVESTATE_DEAD) TIME(0x0800B57A, 0x0800B57A, 0x0800B76Fu);
#endif

    if (!(player->moveState & MOVESTATE_DEAD)) {
      TIME(0x0800B57C, 0x0800B582, gGameMode > 1 ? 0x0800B585u : 0x0800B595u, IW);
#ifndef MATCHING
      if (gGameMode > 1)
        TIME(0x0800B584, 0x0800B592, (s8)eb->me->x == MAP_ENTITY_BEATEN_ELSEWHERE ? 0x0800B521u : 0x0800B595u, IW, EW);
#endif
      if (gGameMode > 1 && ((s8)eb->me->x == MAP_ENTITY_BEATEN_ELSEWHERE)) {
        TIME(0x0800B520, 0x0800B532, 0x0801FEA1u);
        CreateDustCloud(sx, sy);
        TIME(0x0800B534, 0x0800B53A, 0x08054921u);
        CreateTrappedAnimal(sx, sy);
        TIME(0x0800B53C, 0x0800B53E, 0x0800B785u);
        TIME(0x0800B784, 0x0800B792, BACK);
        return 1;
      }

      {
#ifndef MATCHING
        // the Rush boost's box beats it without a bounce, and shakes the screen (defeat.js attackTest)
        if (sa_rush_box(s, sx, sy, player)) {
          CreateDustCloud(sx, sy);
          CreateTrappedAnimal(sx, sy);
          CreateEnemyDefeatScoreAndManageLives(sx, sy);
          sa_rush_shake();
          return 1;
        }
#endif
        TIME(0x0800B594, 0x0800B59E, sprPlayer->hitboxes[1].index != -1 ? 0x0800B5A1u : 0x0800B675u, IW);
        if (sprPlayer->hitboxes[1].index != -1) {
          BOXES_TOUCH_TIME(0x0800B5A0, 0x0800B675u, sx, sy, s->hitboxes[0], player->x >> 8, player->y >> 8,
                           sprPlayer->hitboxes[1]);
          if (BOXES_TOUCH(sx, sy, s->hitboxes[0], player->x >> 8, player->y >> 8, sprPlayer->hitboxes[1])) {
            TIME(0x0800B636, 0x0800B63C, gGameMode > 1 ? 0x0800B63Fu : 0x0800B655u, IW);
            if (gGameMode > 1) {
              struct RoomEventEnemy *roomEvent;
              TIME(0x0800B63E, 0x0800B640, 0x080182B1u);
              roomEvent = CreateRoomEvent();
              roomEvent->type = ROOMEVENT_ENEMY_DESTROYED;
              roomEvent->x = eb->regionX;
              roomEvent->y = eb->regionY;
              roomEvent->id = eb->id;
              TIME(0x0800B642, 0x0800B652, 0x0800B655u, IW, IW, IW, IW, IW, IW, IW);
            }

            TIME(0x0800B654, 0x0800B65C, player->speedAirY > 0 ? 0x0800B65Fu : 0x0800B743u, IW, IW);
            if (player->speedAirY > 0) {
              player->speedAirY = -player->speedAirY;
              TIME(0x0800B65E, 0x0800B662, 0x0800B743u, IW);
            }

            TIME(0x0800B742, 0x0800B74E, 0x0801FEA1u);
            CreateDustCloud(sx, sy);
            TIME(0x0800B750, 0x0800B756, 0x08054921u);
            CreateTrappedAnimal(sx, sy);
            TIME(0x0800B758, 0x0800B75E, 0x080095CDu);
            CreateEnemyDefeatScoreAndManageLives(sx, sy);
            TIME(0x0800B760, 0x0800B762, 0x0800B785u);
            TIME(0x0800B784, 0x0800B792, BACK);

            return 1;
          }
        }

        TIME(0x0800B674, 0x0800B67E, sprPlayer->hitboxes[0].index != -1 ? 0x0800B681u : 0x0800B76Fu, IW);
#ifndef MATCHING
        if (sprPlayer->hitboxes[0].index != -1)
          BOXES_TOUCH_TIME(0x0800B680, 0x0800B76Fu, sx, sy, s->hitboxes[0], player->x >> 8, player->y >> 8,
                           sprPlayer->hitboxes[0]);
#endif
        if (sprPlayer->hitboxes[0].index != -1
            && (BOXES_TOUCH(sx, sy, s->hitboxes[0], player->x >> 8, player->y >> 8, sprPlayer->hitboxes[0]))) {
          TIME(0x0800B716, 0x0800B722, (player->itemEffect & ITEM_EFFECT_INVINCIBLE) ? 0x0800B725u : 0x0800B769u, IW);
          if (player->itemEffect & ITEM_EFFECT_INVINCIBLE) {
            TIME(0x0800B724, 0x0800B72A, gGameMode > 1 ? 0x0800B72Du : 0x0800B743u, IW);
            if (gGameMode > 1) {
              struct RoomEventEnemy *roomEvent;
              TIME(0x0800B72C, 0x0800B72E, 0x080182B1u);
              roomEvent = CreateRoomEvent();
              roomEvent->type = ROOMEVENT_ENEMY_DESTROYED;
              roomEvent->x = eb->regionX;
              roomEvent->y = eb->regionY;
              roomEvent->id = eb->id;
              TIME(0x0800B730, 0x0800B740, 0x0800B743u, IW, IW, IW, IW, IW, IW, IW);
            }

            TIME(0x0800B742, 0x0800B74E, 0x0801FEA1u);
            CreateDustCloud(sx, sy);
            TIME(0x0800B750, 0x0800B756, 0x08054921u);
            CreateTrappedAnimal(sx, sy);
            TIME(0x0800B758, 0x0800B75E, 0x080095CDu);
            CreateEnemyDefeatScoreAndManageLives(sx, sy);
            TIME(0x0800B760, 0x0800B762, 0x0800B785u);
            TIME(0x0800B784, 0x0800B792, BACK);

            return 1;
          } else {
            TIME(0x0800B768, 0x0800B76C, 0x0800C559u);
            Coll_DamagePlayer(player);
          }
        }
      }
    }
    TIME(0x0800B76E, 0x0800B77E, i + 1 < (s8)gUnknown_03005088 ? 0x0800B781u : 0x0800B783u, IW);
#ifndef MATCHING
    if (i + 1 < (s8)gUnknown_03005088) TIME(0x0800B780, 0x0800B780, 0x0800B55Fu);
#endif
  } while (++i < (s8)gUnknown_03005088);

  TIME(0x0800B782, 0x0800B792, BACK);
  return 0;
}

/** Coll_Player_Projectile, 0x0800B798: a shot's sprite at a place hurting each character alive whose body it touches,
 *  and whether it hurt any. */
u32 Coll_Player_Projectile(struct Sprite *s, s16 sx, s16 sy) {
  struct StagePlayer *p;
  struct PlayerSprite2 *sprPlayer;
  u32 result = 0;
  s32 i;

  TIME(0x0800B798, 0x0800B7B8, s->hitboxes[0].index == -1 ? 0x0800B897u : 0x0800B7BBu, IW);
  if (s->hitboxes[0].index != -1) {
    i = 0;
    TIME(0x0800B7BA, 0x0800B7C8, 0x0800B7CBu);
    do {
      TIME_PICK(i, 0x0800B7CA, 0x0800B7D0);
      p = PLAYER(i);
      {
        sprPlayer = &p->bodySprite->s;

        TIME(0x0800B7D4, 0x0800B7E4, (p->moveState & MOVESTATE_DEAD) ? 0x0800B887u : 0x0800B7E7u, IW, IW);
#ifndef MATCHING
        if (!(p->moveState & MOVESTATE_DEAD))
          TIME(0x0800B7E6, 0x0800B7EE, sprPlayer->hitboxes[0].index == -1 ? 0x0800B887u : 0x0800B7F1u, IW);
#endif
        if ((p->moveState & MOVESTATE_DEAD) || sprPlayer->hitboxes[0].index == -1) {
          TIME(0x0800B886, 0x0800B894, i + 1 < (s8)gUnknown_03005088 ? 0x0800B7CBu : 0x0800B897u, IW);
          continue;
        }

        TIME_BOXES(0x0800B7F0, 0x1C, 0x1C, 0x0800B887u, sx, sy, s->hitboxes[0], p->x >> 8, p->y >> 8,
                   sprPlayer->hitboxes[0]);
        if (BOXES_TOUCH(sx, sy, s->hitboxes[0], p->x >> 8, p->y >> 8, sprPlayer->hitboxes[0])) {
          TIME(0x0800B87C, 0x0800B880, 0x0800C559u);
          Coll_DamagePlayer(p);
          result = 1;
          TIME(0x0800B882, 0x0800B884, 0x0800B887u);
        }
      }
      TIME(0x0800B886, 0x0800B894, i + 1 < (s8)gUnknown_03005088 ? 0x0800B7CBu : 0x0800B897u, IW);
      // (stepped with `=`, so the console's stack has it at Coll_DamagePlayer's call: tools/README.md)
    } while (i = i + 1, i < (s8)gUnknown_03005088);
  }

  TIME(0x0800B896, 0x0800B8A6, BACK);
  return result;
}

/** Coll_Player_Boss_1, 0x0800BA5C: the Egg Hammer Tank's sprite at a place meeting one character alive, and what
 *  came of it: 2 when its second box hurt them, 1 when their attack box hit its body, which sends them back the way
 *  they came, Amy at half her speed across, 2 again when its body hurt theirs, and 0 for nothing. */
u32 Coll_Player_Boss_1(struct Sprite *s, s16 sx, s16 sy, struct StagePlayer *p) {
  struct PlayerSprite2 *sprPlayer;

  sprPlayer = &p->bodySprite->s;

  if (s->hitboxes[0].index == -1) {
    return 0;
  }

  if (s->hitboxes[1].index == -1) {
    return 0;
  }

  if (p->moveState & MOVESTATE_DEAD) {
    return 0;
  }

  if (sprPlayer->hitboxes[1].index != -1) {
    if (BOXES_TOUCH(sx, sy, s->hitboxes[1], p->x >> 8, p->y >> 8, sprPlayer->hitboxes[0])) {
      Coll_DamagePlayer(p);
      return 2;
    }

    if (BOXES_TOUCH(sx, sy, s->hitboxes[0], p->x >> 8, p->y >> 8, sprPlayer->hitboxes[1])) {
      if (p->character != CHARACTER_AMY) {
        p->speedAirX = -p->speedAirX;
        p->speedAirY = -p->speedAirY;
      } else {
        p->speedAirX = p->speedAirX >> 1;
        p->speedAirY = -p->speedAirY;
      }

      return 1;
    }
  }

  if (sprPlayer->hitboxes[0].index != -1) {
    if (BOXES_TOUCH(sx, sy, s->hitboxes[0], p->x >> 8, p->y >> 8, sprPlayer->hitboxes[0])) {
      Coll_DamagePlayer(p);
      return 2;
    }
  }

  return 0;
}

/** Coll_DamagePlayer, 0x0800C558: a character hurt, unless they're invincible or were just hurt: thrown back and up,
 *  half as far in water, standing up, out of whatever held them. The player with no shield loses their rings, 10 at
 *  most in a ring race, and with none dies, outside a demo and the two modes nobody dies in; a shield is lost in
 *  their place. In a multiplayer game the other consoles are told of the rings. */
u32 Coll_DamagePlayer(struct StagePlayer *p) {
  TIME(0x0800C558, 0x0800C562, (s16)p->unk1E > 0 ? 0x0800C56Du : 0x0800C565u, IW);
#ifndef MATCHING
  if ((s16)p->unk1E <= 0) TIME(0x0800C564, 0x0800C56A, (s16)p->unk1C > 0 ? 0x0800C56Du : 0x0800C571u, IW);
#endif
  if ((s16)p->unk1E > 0 || (s16)p->unk1C > 0) {
    TIME(0x0800C56C, 0x0800C56E, 0x0800C70Du);
    TIME(0x0800C70C, 0x0800C710, BACK);
    return 0;
  }

#ifndef MATCHING
  if (sa_rush_protects(p)) return 0;
  sa_boost_hit(p);
  if (p == &gStagePlayer) {
    extern void sa_ach_player_hit(void);
    sa_ach_player_hit();
  }
#endif
  p->unk1C = HURT_SAFE_FRAMES;

  TIME(0x0800C570, 0x0800C57C, p->speedAirX < 0 ? 0x0800C58Bu : 0x0800C57Fu, IW, IW, IW);
#ifndef MATCHING
  if (p->speedAirX >= 0) TIME(0x0800C57E, 0x0800C580, p->speedAirX != 0 ? 0x0800C591u : 0x0800C583u);
  if (p->speedAirX == 0)
    TIME(0x0800C582, 0x0800C588, (p->moveState & MOVESTATE_FACING_LEFT) ? 0x0800C58Bu : 0x0800C591u);
#endif
  if ((p->speedAirX < 0) || (p->speedAirX == 0 && (p->moveState & MOVESTATE_FACING_LEFT))) {
    p->speedAirX = +0x180;
    TIME(0x0800C58A, 0x0800C58E, 0x0800C593u);
  } else {
    p->speedAirX = -0x180;
    TIME(0x0800C590, 0x0800C590, 0x0800C593u);
  }

  p->speedAirY = -0x300;

  TIME(0x0800C592, 0x0800C5A0, (p->moveState & MOVESTATE_IN_WATER) ? 0x0800C5A3u : 0x0800C5B1u, IW, IW);
  if (p->moveState & MOVESTATE_IN_WATER) {
    p->speedAirY = p->speedAirY >> 1;
    p->speedAirX = p->speedAirX >> 1;
    TIME(0x0800C5A2, 0x0800C5AE, 0x0800C5B1u, IW, IW, IW);
  }

  p->moveState &= ~MOVESTATE_STOOD_ON_OBJ;
  p->moveState &= ~MOVESTATE_20;
  p->moveState &= ~MOVESTATE_4;
  p->moveState &= ~MOVESTATE_FLIP_WITH_MOVE_DIR;
  p->moveState |= MOVESTATE_IN_AIR;
  p->moveState &= ~MOVESTATE_SPINDASH;
  p->moveState &= ~MOVESTATE_100;

  p->unk40 = CHARSTATE_HURT;

  TIME(0x0800C5B0, 0x0800C5DE, 0x08045139u, IW, IW);
  PlayerSetHeight(p, 14);
  p->unkE = 6;
  p->unkF = 14;

#ifdef MATCHING
  // the original's compiler writes these two zeros its own way only when told each instruction
  {
    u8 *ptr = &p->unk3D;
    u32 zero = 0;
    asm("strb %0, [%1]" ::"r"(zero), "r"(ptr));
    asm("add %0, #1" : "=r"(ptr));
    asm("strb %0, [%1]" ::"r"(zero), "r"(ptr));
  }
#else
  p->unk3D = 0;
  p->unk3E = 0;
#endif

  TIME(0x0800C5E0, 0x0800C602, (p->moveState & MOVESTATE_1000000) ? 0x0800C605u : 0x0800C659u, IW, IW, IW, IW, IW);
  if (p->moveState & MOVESTATE_1000000) {
    p->unk27 ^= 1;

    TIME(0x0800C604, 0x0800C61C, 0x08043AA5u, IW, IW, IW);
    if (PlayerCastCeilingSensor(p->unk14 + 0x80, p) < 4) {
      p->unk27 ^= 1;
      TIME(0x0800C61E, 0x0800C620, 0x0800C623u);
      TIME(0x0800C622, 0x0800C628, 0x0800C659u, IW, IW);
    } else {
      TIME(0x0800C61E, 0x0800C620, 0x0800C639u);
      TIME(0x0800C638, 0x0800C656, 0x0800C659u, IW, IW, IW, IW, IW, IW, IW);
      p->moveState &= ~MOVESTATE_1000000;
      p->itemEffect &= ~ITEM_EFFECT_HELD;
      p->bodySprite->s.frameFlags &= ~0x3000;
      p->bodySprite->s.frameFlags |= 0x2000;
    }
  }

  p->itemEffect &= ~ITEM_EFFECT_HELD;

  TIME(0x0800C658, 0x0800C66E, p->playerId != 0 ? 0x0800C70Bu : 0x0800C671u, IW, IW, IW);
  if (p->playerId == 0) {
    TIME(0x0800C670, 0x0800C676,
         (p->itemEffect & (ITEM_EFFECT_SHIELD | ITEM_EFFECT_MAGNET_SHIELD)) ? 0x0800C6FDu : 0x0800C679u);
    if (!(p->itemEffect & (ITEM_EFFECT_SHIELD | ITEM_EFFECT_MAGNET_SHIELD))) {
      TIME(0x0800C678, 0x0800C67E, gRingCount == 0 ? 0x0800C6D1u : 0x0800C681u, IW);
      if (gRingCount != 0) {
        u32 rings = gRingCount;

        TIME(0x0800C680, 0x0800C688, gGameMode != GAME_MODE_RING_RACE ? 0x0800C695u : 0x0800C68Bu, IW);
#ifndef MATCHING
        if (gGameMode == GAME_MODE_RING_RACE) {
          TIME(0x0800C68A, 0x0800C68E, rings > 10 ? 0x0800C691u : 0x0800C693u);
          if (rings > 10) TIME(0x0800C690, 0x0800C690, 0x0800C693u);
          TIME(0x0800C692, 0x0800C692, 0x0800C695u);
        }
#endif
        if (gGameMode == GAME_MODE_RING_RACE) {
#ifdef MATCHING
          register u32 rings2 asm("r0") = rings;
#else
          u32 rings2 = rings;
#endif

          if (rings > 10) {
            rings2 = 10;
          }
          rings = rings2;
        }

        TIME(0x0800C694, 0x0800C6A0, 0x08040ADDu, IW, IW);
        InitScatteringRings(p->x >> 8, p->y >> 8, rings);

        TIME(0x0800C6A2, 0x0800C6A8, gGameMode > 1 ? 0x0800C6ABu : 0x0800C6B5u, IW);
        if (gGameMode > 1) {
          struct RoomEventRings *roomEvent;
          TIME(0x0800C6AA, 0x0800C6AC, 0x080182B1u);
          roomEvent = CreateRoomEvent();
          roomEvent->type = ROOMEVENT_RING_LOSS;
          roomEvent->ringCount = rings;
          TIME(0x0800C6AE, 0x0800C6B2, 0x0800C6B5u, IW, IW);
        }

        gRingCount -= rings;
        TIME(0x0800C6B4, 0x0800C6BC, 0x0800C70Bu, IW, IW);
      } else {
        TIME(0x0800C6D0, 0x0800C6DA, (gStageFlags & STAGE_FLAG_DEMO) ? 0x0800C70Bu : 0x0800C6DDu, IW);
        if (!(gStageFlags & STAGE_FLAG_DEMO)) {
          TIME(0x0800C6DC, 0x0800C6E2, gGameMode == 4 ? 0x0800C70Bu : 0x0800C6E5u, IW);
          if (gGameMode == 4) {
            TIME(0x0800C70A, 0x0800C710, BACK);
            return 1;
          }

          TIME(0x0800C6E4, 0x0800C6E6, gGameMode == 5 ? 0x0800C70Bu : 0x0800C6E9u);
          if (gGameMode == 5) {
            TIME(0x0800C70A, 0x0800C710, BACK);
            return 1;
          }

          p->moveState |= MOVESTATE_DEAD;
          TIME(0x0800C6E8, 0x0800C6F0, 0x0800C70Bu, IW, IW);
        }
      }
    } else {
      TIME(0x0800C6FC, 0x0800C700, 0x080977E5u);
      m4aSongNumStart(SE_SHIELD_LOST);
      p->itemEffect &= ~(ITEM_EFFECT_MAGNET_SHIELD | ITEM_EFFECT_SHIELD);
      TIME(0x0800C702, 0x0800C708, 0x0800C70Bu, IW, IW);
    }
  }

  TIME(0x0800C70A, 0x0800C710, BACK);
  return 1;
}
