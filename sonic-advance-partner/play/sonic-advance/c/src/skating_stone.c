// The skating stone: a round stone on Ice Mountain that waits where it was left, until a player lands on it,
// when it slides away along the ground at speed, breaking into pieces if it lands too hard or hits a wall.
#include "core.h"
#include "malloc.h"
#include "sprite.h"
#include "stage_init.h"
#include "stage_objects.h"
#include "task.h"
#include "skating_stone.h"
#include "extra_hooks.h"

void m4aSongNumStop(u16 n);
u32 Coll_Player_SkatingStone(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p);
u32 Coll_Player_PlatformCrumbling(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p);
u32 Coll_Player_Entity_Intersection(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p);
void PlayerSetHeight(struct StagePlayer *p, s32 height);
void Player_TransitionCancelFlyingAndBoost(struct StagePlayer *p);
void *CreateRoomEvent(void);
s32 Div(s32 num, s32 denom);
s32 EntitySensorCast(s32 pos, s32 other, s32 layer, s32 step, u8 *outRotation,
                     s32 (*func)(s32 pos, s32 other, u32 layer, u8 *outRotation));
s32 PlayerSensorCast(s32 pos, s32 other, s32 layer, s32 step, u8 *outRotation,
                     s32 (*func)(s32 pos, s32 other, u32 layer, u8 *outRotation));
s32 GetTileWidthAndRotation(s32 x, s32 y, u32 layerAndFlags, u8 *outRotation);

// Amy, and a player walking
#define CHARACTER_AMY 3
#define CHARSTATE_WALK_A 4

extern const s16 gSineTable[];

#define ABS(value) ((value) < 0 ? -(value) : (value))

// a player dead, in the air, stood on something, curled up spinning, and turned with its run
#define MOVESTATE_IN_AIR 0x2
#define MOVESTATE_SPIN_ATTACK 0x4
#define MOVESTATE_STOOD_ON_OBJ 0x8
#define MOVESTATE_DEAD 0x80
// a solid object answers for a player on top of it, or held under it
#define SOLID_ON_TOP 0x8
#define SOLID_UNDER 0x10000
// a player climbing a wall: up, and down
#define CHARSTATE_CLIMB_UP 72
#define CHARSTATE_CLIMB_DOWN 73
// a stone another console in the game has started
#define MAP_ENTITY_SET_OFF_ELSEWHERE -3
// what this console tells the others when a player starts a stone
#define ROOMEVENT_PLATFORM_CHANGE 1

/** What this console tells the others of a stone a player started: which region its entity is in, which
 *  entity, and what it does. */
struct RoomEventPlatform {
  /* 0x00 */ u8 type;
  /* 0x01 */ u8 x;
  /* 0x02 */ u8 y;
  /* 0x03 */ u8 id;
  /* 0x04 */ u8 action;
};

// a sprite turned, at twice its size, by one of the console's matrices
#define SPRITE_ROTATED(matrix) ((matrix) | 0x20 | 0x40)
// what `from` points at copied to `to`, and `from` pointed at the copy: the original names the copy's place in the
// copy itself, which the console's compiler takes after where from; elsewhere that order has to be written out
#ifdef MATCHING
#define COPY_ON(from, to) DMA3_COPY16(from, (from = (to)), sizeof(*(from)))
#else
#define COPY_ON(from, to) { DMA3_COPY16(from, to, sizeof(*(from))) from = (to); }
#endif
// the breaking sound a stone's pieces make
#define SE_BOSS_HIT 143
// the pieces' kinds, small and large, stone and ice, and the tiles each takes
#define ANIM_ICE_STONE_PIECE_SMALL 0x22A
#define ANIM_STONE_PIECE_SMALL 0x225
#define TILES_STONE_PIECE_SMALL 1
#define ANIM_ICE_STONE_PIECE_LARGE 0x229
#define TILES_ICE_STONE_PIECE_LARGE 64
#define ANIM_STONE_PIECE_LARGE 0x224
#define TILES_STONE_PIECE_LARGE 16
// how many frames the pieces fly, how fast they start up and fall back, how fast they grow and how big they get
#define PIECES_FRAMES 60
#define PIECES_RISE -0x200
#define PIECES_FALL 40
#define PIECES_GROWTH 8
#define PIECES_BIGGEST 0x200
// how far each pair of pieces turns a frame
#define PIECES_TURN_FAST 42
#define PIECES_TURN_SLOW 14

