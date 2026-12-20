// What a character carries from an item box, drawn around them: the shield, the magnetic one, and the sparkles
// of invincibility.
#include "core.h"
#include "sprite.h"
#include "stage.h"
#include "stage_init.h"
#include "stage_objects.h"
#include "malloc.h"
#include "task.h"
#include "item_tasks.h"

/** An item's task: its sprite, and which player carries it. */
struct ItemTask {
  /* 0x00 */ struct Sprite s;
  /* 0x30 */ u8 playerId;
  /* 0x31 */ u8 filler31[7];
};

/** Another console's player, as far as an item drawn around it goes: its sprite, where it is in the stage, and the
 *  items it carries. */
struct MultiplayerPlayerItems {
  /* 0x00 */ struct Sprite s;
  /* 0x30 */ u8 filler30[0x20];
  /* 0x50 */ s16 x;
  /* 0x52 */ s16 y;
  /* 0x54 */ u8 filler54[3];
  /* 0x57 */ u8 itemEffect;
};

/** A sparkle, as far as invincibility sets it up: the task PlayerCreateEffect makes (stage_player_effects.c). */
struct SparkleEffect {
  /* 0x00 */ u8 filler0[0x18];
  /* 0x18 */ struct Sprite s;
};

struct Task *PlayerCreateEffect(s16 x, s16 y, u8 flags, s8 playerId, void (*main)(void),
                                void (*destructor)(struct Task *));
void Task_PlayerEffect(void);
void TaskDestructor_PlayerEffect(struct Task *t);

// the shield's sprite, and its size in tiles
#define ANIM_SHIELD_NORMAL 750
#define TILES_SHIELD_NORMAL 36
// and the magnetic shield's
#define ANIM_SHIELD_MAGNETIC 751
#define TILES_SHIELD_MAGNETIC 36
// and invincibility's, with the small sparkle it scatters, its second variant
#define ANIM_INVINCIBILITY 752
#define TILES_INVINCIBILITY 36
#define TILES_SPARKLE 9
// the sound of a shield taken
#define SE_ACTIVATE_SHIELD 168
// what a character carries: the shield, invincibility, which hides it, and the magnetic shield
#define ITEM_EFFECT_SHIELD 0x01
#define ITEM_EFFECT_INVINCIBLE 0x02
#define ITEM_EFFECT_SHIELD_MAGNETIC 0x08
// which layer a sprite is drawn on
#define SPRITE_FLAG_MASK_PRIORITY 0x3000
// the frames the stage has run
#define gStageTime gUnknown_03005120
// the original's 32-bit random number after `seed`
#define RANDOM_AFTER(seed) ((seed) * 0x196225 + 0x3C6EF35F)
// a sine and a cosine in 1/256, from the table's 1/16384
#define SIN_24_8(angle) (gSineTable[angle] >> 6)
#define COS_24_8(angle) (gSineTable[(angle) + 256] >> 6)

extern const s16 gSineTable[1280];

/** CreateItemTask_Shield_Normal, 0x0804B598: the task of a shield around a player, with its sound. */
struct Task *CreateItemTask_Shield_Normal(s8 playerId) {
  struct Task *t = TaskCreate(CODE(Task_Item_Shield_Normal), sizeof(struct ItemTask), 0x4001, 0,
                              CODE(TaskDestructor_ItemTasks));
  struct ItemTask *item = TASK_DATA(t);
  struct Sprite *s = &item->s;

  item->playerId = playerId;

  s->graphics.dest = VramMalloc(TILES_SHIELD_NORMAL);
  s->graphics.size = 0;
  s->graphics.anim = ANIM_SHIELD_NORMAL;
  s->variant = 0;
  s->prevVariant = 0xFF;
  s->oamFlags = SPRITE_OAM_ORDER(8);
  s->qAnimDelay = 0;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->frameFlags = SPRITE_PRIORITY(2);

  m4aSongNumStart(SE_ACTIVATE_SHIELD);

  return t;
}

/** CreateItemTask_Invincibility, 0x0804B644: the task of the sparkles around an invincible player. Its tune is the item
 *  box's to play. */
struct Task *CreateItemTask_Invincibility(s8 playerId) {
  struct Task *t = TaskCreate(CODE(Task_Item_Invincibility), sizeof(struct ItemTask), 0x4001, 0,
                              CODE(TaskDestructor_ItemTasks));
  struct ItemTask *item = TASK_DATA(t);
  struct Sprite *s = &item->s;

  item->playerId = playerId;

  s->graphics.dest = VramMalloc(TILES_INVINCIBILITY);
  s->graphics.size = 0;
  s->graphics.anim = ANIM_INVINCIBILITY;
  s->variant = 0;
  s->prevVariant = 0xFF;
  s->oamFlags = SPRITE_OAM_ORDER(8);
  s->qAnimDelay = 0;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->frameFlags = SPRITE_PRIORITY(2);

