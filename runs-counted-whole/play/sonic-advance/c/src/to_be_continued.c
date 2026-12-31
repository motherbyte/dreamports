// The end of an act that isn't there: past a sign on the map the picture and the sound fade out, and "TO BE CONTINUED"
// crosses the screen with two smaller copies after it. No act of the game has the sign.
#include "core.h"
#include "logos.h"
#include "stage_objects.h"
#include "task.h"

#define Q(n) ((s32)((n) * 256))
#define I(n) ((n) >> 8)
#define DISPLAY_WIDTH 240
#define ANIM_TO_BE_CONTINUED 717
#define PLACES 16
#define COPIES 2
#define COPY_TILES (56 * 32)
/** Where every place starts, off the screen: 480 across for each half, and halfway down. */
#define NO_PLACE ((480 << 16) | (DISPLAY_HEIGHT / 2))
#define ONE_CYCLE 0x3FF
#define COS(angle) (gSineTable[(angle) + 0x100] >> 6)
#define BLDCNT_DARKEN_ALL 0xFF
#define STAGE_FLAG_ACT_START 0x1
#define SOUND_FADE_STEPS 4

struct MP2KPlayerState;

/** A smaller copy: where it is in the line of places, and its own line. */
struct ToBeContinuedCopy {
  /* 0x00 */ struct Sprite s;
  /* 0x30 */ u16 next;
  /* 0x32 */ u16 places[PLACES][2];
};

/** The words: the last places they were in, which the copies follow, their tasks, and how far across they are. */
struct ToBeContinuedScreen {
  /* 0x00 */ struct Sprite s;
  /* 0x30 */ u16 next;
  /* 0x32 */ u16 places[PLACES][2];
  /* 0x74 */ struct Task *copies[COPIES];
  /* 0x7C */ u16 angle;
  /* 0x7E */ u16 frames;
};

/** The sign on the map. */
struct ToBeContinuedText {
  /* 0x00 */ struct MapEntity *me;
  /* 0x04 */ u16 regionX;
  /* 0x06 */ u16 regionY;
  /* 0x08 */ u8 meX;
  /* 0x09 */ u8 id;
  /* 0x0A */ u16 unkA;
  /* 0x0C */ s16 qBlend;
};

extern const s16 gSineTable[];
extern struct MP2KPlayerState gMPlayInfo_BGM, gMPlayInfo_SE1, gMPlayInfo_SE2, gMPlayInfo_SE3;

void m4aMPlayFadeOut(struct MP2KPlayerState *mplayInfo, u16 speed);
void CreateToBeContinuedScreen(void);
void Task_ToBeContinuedScreenInit(void);
void Task_80124C4(void);
void Task_801252C(void);
struct Task *sub_80125C0(struct Task *before, u8 priority);
void Task_ShrunkToBeContinuedScreenInit(void);
void TaskDestructor_ToBeContinuedScreen(struct Task *t);
void TaskDestructor_8012724(struct Task *t);
void Task_ToBeContinuedText(void);
void Task_80256D4(void);
void Task_DestroyActiveTasks(void);
void CreateEntity_ToBeContinuedText(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);

/** CreateToBeContinuedScreen, 0x08012298: the words' screen, their task and their two copies'. */
void CreateToBeContinuedScreen(void) {
  struct Task *t, *before;
  struct ToBeContinuedScreen *screen;
  u8 i;
  struct Sprite *s;

  gDispCnt = DISPCNT_OBJ_ON | DISPCNT_OBJ_1D_MAP;
  t = TaskCreate(CODE(Task_ToBeContinuedScreenInit), sizeof(struct ToBeContinuedScreen), 0x2000, 0,
                 CODE(TaskDestructor_ToBeContinuedScreen));
  screen = TASK_DATA(t);
  s = &screen->s;
  screen->next = 0;
  screen->angle = 0;

  s->x = DISPLAY_WIDTH;
  s->y = DISPLAY_HEIGHT / 2;
  s->graphics.dest = (void *)OBJ_VRAM0;
  s->oamFlags = SPRITE_OAM_ORDER(18);
  s->graphics.size = 0;
  s->graphics.anim = ANIM_TO_BE_CONTINUED;
  s->variant = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = -1;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = SPRITE_PRIORITY(0);
  UpdateSpriteAnimation(s);

  before = t;
  for (i = 0; i < COPIES; i++) screen->copies[i] = before = sub_80125C0(before, i + 1);

  DMA3_FILL32(NO_PLACE, screen->places, sizeof(screen->places));
  gBgPalette[0] = 0;
  gFlags |= FLAGS_UPDATE_BACKGROUND_PALETTES;
}