extern u8 gOamMatrixIndex;   // the next of the console's matrices a turned sprite takes

// the stone's sound, started when it lands after a fall and stopped when it breaks or goes
#define SONG_SKATING_STONE 198
// its sprite and the tiles it takes, and its animations on Ice Mountain and elsewhere
#define TILES_SKATING_STONE 24
#define ANIM_ICE_STONE 0x211
#define ANIM_SKATING_STONE 0x223
// Ice Mountain, by its number counted from 0, whose stone is ice
#define ZONE_ICE_MOUNTAIN 3

/** A skating stone: its entity and sprite, what it keeps in the stretch between its sprite and its speeds,
 *  its speeds and offsets in 256ths of a pixel, whether it is falling, how many landings it has left, which
 *  players are on it, and which way it slides. */
struct SkatingStone {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct Sprite s;
  /* 0x3C */ u8 filler3C[96];
  /* 0x9C */ s32 unk9C;
  /* 0xA0 */ s32 qVelX;
  /* 0xA4 */ s32 qVelY;
  /* 0xA8 */ s32 qOffX;
  /* 0xAC */ s32 qOffY;
  /* 0xB0 */ u8 air;
  /* 0xB1 */ u8 hops;
  /* 0xB2 */ u8 riding;
  /* 0xB3 */ u8 left;
};

/** CreateEntity_SkatingStone, 0x0808C4BC: the stone's task for its entity, waiting where it is in the stage,
 *  its sprite drawn eighteenth with priority 2: ice in Ice Mountain, stone elsewhere. */
void CreateEntity_SkatingStone(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t = TaskCreate(CODE(Task_SkatingStoneInit), sizeof(struct SkatingStone), 0x2000, 0,
                              CODE(TaskDestructor_SkatingStone));
  struct SkatingStone *stone = TASK_DATA(t);
  struct Sprite *s = &stone->s;

  stone->base.regionX = regionX;
  stone->base.regionY = regionY;
  stone->base.me = me;
  stone->base.meX = me->x;
  stone->base.id = id;

  stone->unk9C = 0;
  stone->qVelX = 0;
  stone->qVelY = 0;
  stone->qOffX = 0;
  stone->qOffY = 0;
  stone->air = 0;
  stone->hops = me->d[0];
  stone->riding = 0;
  stone->left = me->d[1];

  s->x = TO_WORLD_POS(me->x, regionX);
  s->y = TO_WORLD_POS(me->y, regionY);
  SET_MAP_ENTITY_INITIALIZED(me);

  if ((gCurrentLevel >> 1) == ZONE_ICE_MOUNTAIN) {
    s->graphics.dest = VramMalloc(TILES_SKATING_STONE);
    s->graphics.anim = ANIM_ICE_STONE;
    s->variant = 0;
  } else {
    s->graphics.dest = VramMalloc(TILES_SKATING_STONE);
    s->graphics.anim = ANIM_SKATING_STONE;
    s->variant = 0;
  }

  s->oamFlags = SPRITE_OAM_ORDER(18);
  s->graphics.size = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = SPRITE_PRIORITY(2);
  UpdateSpriteAnimation(s);
}

/** Task_SkatingStoneInit, 0x0808C628: the stone waiting where it was left. Knuckles climbing against it is
 *  held to it, stopped 6 pixels under it when he is below and not climbing down, and tested once when he is
 *  above and not climbing up. A player landing on it is put in the air 44 pixels above where it was left,
 *  standing, and the stone starts to slide; another console starting it does the same. When no player starts
 *  it and its sprite is off the screen, it goes. */