  return t;
}

/** CreateItemTask_Shield_Magnetic, 0x0804B6E8: the task of a magnetic shield around a player, with its sound. */
struct Task *CreateItemTask_Shield_Magnetic(s8 playerId) {
  struct Task *t = TaskCreate(CODE(Task_Item_Shield_Magnetic), sizeof(struct ItemTask), 0x4001, 0,
                              CODE(TaskDestructor_ItemTasks));
  struct ItemTask *item = TASK_DATA(t);

  item->playerId = playerId;

  {
    struct ItemTask *item2 = TASK_DATA(t);
    struct Sprite *s = &item2->s;

    s->graphics.dest = VramMalloc(TILES_SHIELD_MAGNETIC);
    s->graphics.size = 0;
    s->graphics.anim = ANIM_SHIELD_MAGNETIC;
    s->variant = 0;
    s->prevVariant = 0xFF;
    s->oamFlags = SPRITE_OAM_ORDER(8);
    s->qAnimDelay = 0;
    s->animSpeed = SPRITE_ANIM_SPEED_1;
    s->palId = 0;
    s->frameFlags = SPRITE_PRIORITY(2);
  }

  m4aSongNumStart(SE_ACTIVATE_SHIELD);

  return t;
}

/** Task_Item_Shield_Normal, 0x0804B838: a frame of the shield. It goes once its player has lost it. It follows its
 *  player on the screen, on their layer, hidden while they are invincible, and is drawn two frames in every four, the
 *  player's and the partner's on different ones. In multiplayer it follows the other console's player. */
void Task_Item_Shield_Normal(void) {
  struct Task *t = gCurTask;
  s8 pid = ({
    struct ItemTask *it = TASK_DATA(t);
    it->playerId;
  });
  s32 pid2;

  struct ItemTask *item = TASK_DATA(t);
  struct StageCamera *cam = &gStageCamera;
  struct StagePlayer *p;
#ifdef MATCHING
  register bool32 b asm("r3");
#else
  bool32 b;
#endif

  if (gGameMode > 1) {
    struct MultiplayerPlayerItems *mpp = TASK_DATA(gMultiplayerPlayerTasks[pid]);

    if (!(mpp->itemEffect & ITEM_EFFECT_SHIELD)) {
      TaskDestroy(t);
      return;
    }

    item->s.x = mpp->x - cam->x;
    item->s.y = mpp->y - cam->y;

    item->s.frameFlags &= ~SPRITE_FLAG_MASK_PRIORITY;
    item->s.frameFlags |= mpp->s.frameFlags & SPRITE_FLAG_MASK_PRIORITY;
  } else {
    p = PLAYER(pid);

    if ((p->itemEffect & ITEM_EFFECT_SHIELD) == 0) {
      TaskDestroy(t);
      return;
    }

    if (!(p->itemEffect & ITEM_EFFECT_INVINCIBLE)) {
      s32 screenX, screenY;

      screenX = (p->x >> 8) - (u16)cam->x;
      item->s.x = screenX + p->unk50;

      screenY = (p->y >> 8) - (u16)cam->y;
      item->s.y = screenY;

      item->s.frameFlags &= ~SPRITE_FLAG_MASK_PRIORITY;

      item->s.frameFlags |= p->bodySprite->s.frameFlags & SPRITE_FLAG_MASK_PRIORITY;
    } else {
      return;
    }
  }

  UpdateSpriteAnimation(&item->s);

  pid2 = pid;
  b = 1;
  pid2 &= b;

  if (((gStageTime & 0x2) && (pid2 != b)) || (!(gStageTime & 0x2) && (pid2 != 0))) {
    DisplaySprite(&item->s);
  }
}

