// Tails on Casino Paradise's marble tracks: his two tails, turned the way he rolls, drawn over the track beside him
// for as long as he's on it.
#include "malloc.h"
#include "sprite.h"
#include "stage_init.h"
#include "task.h"

#define CHARACTER_TAILS 1
#define PLAYER_MARBLE_TRACK 32
#define ANIM_TAILS_MARBLE_TRACK 138
#define MARBLE_TRACK_TILES 64
#define SPRITE_PRIORITY_MASK 0x3000
#define SPRITE_ROT_SCALE_MASK 0x1F
#define SPRITE_ROT_SCALE_ENABLE 0x20

/** How a sprite is turned, stretched and placed, as TransformSprite takes it. */
struct TailsTransform {
  /* 0x00 */ u16 rotation;
  /* 0x02 */ s16 scaleX;
  /* 0x04 */ s16 scaleY;
  /* 0x06 */ s16 x;
  /* 0x08 */ s16 y;
};

/** A player's effect (stage_player_effects.c), with how its sprite is turned. */
struct TailsEffect {
  /* 0x00 */ s32 x;
  /* 0x04 */ s32 y;
  /* 0x08 */ u8 filler8[0xC];
  /* 0x14 */ u16 flags;
  /* 0x16 */ u8 playerId;
  /* 0x18 */ struct Sprite s;
  /* 0x48 */ struct TailsTransform transform;
};

extern u8 gOamMatrixIndex;

struct Task *PlayerCreateEffect(s16 x, s16 y, u8 flags, s8 playerId, void (*main)(void),
                                void (*destructor)(struct Task *));
void TaskDestructor_PlayerEffect(struct Task *t);
void TransformSprite(struct Sprite *s, struct TailsTransform *transform);
void Task_8047D04(void);
struct Task *Player_Tails_InitGfxMarbleTrack(struct StagePlayer *p);

/** Task_8047D04, 0x08047CD0: a frame of the tails: turned and stretched as the track has him, and gone once he's off
 *  it, or at once in a game of more consoles than one. */
void Task_8047D04(void) {
  struct TailsEffect *e = TASK_DATA(gCurTask);
  u8 id = e->playerId;
  struct Sprite *s = &e->s;
  struct TailsTransform *tf = &e->transform;
  struct StageCamera *cam = &gStageCamera;
  struct StagePlayer *p;
  s32 scaleX, scaleY;

  if (gGameMode > 1) {
    TaskDestroy(gCurTask);
    return;
  }

  p = &gStagePlayer;
  if (id != 0) p = &gStagePartner;

  if (p->character != CHARACTER_TAILS || (s8)p->unk40 != PLAYER_MARBLE_TRACK || (s8)p->unk6D[0] == 0x7F) {
    TaskDestroy(gCurTask);
    return;
  }

  tf->x = (p->x >> 8) - cam->x + p->unk50;
  tf->y = (p->y >> 8) - cam->y;

  s->frameFlags &= ~SPRITE_PRIORITY_MASK;
  s->frameFlags |= SPRITE_PRIORITY(0);
  s->frameFlags |= p->tailSprite->s.frameFlags & SPRITE_PRIORITY_MASK;
  s->frameFlags &= ~SPRITE_ROT_SCALE_MASK;
  s->frameFlags |= gOamMatrixIndex++ | SPRITE_ROT_SCALE_ENABLE;

  tf->rotation = p->charState.tails.unk81 * 4;
  tf->scaleX = 0x100;
  tf->scaleY = 0x100;
  scaleX = (s16)p->unk54;
  scaleY = (s16)p->unk56;
  tf->scaleX = scaleX;
  tf->scaleY = scaleY;

  UpdateSpriteAnimation(s);
  TransformSprite(s, tf);
  DisplaySprite(s);
}

/** Player_Tails_InitGfxMarbleTrack, 0x08047DE4: the tails' task and sprite, as he comes onto a track. */
struct Task *Player_Tails_InitGfxMarbleTrack(struct StagePlayer *p) {
  struct Task *t = PlayerCreateEffect(0, 0, 0x60, p->playerId, CODE(Task_8047D04), CODE(TaskDestructor_PlayerEffect));
  struct TailsEffect *e = TASK_DATA(t);
  struct Sprite *s = &e->s;
  struct TailsTransform *tf = &e->transform;

  s->graphics.dest = VramMalloc(MARBLE_TRACK_TILES);
  s->graphics.anim = ANIM_TAILS_MARBLE_TRACK;
  s->variant = 1;
  s->oamFlags = SPRITE_OAM_ORDER(16);
  s->frameFlags = SPRITE_PRIORITY(2);

  tf->rotation = 0;
  tf->scaleX = 0x100;
  tf->scaleY = 0x100;
  tf->x = 0;
  tf->y = 0;
  return t;
}
