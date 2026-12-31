// A demo as it plays, which the title screen starts when it's left alone (title.c): its two signs, PRESS START and
// DEMO PLAY, over the stage, and its end, after 30 seconds or at Start, with the sound and the picture fading out.
#include "core.h"
#include "logos.h"
#include "malloc.h"
#include "sprite.h"
#include "stage_init.h"
#include "task.h"
#include "time.h"
#ifdef MATCHING
void *memcpy(void *, const void *, unsigned int);
#else
void *memcpy(void *dest, const void *src, unsigned long n);
#endif

#define Q(n) ((s32)((n) * 256))
#define DISPLAY_WIDTH 240
#define DEMO_FRAMES (30 * 60)
#define END_FRAMES 48
#define ANIM_DEMO_PLAY 721
#define DEMO_PLAY_TILES 3
#define PRESS_START_TILES 46
#define BLDCNT_EFFECT_MASK 0xC0
#define BLDCNT_EFFECT_BLEND 0x40
#define BLDCNT_LIGHTEN_ALL 0xBF
#define SPRITE_BLENDED 0x80
#define SPRITE_MODE_MASK 0x180
#define STAGE_FLAG_DEMO_RUNNING 0x40
#define MOVESTATE_IGNORE_INPUT 0x200000
#define SOUND_FADE_STEPS 4

struct MP2KPlayerState;

/** What the demo keeps: its two signs, how far it has faded, how long since, whether Start ended it, and the time limit
 *  as the player had it. */
struct DemoManager {
  /* 0x00 */ struct Sprite pressStart;
  /* 0x30 */ struct Sprite demoPlay;
  /* 0x60 */ u16 qBlend;
  /* 0x62 */ u16 endFrames;
  /* 0x64 */ u8 startPressed;
  /* 0x65 */ u8 timeLimitDisabled;
};

/** The PRESS START sign's animation in each language. */
extern const u16 gUnknown_080B83E4[2];
extern struct MP2KPlayerState gMPlayInfo_BGM, gMPlayInfo_SE1, gMPlayInfo_SE2, gMPlayInfo_SE3;

void m4aMPlayFadeOut(struct MP2KPlayerState *mplayInfo, u16 speed);
void CreateDemoManager(void);
void Task_DemoManagerMain(void);
void Task_DemoManagerEndFadeout(void);
void Task_DemoManagerFadeout(void);
void TaskDestructor_DemoManagerMain(struct Task *t);

/** CreateDemoManager, 0x08012874: the demo's task and its two signs, see-through unless the stage uses its blending for
 *  something else. */
void CreateDemoManager(void) {
  u8 blend;
  struct Task *t;
  struct DemoManager *demo;
  struct Sprite *s;
  u16 anims[2];

  memcpy(&anims, gUnknown_080B83E4, sizeof(anims));
  blend = gBldRegs.bldCnt & BLDCNT_EFFECT_MASK;
  t = TaskCreate(CODE(Task_DemoManagerMain), sizeof(struct DemoManager), 1, 0, CODE(TaskDestructor_DemoManagerMain));
  demo = TASK_DATA(t);

  demo->qBlend = 0;
  demo->endFrames = 0;
  demo->startPressed = FALSE;
  demo->timeLimitDisabled = gLoadedSaveGame.language;
  gStageFlags |= STAGE_FLAG_DEMO_RUNNING;

  s = &demo->pressStart;
  s->x = DISPLAY_WIDTH / 2;
  s->y = DISPLAY_HEIGHT / 2 + 33;
  s->graphics.dest = VramMalloc(PRESS_START_TILES);
  s->graphics.size = 0;
  s->graphics.anim = anims[gLoadedSaveGame.uiLanguage];
  s->variant = 0;
  s->animCursor = 0;
  s->prevVariant = -1;
  s->qAnimDelay = 0;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->oamFlags = SPRITE_OAM_ORDER(15);
  s->frameFlags = SPRITE_PRIORITY(1);
  if (blend != BLDCNT_EFFECT_BLEND) s->frameFlags |= SPRITE_BLENDED;
  UpdateSpriteAnimation(s);

  s = &demo->demoPlay;
  s->x = DISPLAY_WIDTH / 2;
  s->y = DISPLAY_HEIGHT / 2;
  s->graphics.dest = VramMalloc(DEMO_PLAY_TILES);
  s->graphics.size = 0;
  s->graphics.anim = ANIM_DEMO_PLAY;
  s->variant = 0;
  s->animCursor = 0;
  s->prevVariant = -1;
  s->qAnimDelay = 0;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->oamFlags = SPRITE_OAM_ORDER(15);
  s->frameFlags = SPRITE_PRIORITY(1);
  if (blend != BLDCNT_EFFECT_BLEND) s->frameFlags |= SPRITE_BLENDED;
  UpdateSpriteAnimation(s);
}

