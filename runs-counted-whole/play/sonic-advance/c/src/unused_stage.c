// The acts' functions that nothing in the game calls: a few left from the making of the game, and the copies the
// compiler kept of small functions that it had written into the ones around them. They run only if something is
// changed to call them, so none keeps the console's time.
#include "stage_init.h"
#include "core.h"
#include "malloc.h"
#include "mp_player.h"
#include "sprite.h"
#include "stage.h"
#include "stage_objects.h"
#include "task.h"
#include "casino_paradise_bg.h"

#define gStageTime gUnknown_03005120
#define SPRITE_FLAG_MASK_PRIORITY 0x3000
#define ANIM_OVER 0x4000

extern u8 gUnknown_0300504C;

struct CollisionBox;
u32 Coll_Player_Entity_RectIntersection(struct Sprite *s, s16 sx, s16 sy, struct StagePlayer *p,
                                        struct CollisionBox *box);
struct Task *PlayerCreateEffect(s16 x, s16 y, u8 flags, s8 playerId, void (*main)(void),
                                void (*destructor)(struct Task *));
void TaskDestructor_PlayerEffect(struct Task *t);
void DestroyDust(void);
void DestroyScatteredRings(void);
void DestroyCameraTask(void);
void Task_Dummy(void);
void TaskDestructor_Dummy(struct Task *t);

/** Coll_Player_WideBox, 0x0800CE98: a sprite against the player's box, 5 pixels wider each way and one shorter. */
u32 Coll_Player_WideBox(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p) {
  s8 box[4] = {-(p->unkE + 5), 1 - p->unkF, p->unkE + 5, p->unkF - 1};

  return Coll_Player_Entity_RectIntersection(s, x, y, p, (struct CollisionBox *)&box);
}

/** CreateDummyTask, 0x0803CDCC: a task that does nothing. */
void CreateDummyTask(void) { gDummyTask = TaskCreate(CODE(Task_Dummy), 0, 0x100, 0, CODE(TaskDestructor_Dummy)); }

/** DestroyDummyTask, 0x0803CDF8: that task over. */
void DestroyDummyTask(void) {
  TaskDestroy(gDummyTask);
  gDummyTask = NULL;
}

/** Task_Dummy, 0x0803CE10: nothing. */
void Task_Dummy(void) {}

/** TaskDestructor_Dummy, 0x0803CE14: the task that does nothing forgotten. */
void TaskDestructor_Dummy(struct Task *t) { gDummyTask = NULL; }

/** DestroyCameraTask, 0x0803F610: the camera's task over. */
void DestroyCameraTask(void) {
  TaskDestroy(gStageCamera.movementTask);
  gStageCamera.movementTask = NULL;
}

/** CameraShakeByChance, 0x0803F934: the camera shaken up by 1 to 8 pixels every other frame. */
void CameraShakeByChance(void) {
  struct StageCamera *cam = &gStageCamera;

  if (gStageTime & 1) {
    cam->unkE = ((u32)((gPseudoRandom = gPseudoRandom * 0x196225 + 0x3C6EF35F) & 0x70000) >> 16) - 8;
  }
}

/** A firework's sprite: its animation, its variant and the tiles it takes. */
struct FireworkTiles {
  /* 0x00 */ u16 anim;
  /* 0x02 */ u8 variant;
  /* 0x03 */ u8 numTiles;
};

/** The two fireworks, small and big. */
extern const struct FireworkTiles gUnknown_084A6C38[2];

/** A firework, in the task of a player's effect (casino_paradise_bg.c). */
struct Firework {
  /* 0x00 */ s32 x;
  /* 0x04 */ s32 y;
  /* 0x08 */ u8 filler8[0x10];
  /* 0x18 */ struct Sprite s;
};

/** CreateFirework, 0x0803F974: one of the Casino Paradise's fireworks at a place, small or big. */
struct Task *CreateFirework(s16 x, s16 y, u32 kind) {
  const struct FireworkTiles *tiles = &gUnknown_084A6C38[kind % 2];
  struct Firework *firework;
  struct Task *t;
  struct Sprite *s;

