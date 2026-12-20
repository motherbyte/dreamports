// The time run out in an act: TIME OVER comes in over it, and the act starts again.
#include "core.h"
#include "sprite.h"
#include "stage.h"
#include "stage_init.h"
#include "task.h"
#include "ui.h"
#include "game_over.h"

void VramFree(void *addr);

// the words' sprite, which of its words these are, and the tiles they take
#define ANIM_GAME_OVER 715
#define WORD_TIME 4
#define WORD_OVER 1
#define TILES_TIME 14
#define TILES_OVER 64
#define LEVEL_EGG_ROCKET 10
#define CAMERA_STOPPED 0x2000
#define DISPCNT_WINDOWS 0xE000
#define DISPLAY_WIDTH 240
#define WORDS_X 120
#define WORDS_Y 60

/** The words' task: the fade behind them, TIME and OVER, and the frames so far, which the other task counts. */
struct TimeOverWords {
  /* 0x00 */ struct StrcUi_805423C fade;
  /* 0x0C */ struct Sprite s;
  /* 0x3C */ struct Sprite s2;
  /* 0x6C */ s32 frames;
};

/** The counting task: the words' task, and the frames so far. */
struct TimeOverTimer {
  /* 0x00 */ struct Task *words;
  /* 0x04 */ s16 frames;
};

/** CreateTimeOver, 0x0805B9B4: the two words off the screen's right, the fade, and the task that counts. */
void CreateTimeOver(void) {
  struct TimeOverTimer *timer;
  struct Sprite *s;
  struct Task *t2 = NULL;
  struct Task *t = TaskCreate(CODE(Task_TimeOverWords), sizeof(struct TimeOverWords), 0x2220, 0,
                              CODE(TaskDestructor_TimeOverWords));
  struct TimeOverWords *words = TASK_DATA(t);
  struct StrcUi_805423C *fade = &words->fade;

  words->frames = 0;
  fade->unk0 = 0;
  fade->unk2 = 1;
  fade->unk4 = 1;
  fade->unk6 = 0;
  fade->unk8 = 64;
  fade->unkA = 8;

  s = &words->s;
  s->graphics.dest = VramMalloc(TILES_TIME);
  s->graphics.size = 0;
  s->frameFlags = 0;
  s->x = DISPLAY_WIDTH + 60;
  s->y = WORDS_Y;
  s->oamFlags = 3;
  s->qAnimDelay = 0;
  s->prevVariant = -1;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->graphics.anim = ANIM_GAME_OVER;
  s->variant = WORD_TIME;

  s = &words->s2;
  s->graphics.dest = VramMalloc(TILES_OVER);
  s->graphics.size = 0;
  s->frameFlags = 0;
  s->x = DISPLAY_WIDTH + 60;
  s->y = WORDS_Y;
  s->oamFlags = 3;
  s->qAnimDelay = 0;
  s->prevVariant = -1;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->graphics.anim = ANIM_GAME_OVER;
  s->variant = WORD_OVER;

  gDispCnt &= ~DISPCNT_WINDOWS;
  sub_80543A4(&words->fade);

  t2 = TaskCreate(CODE(Task_TimeOverTimer), sizeof(struct TimeOverTimer), 0x2200, 0,
                  CODE(TaskDestructor_TimeOverTimer));
  timer = TASK_DATA(t2);
  timer->frames = 0;
  timer->words = t;
}

/** Task_TimeOverTimer, 0x0805BB14: a frame counted for the words. After three and a half seconds the screen fades, and
 *  after five and a half everything of the act goes and it starts again with no rings. */
void Task_TimeOverTimer(void) {
  struct TimeOverTimer *timer = TASK_DATA(gCurTask);
  struct TimeOverWords *words = TASK_DATA(timer->words);

  words->frames = timer->frames;
  if (timer->frames > 210) {
    if ((s8)gCurrentLevel == LEVEL_EGG_ROCKET) {
      gStageCamera.unk26 |= CAMERA_STOPPED;
    }
    sub_805423C(&words->fade);
  }

  if (++timer->frames > 330) {
    TaskDestroy(timer->words);
    TaskDestroy(gCurTask);

    TasksDestroyInPriorityRange(0, 0xFFFF);
    gBackgroundsCopyQueueCursor = gBackgroundsCopyQueueIndex;
    gBgSpritesCount = 0;
    gVramGraphicsCopyCursor = gVramGraphicsCopyQueueIndex;

    gUnknown_03004FEC = 0;
    StageInit();
  }
}

/** Task_TimeOverWords, 0x0805BBCC: the words come in from the right after half a second, 2 pixels a frame, and stop in
 *  the middle. */
void Task_TimeOverWords(void) {
  struct Sprite *s;
  s16 frames;
  struct TimeOverWords *words = TASK_DATA(gCurTask);

  frames = words->frames;
  if (frames > 120) {
    words->s2.x = words->s.x = WORDS_X;
  } else if (frames > 30) {
    words->s2.x = words->s.x = (DISPLAY_WIDTH + 60) - ((frames - 30) * 2);
  }

  s = &words->s;
  UpdateSpriteAnimation(s);
  DisplaySprite(s);

  s = &words->s2;
  UpdateSpriteAnimation(s);
  DisplaySprite(s);
}

/** TaskDestructor_TimeOverWords, 0x0805BC2C: the words' tiles given back, and the windows off. */
void TaskDestructor_TimeOverWords(struct Task *t) {
  struct TimeOverWords *words = TASK_DATA(t);

  VramFree(words->s.graphics.dest);
  VramFree(words->s2.graphics.dest);

  gDispCnt &= ~DISPCNT_WINDOWS;
}

/** TaskDestructor_TimeOverTimer, 0x0805BC5C: nothing to give back. */
void TaskDestructor_TimeOverTimer(struct Task *t) {}
