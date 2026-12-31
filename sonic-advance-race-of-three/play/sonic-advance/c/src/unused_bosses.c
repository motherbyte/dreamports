// The bosses' functions that nothing in the game calls: the compiler kept a copy of each small function that it had
// written into the ones around it. They run only if something is changed to call them, so none keeps the console's
// time. Each boss's own file has its whole memory. Only the parts read here are named below.
#include "core.h"
#include "boss_collision.h"
#include "dma.h"
#include "malloc.h"
#include "sprite.h"
#include "stage_init.h"
#include "stage_objects.h"
#include "stage_goal.h"
#include "task.h"

u32 Coll_Player_Box(struct Hitbox hb, s16 x, s16 y, struct StagePlayer *p);

#define ANIM_OVER 0x4000
#define gRingCount gUnknown_03004FEC
#define gCourseTime gUnknown_03005034
#define gNumSingleplayerCharacters ((s8)gUnknown_03005088)
#define HIT_PLAYER 2
#define EGGMAN_ANIM 694

/** The Egg Wrecker's and the Egg Drillster's memory. */
struct ShortBoss {
  /* 0x00 */ u8 head[12];
  /* 0x0C */ struct Sprite body;
  /* 0x3C */ struct Sprite eggman;
};

/** The Egg Hammer Tank's, the Egg Snake's and the Egg X's, whose first sprite has a second box to be hit in. */
struct Boss {
  /* 0x00 */ u8 head[12];
  /* 0x0C */ struct Sprite body;
  /* 0x3C */ struct Hitbox reserved;
  /* 0x44 */ struct Sprite eggman;
};

/** The Egg Press's, whose first sprite has three. */
struct PressBoss {
  /* 0x00 */ u8 head[12];
  /* 0x0C */ struct Sprite body;
  /* 0x3C */ struct Hitbox reserved[2];
  /* 0x4C */ struct Sprite eggman;
};

/** A part of the Egg X with a task of its own. */
struct EggXPart {
  /* 0x00 */ struct Sprite s;
  /* 0x30 */ struct Sprite s2;
  /* 0x60 */ u8 unk60[24];
  /* 0x78 */ u8 step;
};

/** A boss's Eggman back to his first animation once he's done laughing or being hurt. */
#define EGGMAN_CALM(type)                                                     \
  {                                                                           \
    struct type *boss = TASK_DATA(gCurTask);                                  \
    struct Sprite *eggman = &boss->eggman;                                    \
    if (eggman->variant != 0 && (eggman->frameFlags & ANIM_OVER)) {           \
      eggman->variant = 0;                                                    \
      eggman->prevVariant = 0xFF;                                             \
    }                                                                         \
  }

/** Eggman drawn where his machine is. */
#define EGGMAN_FOLLOW(type)                  \
  struct type *boss = TASK_DATA(gCurTask);   \
  struct Sprite *body = &boss->body;         \
  struct Sprite *eggman = &boss->eggman;     \
  eggman->x = body->x;                       \
  eggman->y = body->y;

/** The machine drawn at a place of the act. */
#define BODY_AT(type, worldX, worldY)        \
  {                                          \
    struct type *boss = TASK_DATA(gCurTask); \
    struct Sprite *body = &boss->body;       \
    body->x = (worldX) - gStageCamera.x;     \
    body->y = (worldY) - gStageCamera.y;     \
  }

/** Eggman set laughing. */
#define LAUGHS(animation)           \
  eggman->variant = (animation);    \
  eggman->frameFlags &= ~ANIM_OVER; \
  eggman->prevVariant = 0xFF;
#define WRECKER_LAUGHS              \
  eggman->variant = 1;              \
  eggman->prevVariant = 0xFF;       \
  eggman->frameFlags &= ~ANIM_OVER;

