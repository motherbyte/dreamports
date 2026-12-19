// What a player's moves show beside it, each a sprite task of its own: Sonic's shield in the air, in C.
#include "stage_init.h"
#include "sprite.h"
#include "malloc.h"
#include "time.h"

/** A sprite a player's move shows: where it is, how its place is worked out, and whose it is. */
struct PlayerEffect {
  /* 0x00 */ s32 x;
  /* 0x04 */ s32 y;
  /* 0x08 */ u8 filler8[0xC];
  /* 0x14 */ u16 flags;
  /* 0x16 */ s8 playerId;
  /* 0x18 */ struct Sprite s;
  /* 0x48 */ u8 filler48[0xC];
};

// what flags asks for: whose place the sprite takes, and what it's drawn against
#define EFFECT_PLACE 0x03          // 0 the stage's camera, 1 the camera's second place, 2 the screen
#define EFFECT_FOLLOW 0x30         // 0x10 the water's level, 0x20 its player
#define EFFECT_FOLLOW_WATER 0x10
#define EFFECT_FOLLOW_PLAYER 0x20
#define EFFECT_FACE_PLAYER 0x40    // turned the way the player faces
#define EFFECT_STAGE_FLIP 0x80     // upside down while the stage is

/** Another console's player in a multiplayer game, as far as its place on the screen. */
struct MultiplayerPlayerPlace {
  /* 0x00 */ u8 filler0[0x50];
  /* 0x50 */ s16 x;
  /* 0x52 */ s16 y;
};

struct Task *PlayerCreateEffect(s16 x, s16 y, u8 flags, s8 playerId, void (*main)(void),
                                void (*destructor)(struct Task *));
void Task_PlayerEffect(void);
void TaskDestructor_PlayerEffect(struct Task *t);
struct Task *PlayerCreateInstaShield(struct StagePlayer *p);
void PlayerSonicAirAction(struct StagePlayer *p);

/** Task_PlayerEffect, 0x08040244: a frame of a player's effect: gone once its animation has ended, or else put where
 *  its flags say, turned as they say, animated and drawn. */
void Task_PlayerEffect(void) {
  struct Task *t = gCurTask;
  struct PlayerEffect *e = TASK_DATA(t);
  struct Sprite *s = &e->s;

  if (s->frameFlags & 0x4000) {
    TaskDestroy(t);
    return;
  }

  switch (e->flags & EFFECT_PLACE) {
    case 0:
      switch (e->flags & EFFECT_FOLLOW) {
        case EFFECT_FOLLOW_PLAYER: {
          u8 id = e->playerId;

          if (gGameMode > 1) {
            struct MultiplayerPlayerPlace *mp = TASK_DATA(gMultiplayerPlayerTasks[(s8)id]);

            s->x = mp->x;
            s->y = mp->y;
          } else {
            struct StagePlayer *p = id != 0 ? &gStagePartner : &gStagePlayer;

            e->x = p->x >> 8;
            e->y = p->y >> 8;
          }
          break;
        }
        case EFFECT_FOLLOW_WATER:
          e->y = gStageWater.currentWaterLevel;
          break;
      }
      {
        struct StageCamera *cam = &gStageCamera;

        s->x = e->x - cam->x;
        s->y = e->y - cam->y;
      }
      break;
    case 1: {
      struct StageCamera *cam = &gStageCamera;

      s->x = e->x - cam->unk28;
      s->y = e->y - cam->unk2A;
      break;
    }
    case 2:
      s->x = e->x;
      s->y = e->y;
      break;
  }

  if (e->flags & EFFECT_FACE_PLAYER) {
    if (!(gStagePlayer.moveState & 1)) {
      s->frameFlags |= 0x400;
    } else {
      s->frameFlags &= ~0x400;
    }
  }

  if (e->flags & EFFECT_STAGE_FLIP) {
    if (gStageFlags & 0x80) {
      s->frameFlags |= 0x800;
    } else {
      s->frameFlags &= ~0x800;
    }
  }

  UpdateSpriteAnimation(s);
  DisplaySprite(s);
}

/** PlayerCreateEffect, 0x080403A8: a task for a player's effect, its place and flags kept and its sprite empty, for
 *  its maker to fill. */
struct Task *PlayerCreateEffect(s16 x, s16 y, u8 flags, s8 playerId, void (*main)(void),
                                void (*destructor)(struct Task *)) {
  struct Task *t = TaskCreate(main, sizeof(struct PlayerEffect), 0x4001, 0, destructor);
  struct PlayerEffect *e = TASK_DATA(t);
  struct Sprite *s = &e->s;

  e->x = x;
  e->y = y;
  e->flags = flags;
  e->playerId = playerId;
  s->graphics.dest = NULL;
  s->graphics.size = 0;
  s->graphics.anim = 0;
  s->variant = 0;
  s->prevVariant = 0xFF;
  s->oamFlags = 0;
  s->qAnimDelay = 0;
  s->animSpeed = 16;
  s->palId = 0;
  s->frameFlags = 0;
  return t;
}

