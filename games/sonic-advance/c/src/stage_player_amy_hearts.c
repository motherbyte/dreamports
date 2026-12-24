// The hearts Amy's hammer throws: one task for each swing, with room for four of them at a time.
#include "stage_player_amy.h"
#include "sprite.h"
#include "malloc.h"

#define NUM_HEARTS 4
// the steps a swing throws them in, and a step that throws none
#define NUM_HEART_STEPS 8
#define NO_HEART 0xFFFF

#define ANIM_HEART 0x2F7
#define TILES_HEART 4
// the first of her poses that throw hearts: the hammer swing on the ground
#define POSE_HAMMER 87

#define UPSIDE_DOWN (gStageFlags & 0x80)

/** Where a heart is in the act, in 1/256 px, and whether it's there. */
struct AmyHeart {
  /* 0x00 */ s32 x;
  /* 0x04 */ s32 y;
  /* 0x08 */ u16 unk8;
  /* 0x0A */ u16 unkA;
  /* 0x0C */ u8 shown;
};

struct AmyHearts {
  /* 0x000 */ struct Sprite sprites[NUM_HEARTS];
  /* 0x0C0 */ struct AmyHeart hearts[NUM_HEARTS];
  /* 0x100 */ s8 pose;   // hers as the swing started: they end when it does
  /* 0x101 */ s8 swing;  // which of her swings
  /* 0x102 */ u16 time;
  /* 0x104 */ u16 step;
  /* 0x106 */ u16 unk106;
};

// a step's three numbers: when it throws its heart, and how far from her
#define STEP_TIME 0
#define STEP_X 1
#define STEP_Y 2

// each swing's steps
extern const s16 gAmyHeartSteps[][NUM_HEART_STEPS][3];

/** CreateAmyAttackHeartEffect, 0x0803C578: the hearts of the swing Amy starts, in the modes played alone. */
void CreateAmyAttackHeartEffect(void) {
  if (gGameMode <= 1 && gStagePlayer.character == 3) {
    struct Task *t = TaskCreate(CODE(Task_AmyHearts), sizeof(struct AmyHearts), 0x3001, 0,
                                CODE(TaskDestructor_AmyHearts));
    struct AmyHearts *h = TASK_DATA(t);
    u8 i;

    h->pose = gStagePlayer.unk40;
    h->swing = gStagePlayer.unk40 - POSE_HAMMER;
    h->time = 0;
    h->step = 0;
    h->unk106 = 0;
    for (i = 0; i < NUM_HEARTS; i++) h->hearts[i].shown = FALSE;
  }
}

/** Task_AmyHearts, 0x0803C618: a frame of the hearts: gone once her pose changes, or else each that has faded let go,
 *  the next thrown when its time comes, and the rest drawn. */
void Task_AmyHearts(void) {
  struct AmyHearts *h = TASK_DATA(gCurTask);
  struct Sprite *s;
  u32 never;
  u8 i;
  u16 time;

  if (h->pose != (s8)gStagePlayer.unk40) {
    TaskDestroy(gCurTask);
    return;
  }

  for (i = 0; i < NUM_HEARTS; i++) {
    if (h->hearts[i].shown) {
      s = &h->sprites[i];
      if (s->frameFlags & SPRITE_FLAG_ANIM_OVER) {
        h->hearts[i].shown = FALSE;
        VramFree(s->graphics.dest);
      }
    }
  }

  time = (u16)gAmyHeartSteps[h->swing][h->step][STEP_TIME] * 16;
  never = NO_HEART;
  if (time != never) {
    u16 now = h->time;

    h->time = now + gStagePlayer.bodySprite->s.animSpeed;
    if (now >= time) {
      AmyHeartsThrow(h->step);
      h->step = ((h->step + 1) & never) % NUM_HEART_STEPS;
      if (h->step == 0) h->time = 0;
    }
  }

  for (i = 0; i < NUM_HEARTS; i++) {
    if (h->hearts[i].shown) {
      s16 x, y;

      s = &h->sprites[i];
      x = h->hearts[i].x >> 8;
      y = h->hearts[i].y >> 8;
      s->x = x - gStageCamera.x;
      s->y = y - gStageCamera.y;
      UpdateSpriteAnimation(s);
      DisplaySprite(s);
    }
  }
}

/** AmyHeartsThrow, 0x0803C754: a heart in the first free place, if there is one, as far from her as the step says,
 *  the way she faces. */
void AmyHeartsThrow(u16 step) {
  struct AmyHearts *h = TASK_DATA(gCurTask);
  u8 i;

  for (i = 0; i < NUM_HEARTS; i++) {
    if (!h->hearts[i].shown) break;
  }

  if (i < NUM_HEARTS) {
    struct Sprite *s = &h->sprites[i];

    h->hearts[i].shown = -1;
    h->hearts[i].x = gStagePlayer.x;
    h->hearts[i].y = gStagePlayer.y;
    if (gStagePlayer.moveState & 1) {
      h->hearts[i].x -= gAmyHeartSteps[h->swing][step][STEP_X] << 8;
    } else {
      h->hearts[i].x += gAmyHeartSteps[h->swing][step][STEP_X] << 8;
    }
    if (UPSIDE_DOWN) {
      h->hearts[i].y -= gAmyHeartSteps[h->swing][step][STEP_Y] << 8;
    } else {
      h->hearts[i].y += gAmyHeartSteps[h->swing][step][STEP_Y] << 8;
    }
    h->hearts[i].unk8 = 0;
    h->hearts[i].unkA = 0;

    s->graphics.dest = VramMalloc(TILES_HEART);
    s->oamFlags = SPRITE_OAM_ORDER(16);
    s->graphics.size = 0;
    s->graphics.anim = ANIM_HEART;
    s->variant = 0;
    s->animCursor = 0;
    s->qAnimDelay = 0;
    s->prevVariant = -1;
    s->animSpeed = gStagePlayer.bodySprite->s.animSpeed;
    s->palId = 0;
    s->frameFlags = SPRITE_PRIORITY(2);
  }
}

/** TaskDestructor_AmyHearts, 0x0803C90C: the tiles of the hearts still there, given back. */
void TaskDestructor_AmyHearts(struct Task *t) {
  struct AmyHearts *h = TASK_DATA(t);
  u8 i;

  for (i = 0; i < NUM_HEARTS; i++) {
    if (h->hearts[i].shown) {
      struct Sprite *s = &h->sprites[i];

      VramFree(s->graphics.dest);
    }
  }
}