/** A part of a boss that hurts whoever it touches, and an Eggman who laughs when it does. */
#define PART_HITS(type, laughs, worldX, worldY)                                       \
  {                                                                                   \
    struct Sprite *s = TASK_DATA(gCurTask);                                           \
    u32 hit, partnerHit;                                                              \
    hit = sub_800BF10(s, (worldX), (worldY), &gStagePlayer);                          \
    if (gNumSingleplayerCharacters == 2) {                                            \
      partnerHit = sub_800BF10(s, (worldX), (worldY), &gStagePartner);                \
    } else {                                                                          \
      partnerHit = 0;                                                                 \
    }                                                                                 \
    if (hit == HIT_PLAYER || partnerHit == HIT_PLAYER) {                              \
      struct type *boss = TASK_DATA(TASK_AT(gCurTask->parent));                       \
      struct Sprite *eggman = &boss->eggman;                                          \
      laughs                                                                          \
    }                                                                                 \
  }

/** The memory of the task that waits for the act's results: two counts of frames. */
struct ResultsWait {
  /* 0x00 */ u8 unk0[4];
  /* 0x04 */ s16 posed;
  /* 0x06 */ s16 waited;
};

/** Task_BossResultsWait, 0x0801758C: the act's results a second after the player's pose is over, or after four
 *  seconds if it never is. */
void Task_BossResultsWait(void) {
  struct ResultsWait *wait = TASK_DATA(gCurTask);
  struct StagePlayer *p = &gStagePlayer;

  if (p->bodySprite->s.frameFlags & ANIM_OVER) {
    if (wait->posed++ > 60) {
      CreateStageResults(gRingCount, gCourseTime);
      TaskDestroy(gCurTask);
    }
  }
  if (wait->posed == 0) {
    if (wait->waited++ > 240) {
      CreateStageResults(gRingCount, gCourseTime);
      TaskDestroy(gCurTask);
    }
  }
}

/** TaskDestructor_EggHammerTankCopy, 0x0802781C: the Egg Hammer Tank's sprites' tiles given back. */
void TaskDestructor_EggHammerTankCopy(struct Task *t) {
  struct Boss *boss = TASK_DATA(t);

  VramFree(boss->body.graphics.dest);
  VramFree(boss->eggman.graphics.dest);
}

/** EggPressEggmanCalm, 0x0802EEF4: the Egg Press's Eggman back to his first animation once another is over. */
void EggPressEggmanCalm(void) {
  EGGMAN_CALM(PressBoss)
}

/** EggPressBodyAt, 0x0802EF30: the Egg Press drawn at a place of the act. */
void EggPressBodyAt(s16 worldX, s16 worldY) {
  BODY_AT(PressBoss, worldX, worldY)
}

/** EggSnakeEggmanFollow, 0x0803421C: the Egg Snake's Eggman drawn where the snake is. */
void EggSnakeEggmanFollow(void) {
  EGGMAN_FOLLOW(Boss)
}

/** EggSnakeBodyAt, 0x0803423C: the Egg Snake drawn at a place of the act. */
void EggSnakeBodyAt(s16 worldX, s16 worldY) {
  BODY_AT(Boss, worldX, worldY)
}

/** EggWreckerPartHits, 0x080357FC: a part of the Egg Wrecker's against the characters. */
void EggWreckerPartHits(s16 worldX, s16 worldY) {
  PART_HITS(ShortBoss, WRECKER_LAUGHS, worldX, worldY)
}

/** EggWreckerEggmanCalm, 0x08035898: the Egg Wrecker's Eggman back to his first animation once another is over. */
void EggWreckerEggmanCalm(void) {
  EGGMAN_CALM(ShortBoss)
}

/** EggWreckerEggmanFollow, 0x080358D4: the Egg Wrecker's Eggman drawn where it is, 3 pixels higher in the animation
 *  he's in at first. */
void EggWreckerEggmanFollow(void) {
  EGGMAN_FOLLOW(ShortBoss)
  if (eggman->graphics.anim == EGGMAN_ANIM) eggman->y -= 3;
}