/** TaskDestructor_PlayerEffect, 0x08040454: an effect gone, its tiles given back. */
void TaskDestructor_PlayerEffect(struct Task *t) {
  struct PlayerEffect *e = TASK_DATA(t);
  struct Sprite *s = &e->s;

  TIME(0x08040454, 0x08040460, 0x08006C35, IW, IW);
  VramFree(s->graphics.dest);
  TIME(0x08040462, 0x08040464, BACK);
}

/** PlayerCreateInstaShield, 0x080478F8: the shield Sonic's second jump press draws round him, following its player
 *  and turned the way he faces. */
struct Task *PlayerCreateInstaShield(struct StagePlayer *p) {
  struct Task *t = PlayerCreateEffect(0, 0, EFFECT_STAGE_FLIP | EFFECT_FOLLOW_PLAYER, p->playerId,
                                      CODE(Task_PlayerEffect), CODE(TaskDestructor_PlayerEffect));
  struct PlayerEffect *e = TASK_DATA(t);
  struct Sprite *s = &e->s;

  s->graphics.dest = VramMalloc(16);
  s->graphics.anim = 50;
  s->variant = 1;
  s->oamFlags = 0x200;
  s->frameFlags = 0x2000;
  return t;
}

// the splash's sprite, the hit on the water's surface
#define ANIM_WATER_SURFACE_HIT 0x245
#define TILES_WATER_SURFACE_HIT 12

/** CreateWaterSplash, 0x0804C878: the splash where a player went into the water or out of it, at its place across
 *  and down: a player's effect following the water's level, its sprite the surface hit's, drawn seventh with
 *  priority 2. */
struct Task *CreateWaterSplash(s16 x, s16 y) {
  struct Task *t = PlayerCreateEffect(x, y, EFFECT_FOLLOW_WATER, 0, CODE(Task_PlayerEffect),
                                      CODE(TaskDestructor_PlayerEffect));
  struct PlayerEffect *e = TASK_DATA(t);
  struct Sprite *s = &e->s;

  s->graphics.dest = VramMalloc(TILES_WATER_SURFACE_HIT);
  s->graphics.anim = ANIM_WATER_SURFACE_HIT;
  s->variant = 0;
  s->oamFlags = SPRITE_OAM_ORDER(7);
  s->frameFlags = SPRITE_PRIORITY(2);
  return t;
}

/** How a sprite is turned, stretched and placed: TransformSprite's second value (sprite.c). */
struct SpriteTransform {
  /* 0x00 */ s16 rotation;
  /* 0x02 */ s16 scaleX;
  /* 0x04 */ s16 scaleY;
  /* 0x06 */ s16 x;
  /* 0x08 */ s16 y;
};

/** A drowning countdown number: where it appeared against the camera in 8.8ths of a pixel, how fast it rises, its
 *  frames, and its sprite, turned and stretched by its transform. */
struct DrowningCountdown {
  /* 0x00 */ s32 x;
  /* 0x04 */ s32 y;
  /* 0x08 */ s16 unk8;
  /* 0x0A */ s16 unkA;
  /* 0x0C */ u8 fillerC[4];
  /* 0x10 */ s16 timer;
  /* 0x12 */ u16 filler12;
  /* 0x14 */ u16 flags;
  /* 0x16 */ s8 playerId;
  /* 0x17 */ u8 filler17;
  /* 0x18 */ struct Sprite s;
  /* 0x48 */ struct SpriteTransform transform;
};

extern const s16 gSineTable[];
extern u8 gOamMatrixIndex;
void TransformSprite(struct Sprite *s, struct SpriteTransform *transform);
void Task_DrowningCountdown(void);

/** Task_DrowningCountdown, 0x0804BE48: a number of the countdown over a drowning player, where it appeared
 *  against the camera: growing to full size over its first 32 frames and rising, slower and slower, over its
 *  first 64, gone after its 129th frame or off the screen. */