/** Task_DemoManagerMain, 0x080129EC: the demo plays. Start ends it, and so do 30 seconds; PRESS START blinks. */
void Task_DemoManagerMain(void) {
  struct DemoManager *demo = TASK_DATA(gCurTask);

  if (gPhysicalInput & START_BUTTON) {
    gStagePlayer.moveState |= MOVESTATE_IGNORE_INPUT;
    gStagePlayer.unk38 = 0;
    gDestroySpotlights = 1;
    demo->startPressed = TRUE;
    gCurTask->main = CODE(Task_DemoManagerFadeout);
    gBldRegs.bldCnt = BLDCNT_LIGHTEN_ALL;
    gBldRegs.bldY = 0;
    gUnknown_03005040[0] = 0xFF;
    m4aMPlayFadeOut(&gMPlayInfo_BGM, SOUND_FADE_STEPS);
    m4aMPlayFadeOut(&gMPlayInfo_SE1, SOUND_FADE_STEPS);
    m4aMPlayFadeOut(&gMPlayInfo_SE2, SOUND_FADE_STEPS);
    m4aMPlayFadeOut(&gMPlayInfo_SE3, SOUND_FADE_STEPS);
  } else if (gUnknown_03004FE4 > DEMO_FRAMES) {
    demo->startPressed = FALSE;
    gCurTask->main = CODE(Task_DemoManagerFadeout);
    gBldRegs.bldCnt = BLDCNT_LIGHTEN_ALL;
    gBldRegs.bldY = 0;
    gUnknown_03005040[0] = 0xFF;
    m4aMPlayFadeOut(&gMPlayInfo_BGM, SOUND_FADE_STEPS);
    m4aMPlayFadeOut(&gMPlayInfo_SE1, SOUND_FADE_STEPS);
    m4aMPlayFadeOut(&gMPlayInfo_SE2, SOUND_FADE_STEPS);
    m4aMPlayFadeOut(&gMPlayInfo_SE3, SOUND_FADE_STEPS);
  }

  {
    struct Sprite *s = &demo->pressStart;

    if (gUnknown_03004FE4 & 0x20) {
      if (gBldRegs.bldY != 0) s->frameFlags |= SPRITE_BLENDED;
      else s->frameFlags &= ~SPRITE_MODE_MASK;
      DisplaySprite(s);
    }

    if (gBldRegs.bldY != 0) demo->demoPlay.frameFlags |= SPRITE_BLENDED;
    else demo->demoPlay.frameFlags &= ~SPRITE_MODE_MASK;
    DisplaySprite(&demo->demoPlay);
  }
}

/** Task_DemoManagerEndFadeout, 0x08012B5C: 48 white frames later every task goes, and SEGA's logo opens the game again,
 *  or the title screen, if Start ended the demo. */
void Task_DemoManagerEndFadeout(void) {
  struct DemoManager *demo = TASK_DATA(gCurTask);

  demo->endFrames++;
  if (demo->endFrames >= END_FRAMES) {
    gLoadedSaveGame.language = demo->timeLimitDisabled;
    TasksDestroyInPriorityRange(0, 0xFFFF);
    gBackgroundsCopyQueueCursor = gBackgroundsCopyQueueIndex;
    gBgSpritesCount = 0;
    gVramGraphicsCopyCursor = gVramGraphicsCopyQueueIndex;

    if (!demo->startPressed) CreateSegaLogo();
    else CreateTitleScreen(1);
  }
}

/** Task_DemoManagerFadeout, 0x08012BE8: the picture fades to white, a quarter of a step a frame. */
void Task_DemoManagerFadeout(void) {
  struct DemoManager *demo = TASK_DATA(gCurTask);

  demo->qBlend += Q(0.25);
  gBldRegs.bldY = demo->qBlend >> 8;
  if (demo->qBlend >= Q(16)) gCurTask->main = CODE(Task_DemoManagerEndFadeout);
}

/** TaskDestructor_DemoManagerMain, 0x08012C24: the signs' tiles go back, and the demo is over. */
void TaskDestructor_DemoManagerMain(struct Task *t) {
  struct DemoManager *demo = TASK_DATA(t);

  VramFree(demo->pressStart.graphics.dest);
  VramFree(demo->demoPlay.graphics.dest);
  gDestroySpotlights = 0;
  gStageFlags &= ~STAGE_FLAG_DEMO_RUNNING;
}