void Task_SkatingStoneInit(void) {
  bool32 sliding = FALSE;
  s16 worldX, worldY;
  struct SkatingStone *stone = TASK_DATA(gCurTask);
  struct Sprite *s = &stone->s;
  struct MapEntity *me = stone->base.me;
  s32 i;

  worldX = TO_WORLD_POS(stone->base.meX, stone->base.regionX);
  worldY = TO_WORLD_POS(me->y, stone->base.regionY);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  i = 0;
  do {
    if (!(PLAYER_AT(i).moveState & MOVESTATE_DEAD)) {
      if (sub_80549FC()) {
        if (PLAYER_AT(i).y > (worldY << 8)) {
          if ((s8)PLAYER_AT(i).unk40 != CHARSTATE_CLIMB_DOWN) {
            if (Coll_Player_SkatingStone(s, worldX, worldY, &PLAYER_AT(i)) & SOLID_UNDER) {
              PLAYER_AT(i).y = (worldY + 6) << 8;
            }
          }
        } else if ((s8)PLAYER_AT(i).unk40 != CHARSTATE_CLIMB_UP) {
          Coll_Player_SkatingStone(s, worldX, worldY, &PLAYER_AT(i));
        }
      } else if (Coll_Player_SkatingStone(s, worldX, worldY, &PLAYER_AT(i)) & SOLID_ON_TOP) {
        PLAYER_AT(i).moveState &= ~MOVESTATE_STOOD_ON_OBJ;
        PLAYER_AT(i).moveState |= MOVESTATE_IN_AIR;
        PLAYER_AT(i).moveState &= ~0x100;
        PLAYER_AT(i).moveState &= ~MOVESTATE_SPIN_ATTACK;
        PLAYER_AT(i).moveState &= ~0x10;

        PlayerSetHeight(&PLAYER_AT(i), 14);
        PLAYER(i)->unkE = 6;
        PLAYER(i)->unkF = 14;
        PLAYER_AT(i).y = (worldY - 44) << 8;

        stone->riding |= 1 << i;
        stone->qVelX = 0;
        stone->qVelY = 0;
        stone->qOffX = 0;
        stone->qOffY = 0;
        sliding = TRUE;
#ifndef MATCHING
        // Bug fixes: its sound starts as it starts to slide; the cartridge's only starts when it lands after a
        // fall (skatingstones.js)
        if (sa_fixes_on()) m4aSongNumStart(SONG_SKATING_STONE);
#endif

        if (gGameMode > 1) {
          struct RoomEventPlatform *roomEvent = CreateRoomEvent();
          roomEvent->type = ROOMEVENT_PLATFORM_CHANGE;
          roomEvent->x = stone->base.regionX;
          roomEvent->y = stone->base.regionY;
          roomEvent->id = stone->base.id;
          roomEvent->action = 1;
        }
      }
    }

    if (gGameMode > 1 && (s8)me->x == MAP_ENTITY_SET_OFF_ELSEWHERE) {
      sliding = TRUE;
    }
  } while (++i < (s8)gUnknown_03005088);

  if (sliding) {
    gCurTask->main = CODE(Task_SkatingStoneSlide);
  }

  if (IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, stone->base.meX);
    TaskDestroy(gCurTask);
    return;
  } else {
    DisplaySprite(s);
  }
}

/** Task_SkatingStoneSlide, 0x0808C970: the stone sliding with its riders standing on it. It follows the
 *  ground on the first player's layer, gathering speed downhill and throwing its riders up the slope, leaps
 *  where the ground drops away, and lands the number of times it was left to land. It breaks, throwing its
 *  riders off, when it lands with none left or runs into a wall ahead of it on its right, whichever way it
 *  slides. A player who comes down on it while it slides climbs aboard; walls to either side of a rider push
 *  him off it, and while his body touches its box 12 pixels up it carries him, dropping him where that would
 *  take him into a wall; it is drawn under his feet. */