void Task_DrowningCountdown(void) {
  struct DrowningCountdown *c = TASK_DATA(gCurTask);
  struct Sprite *s = &c->s;
  struct SpriteTransform *tf = &c->transform;
  s32 scale;

  tf->x = c->x >> 8;
  tf->y = c->y >> 8;
  scale = (c->timer + 1) << 3;
  TIME(0x0804BE48, 0x0804BE78, scale <= 256 ? 0x0804BE7Du : 0x0804BE7Bu, IW, IW, IW, IW, IW, IW, IW);
  if (scale > 256) {
    scale = 256;
    TIME(0x0804BE7A, 0x0804BE7A, 0x0804BE7Du);
  }
  tf->scaleX = scale;
  tf->scaleY = scale;
  TIME(0x0804BE7C, 0x0804BE88, (c->flags & 1) ? 0x0804BE8Bu : 0x0804BE8Fu, IW, IW, IW);
  if (c->flags & 1) {
    tf->scaleX = -tf->scaleX;
    TIME(0x0804BE8A, 0x0804BE8C, 0x0804BE8Fu, IW);
  }
  TIME(0x0804BE8E, 0x0804BE96, (c->flags & 2) ? 0x0804BE99u : 0x0804BE9Fu, IW);
  if (c->flags & 2) {
    tf->scaleY = -tf->scaleY;
    TIME(0x0804BE98, 0x0804BE9C, 0x0804BE9Fu, IW, IW);
  }

  TIME(0x0804BE9E, 0x0804BEAA, (u16)(tf->x + 32) > 304 ? 0x0804BEC3u : 0x0804BEADu, IW);
#ifndef MATCHING
  if ((u16)(tf->x + 32) <= 304) {
    TIME(0x0804BEAC, 0x0804BEB6, (u16)(tf->y + 32) > 224 ? 0x0804BEC3u : 0x0804BEB9u, IW);
    if ((u16)(tf->y + 32) <= 224) {
      TIME(0x0804BEB8, 0x0804BEC0, c->timer > 128 ? 0x0804BEC3u : 0x0804BED1u, IW, IW);
    }
  }
#endif
  if ((u16)(tf->x + 32) > 304 || (u16)(tf->y + 32) > 224 || c->timer > 128) {
    TaskDestroy(gCurTask);
    return;
  }

  TIME(0x0804BED0, 0x0804BED2, c->timer <= 64 ? 0x0804BED5u : 0x0804BEF9u);
  if (c->timer <= 64) {
    c->y += (-(gSineTable[(c->timer * 4) + 256] >> 6) * c->unkA) >> 8;
    TIME(0x0804BED4, 0x0804BEF6, 0x0804BEF9u, IW, ROM, IW, IW, IW);
  }
  c->timer++;

  s->frameFlags = SPRITE_PRIORITY(2);
  s->frameFlags |= gOamMatrixIndex++ | 0x20;
  TIME(0x0804BEF8, 0x0804BF1A, 0x080034CDu, IW, IW, IW, IW, IW, IW);
  UpdateSpriteAnimation(s);
  TIME(0x0804BF1E, 0x0804BF22, 0x080037D1u);
  TransformSprite(s, tf);
  TIME(0x0804BF26, 0x0804BF28, 0x08004159u);
  DisplaySprite(s);
  TIME(0x0804BF2C, 0x0804BF30, BACK);
}

#define ANIM_DROWNING_COUNTDOWN 0x30D
#define TILES_DROWNING_COUNTDOWN 4

/** CreateDrowningCountdown, 0x0804BF3C: a number of the drowning countdown, 5 to 0, over its player: where the
 *  player is against the camera when it appears, in 8.8ths of a pixel, with its sprite the number's, drawn
 *  ninth with priority 2. */
struct Task *CreateDrowningCountdown(struct StagePlayer *p, s32 num) {
  struct StageCamera *cam = &gStageCamera;
  struct Task *t = PlayerCreateEffect(0, 0, 0, 0, CODE(Task_DrowningCountdown), CODE(TaskDestructor_PlayerEffect));
  struct DrowningCountdown *c = TASK_DATA(t);
  struct Sprite *s;

  c->x = p->x - (cam->x << 8);
  c->y = p->y - (cam->y << 8);
  c->unk8 = 0;
  c->unkA = 288;
  c->timer = 0;
  c->playerId = p->playerId;

  s = &c->s;
  s->graphics.dest = VramMalloc(TILES_DROWNING_COUNTDOWN);
  s->graphics.anim = ANIM_DROWNING_COUNTDOWN;
  s->variant = 5 - num;
  s->oamFlags = SPRITE_OAM_ORDER(9);
  s->frameFlags = SPRITE_PRIORITY(2);

  {
    struct SpriteTransform *tf = &c->transform;

    tf->rotation = 0;
    tf->scaleX = 0;
    tf->scaleY = 0;
    tf->x = 0;
    tf->y = 0;
  }
  return t;
}

/** PlayerSonicAirAction, 0x080478AC: Sonic's own move in the air: his shield, with its pose and sound, drawn the way
 *  he faces. */
void PlayerSonicAirAction(struct StagePlayer *p) {
  struct PlayerEffect *e;
  struct Sprite *s;

  p->unk40 = 43;
  m4aSongNumStart(113);
  e = TASK_DATA(PlayerCreateInstaShield(p));
  s = &e->s;
  if (!(p->moveState & 1)) {
    s->frameFlags |= 0x400;
  } else {
    s->frameFlags &= ~0x400;
  }
}
