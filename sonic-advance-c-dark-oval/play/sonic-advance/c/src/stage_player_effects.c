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
void Task_FloatSplash(void);
void TaskDestructor_PlayerEffect(struct Task *t);
struct Task *PlayerCreateInstaShield(struct StagePlayer *p);
void PlayerSonicAirAction(struct StagePlayer *p);

/** Task_PlayerEffect, 0x08040244: a frame of a player's effect: gone once its animation has ended, or else put where
 *  its flags say, turned as they say, animated and drawn. */
void Task_PlayerEffect(void) {
  struct Task *t = gCurTask;
  struct PlayerEffect *e = TASK_DATA(t);
  struct Sprite *s = &e->s;

  TIME(0x08040244, 0x08040260, (s->frameFlags & 0x4000) ? 0x08040263u : 0x08040271u, IW, IW, IW);
  if (s->frameFlags & 0x4000) {
    TIME(0x08040262, 0x08040266, 0x08001621u);
    TaskDestroy(t);
    TIME(0x08040268, 0x08040268, 0x0804039Du);
    TIME(0x0804039C, 0x080403A0, BACK);
    return;
  }

#ifndef MATCHING
  {
    u32 place = e->flags & EFFECT_PLACE;

    TIME(0x08040270, 0x08040278, place == 1 ? 0x08040311u : 0x0804027Bu, IW);
    if (place == 0) {
      TIME(0x0804027A, 0x0804027C, 0x0804027Fu);
      TIME(0x0804027E, 0x08040280, 0x0804028Bu);
    } else if (place != 1) {
      TIME(0x0804027A, 0x0804027C, 0x08040285u);
      if (place == 2) TIME(0x08040284, 0x08040286, 0x08040329u);
      else TIME(0x08040284, 0x08040288, 0x08040331u);
    }
  }
#endif
  switch (e->flags & EFFECT_PLACE) {
    case 0:
#ifndef MATCHING
      {
        u32 follow = e->flags & EFFECT_FOLLOW;

        TIME(0x0804028A, 0x08040290, follow == EFFECT_FOLLOW_WATER ? 0x080402EDu : 0x08040293u);
        if (follow != EFFECT_FOLLOW_WATER)
          TIME(0x08040292, 0x08040294, follow == EFFECT_FOLLOW_PLAYER ? 0x08040297u : 0x080402F5u);
      }
#endif
      switch (e->flags & EFFECT_FOLLOW) {
        case EFFECT_FOLLOW_PLAYER: {
          u8 id = e->playerId;

          TIME(0x08040296, 0x0804029E, gGameMode > 1 ? 0x080402A1u : 0x080402D1u, IW, IW);
          if (gGameMode > 1) {
            struct MultiplayerPlayerPlace *mp = TASK_DATA(gMultiplayerPlayerTasks[(s8)id]);

            s->x = mp->x;
            s->y = mp->y;
            TIME(0x080402A0, 0x080402BC, 0x080402F5u, IW, IW, IW, IW, IW, IW);
          } else {
            struct StagePlayer *p = id != 0 ? &gStagePartner : &gStagePlayer;

            TIME(0x080402D0, 0x080402D4, id != 0 ? 0x080402D7u : 0x080402D9u);
#ifndef MATCHING
            if (id != 0) TIME(0x080402D6, 0x080402D6, 0x080402D9u);
#endif
            e->x = p->x >> 8;
            e->y = p->y >> 8;
            TIME(0x080402D8, 0x080402E2, 0x080402F3u, IW, IW, IW);
            TIME(0x080402F2, 0x080402F2, 0x080402F5u, IW);
          }
          break;
        }
        case EFFECT_FOLLOW_WATER:
          e->y = gStageWater.currentWaterLevel;
          TIME(0x080402EC, 0x080402F2, 0x080402F5u, IW, IW);
          break;
      }
      {
        struct StageCamera *cam = &gStageCamera;

        s->x = e->x - cam->x;
        s->y = e->y - cam->y;
        TIME(0x080402F4, 0x08040304, 0x0804032Fu, IW, IW, IW, IW, IW);
        TIME(0x0804032E, 0x0804032E, 0x08040331u, IW);
      }
      break;
    case 1: {
      struct StageCamera *cam = &gStageCamera;

      s->x = e->x - cam->unk28;
      s->y = e->y - cam->unk2A;
      TIME(0x08040310, 0x08040320, 0x0804032Fu, IW, IW, IW, IW, IW);
      TIME(0x0804032E, 0x0804032E, 0x08040331u, IW);
      break;
    }
    case 2:
      s->x = e->x;
      s->y = e->y;
      TIME(0x08040328, 0x0804032E, 0x08040331u, IW, IW, IW, IW);
      break;
  }

  TIME(0x08040330, 0x08040338, (e->flags & EFFECT_FACE_PLAYER) ? 0x0804033Bu : 0x0804035Du, IW);
  if (e->flags & EFFECT_FACE_PLAYER) {
    TIME(0x0804033A, 0x08040344, (gStagePlayer.moveState & 1) ? 0x08040355u : 0x08040347u, IW);
    if (!(gStagePlayer.moveState & 1)) {
      s->frameFlags |= 0x400;
      TIME(0x08040346, 0x0804034E, 0x0804035Bu, IW);
    } else {
      s->frameFlags &= ~0x400;
      TIME(0x08040354, 0x08040358, 0x0804035Bu, IW);
    }
    TIME(0x0804035A, 0x0804035A, 0x0804035Du, IW);
  }

  TIME(0x0804035C, 0x08040366, (e->flags & EFFECT_STAGE_FLIP) ? 0x08040369u : 0x08040391u, IW);
  if (e->flags & EFFECT_STAGE_FLIP) {
    TIME(0x08040368, 0x08040372, (gStageFlags & 0x80) ? 0x08040375u : 0x08040389u, IW);
    if (gStageFlags & 0x80) {
      s->frameFlags |= 0x800;
      TIME(0x08040374, 0x0804037C, 0x0804038Fu, IW);
    } else {
      s->frameFlags &= ~0x800;
      TIME(0x08040388, 0x0804038C, 0x0804038Fu, IW);
    }
    TIME(0x0804038E, 0x0804038E, 0x08040391u, IW);
  }

  TIME(0x08040390, 0x08040394, 0x080034CDu);
  UpdateSpriteAnimation(s);
  TIME(0x08040396, 0x0804039A, 0x08004159u);
  DisplaySprite(s);
  TIME(0x0804039C, 0x080403A0, BACK);
}

