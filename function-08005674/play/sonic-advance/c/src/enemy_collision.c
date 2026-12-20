// An enemy meeting the characters: beaten by an attack, or by a body that's invincible, and hurting any other.
#include "core.h"
#include "sprite.h"
#include "stage_objects.h"
#include "task.h"
#include "extra_hooks.h"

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
  if (s->hitboxes[0].index == -1) {
    return 0;
  }

  i = 0;
  eb = TASK_DATA(gCurTask);
  do {
    player = PLAYER(i);
    sprPlayer = &player->bodySprite->s;

    if (!(player->moveState & MOVESTATE_DEAD)) {
      if (gGameMode > 1 && ((s8)eb->me->x == MAP_ENTITY_BEATEN_ELSEWHERE)) {
        CreateDustCloud(sx, sy);
        CreateTrappedAnimal(sx, sy);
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
        if (sprPlayer->hitboxes[1].index != -1) {
          if (BOXES_TOUCH(sx, sy, s->hitboxes[0], player->x >> 8, player->y >> 8, sprPlayer->hitboxes[1])) {
            if (gGameMode > 1) {
              struct RoomEventEnemy *roomEvent = CreateRoomEvent();
              roomEvent->type = ROOMEVENT_ENEMY_DESTROYED;
              roomEvent->x = eb->regionX;
              roomEvent->y = eb->regionY;
              roomEvent->id = eb->id;
            }

            if (player->speedAirY > 0) {
              player->speedAirY = -player->speedAirY;
            }

            CreateDustCloud(sx, sy);
            CreateTrappedAnimal(sx, sy);
            CreateEnemyDefeatScoreAndManageLives(sx, sy);

            return 1;
          }
        }

        if (sprPlayer->hitboxes[0].index != -1
            && (BOXES_TOUCH(sx, sy, s->hitboxes[0], player->x >> 8, player->y >> 8, sprPlayer->hitboxes[0]))) {
          if (player->itemEffect & ITEM_EFFECT_INVINCIBLE) {
            if (gGameMode > 1) {
              struct RoomEventEnemy *roomEvent = CreateRoomEvent();
              roomEvent->type = ROOMEVENT_ENEMY_DESTROYED;
              roomEvent->x = eb->regionX;
              roomEvent->y = eb->regionY;
              roomEvent->id = eb->id;
            }

            CreateDustCloud(sx, sy);
            CreateTrappedAnimal(sx, sy);
            CreateEnemyDefeatScoreAndManageLives(sx, sy);

            return 1;
          } else {
            Coll_DamagePlayer(player);
          }
        }
      }
    }
  } while (++i < (s8)gUnknown_03005088);

  return 0;
}

/** Coll_Player_Projectile, 0x0800B798: a shot's sprite at a place hurting each character alive whose body it touches,
 *  and whether it hurt any. */
u32 Coll_Player_Projectile(struct Sprite *s, s16 sx, s16 sy) {
  struct StagePlayer *p;
  struct PlayerSprite2 *sprPlayer;
  u32 result = 0;
  s32 i;

  if (s->hitboxes[0].index != -1) {
    i = 0;
    do {
      p = PLAYER(i);
      {
        sprPlayer = &p->bodySprite->s;

        if ((p->moveState & MOVESTATE_DEAD) || sprPlayer->hitboxes[0].index == -1) {
          continue;
        }

        if (BOXES_TOUCH(sx, sy, s->hitboxes[0], p->x >> 8, p->y >> 8, sprPlayer->hitboxes[0])) {
          Coll_DamagePlayer(p);
          result = 1;
        }
      }
    } while (++i < (s8)gUnknown_03005088);
  }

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
  if ((s16)p->unk1E > 0 || (s16)p->unk1C > 0) {
    return 0;
  }

#ifndef MATCHING
  if (sa_rush_protects(p)) return 0;
  sa_boost_hit(p);
#endif
  p->unk1C = HURT_SAFE_FRAMES;

  if ((p->speedAirX < 0) || (p->speedAirX == 0 && (p->moveState & MOVESTATE_FACING_LEFT))) {
    p->speedAirX = +0x180;
  } else {
    p->speedAirX = -0x180;
  }

  p->speedAirY = -0x300;

  if (p->moveState & MOVESTATE_IN_WATER) {
    p->speedAirY = p->speedAirY >> 1;
    p->speedAirX = p->speedAirX >> 1;
  }

  p->moveState &= ~MOVESTATE_STOOD_ON_OBJ;
  p->moveState &= ~MOVESTATE_20;
  p->moveState &= ~MOVESTATE_4;
  p->moveState &= ~MOVESTATE_FLIP_WITH_MOVE_DIR;
  p->moveState |= MOVESTATE_IN_AIR;
  p->moveState &= ~MOVESTATE_SPINDASH;
  p->moveState &= ~MOVESTATE_100;

  p->unk40 = CHARSTATE_HURT;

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

  if (p->moveState & MOVESTATE_1000000) {
    p->unk27 ^= 1;

    if (PlayerCastCeilingSensor(p->unk14 + 0x80, p) < 4) {
      p->unk27 ^= 1;
    } else {
      p->moveState &= ~MOVESTATE_1000000;
      p->itemEffect &= ~ITEM_EFFECT_HELD;
      p->bodySprite->s.frameFlags &= ~0x3000;
      p->bodySprite->s.frameFlags |= 0x2000;
    }
  }

  p->itemEffect &= ~ITEM_EFFECT_HELD;

  if (p->playerId == 0) {
    if (!(p->itemEffect & (ITEM_EFFECT_SHIELD | ITEM_EFFECT_MAGNET_SHIELD))) {
      if (gRingCount != 0) {
        u32 rings = gRingCount;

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

        InitScatteringRings(p->x >> 8, p->y >> 8, rings);

        if (gGameMode > 1) {
          struct RoomEventRings *roomEvent = CreateRoomEvent();
          roomEvent->type = ROOMEVENT_RING_LOSS;
          roomEvent->ringCount = rings;
        }

        gRingCount -= rings;
      } else if (!(gStageFlags & STAGE_FLAG_DEMO)) {
        if (gGameMode == 4) {
          return 1;
        }

        if (gGameMode == 5) {
          return 1;
        }

        p->moveState |= MOVESTATE_DEAD;
      }
    } else {
      m4aSongNumStart(SE_SHIELD_LOST);
      p->itemEffect &= ~(ITEM_EFFECT_MAGNET_SHIELD | ITEM_EFFECT_SHIELD);
    }
  }

  return 1;
}
