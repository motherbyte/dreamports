// The scene after a special stage whose Emerald was won: the character falls through the sky, catches the Emerald and
// flies off to the left, and the results come next.
#include "core.h"
#include "special_stage_results.h"
#include "stage_init.h"
#include "congratulations.h"
#include "task.h"
#include "ui.h"

extern const u16 gUnknown_086844A0[4][2];
extern const u16 gUnknown_086844B0[4][2];
extern const u16 gUnknown_086844C0[][4][2];
extern const u16 gUnknown_08684530[4][2];
extern const u8 gUnknown_08480034[];
extern const u8 gUnknown_086B4D10[];
extern const u16 gUnknown_086B4B10[];
extern const u8 gUnknown_086B7690[];

s32 Div(s32 num, s32 denom);

struct EmeraldActor {
  /* 0x00 */ struct Sprite s;
  /* 0x30 */ u32 frame;
  /* 0x34 */ s32 qVelY;
  /* 0x38 */ s32 qY;
  /* 0x3C */ s32 qVelX;
  /* 0x40 */ s32 qX;
};

struct EmeraldCloud {
  /* 0x00 */ struct EmeraldActor a;
  /* 0x44 */ s32 drift[8];
};

struct EmeraldScene {
  /* 0x00 */ struct StrcUi_805423C fade;
  /* 0x0C */ struct Task *character;
  /* 0x10 */ struct Task *emerald;
  /* 0x14 */ struct Task *second;
  /* 0x18 */ struct Task *first;
  /* 0x1C */ s16 frame;
  /* 0x1E */ u8 unk1E;
  /* 0x20 */ s16 unk20;
  /* 0x22 */ s16 unk22;
  /* 0x24 */ u8 faded;
};

void CreateSpecialStageEmeraldScene(void);
void Task_EmeraldSceneShow(void);
void Task_EmeraldSceneRise(void);
void Task_EmeraldSceneFall(void);
void Task_EmeraldSceneStill(void);
void Task_EmeraldSceneDrop(void);
void Task_EmeraldSceneDrift(void);
void Task_EmeraldSceneFlash(void);

/** CreateSpecialStageEmeraldScene, 0x08068CD8: the sky after a special stage whose Emerald was won: sets up the
 *  clouds layer, the character who falls, the two who fly past and the four clouds. */
