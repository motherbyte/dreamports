// The fall into a special stage: 90 frames falling past streaks of light, then 150 frames on the board over the clouds
// with the blinking prompt before the stage starts.
#include "special_stage_intro.h"
#include "core.h"
#include "stage_init.h"

#define PseudoRandom32() (gPseudoRandom = (gPseudoRandom * 0x196225) + 0x3C6EF35F)

extern const u16 gUnknown_08684480[4][2];
extern const u16 gUnknown_08684490[4][2];
extern const u8 gUnknown_086B4D10[];
extern const u16 gUnknown_086B4B10[];
extern const u8 gUnknown_086B7690[];

void CreateSpecialStage(void);
s32 Div(s32 num, s32 denom);
s32 Mod(s32 num, s32 denom);

struct SpecialStageIntro {
  /* 0x00 */ struct StrcUi_805423C fade;
  /* 0x0C */ struct Task *streaksTask;
  /* 0x10 */ struct Task *fallTask;
  /* 0x14 */ struct Task *wordTask;
  /* 0x18 */ s16 frame;
  /* 0x1A */ u8 unk1A;
  /* 0x1C */ u16 unk1C;
  /* 0x1E */ u16 unk1E;
};

struct SpecialStageIntroActor {
  /* 0x00 */ struct Sprite s;
  /* 0x30 */ u32 frame;
  /* 0x34 */ s32 qVelY;
  /* 0x38 */ s32 qY;
  /* 0x3C */ s32 qVelX;
  /* 0x40 */ s32 qX;
  /* 0x44 */ s32 xs[16];
  /* 0x84 */ s32 ys[16];
};

/** CreateSpecialStageIntro, 0x08068654: clears the act's tasks and queues, sets up the clouds layer, spawns the
 *  falling character, the 16 light streaks, and the controller task, and starts the intro music. */
void CreateSpecialStageIntro(void) {
  struct Task *streaksTask;
  struct Task *fallTask;
  struct SpecialStageIntroActor *actor;
  struct SpecialStageIntro *intro;
  struct Sprite *s;
  u8 i;

  TasksDestroyInPriorityRange(0, 0xFFFF);
  gBackgroundsCopyQueueCursor = gBackgroundsCopyQueueIndex;
  gBgSpritesCount = 0;
  gVramGraphicsCopyCursor = gVramGraphicsCopyQueueIndex;

  sub_80535FC();
  UiGfxStackInit();

  gDispCnt = 0x1140;
  gBgCntRegs[0] = 0x9D86;
  gBgScrollRegs[0][0] = 0;
  gBgScrollRegs[0][1] = 0x128;

  fallTask = TaskCreate(CODE(Task_SpecialStageIntroFallActor), sizeof(struct SpecialStageIntroActor), 0x2120, 0, NULL);
  actor = TASK_DATA(fallTask);
  s = &actor->s;
  s->graphics.dest = (void *)(OBJ_VRAM0 + 0x20);
  s->graphics.anim = gUnknown_08684480[gSelectedCharacter][0];
  s->variant = gUnknown_08684480[gSelectedCharacter][1];
  s->x = 120;
  s->y = 180;
  s->oamFlags = SPRITE_OAM_ORDER(6);
  s->graphics.size = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 1;
  s->hitboxes[0].index = -1;
  s->frameFlags = 0x1000;
  UpdateSpriteAnimation(s);

  actor->frame = 0;
  actor->qVelX = -0x100;
  actor->qX = 120 << 8;
  actor->qVelY = -0x3D0;
  actor->qY = 180 << 8;

  streaksTask = TaskCreate(CODE(Task_SpecialStageIntroStreaks), sizeof(struct SpecialStageIntroActor), 0x2120, 0, NULL);
  actor = TASK_DATA(streaksTask);
  s = &actor->s;
  actor->frame = 0;
  actor->qVelY = 15;
  actor->qY = 0;
  actor->qVelX = 0;
  actor->qX = 0;

  for (i = 0; i < 16; i++) {
    actor->ys[i] = Mod(PseudoRandom32(), 40) - 20;
    actor->xs[i] = Mod(PseudoRandom32(), 220) + 20;
  }

  s->graphics.dest = (void *)(OBJ_VRAM0 + 0x820);
  s->graphics.anim = 776;
  s->variant = 0;
  s->x = 120;
  s->y = 80;
  s->oamFlags = 0;
  s->graphics.size = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = 0x1000;
  UpdateSpriteAnimation(s);

  intro = TASK_DATA(TaskCreate(CODE(Task_SpecialStageIntroFallMain), sizeof(struct SpecialStageIntro), 0x2100, 0, NULL));
  intro->frame = 0;
  intro->unk1A = 1;
  intro->fallTask = fallTask;
  intro->streaksTask = streaksTask;
  intro->unk1C = 0;
  intro->unk1E = 0;

  intro->fade.unk0 = 0;
  intro->fade.unk2 = 1;
  intro->fade.unk4 = 2;
  intro->fade.unk6 = 0;
  intro->fade.unk8 = 0x150;
  intro->fade.unkA = 1;

  sub_80543A4(&intro->fade);
  m4aSongNumStart(41);
}