/** Task_ToBeContinuedScreenInit, 0x08012398: the words swing in from the right and wait in the middle, and then out to
 *  the left. */
void Task_ToBeContinuedScreenInit(void) {
  struct ToBeContinuedScreen *screen;
  struct Sprite *s;

  gBldRegs.bldCnt = 0;
  gBldRegs.bldY = 0;

  screen = TASK_DATA(gCurTask);
  screen->angle = (screen->angle + 8) & ONE_CYCLE;
  s = &screen->s;
  s->x = ((COS(screen->angle) * 15) >> 4) + DISPLAY_WIDTH / 2;

  screen->places[screen->next][0] = s->x;
  screen->places[screen->next][1] = s->y;
  screen->next = (screen->next + 1) % (u32)PLACES;
  DisplaySprite(s);

  if (screen->angle == 0x100) {
    s->x = DISPLAY_WIDTH / 2;
    screen->frames = 0;
    gCurTask->main = CODE(Task_80124C4);
  } else if (screen->angle == 0x200) {
    screen->frames = 0;
    gCurTask->main = CODE(Task_801252C);
  }
}

/** Task_80124C4, 0x08012478: a second in the middle. */
void Task_80124C4(void) {
  struct ToBeContinuedScreen *screen = TASK_DATA(gCurTask);
  struct Sprite *s = &screen->s;

  screen->places[screen->next][0] = s->x;
  screen->places[screen->next][1] = s->y;
  screen->next = (screen->next + 1) % (u32)PLACES;
  DisplaySprite(s);

  if (++screen->frames == 61) gCurTask->main = CODE(Task_ToBeContinuedScreenInit);
}

/** Task_801252C, 0x080124E0: a second after the words have gone, SEGA's logo opens the game again. */
void Task_801252C(void) {
  struct ToBeContinuedScreen *screen = TASK_DATA(gCurTask);
  struct Sprite *s = &screen->s;

  screen->places[screen->next][0] = s->x;
  screen->places[screen->next][1] = s->y;
  screen->next = (screen->next + 1) % (u32)PLACES;

  if (++screen->frames == 61) {
    TasksDestroyInPriorityRange(0, 0xFFFF);
    gBackgroundsCopyQueueCursor = gBackgroundsCopyQueueIndex;
    gBgSpritesCount = 0;
    gVramGraphicsCopyCursor = gVramGraphicsCopyQueueIndex;
    CreateSegaLogo();
  }
}

/** sub_80125C0, 0x08012574: a smaller copy, which follows `before`, the words or the copy before it. */
struct Task *sub_80125C0(struct Task *before, u8 priority) {
  struct Task *t;
  struct ToBeContinuedCopy *copy;
  struct ToBeContinuedScreen *screen;
  struct Sprite *s;

  t = TaskCreate(CODE(Task_ShrunkToBeContinuedScreenInit), sizeof(struct ToBeContinuedCopy), 0x2000 | priority, 0,
                 CODE(TaskDestructor_8012724));
  t->parent = (u16)(u32)before;
  copy = TASK_DATA(t);
  s = &copy->s;
  screen = TASK_DATA(before);
  copy->next = (screen->next + 8) % (u32)PLACES;

  s->x = screen->s.x;
  s->y = screen->s.y;
  s->graphics.dest = (u8 *)screen->s.graphics.dest + COPY_TILES;
  s->oamFlags = SPRITE_OAM_ORDER(priority + 18);
  s->graphics.size = 0;
  s->graphics.anim = ANIM_TO_BE_CONTINUED;
  s->variant = priority;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = -1;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = SPRITE_PRIORITY(0);
  UpdateSpriteAnimation(s);