/** EggWreckerBodyAt, 0x08035908: the Egg Wrecker drawn at a place of the act. */
void EggWreckerBodyAt(s16 worldX, s16 worldY) {
  BODY_AT(ShortBoss, worldX, worldY)
}

/** EggDrillsterPartHits, 0x08036CC4: a part of the Egg Drillster's against the characters. */
void EggDrillsterPartHits(s16 worldX, s16 worldY) {
  PART_HITS(ShortBoss, LAUGHS(1), worldX, worldY)
}

/** EggDrillsterEggmanCalm, 0x08036D60: the Egg Drillster's Eggman back to his first animation once another is over. */
void EggDrillsterEggmanCalm(void) {
  EGGMAN_CALM(ShortBoss)
}

/** EggDrillsterEggmanFollow, 0x08036D9C: the Egg Drillster's Eggman drawn where it is. */
void EggDrillsterEggmanFollow(void) {
  EGGMAN_FOLLOW(ShortBoss)
}

/** EggDrillsterBodyAt, 0x08036DBC: the Egg Drillster drawn at a place of the act. */
void EggDrillsterBodyAt(s16 worldX, s16 worldY) {
  BODY_AT(ShortBoss, worldX, worldY)
}

/** EggXFlash, 0x0803A5E4: the Egg X's colours all white, for a frame. */
void EggXFlash(void) {
  DMA3_FILL16(0x7FFF, &gObjPalette[12 * 16], 32);
  gFlags |= 2;
}

/** EggXPartHits, 0x0803A620: a part of the Egg X's against the characters. */
void EggXPartHits(s16 worldX, s16 worldY) {
  PART_HITS(Boss, LAUGHS(3), worldX, worldY)
}

/** EggXBoxHits, 0x0803A6BC: a box of the act against the characters, for the Egg X to hurt them with. */
void EggXBoxHits(s16 worldX, s16 worldY, u8 left, u8 right, u8 top, u8 bottom) {
  u32 hit, partnerHit;
  struct Hitbox box;

  box.index = 0;
  box.left = left;
  box.right = right;
  box.top = top;
  box.bottom = bottom;

  hit = Coll_Player_Box(box, worldX, worldY, &gStagePlayer);
  if (gNumSingleplayerCharacters == 2) {
    partnerHit = Coll_Player_Box(box, worldX, worldY, &gStagePartner);
  } else {
    partnerHit = 0;
  }

  if ((hit | partnerHit) == HIT_PLAYER) {
    struct Boss *boss = TASK_DATA(gCurTask);
    struct Sprite *eggman = &boss->eggman;

    eggman->variant = 3;
    eggman->frameFlags &= ~ANIM_OVER;
    eggman->prevVariant = 0xFF;
  }
}

/** EggXArmHits, 0x0803A7A4: another of its parts against the characters. */
void EggXArmHits(s16 worldX, s16 worldY) {
  PART_HITS(Boss, LAUGHS(3), worldX, worldY)
}

/** EggXEggmanCalm, 0x0803A840: the Egg X's Eggman back to his first animation once another is over. */
void EggXEggmanCalm(void) {
  EGGMAN_CALM(Boss)
}

/** EggXEggmanFollow, 0x0803A87C: the Egg X's Eggman drawn where it is. */
void EggXEggmanFollow(void) {
  EGGMAN_FOLLOW(Boss)
}

/** EggXBodyAt, 0x0803A89C: the Egg X drawn at a place of the act. */
void EggXBodyAt(s16 worldX, s16 worldY) {
  BODY_AT(Boss, worldX, worldY)
}

/** EggXPartStep, 0x0803A8D0: a part of the Egg X's told which of its three moves is next. */
void EggXPartStep(u8 move) {
  struct EggXPart *part = TASK_DATA(gCurTask);

  switch (move) {
    case 1:
      part->step = 8;
      break;
    case 2:
      part->step = 9;
      break;
    case 3:
      part->step = 10;
      break;
  }
}