  t = PlayerCreateEffect(x, y, 0, 0, CODE(Task_UpdateFireworkAnimation), CODE(TaskDestructor_PlayerEffect));
  firework = TASK_DATA(t);
  s = &firework->s;

  s->graphics.dest = VramMalloc(tiles->numTiles);
  s->graphics.anim = tiles->anim;
  s->variant = tiles->variant;
  s->oamFlags = SPRITE_OAM_ORDER(31);
  s->frameFlags = SPRITE_PRIORITY(3);

  return t;
}

/** DestroyDust, 0x080405E8: the task of the dust of a player who brakes over. */
void DestroyDust(void) {
  if (gStageBrakingDust.t != NULL) {
    TaskDestroy(gStageBrakingDust.t);
    gStageBrakingDust.t = NULL;
  }
}

/** DestroyScatteredRings, 0x08041F94: the task of the rings a hurt player drops over. */
void DestroyScatteredRings(void) {
  TaskDestroy(gRingsScatterTask);
  gRingsScatterTask = NULL;
}

/** DestroyPlayerTasks, 0x08046C90: a player's task over, and for the first player the dust's and the rings'. */
void DestroyPlayerTasks(struct StagePlayer *p) {
  TaskDestroy(p->spriteTask);
  p->spriteTask = NULL;

  if (p->playerId == 0) {
    DestroyDust();
    DestroyScatteredRings();
  }
}

/** DestroyStageTasks, 0x0803DC14: an act's tasks over: its own, the players' and the camera's. */
void DestroyStageTasks(void) {
  TaskDestroy(gGameStageTask);
  gGameStageTask = NULL;
  DestroyPlayerTasks(&gStagePlayer);
  if (gGameMode < 2) DestroyPlayerTasks(&gStagePartner);
  DestroyCameraTask();
}

/** What a player carries, in its task (item_tasks.c). */
struct ItemTask {
  /* 0x00 */ struct Sprite s;
  /* 0x30 */ u8 playerId;
};

/** The part of a player of a round between consoles that is read here. */
struct RoundPlayer {
  /* 0x00 */ struct Sprite s;
  /* 0x30 */ u8 unk30[0x20];
  /* 0x50 */ s16 x;
  /* 0x52 */ s16 y;
};

/** Task_ItemOnce, 0x0804BA88: a sprite that follows its player, on their layer, and is gone once its animation ends. */
void Task_ItemOnce(void) {
  struct ItemTask *item = TASK_DATA(gCurTask);
  s8 playerId = item->playerId;
  struct Sprite *s = &item->s;
  struct StageCamera *cam = &gStageCamera;
  s16 x, y;
  u32 layer;

  if (s->frameFlags & ANIM_OVER) {
    TaskDestroy(gCurTask);
    return;
  }

  layer = 0;
  if (gGameMode > 1) {
    struct RoundPlayer *player = TASK_DATA(gMultiplayerPlayerTasks[playerId]);
    x = player->x;
    y = player->y;
    layer |= player->s.frameFlags & SPRITE_FLAG_MASK_PRIORITY;
  }
  if (gGameMode < 2) {
    struct StagePlayer *p = PLAYER(playerId);
    x = (p->x >> 8) + p->unk50;
    y = p->y >> 8;
    layer |= p->bodySprite->s.frameFlags & SPRITE_FLAG_MASK_PRIORITY;
  }

  s->x = x - cam->x;
  s->y = y - cam->y;
  s->frameFlags &= ~SPRITE_FLAG_MASK_PRIORITY;
  s->frameFlags |= layer;

  UpdateSpriteAnimation(s);
  DisplaySprite(s);
}

/** DestroyWater, 0x0804C860: the water's task over. */
void DestroyWater(void) {
  TaskDestroy(gStageWater.t);
  gStageWater.t = NULL;
}

/** Two colours under water: half of each, and the water's blend for the other half. */
#define WATER_TINT_COLOURS(colours, blend)                                                                  \
  ((((colours) & 0x7BDE7BDE) + ((((colours) & 0x739C739C) + ((blend) & 0x739C739C)) >> 1)) >> 1)