void CreateSpecialStageEmeraldScene(void) {
  struct Task *tasks[4];
  struct Strc_80528AC gfx;
  struct Task *character;
  struct Task *first;
  struct Task *second;
  struct Task *t;
  struct EmeraldActor *actor;
  struct EmeraldCloud *cloud;
  struct EmeraldScene *scene;
  struct Sprite *s;
  u8 i;

  sub_80535FC();
  UiGfxStackInit();
  gDispCnt = 0x1140;
  gBgCntRegs[0] = 0x9D86;
  gBgScrollRegs[0][0] = 0;
  gBgScrollRegs[0][1] = 0x128;
  t = TaskCreate(CODE(Task_EmeraldSceneStill), sizeof(struct EmeraldActor), 0x2120, 0, NULL);
  character = t;
  actor = TASK_DATA(t);
  s = &actor->s;
  s->graphics.dest = (void *)OBJ_VRAM0 + 0x20;
  s->graphics.anim = gUnknown_086844A0[gSelectedCharacter][0];
  s->variant = gUnknown_086844A0[gSelectedCharacter][1];
  s->x = 0x78;
  s->y = 0xB4;
  s->oamFlags = 0x180;
  s->graphics.size = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = 0x10;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = 0x1000;
  UpdateSpriteAnimation(s);
  actor->frame = 0;
  actor->qVelX = 0;
  actor->qX = (170 << 8);
  actor->qVelY = 0x4A0;
  actor->qY = -(32 << 8);

  t = TaskCreate(CODE(Task_EmeraldSceneDrift), sizeof(struct EmeraldActor), 0x2120, 0, NULL);
  first = t;
  actor = TASK_DATA(t);
  s = &actor->s;
  s->graphics.dest = (void *)OBJ_VRAM0 + 0x0820;
  s->graphics.anim = gUnknown_086844B0[gSelectedCharacter][0];
  s->variant = gUnknown_086844B0[gSelectedCharacter][1];
  s->x = 0x12C;
  s->y = 100;
  s->oamFlags = 0x240;
  s->graphics.size = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = 0x10;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = 0x1000;
  UpdateSpriteAnimation(s);
  actor->frame = 0;
  actor->qVelX = -(1 << 8);
  actor->qX = (350 << 8);
  actor->qVelY = 0;
  actor->qY = (100 << 8);

  t = TaskCreate(CODE(Task_EmeraldSceneDrift), sizeof(struct EmeraldActor), 0x2120, 0, NULL);
  second = t;
  actor = TASK_DATA(t);
  s = &actor->s;
  s->graphics.dest = (void *)OBJ_VRAM0 + 0x12A0;
  s->graphics.anim = 0x2E0;
  s->variant = 0;
  s->x = 0x15E;
  s->y = 100;
  s->oamFlags = 0x300;
  s->graphics.size = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = -1;
  s->animSpeed = 0x10;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = 0x1000;
  UpdateSpriteAnimation(s);

  actor->frame = 0;
  actor->qVelX = -(1 << 8);
  actor->qX = (350 << 8);
  actor->qVelY = 0;
  actor->qY = (100 << 8);
  for (i = 0; i < 4; i++) {
    tasks[i] = TaskCreate(CODE(Task_CongratsCloudDrift), sizeof(struct EmeraldCloud), 0x2120, 0, NULL);
    cloud = TASK_DATA(tasks[i]);
    s = &cloud->a.s;
    cloud->a.qVelX = 0;
    if (i == 0) {
      cloud->drift[4] = (50 << 8);
      cloud->drift[0] = (80 << 8);
      cloud->drift[1] = 0x80;
      cloud->drift[5] = 0;
      s->graphics.dest = (void *)OBJ_VRAM0 + 0x6040;
      s->graphics.anim = 0x316;
      s->variant = 0;
    } else if (i == 1) {
      cloud->drift[4] = (100 << 8);
      cloud->drift[0] = (40 << 8);
      cloud->drift[1] = 0x40;
      cloud->drift[5] = 0;
      s->graphics.dest = (void *)OBJ_VRAM0 + 0x6180;
      s->graphics.anim = 0x317;
      s->variant = 0;
    } else if (i == 2) {
      cloud->drift[4] = (120 << 8);
      cloud->drift[0] = (120 << 8);
      cloud->drift[1] = 0x100;
      cloud->drift[5] = 0;
      s->graphics.dest = (void *)OBJ_VRAM0 + 0x6420;
      s->graphics.anim = 0x318;
      s->variant = 0;
    } else {
      cloud->drift[4] = (20 << 8);
      cloud->drift[0] = (160 << 8);
      cloud->drift[1] = 0x120;
      cloud->drift[5] = 0;
      s->graphics.dest = (void *)OBJ_VRAM0 + 0x7080;
      s->graphics.anim = 0x319;
      s->variant = 0;
    }
    s->x = 180;
    s->y = 80;
    s->oamFlags = SPRITE_OAM_ORDER(27);
    s->graphics.size = 0;
    s->animCursor = 0;
    s->qAnimDelay = 0;
    s->prevVariant = -1;
    s->animSpeed = 0x10;
    s->palId = 0;
    s->hitboxes[0].index = -1;
    s->frameFlags = 0x1000;
  }

  scene = TASK_DATA(TaskCreate(CODE(Task_EmeraldSceneFall), sizeof(struct EmeraldScene), 0x2100, 0, NULL));

  scene->frame = 0;
  scene->unk1E = 1;
  scene->character = character;
  scene->first = first;
  scene->second = second;
  scene->faded = 0;
  scene->unk20 = 0;
  scene->unk22 = 0;
  scene->fade.unk0 = 0;
  scene->fade.unk2 = 1;
  scene->fade.unk4 = 8;
  scene->fade.unk6 = 0;
  scene->fade.unk8 = 0x128;
  scene->fade.unkA = 1;
  sub_805423C(&scene->fade);

  gfx.uiGfxID = 128;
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

/** Task_EmeraldSceneShow, 0x080690CC: the character catches the Emerald: makes the flash and the Emerald on the first
 *  frame, shakes everybody, and goes on to the results once the fade is over. */
void Task_EmeraldSceneShow(void) {
  struct EmeraldActor *first;
  struct EmeraldActor *second;
  struct EmeraldActor *flash;
  struct EmeraldActor *character;
  struct EmeraldActor *emerald;
  struct Task *t;
  u32 frame;

  struct EmeraldScene *scene = TASK_DATA(gCurTask);
  struct Sprite *s;

  character = TASK_DATA(scene->character);
  first = TASK_DATA(scene->first);
  second = TASK_DATA(scene->second);
  frame = scene->frame + 1;
  if (frame == 1) {
    flash = TASK_DATA(TaskCreate(CODE(Task_EmeraldSceneFlash), sizeof(struct EmeraldActor), 0x2120, 0, NULL));
    s = &flash->s;
    s->graphics.dest = (void *)OBJ_VRAM0 + 0x3820;
    s->graphics.anim = 0x2FD;
    s->variant = 0;
    s->x = 0x78;
    s->y = 0xB4;
    s->oamFlags = 0;
    s->graphics.size = 0;
    s->animCursor = 0;
    s->qAnimDelay = 0;
    s->prevVariant = -1;
    s->animSpeed = 0x10;
    s->palId = 0;
    s->hitboxes[0].index = -1;
    s->frameFlags = 0x1000;
    UpdateSpriteAnimation(s);
    flash->frame = 0;
    flash->qVelX = -(1 << 8);
    flash->qX = character->qX - (8 << 8);
    flash->qVelY = 0;
    flash->qY = character->qY + (10 << 8);

    t = TaskCreate(CODE(Task_EmeraldSceneDrift), sizeof(struct EmeraldActor), 0x2120, 0, NULL);
    scene->emerald = t;
    emerald = TASK_DATA(t);
    s = &emerald->s;
    s->graphics.dest = (void *)OBJ_VRAM0 + 0xAA0;
    s->graphics.anim = gUnknown_086844C0[gUnknown_08480034[gCurrentLevel]][gSelectedCharacter][0];
    s->variant = gUnknown_086844C0[gUnknown_08480034[gCurrentLevel]][gSelectedCharacter][1];
    s->x = 0x78;
    s->y = 0xB4;
    s->oamFlags = 0x180;
    s->graphics.size = 0;
    s->animCursor = 0;
    s->qAnimDelay = 0;
    s->prevVariant = -1;
    s->animSpeed = 0x10;
    s->palId = 0;
    s->hitboxes[0].index = -1;
    s->frameFlags = 0x1000;
    UpdateSpriteAnimation(s);
    emerald->frame = 0;
    emerald->qVelX = -(1 << 8);
    emerald->qX = character->qX;
    emerald->qVelY = 0;
    emerald->qY = character->qY;
  } else {
    emerald = TASK_DATA(scene->emerald);
  }

  if (frame > 7U) {
    if (second->qY >= (100 << 8)) {
      second->qY = (s32)(second->qY - (1 << 8));
      first->qY = (s32)(first->qY - (1 << 8));
      character->qY -= (1 << 8);
      emerald->qY -= (1 << 8);
    }
  }
  if (frame == 1) {
    second->qY = (s32)(second->qY + 0xA00);
    first->qY = (s32)(first->qY + 0xA00);
    character->qY = (s32)(character->qY + 0xA00);
    emerald->qY = (s32)(emerald->qY + 0xA00);
  }
  if (sub_805423C(&scene->fade) && (s16)scene->fade.unk4 == 4) {
    if (scene->faded > 0xAU) {
      TasksDestroyInPriorityRange(0, 0xFFFF);
      gBackgroundsCopyQueueCursor = gBackgroundsCopyQueueIndex;
      gBgSpritesCount = 0;
      gVramGraphicsCopyCursor = gVramGraphicsCopyQueueIndex;
      CreateSpecialStageResults(1);
      return;
    }
    scene->faded = scene->faded + 1;
  }
  if ((0x12C - Div(0x2000, 0x128)) == frame) {
    scene->fade.unk0 = 0;
    scene->fade.unk2 = 1;
    scene->fade.unk4 = 4;
    scene->fade.unk6 = 0;
    scene->fade.unk8 = 0x128;
    scene->fade.unkA = 1;
  }
  scene->frame = (s16)frame;
  character->frame = frame;
}

/** Task_EmeraldSceneRise, 0x0806939C: the character with the Emerald, who moves to the left until off the screen. */
void Task_EmeraldSceneRise(void) {
  struct EmeraldActor *actor = TASK_DATA(gCurTask);
  struct Sprite *s = &actor->s;

  if (actor->frame == 0) {
    s->graphics.anim = gUnknown_08684530[gSelectedCharacter][0];
    s->variant = gUnknown_08684530[gSelectedCharacter][1];
    s->prevVariant = -1;
    actor->qY += (16 << 8);
  }

  actor->qX -= (1 << 8);
  if (actor->qX < -(100 << 8)) {
    actor->qX = -(100 << 8);
  }

  s->x = (actor->qX >> 8);
  s->y = (actor->qY >> 8);
  UpdateSpriteAnimation(s);
  DisplaySprite(s);
}

/** Task_EmeraldSceneFall, 0x080694B4: the first 161 frames: drops the character from frame 140 and then starts the
 *  catch with its music. */
void Task_EmeraldSceneFall(void) {
  struct EmeraldScene *scene = TASK_DATA(gCurTask);
  struct EmeraldActor *character = TASK_DATA(scene->character);
  u32 frame;

  frame = scene->frame + 1;
  sub_805423C(&scene->fade);
  if (frame == 0x8C) {
    scene->character->main = CODE(Task_EmeraldSceneDrop);
  }
  if (frame > 0xA1U) {
    m4aSongNumStart(0x2DU);

    frame = 0;
    scene->frame = 0;
    character->frame = 0;
    scene->character->main = CODE(Task_EmeraldSceneRise);
    gCurTask->main = CODE(Task_EmeraldSceneShow);
    return;
  }
  scene->frame = (s16)frame;
  character->frame = frame;
}

/** Task_EmeraldSceneStill, 0x08069518: the character before the drop, who does nothing. */
void Task_EmeraldSceneStill(void) { }

/** Task_EmeraldSceneDrop, 0x0806951C: the character falling to the middle of the screen. */
void Task_EmeraldSceneDrop(void) {
  struct EmeraldActor *actor = TASK_DATA(gCurTask);
  struct Sprite *s = &actor->s;

  actor->qY += 0x4A0;
  if (actor->qY > (80 << 8)) {
    actor->qY = (80 << 8);
  }
  s->x = (actor->qX >> 8);
  s->y = (actor->qY >> 8);
  UpdateSpriteAnimation(s);
  DisplaySprite(s);
}

/** Task_EmeraldSceneDrift, 0x08069568: whoever moves to the left until off the screen. */
void Task_EmeraldSceneDrift(void) {
  struct EmeraldActor *actor = TASK_DATA(gCurTask);
  struct Sprite *s = &actor->s;

  actor->qX -= (1 << 8);
  if (actor->qX < -(100 << 8)) {
    actor->qX = -(100 << 8);
  }

  s->x = (actor->qX >> 8);
  s->y = (actor->qY >> 8);
  UpdateSpriteAnimation(s);
  DisplaySprite(s);
}

/** Task_EmeraldSceneFlash, 0x08069600: the flash of the Emerald, drawn twice, once turned around, until its animation
 *  ends. */
void Task_EmeraldSceneFlash(void) {
  struct EmeraldActor *actor = TASK_DATA(gCurTask);
  struct Sprite *s = &actor->s;

  s->x = (actor->qX >> 8);
  s->y = (actor->qY >> 8);

  if (UpdateSpriteAnimation(s) == 0) {
    TaskDestroy(gCurTask);
    return;
  }

  s->frameFlags &= ~0x400;
  DisplaySprite(s);
  s->frameFlags |= 0x400;
  DisplaySprite(s);
}