void Task_SkatingStoneSlide(void) {
  struct SkatingStone *stone = TASK_DATA(gCurTask);
  struct Sprite *s = &stone->s;
  struct MapEntity *me = stone->base.me;
  s16 worldX, worldY;
  s32 layer = 0;
  s32 i;
  u8 rot;

  worldX = TO_WORLD_POS(stone->base.meX, stone->base.regionX);
  worldY = TO_WORLD_POS(me->y, stone->base.regionY);

  stone->qOffY += stone->qVelY;
  s->y = (stone->qOffY >> 8) + worldY - gStageCamera.y;

  if (IS_OUT_OF_DISPLAY_RANGE(worldX, worldY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    m4aSongNumStop(SONG_SKATING_STONE);
    SET_MAP_ENTITY_NOT_INITIALIZED(me, stone->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  i = 0;
  do {
    if (!(PLAYER_AT(i).moveState & MOVESTATE_DEAD)) {
      if (i == 0) layer = PLAYER_AT(i).unk27;

      if (i < 8 && (stone->riding & (1 << i))) {
        PLAYER_AT(i).y =
            (worldY << 8) + stone->qOffY - ((PLAYER_AT(i).moveState & 0x404) ? 42 : 46) * 256;
      }
    }
  } while (++i < (s8)gUnknown_03005088);

  if (stone->air != 0) {
    if (EntitySensorCast(worldY + (stone->qOffY >> 8), worldX + (stone->qOffX >> 8), layer, 8, NULL,
                         CODE(GetTileHeightAndRotation))
        >= 0) {
      stone->qVelY += 32;
    } else {
      stone->qVelY = 0;
      stone->air = 0;

      if (stone->hops == 0) {
        i = 0;
        do {
          if (!(PLAYER_AT(i).moveState & MOVESTATE_DEAD) && i < 8 && (stone->riding & (1 << i))) {
            PLAYER_AT(i).speedAirY = -768;
            PLAYER_AT(i).speedAirX = stone->qVelX;
            PLAYER_AT(i).speedGroundX = stone->qVelX;
            Player_TransitionCancelFlyingAndBoost(&PLAYER_AT(i));
            PLAYER_AT(i).moveState &= ~MOVESTATE_STOOD_ON_OBJ;
            PLAYER_AT(i).moveState |= MOVESTATE_IN_AIR;
            PLAYER_AT(i).unk28 = 0;
            PLAYER_AT(i).unk40 = PLAYER_AT(i).character == CHARACTER_AMY ? 85 : 5;
#ifndef MATCHING
            // Bug fixes: thrown off spinning, the player is curled up as well, at a ball's height, unless it's Amy;
            // the cartridge shows the spin and leaves them not curled up (skatingstones.js)
            if (sa_fixes_on() && PLAYER_AT(i).character != CHARACTER_AMY) {
              PLAYER_AT(i).moveState |= MOVESTATE_SPIN_ATTACK;
              PlayerSetHeight(&PLAYER_AT(i), 9);
              PLAYER_AT(i).unkE = 6;
              PLAYER_AT(i).unkF = 9;
            }
#endif
            stone->riding &= ~(1 << i);
          }
        } while (++i < (s8)gUnknown_03005088);

        goto break_up;
      }

      m4aSongNumStart(SONG_SKATING_STONE);
      stone->hops--;
    }
  } else {
    s32 ground = PlayerSensorCast(worldY + (stone->qOffY >> 8), worldX + (stone->qOffX >> 8), layer, 8, &rot,
                                  CODE(GetTileHeightAndRotation));

    if (ground > 5) {
      m4aSongNumStop(SONG_SKATING_STONE);

      if ((gCurrentLevel >> 1) == ZONE_ICE_MOUNTAIN) {
        stone->qVelY += ABS(Div(stone->qVelX * 2, 5));
      } else {
        stone->qVelY -= ABS(Div(stone->qVelX * 3, 5));
      }
      stone->air = 1;
    } else {
      i = 0;
      do {
        if (!(PLAYER_AT(i).moveState & MOVESTATE_DEAD) && i < 8 && (stone->riding & (1 << i))) {
          PLAYER_AT(i).x += stone->left ? Div(gSineTable[(rot << 2) + 256], 6070)
                                        : -Div(gSineTable[(rot << 2) + 256], 6070);
        }
      } while (++i < (s8)gUnknown_03005088);

      stone->qVelX += stone->left ? -Div(gSineTable[(rot << 2) + 256], 1440)
                                  : Div(gSineTable[(rot << 2) + 256], 1440);
      stone->qOffY += (ground + 3) << 8;
    }
  }

#ifndef MATCHING
  // Bug fixes: sliding left, the wall that breaks it is the one 18 pixels to its left, ahead of it; the cartridge
  // looks to its right whichever way it slides (skatingstones.js)
  if (sa_fixes_on() && stone->left) {
    if (EntitySensorCast(worldX + (stone->qOffX >> 8) - 18, worldY + (stone->qOffY >> 8) - 30, layer, 8, &rot,
                         CODE(GetTileWidthAndRotation))
        < 0) {
      goto wall_ahead;
    }
    goto no_wall;
  }
#endif
  if (EntitySensorCast(worldX + (stone->qOffX >> 8) + 18, worldY + (stone->qOffY >> 8) - 30, layer, 8, &rot,
                       CODE(GetTileWidthAndRotation))
      < 0) {
#ifndef MATCHING
  wall_ahead:
#endif
    i = 0;
    do {
      if (!(PLAYER_AT(i).moveState & MOVESTATE_DEAD) && i < 8 && (stone->riding & (1 << i))) {
        PLAYER_AT(i).speedAirY = -768;
        PLAYER_AT(i).speedAirX = stone->qVelX;
        PLAYER_AT(i).speedGroundX = stone->qVelX;
        Player_TransitionCancelFlyingAndBoost(&PLAYER_AT(i));
        PLAYER_AT(i).moveState &= ~MOVESTATE_STOOD_ON_OBJ;
        PLAYER_AT(i).moveState |= MOVESTATE_IN_AIR;
        PLAYER_AT(i).unk28 = 0;
        PLAYER_AT(i).unk40 = PLAYER_AT(i).character == CHARACTER_AMY ? 85 : 5;
#ifndef MATCHING
        // Bug fixes: as above, thrown off spinning the player is curled up (skatingstones.js)
        if (sa_fixes_on() && PLAYER_AT(i).character != CHARACTER_AMY) {
          PLAYER_AT(i).moveState |= MOVESTATE_SPIN_ATTACK;
          PlayerSetHeight(&PLAYER_AT(i), 9);
          PLAYER_AT(i).unkE = 6;
          PLAYER_AT(i).unkF = 9;
        }
#endif
        stone->riding &= ~(1 << i);
      }
    } while (++i < (s8)gUnknown_03005088);
  } else {
#ifndef MATCHING
  no_wall:
#endif
    i = 0;
    do {
      if (!(PLAYER_AT(i).moveState & MOVESTATE_DEAD)) {
        if (i < 8 && (stone->riding & (1 << i))) {
          if (PLAYER_AT(i).moveState & MOVESTATE_IN_AIR) {
            stone->riding &= ~(1 << i);
          } else {
            s32 res;

            PLAYER_AT(i).moveState &= ~MOVESTATE_IN_AIR;
            PLAYER_AT(i).moveState &= ~0x100;
            PLAYER_AT(i).moveState &= ~0x10;

            res = EntitySensorCast(PLAYER_AT(i).x >> 8, PLAYER_AT(i).y >> 8, PLAYER_AT(i).unk27, 8, NULL,
                                   CODE(GetTileWidthAndRotation));
            if (res < 0) {
              PLAYER_AT(i).moveState &= ~MOVESTATE_STOOD_ON_OBJ;
              PLAYER_AT(i).moveState |= MOVESTATE_IN_AIR;
              stone->riding &= ~(1 << i);
              PLAYER_AT(i).x += res << 8;
            }

            res = EntitySensorCast(PLAYER_AT(i).x >> 8, PLAYER_AT(i).y >> 8, PLAYER_AT(i).unk27, -8, NULL,
                                   CODE(GetTileWidthAndRotation));
            if (res < 0) {
              PLAYER_AT(i).moveState &= ~MOVESTATE_STOOD_ON_OBJ;
              PLAYER_AT(i).moveState |= MOVESTATE_IN_AIR;
              stone->riding &= ~(1 << i);
              PLAYER_AT(i).x -= res << 8;
            }

            if (!Coll_Player_Entity_Intersection(s, worldX + (stone->qOffX >> 8),
                                                 worldY + (stone->qOffY >> 8) - 12, &PLAYER_AT(i))) {
              Player_TransitionCancelFlyingAndBoost(&PLAYER_AT(i));
              PLAYER_AT(i).moveState &= ~MOVESTATE_STOOD_ON_OBJ;
              PLAYER_AT(i).moveState |= MOVESTATE_IN_AIR;
              stone->riding &= ~(1 << i);
            } else {
              PLAYER_AT(i).x += stone->qVelX * 2;

              res = PlayerSensorCast((PLAYER_AT(i).x + stone->qVelX * 2) >> 8, PLAYER_AT(i).y >> 8,
                                     PLAYER_AT(i).unk27, 8, NULL, CODE(GetTileWidthAndRotation));
              if (res < 0) {
                Player_TransitionCancelFlyingAndBoost(&PLAYER_AT(i));
                PLAYER_AT(i).moveState &= ~MOVESTATE_STOOD_ON_OBJ;
                PLAYER_AT(i).moveState |= MOVESTATE_IN_AIR;
                PLAYER_AT(i).unk40 = PLAYER_AT(i).character == CHARACTER_AMY ? 85 : 5;
                PLAYER_AT(i).unk28 = 0;
                stone->riding &= ~(1 << i);
                PLAYER_AT(i).x += res << 8;
                PLAYER_AT(i).speedAirX = 0;
              } else {
                res = PlayerSensorCast((PLAYER_AT(i).x + stone->qVelX * 2) >> 8, PLAYER_AT(i).y >> 8,
                                       PLAYER_AT(i).unk27, -8, NULL, CODE(GetTileWidthAndRotation));
                if (res < 0) {
                  Player_TransitionCancelFlyingAndBoost(&PLAYER_AT(i));
                  PLAYER_AT(i).moveState &= ~MOVESTATE_STOOD_ON_OBJ;
                  PLAYER_AT(i).moveState |= MOVESTATE_IN_AIR;
                  PLAYER_AT(i).unk40 = PLAYER_AT(i).character == CHARACTER_AMY ? 85 : 5;
                  PLAYER_AT(i).unk28 = 0;
                  stone->riding &= ~(1 << i);
                  PLAYER_AT(i).x -= res << 8;
                  PLAYER_AT(i).speedAirX = 0;
                }
              }

              s->y = (PLAYER_AT(i).y >> 8) - gStageCamera.y
                     + ((PLAYER_AT(i).moveState & 0x404) ? 42 : 46);
            }
          }
        } else if (Coll_Player_PlatformCrumbling(s, worldX + (stone->qOffX >> 8), worldY + (stone->qOffY >> 8),
                                                 &PLAYER_AT(i))
                   & SOLID_ON_TOP) {
          PLAYER_AT(i).y += 0x100;
          if (i < 8) stone->riding |= 1 << i;
          Player_TransitionCancelFlyingAndBoost(&PLAYER_AT(i));
          PLAYER_AT(i).moveState |= MOVESTATE_STOOD_ON_OBJ;
          PLAYER_AT(i).moveState &= ~MOVESTATE_IN_AIR;
          PLAYER_AT(i).moveState &= ~0x100;
          PLAYER_AT(i).moveState &= ~0x10;
          PLAYER_AT(i).moveState &= ~MOVESTATE_SPIN_ATTACK;
          PLAYER_AT(i).unk40 = CHARSTATE_WALK_A;
          PlayerSetHeight(&PLAYER_AT(i), 14);
          PLAYER_AT(i).unkE = 6;
          PLAYER_AT(i).unkF = 14;
        }
      }
    } while (++i < (s8)gUnknown_03005088);

    stone->qOffX += stone->qVelX * 2;
    s->x = worldX + (stone->qOffX >> 8) - gStageCamera.x;
    UpdateSpriteAnimation(s);
    DisplaySprite(s);
    return;
  }

break_up:
  m4aSongNumStop(SONG_SKATING_STONE);

  // the place the pieces turn about, as the screen's middle
  gUnknown_0300120C = s->x;
  gUnknown_030020C0 = s->y;
  CreateSkatingStoneDebris(worldX + (stone->qOffX >> 8) - s->x, worldY + (stone->qOffY >> 8) - (s->y + 20));

  SET_MAP_ENTITY_NOT_INITIALIZED(me, stone->base.meX);
  TaskDestroy(gCurTask);
}

/** TaskDestructor_SkatingStone, 0x0808DB20: the stone gone, its tiles given back and its sound stopped. */
void TaskDestructor_SkatingStone(struct Task *t) {
  struct SkatingStone *stone = TASK_DATA(t);

  VramFree(stone->s.graphics.dest);
#ifndef MATCHING
  // Bug fixes: a stone that goes while it still waits leaves the sound alone, which is another stone's, sliding;
  // the cartridge stops it for every stone that goes (skatingstones.js)
  if (!(sa_fixes_on() && t->main == CODE(Task_SkatingStoneInit)))
#endif
  m4aSongNumStop(SONG_SKATING_STONE);
}

void sa2__sub_8004E14(struct Sprite *s, struct PieceTransform *transform);

/** How a piece is turned, stretched and placed. The console's compiler made every struct a whole number of words
 *  long, so each takes 12 bytes in the pieces' task. */
struct PieceTransform {
  /* 0x00 */ s16 rotation;
  /* 0x02 */ s16 scaleX;
  /* 0x04 */ s16 scaleY;
  /* 0x06 */ s16 x;
  /* 0x08 */ s16 y;
  /* 0x0A */ u16 unused;
};

/** The pieces a skating stone breaks into: their four sprites, how each is turned, stretched and placed, the
 *  frames they have flown, and how fast they go up, in 256ths of a pixel. */
struct SkatingStoneDebris {
  /* 0x00 */ struct Sprite s1;
  /* 0x30 */ struct Sprite s2;
  /* 0x60 */ struct Sprite s3;
  /* 0x90 */ struct Sprite s4;
  /* 0xC0 */ struct PieceTransform transform1;
  /* 0xCC */ struct PieceTransform transform2;
  /* 0xD8 */ struct PieceTransform transform3;
  /* 0xE4 */ struct PieceTransform transform4;
  /* 0xF0 */ u16 frames;
  /* 0xF2 */ s16 qSpeedY;
};

/** TaskDestructor_SkatingStoneDebris, 0x0808DB3C: the pieces gone, the first and third sprites' tiles given
 *  back (the second and fourth share them). */
void TaskDestructor_SkatingStoneDebris(struct Task *t) {
  struct SkatingStoneDebris *debris = TASK_DATA(t);

  VramFree(debris->s1.graphics.dest);
  VramFree(debris->s3.graphics.dest);
}

/** CreateSkatingStoneDebris, 0x0808D6EC: a skating stone's four pieces at a place from the middle the screen
 *  turns about: a small one and a large one where the stone was, and the same pair 16 pixels above, ice in Ice
 *  Mountain and stone elsewhere. Each is turned by a matrix of its own, starting at three quarters of its size
 *  and flying up, with the sound of breaking. */
void CreateSkatingStoneDebris(s16 x, s16 y) {
  struct Task *t = TaskCreate(CODE(Task_SkatingStoneDebris), sizeof(struct SkatingStoneDebris), 0x2000, 0,
                              CODE(TaskDestructor_SkatingStoneDebris));
  struct SkatingStoneDebris *debris = TASK_DATA(t);
  struct Sprite *s = &debris->s1;
  struct PieceTransform *tf = &debris->transform1;

  debris->frames = 0;
  debris->qSpeedY = PIECES_RISE;

  // a small piece
  s->graphics.dest = VramMalloc(TILES_STONE_PIECE_SMALL);
  if ((gCurrentLevel >> 1) == ZONE_ICE_MOUNTAIN) {
    s->graphics.anim = ANIM_ICE_STONE_PIECE_SMALL;
  } else {
    s->graphics.anim = ANIM_STONE_PIECE_SMALL;
  }
  s->variant = 0;
  s->oamFlags = SPRITE_OAM_ORDER(8);
  s->graphics.size = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->frameFlags = SPRITE_ROTATED(12);

  tf->rotation = 0;
  tf->scaleX = 0xC0;
  tf->scaleY = 0xC0;
  tf->x = x;
  tf->y = y;
  UpdateSpriteAnimation(s);

  // the same, above it
  COPY_ON(s, &debris->s2);
  COPY_ON(tf, &debris->transform2);

  s->frameFlags = SPRITE_ROTATED(13);
  tf->y = y - 16;

  // a large piece, where the stone was
  s = &debris->s3;
  COPY_ON(tf, &debris->transform3);

  if ((gCurrentLevel >> 1) == ZONE_ICE_MOUNTAIN) {
    s->graphics.dest = VramMalloc(TILES_ICE_STONE_PIECE_LARGE);
    s->graphics.anim = ANIM_ICE_STONE_PIECE_LARGE;
  } else {
    s->graphics.dest = VramMalloc(TILES_STONE_PIECE_LARGE);
    s->graphics.anim = ANIM_STONE_PIECE_LARGE;
  }
  s->variant = 0;
  s->oamFlags = SPRITE_OAM_ORDER(8);
  s->graphics.size = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->frameFlags = SPRITE_ROTATED(14);

  tf->y = y;
  UpdateSpriteAnimation(s);

  // the same, above it
  COPY_ON(s, &debris->s4);
  COPY_ON(tf, &debris->transform4);

  s->frameFlags = SPRITE_ROTATED(15);
  tf->y = y - 16;

  m4aSongNumStart(SE_BOSS_HIT);
}

/** A piece of the broken stone for a frame, before it's shown: risen or fallen by the pieces' speed, its place
 *  in the stage kept, and moved onto the screen and `dx` across. */
#define PIECE_ONTO_SCREEN(dx)    \
  tf->y += debris->qSpeedY >> 8; \
  stageX = tf->x;                \
  stageY = tf->y;                \
  tf->x -= gStageCamera.x;       \
  tf->y -= gStageCamera.y;       \
  tf->x += (dx);

/** The same piece at the pieces' size, turned by `turn`, given the next of the console's matrices and shown, then
 *  put back at its place in the stage. */
#define PIECE_SHOWN(turn)             \
  tf->scaleX = scale;                     \
  tf->scaleY = scale;                     \
  tf->rotation = (tf->rotation + (turn)) & 0x3FF; \
  s->frameFlags &= ~0x1F;             \
  s->frameFlags |= gOamMatrixIndex++; \
  sa2__sub_8004E14(s, tf);            \
  DisplaySprite(s);                   \
  tf->x = stageX;                     \
  tf->y = stageY;

/** Task_SkatingStoneDebris, 0x0808D8A4: a skating stone's four pieces flying apart: up, then falling faster
 *  each frame, the two of each size spreading to either side and turning opposite ways, and all growing to
 *  twice their size. Then they're gone. */
void Task_SkatingStoneDebris(void) {
  struct SkatingStoneDebris *debris = TASK_DATA(gCurTask);
  struct Sprite *s = &debris->s1;
  struct PieceTransform *tf;
  u16 stageX, stageY;
  s16 scale;

  if (debris->frames++ > PIECES_FRAMES) {
    TaskDestroy(gCurTask);
    return;
  }

  debris->qSpeedY += PIECES_FALL;

  // the first small piece, which works out the pieces' size from its own
  tf = &debris->transform1;
  PIECE_ONTO_SCREEN(-debris->frames * 2)
  scale = tf->scaleX + PIECES_GROWTH;
  if (scale > PIECES_BIGGEST) {
    scale = PIECES_BIGGEST;
  }
  PIECE_SHOWN(-PIECES_TURN_FAST)

  s = &debris->s2;
  tf = &debris->transform2;
  PIECE_ONTO_SCREEN(debris->frames)
  PIECE_SHOWN(PIECES_TURN_FAST)

  s = &debris->s3;
  tf = &debris->transform3;
  PIECE_ONTO_SCREEN(debris->frames * 2)
  PIECE_SHOWN(PIECES_TURN_SLOW)

  s = &debris->s4;
  tf = &debris->transform4;
  PIECE_ONTO_SCREEN(-debris->frames)
  PIECE_SHOWN(-PIECES_TURN_SLOW)
}