  DMA3_FILL32(NO_PLACE, copy->places, sizeof(copy->places));
  return t;
}

/** Task_ShrunkToBeContinuedScreenInit, 0x08012668: a copy goes where what it follows was eight frames ago. */
void Task_ShrunkToBeContinuedScreenInit(void) {
  struct ToBeContinuedCopy *copy = TASK_DATA(gCurTask);
  struct ToBeContinuedScreen *screen = TASK_DATA(TASK_AT(gCurTask->parent));

  copy->s.x = screen->places[copy->next][0];
  copy->s.y = screen->places[copy->next][1];
  copy->places[copy->next][0] = copy->s.x;
  copy->places[copy->next][1] = copy->s.y;
  copy->next = (screen->next + 8) % (u32)PLACES;
  DisplaySprite(&copy->s);
}

/** TaskDestructor_ToBeContinuedScreen, 0x080126D4: nothing to give back. */
void TaskDestructor_ToBeContinuedScreen(struct Task *t) {}

/** TaskDestructor_8012724, 0x080126D8: nothing to give back. */
void TaskDestructor_8012724(struct Task *t) {}

/** Task_ToBeContinuedText, 0x080255C0: the sign waits for the player to pass it, and then the fade out starts. */
void Task_ToBeContinuedText(void) {
  struct ToBeContinuedText *text = TASK_DATA(gCurTask);
  struct MapEntity *me = text->me;
  s16 worldX = TO_WORLD_POS(text->meX, text->regionX);
  s16 worldY = TO_WORLD_POS(me->y, text->regionY);
  s32 playerX = I(gStagePlayer.x);

  if (playerX > worldX) {
    gStageFlags |= STAGE_FLAG_ACT_START;
    gBldRegs.bldCnt = BLDCNT_DARKEN_ALL;
    gBldRegs.bldY = 0;
    text->qBlend = 0;
    text->unkA = 0;
    gCurTask->main = CODE(Task_80256D4);
    m4aMPlayFadeOut(&gMPlayInfo_BGM, SOUND_FADE_STEPS);
    m4aMPlayFadeOut(&gMPlayInfo_SE1, SOUND_FADE_STEPS);
    m4aMPlayFadeOut(&gMPlayInfo_SE2, SOUND_FADE_STEPS);
    m4aMPlayFadeOut(&gMPlayInfo_SE3, SOUND_FADE_STEPS);
  } else if (IS_OUT_OF_DISPLAY_RANGE(worldX, worldY)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, text->meX);
    TaskDestroy(gCurTask);
    return;
  }
}

/** Task_80256D4, 0x080256A4: the picture fades to black, a quarter of a step a frame. */
void Task_80256D4(void) {
  struct ToBeContinuedText *text = TASK_DATA(gCurTask);

  text->qBlend += Q(0.25);
  gBldRegs.bldY = I(text->qBlend);
  if (text->qBlend >= Q(16)) {
    gBldRegs.bldY = 16;
    gCurTask->main = CODE(Task_DestroyActiveTasks);
  }
}

/** Task_DestroyActiveTasks, 0x080256E4: every task goes, and the words' screen opens. */
void Task_DestroyActiveTasks(void) {
  TasksDestroyInPriorityRange(0, 0xFFFF);
  gBackgroundsCopyQueueCursor = gBackgroundsCopyQueueIndex;
  gBgSpritesCount = 0;
  gVramGraphicsCopyCursor = gVramGraphicsCopyQueueIndex;
  CreateToBeContinuedScreen();
}

/** CreateEntity_ToBeContinuedText, 0x08025724: the sign on the map. */
void CreateEntity_ToBeContinuedText(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t = TaskCreate(CODE(Task_ToBeContinuedText), sizeof(struct ToBeContinuedText), 0x2000, 0, NULL);
  struct ToBeContinuedText *text = TASK_DATA(t);

  text->regionX = regionX;
  text->regionY = regionY;
  text->me = me;
  text->meX = me->x;
  SET_MAP_ENTITY_INITIALIZED(me);
}