/** WaterTintColours, 0x0804CA2C: a palette's colours under water, sixteen at a time. */
void WaterTintColours(u32 *to, u32 *from, u32 blend, s32 count) {
  u32 lines = count >> 4;

  while (lines-- > 0) {
    u32 colours;
    colours = *from++; *to++ = WATER_TINT_COLOURS(colours, blend);
    colours = *from++; *to++ = WATER_TINT_COLOURS(colours, blend);
    colours = *from++; *to++ = WATER_TINT_COLOURS(colours, blend);
    colours = *from++; *to++ = WATER_TINT_COLOURS(colours, blend);
    colours = *from++; *to++ = WATER_TINT_COLOURS(colours, blend);
    colours = *from++; *to++ = WATER_TINT_COLOURS(colours, blend);
    colours = *from++; *to++ = WATER_TINT_COLOURS(colours, blend);
    colours = *from++; *to++ = WATER_TINT_COLOURS(colours, blend);
  }
}

/** How a sprite is turned and stretched, and where. */
struct ThrownTurn {
  /* 0x00 */ u16 rotation;
  /* 0x02 */ s16 width;
  /* 0x04 */ s16 height;
  /* 0x06 */ s16 x;
  /* 0x08 */ s16 y;
};
void TransformSprite(struct Sprite *s, struct ThrownTurn *turn);

/** A boss's part thrown through the act (boss_transform.c starts it). */
struct ThrownPart {
  /* 0x00 */ u8 unk0[12];
  /* 0x0C */ struct ThrownTurn turn;
  /* 0x18 */ struct Sprite s;
  /* 0x48 */ u8 unk48[8];
  /* 0x50 */ s32 qX;
  /* 0x54 */ s32 qY;
  /* 0x58 */ s16 speedX;
  /* 0x5A */ s16 speedY;
  /* 0x5C */ s16 accelX;
  /* 0x5E */ s16 accelY;
};

/** Task_ThrownPart, 0x0804CDC4: a frame of a thrown part, until it is off the screen. */
void Task_ThrownPart(void) {
  struct ThrownPart *part = TASK_DATA(gCurTask);
  struct Sprite *s = &part->s;
  struct ThrownTurn *turn = &part->turn;
  struct StageCamera *cam = &gStageCamera;
  s32 x = (part->qX >> 8) - cam->x;
  s32 y = (part->qY >> 8) - cam->y;

  if (x < -32 || x >= 240 + 32 || y >= 160 + 64) {
    TaskDestroy(gCurTask);
    return;
  }

  turn->x = x;
  turn->y = y;
  s->frameFlags &= ~0x1F;
  s->frameFlags |= 0x20 | gUnknown_0300504C++;

  UpdateSpriteAnimation(s);
  TransformSprite(s, turn);
  DisplaySprite(s);

  part->qX += part->speedX;
  part->qY += part->speedY;
  part->speedX += part->accelX;
  part->speedY += part->accelY;
}

/** ThrownPartSpeedUp, 0x0804CF8C: a thrown part's speed one frame later. */
void ThrownPartSpeedUp(struct ThrownPart *part) {
  part->speedX += part->accelX;
  part->speedY += part->accelY;
}

/** ClearHeldButtons, 0x0804D0CC: the last two frames' buttons, held and pressed, forgotten. */
void ClearHeldButtons(void) {
  DMA3_FILL16(0, gUnknown_030060F0, 2 * sizeof(u16));
  DMA3_FILL16(0, gUnknown_03006170, 2 * sizeof(u16));
}

/** KnucklesGlides, 0x080549F4: whether the player is Knuckles, gliding or sliding out of it. */
bool32 KnucklesGlides(void) {
  bool32 result = FALSE;

  if (gSelectedCharacter == 2) {
    if (gStagePlayer.unk40 >= 62 && gStagePlayer.unk40 <= 69) result = TRUE;
  }
  return result;
}

/** AmySwingsHammer, 0x08054A20: whether the player is Amy, in one of three of her hammer's poses. */
bool32 AmySwingsHammer(void) {
  bool32 result = FALSE;

  if (gSelectedCharacter == 3) {
    if (gStagePlayer.unk40 >= 91 && gStagePlayer.unk40 <= 93) result = TRUE;
  }
  return result;
}