/** SpecialStageIntroLoadClouds, 0x080688B0: resets the UI graphics stack and loads the clouds background on frame 1. */
void SpecialStageIntroLoadClouds(u32 frame) {
  struct Strc_80528AC gfx;

  UiGfxStackInit();
  if (frame == 1) {
    gfx.uiGfxID = 0x80;
    gfx.unk2B = 0;
    gfx.tiles = gUnknown_086B4D10;
    gfx.tilesSize = 0x2980;
    gfx.palette = gUnknown_086B4B10;
    gfx.paletteSize = 0x200;
    gfx.layout = gUnknown_086B7690;
    gfx.layoutSize = 0x1000;
    gfx.unk28 = 0;
    gfx.unk29 = 0;
    gfx.unk2A = 0x15;
    sub_80528AC(&gfx);
  }
}

/** Task_SpecialStageIntroFallMain, 0x08068914: drives the 90-frame fall sequence, stepping its fade and loading the
 *  clouds on frame 1, then switches to the board scene and spawns the blinking word sprite. */
void Task_SpecialStageIntroFallMain(void) {
  struct SpecialStageIntro *intro = TASK_DATA(gCurTask);
  struct SpecialStageIntroActor *fall = TASK_DATA(intro->fallTask);
  s32 frame = intro->frame + 1;

  sub_805423C(&intro->fade);
  SpecialStageIntroLoadClouds(frame);

  if ((u32)frame > 90) {
    struct Sprite *s;

    frame = 0;
    intro->frame = frame;
    fall->frame = frame;
    gBgScrollRegs[0][1] = frame;

    intro->fade.unk0 = frame;
    intro->fade.unk2 = 1;
    intro->fade.unk4 = 2;
    intro->fade.unk6 = frame;
    intro->fade.unk8 = 0x150;
    intro->fade.unkA = 1;

#ifdef MATCHING
    intro->wordTask = TaskCreate(CODE(Task_SpecialStageIntroWord), sizeof(struct SpecialStageIntroActor), 0x2120, 0,
                                 (TaskDestructor)frame);
#else
    intro->wordTask = TaskCreate(CODE(Task_SpecialStageIntroWord), sizeof(struct SpecialStageIntroActor), 0x2120, 0, NULL);
#endif
    s = &((struct SpecialStageIntroActor *)TASK_DATA(intro->wordTask))->s;
    s->graphics.dest = (void *)(OBJ_VRAM0 + 0xC80);
    s->graphics.anim = 0x32B;
    s->variant = 0;
    s->x = 120;
    s->y = 120;
    s->oamFlags = frame;
    s->graphics.size = frame;
    s->animCursor = frame;
    s->qAnimDelay = frame;
    s->prevVariant = 0xFF;
    s->animSpeed = SPRITE_ANIM_SPEED_1;
    s->palId = 0;
    s->hitboxes[0].index = -1;
    s->frameFlags = 0x1000;
    UpdateSpriteAnimation(s);

    TaskDestroy(intro->streaksTask);
    intro->fallTask->main = CODE(Task_SpecialStageIntroBoardActor);
    gCurTask->main = CODE(Task_SpecialStageIntroBoardMain);
  } else {
#ifdef MATCHING
    register s32 fadeSpeed asm("r4");
#else
    s32 fadeSpeed;
#endif
    if (90 - Div(0x2000, (fadeSpeed = 0x150)) == frame) {
      intro->fade.unk0 = 0;
      intro->fade.unk2 = 1;
      intro->fade.unk4 = 1;
      intro->fade.unk6 = 0;
      intro->fade.unk8 = fadeSpeed;
      intro->fade.unkA = 1;
    }

    sub_805423C(&intro->fade);
    intro->frame = frame;
    fall->frame = frame;
  }
}