/** Task_Item_Shield_Magnetic, 0x0804B960: a frame of the magnetic shield, as Task_Item_Shield_Normal is of the other. */
void Task_Item_Shield_Magnetic(void) {
  struct Task *t = gCurTask;
  s8 pid = ({
    struct ItemTask *it = TASK_DATA(t);
    it->playerId;
  });
  s32 pid2;

  struct ItemTask *item = TASK_DATA(t);
  struct StageCamera *cam = &gStageCamera;
  struct StagePlayer *p;
#ifdef MATCHING
  register bool32 b asm("r3");
#else
  bool32 b;
#endif

  if (gGameMode > 1) {
    struct MultiplayerPlayerItems *mpp = TASK_DATA(gMultiplayerPlayerTasks[pid]);

    if (!(mpp->itemEffect & ITEM_EFFECT_SHIELD_MAGNETIC)) {
      TaskDestroy(t);
      return;
    }

    item->s.x = mpp->x - cam->x;
    item->s.y = mpp->y - cam->y;

    item->s.frameFlags &= ~SPRITE_FLAG_MASK_PRIORITY;
    item->s.frameFlags |= mpp->s.frameFlags & SPRITE_FLAG_MASK_PRIORITY;
  } else {
    p = PLAYER(pid);

    if ((p->itemEffect & ITEM_EFFECT_SHIELD_MAGNETIC) == 0) {
      TaskDestroy(t);
      return;
    }

    if (!(p->itemEffect & ITEM_EFFECT_INVINCIBLE)) {
      s32 screenX, screenY;

      screenX = (p->x >> 8) - (u16)cam->x;
      item->s.x = screenX + p->unk50;

      screenY = (p->y >> 8) - (u16)cam->y;
      item->s.y = screenY;

      item->s.frameFlags &= ~SPRITE_FLAG_MASK_PRIORITY;

      item->s.frameFlags |= p->bodySprite->s.frameFlags & SPRITE_FLAG_MASK_PRIORITY;
    } else {
      return;
    }
  }

  UpdateSpriteAnimation(&item->s);

  pid2 = pid;
  b = 1;
  pid2 &= b;

  if (((gStageTime & 0x2) && (pid2 != b)) || (!(gStageTime & 0x2) && (pid2 != 0))) {
    DisplaySprite(&item->s);
  }
}

/** Task_Item_Invincibility, 0x0804BB64: a frame of the sparkles around an invincible player. They go once the player's
 *  invincibility has. They follow the player as the shield does, on the two frames in every four it isn't drawn on, and
 *  every eighth frame leave a small sparkle somewhere within 16 pixels, which stays where it is until it ends. */
void Task_Item_Invincibility(void) {
  struct Task *t = gCurTask;
  s32 pid = ({
    struct ItemTask *it = TASK_DATA(t);
    it->playerId;
  });
  struct ItemTask *item = TASK_DATA(t);
  struct StageCamera *cam = &gStageCamera;
  bool32 b;
  s16 screenX, screenY;
  u32 flags;

  if (gGameMode > 1) {
    struct MultiplayerPlayerItems *mpp = TASK_DATA(gMultiplayerPlayerTasks[(s8)pid]);

    if (!(mpp->itemEffect & ITEM_EFFECT_INVINCIBLE)) {
      TaskDestroy(t);
      return;
    }

    screenX = mpp->x;
    screenY = mpp->y;

    flags = mpp->s.frameFlags & SPRITE_FLAG_MASK_PRIORITY;
  } else {
    struct StagePlayer *p = PLAYER(pid);

    if (!(p->itemEffect & ITEM_EFFECT_INVINCIBLE)) {
      TaskDestroy(t);
      return;
    }

    screenX = (p->x >> 8) + p->unk50;
    screenY = p->y >> 8;

    flags = p->bodySprite->s.frameFlags & SPRITE_FLAG_MASK_PRIORITY;
  }

  item->s.x = screenX - cam->x;
  item->s.y = screenY - cam->y;
  item->s.frameFlags &= ~SPRITE_FLAG_MASK_PRIORITY;
  item->s.frameFlags |= flags;

  if ((gStageTime & 0x7) == 0) {
    struct Task *t;
    struct SparkleEffect *effect;
    struct Sprite *s;
    s16 distance, angle;
    u32 seed;

    // two random numbers, the second of which the game keeps
    seed = RANDOM_AFTER(gPseudoRandom);
    distance = (seed >> 8) % 16u;
    seed = RANDOM_AFTER(seed);
    gPseudoRandom = seed;
    angle = (seed >> 8) % 256u;

    t = PlayerCreateEffect(screenX + ((COS_24_8(angle * 4) * distance) >> 8),
                           screenY + ((SIN_24_8(angle * 4) * distance) >> 8), 0, 0, CODE(Task_PlayerEffect),
                           CODE(TaskDestructor_PlayerEffect));
    effect = TASK_DATA(t);
    s = &effect->s;
    s->graphics.dest = VramMalloc(TILES_SPARKLE);
    s->graphics.anim = ANIM_INVINCIBILITY;
    s->variant = 1;
    s->oamFlags = SPRITE_OAM_ORDER(8);
    s->frameFlags = SPRITE_PRIORITY(2);
  }

  UpdateSpriteAnimation(&item->s);

  // the player's on one pair of frames, the partner's on the other
  b = ~pid & 1;
  if (((gStageTime & 0x2) && (b != 1)) || (!(gStageTime & 0x2) && (b != 0))) {
    DisplaySprite(&item->s);
  }
}

/** TaskDestructor_ItemTasks, 0x0804BE34: an item's task gone, its tiles given back. */
void TaskDestructor_ItemTasks(struct Task *t) {
  struct ItemTask *item = TASK_DATA(t);
  VramFree(item->s.graphics.dest);
}