/** PlayerCreateEffect, 0x080403A8: a task for a player's effect, its place and flags kept and its sprite empty, for
 *  its maker to fill. */
struct Task *PlayerCreateEffect(s16 x, s16 y, u8 flags, s8 playerId, void (*main)(void),
                                void (*destructor)(struct Task *)) {
  struct Task *t;
  struct PlayerEffect *e;
  struct Sprite *s;

  TIME(0x080403A8, 0x080403DE, 0x08001589u);
  t = TaskCreate(main, sizeof(struct PlayerEffect), 0x4001, 0, destructor);
  e = TASK_DATA(t);
  s = &e->s;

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
  TIME(0x080403E0, 0x08040438, BACK, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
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

// the swipe's sprite, the arc his tails leave
#define ANIM_TAIL_SWIPE 0x309
#define TILES_TAIL_SWIPE 15

/** CreateTailSwipeEffect, 0x0804802C: the arc Tails's swipe leaves round him, following its player and turned the way
 *  he faces. */
struct Task *CreateTailSwipeEffect(struct StagePlayer *p) {
  struct Task *t = PlayerCreateEffect(0, 0, EFFECT_STAGE_FLIP | EFFECT_FACE_PLAYER | EFFECT_FOLLOW_PLAYER, p->playerId,
                                      CODE(Task_PlayerEffect), CODE(TaskDestructor_PlayerEffect));
  struct PlayerEffect *e = TASK_DATA(t);
  struct Sprite *s = &e->s;

  s->graphics.dest = VramMalloc(TILES_TAIL_SWIPE);
  s->graphics.anim = ANIM_TAIL_SWIPE;
  s->variant = 0;
  s->oamFlags = 0x200;
  s->frameFlags = 0x2000;
  return t;
}

// the uppercut's flame, a part of Knuckles's own sprite
#define ANIM_UPPERCUT 250
#define VARIANT_UPPERCUT_FLAME 3
#define TILES_UPPERCUT_FLAME 24

/** CreateUppercutFlame, 0x08049250: the flame round Knuckles's uppercut, following its player and turned the way he
 *  faces. */
struct Task *CreateUppercutFlame(struct StagePlayer *p) {
  struct Task *t = PlayerCreateEffect(0, 0, EFFECT_STAGE_FLIP | EFFECT_FACE_PLAYER | EFFECT_FOLLOW_PLAYER, p->playerId,
                                      CODE(Task_PlayerEffect), CODE(TaskDestructor_PlayerEffect));
  struct PlayerEffect *e = TASK_DATA(t);
  struct Sprite *s = &e->s;

  s->graphics.dest = VramMalloc(TILES_UPPERCUT_FLAME);
  s->graphics.anim = ANIM_UPPERCUT;
  s->variant = VARIANT_UPPERCUT_FLAME;
  s->oamFlags = 0x200;
  s->frameFlags = 0x2000;
  return t;
}

// the pose of a player floating in the water
#define POSE_FLOAT 82
// the sprite of the water he stirs
#define ANIM_FLOAT_SPLASH 0x30E
#define TILES_FLOAT_SPLASH 8

/** Task_FloatSplash, 0x080490B4: a frame of the water stirred round Knuckles as he floats: at him, in front or behind
 *  as he is, turned the way he faces, and drawn only at the surface. Gone once he doesn't float. */
void Task_FloatSplash(void) {
  struct Task *t = gCurTask;
  struct PlayerEffect *e = TASK_DATA(t);
  s8 id = e->playerId;
  struct Sprite *s = &e->s;
  struct StageCamera *cam = &gStageCamera;
  struct StagePlayer *p;
  struct StageWater *water;
  s32 y;

  if (gGameMode > 1) {
    TaskDestroy(t);
    return;
  }

  p = id != 0 ? &gStagePartner : &gStagePlayer;
  water = &gStageWater;
  if ((s8)p->unk40 != POSE_FLOAT) {
    TaskDestroy(t);
    return;
  }

  s->x = (p->x >> 8) - cam->x + p->unk50;
  y = p->y >> 8;
  s->y = y - ((u16)cam->y + 4);
  s->frameFlags &= ~0x3000;
  s->frameFlags |= p->bodySprite->s.frameFlags & 0x3000;
  if (!(p->moveState & 1)) {
    s->frameFlags |= 0x400;
  } else {
    s->frameFlags &= ~0x400;
  }
  UpdateSpriteAnimation(s);
  if (water->currentWaterLevel >= 0 && (p->y >> 8) - 6 < water->currentWaterLevel) DisplaySprite(s);
}

/** CreateFloatSplash, 0x080492B0: the water Knuckles stirs as he floats. */
struct Task *CreateFloatSplash(struct StagePlayer *p) {
  struct Task *t = PlayerCreateEffect(0, 0, EFFECT_FACE_PLAYER | EFFECT_FOLLOW_PLAYER, p->playerId,
                                      CODE(Task_FloatSplash), CODE(TaskDestructor_PlayerEffect));
  struct PlayerEffect *e = TASK_DATA(t);
  struct Sprite *s = &e->s;

  s->graphics.dest = VramMalloc(TILES_FLOAT_SPLASH);
  s->graphics.anim = ANIM_FLOAT_SPLASH;
  s->variant = 0;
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
  struct Task *t;
  struct PlayerEffect *e;
  struct Sprite *s;

  TIME(0x0804C878, 0x0804C892, 0x080403A9u);
  t = PlayerCreateEffect(x, y, EFFECT_FOLLOW_WATER, 0, CODE(Task_PlayerEffect), CODE(TaskDestructor_PlayerEffect));
  e = TASK_DATA(t);
  s = &e->s;

  TIME(0x0804C894, 0x0804C8A0, 0x08006B55u, IW);
  s->graphics.dest = VramMalloc(TILES_WATER_SURFACE_HIT);
  s->graphics.anim = ANIM_WATER_SURFACE_HIT;
  s->variant = 0;
  s->oamFlags = SPRITE_OAM_ORDER(7);
  s->frameFlags = SPRITE_PRIORITY(2);
  TIME(0x0804C8A2, 0x0804C8C4, BACK, IW, IW, IW, IW, IW);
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
    TIME(0x0804BED4, 0x0804BEF6, 0x0804BEF9u, IW, ROM, IW, (u32)(s32)c->unkA, IW, IW);
  }
  c->timer++;

  s->frameFlags = SPRITE_PRIORITY(2);
  s->frameFlags |= gOamMatrixIndex++ | 0x20;
  TIME(0x0804BEF8, 0x0804BF1C, 0x080034CDu, IW, IW, IW, IW, IW, IW);
  UpdateSpriteAnimation(s);
  TIME(0x0804BF1E, 0x0804BF24, 0x080037D1u);
  TransformSprite(s, tf);
  TIME(0x0804BF26, 0x0804BF2A, 0x08004159u);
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
  struct Task *t;
  struct DrowningCountdown *c;
  struct Sprite *s;

  TIME(0x0804BF3C, 0x0804BF5E, 0x080403A9u);
  t = PlayerCreateEffect(0, 0, 0, 0, CODE(Task_DrowningCountdown), CODE(TaskDestructor_PlayerEffect));
  c = TASK_DATA(t);

  c->x = p->x - (cam->x << 8);
  c->y = p->y - (cam->y << 8);
  c->unk8 = 0;
  c->unkA = 288;
  c->timer = 0;
  c->playerId = p->playerId;

  s = &c->s;
  TIME(0x0804BF60, 0x0804BF9C, 0x08006B55u, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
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
  TIME(0x0804BF9E, 0x0804BFD8, BACK, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  return t;
}

/** PlayerSonicAirAction, 0x080478AC: Sonic's own move in the air: his shield, with its pose and sound, drawn the way
 *  he faces. */
void PlayerSonicAirAction(struct StagePlayer *p) {
  struct PlayerEffect *e;
  struct Sprite *s;

  TIME(0x080478AC, 0x080478BC, 0x080977E5u, IW);
  p->unk40 = 43;
  m4aSongNumStart(113);
  TIME(0x080478BE, 0x080478C2, 0x080478F9u);
  e = TASK_DATA(PlayerCreateInstaShield(p));
  s = &e->s;
  TIME(0x080478C4, 0x080478D2, (p->moveState & 1) ? 0x080478E5u : 0x080478D5u, IW, IW);
  if (!(p->moveState & 1)) {
    s->frameFlags |= 0x400;
    TIME(0x080478D4, 0x080478DC, 0x080478EBu, IW);
  } else {
    s->frameFlags &= ~0x400;
    TIME(0x080478E4, 0x080478E8, 0x080478EBu, IW);
  }
  TIME(0x080478EA, 0x080478F0, BACK, IW);
}