/** Task_SpecialStageIntroBoardMain, 0x08068A44: drives the 150-frame board sequence over the clouds, fading out near
 *  the end and launching the special stage when done. */
void Task_SpecialStageIntroBoardMain(void) {
  struct SpecialStageIntro *intro = TASK_DATA(gCurTask);
  struct SpecialStageIntroActor *fall = TASK_DATA(intro->fallTask);
  s32 frame = intro->frame + 1;
  u32 fadeSpeed = 0x150;

  if ((u32)frame > 150) {
    TasksDestroyInPriorityRange(0, 0xFFFF);
    gBackgroundsCopyQueueCursor = gBackgroundsCopyQueueIndex;
    gBgSpritesCount = 0;
    gVramGraphicsCopyCursor = gVramGraphicsCopyQueueIndex;
    CreateSpecialStage();
    return;
  }

  if ((u32)frame == 150u - (0x2000u / fadeSpeed)) {
    intro->fade.unk0 = 0;
    intro->fade.unk2 = 1;
    intro->fade.unk4 = 1;
    intro->fade.unk6 = 0;
    intro->fade.unk8 = fadeSpeed;
    intro->fade.unkA = 1;
  }

  sub_805423C(&intro->fade);
  intro->frame = frame;
  fall->frame = frame;
}

/** Task_SpecialStageIntroBoardActor, 0x08068ADC: switches the character to their board sprite on frame 0 and arcs them
 *  across the clouds starting after frame 40. */
void Task_SpecialStageIntroBoardActor(void) {
  struct SpecialStageIntroActor *actor = TASK_DATA(gCurTask);
  struct Sprite *s = &actor->s;
  u32 frame = actor->frame;

  if (frame == 0) {
    s->graphics.anim = gUnknown_08684490[gSelectedCharacter][0];
    s->variant = gUnknown_08684490[gSelectedCharacter][1];
    s->prevVariant = 0xFF;
    actor->qVelY -= 0x500;
    actor->qY = 180 << 8;
    actor->qX = 150 << 8;
  }

  if (frame > 40) {
    actor->qX += actor->qVelX;
    actor->qVelY += 0x40;
    actor->qY += actor->qVelY;
    s->x = actor->qX >> 8;
    s->y = actor->qY >> 8;
    UpdateSpriteAnimation(s);
    DisplaySprite(s);
  }
}

/** Task_SpecialStageIntroStreaks, 0x08068B7C: moves and draws the 16 falling light streaks, respawning each streak at a
 *  random position every 16 frames. */
void Task_SpecialStageIntroStreaks(void) {
  struct SpecialStageIntroActor *actor = TASK_DATA(gCurTask);
  struct Sprite *s = &actor->s;
  u32 frame;
  u8 i;

  frame = ++actor->frame;
  s->prevVariant = 0xFF;
  UpdateSpriteAnimation(s);

  for (i = 0; i < 16; i++) {
    if ((frame + i) & 0xF) {
      actor->ys[i] += 16;
    } else {
      actor->ys[i] = Mod(PseudoRandom32(), 40) - 20;
      actor->xs[i] = Mod(PseudoRandom32(), 220) + 20;
    }

    s->x = actor->xs[i];
    s->y = actor->ys[i];
    DisplaySprite(s);
  }
}

/** Task_SpecialStageIntroFallActor, 0x08068C64: moves the falling character upward across the sky each frame. */
void Task_SpecialStageIntroFallActor(void) {
  struct SpecialStageIntroActor *actor = TASK_DATA(gCurTask);
  struct Sprite *s = &actor->s;

  actor->qY -= 0x3D0;
  s->x = actor->qX >> 8;
  s->y = actor->qY >> 8;
  UpdateSpriteAnimation(s);
  DisplaySprite(s);
}

/** Task_SpecialStageIntroWord, 0x08068CA0: blinks the prompt sprite on for 30 frames and off for 30 frames. */
void Task_SpecialStageIntroWord(void) {
  struct SpecialStageIntroActor *actor = TASK_DATA(gCurTask);
  struct Sprite *s = &actor->s;

  if ((u32)Div(++actor->frame, 30) % 2 == 0) {
    UpdateSpriteAnimation(s);
    DisplaySprite(s);
  }
}
