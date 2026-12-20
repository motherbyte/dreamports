// Special stage core: stage setup, checkpoint/goal flow, tunnel background animation, and small shared helpers.
#include "special_stage.h"
#include "malloc.h"

struct MP2KPlayerState;
extern struct MP2KPlayerState gUnknown_02002580;
extern struct MP2KPlayerState gUnknown_020025C0;
extern const u8 gUnknown_087B66AC;

void MPlayStart(struct MP2KPlayerState *mplayInfo, const void *songHeader);
void m4aMPlayImmInit(struct MP2KPlayerState *mplayInfo);
void m4aMPlayVolumeControl(struct MP2KPlayerState *mplayInfo, u16 trackBits, u16 volume);
void m4aMPlayPanpotControl(struct MP2KPlayerState *mplayInfo, u16 trackBits, s8 pan);

extern const u8 gUnknown_08480034[];
extern const u16 gUnknown_08480040[][2];
extern const struct Background gUnknown_0847FEF4;
extern const struct Background gUnknown_0847FF34;
extern const struct Background gUnknown_0847FF74;
extern const struct Background gUnknown_0847FFB4;
extern const struct Background gUnknown_0847FFF4;

void CreateSpStageRings(void);
void CreateSpecialStageTitleCard(s32 isStart);
void CreateSpStageMessage(u8 kind);
void Task_SpStageGoalWait(void);
void CreateSpecialStageResults(s32 cleared);
void CreateSpecialStageEmeraldScene(void);
void Task_SpStageSpawner(void);
void CreateSpecialStagePauseMenu(void);

struct SpSpawnerData {
  /* 0x00 */ u16 unk0;
  /* 0x02 */ u16 unk2;
  /* 0x04 */ u16 unk4;
  /* 0x06 */ u8 unk6;
  /* 0x07 */ u8 unk7;
};

/** CreateSpecialStage, 0x080298D8: initializes special stage counters, ring targets, controls, and spawns the control,
 *  player, spawner, tunnel, ring, and title card tasks. */
void CreateSpecialStage(void) {
  StageInitCounters();
  gUnknown_03005730 = 0;
  gUnknown_0300507C = 0;
  gUnknown_03005078 = 0;

  gUnknown_03005028 = gUnknown_08480040[gUnknown_08480034[gCurrentLevel]][0];
  gUnknown_03005070 = gUnknown_08480040[gUnknown_08480034[gCurrentLevel]][1];
  gUnknown_03005154 = gUnknown_03005028;

  gStagePlayer.itemEffect &= ~4;
  StageSetTimeLimit(gLoadedSaveGame.timeLimitDisabled);

  SpStageCreateControlTasks();
  SpStageCreatePlayer();
  SpStageCreateSpawner();
  CreateSpStageTunnel();
  CreateSpStageRings();
  CreateSpecialStageTitleCard(1);
}

/** Task_SpStageWatch, 0x08029980: watches for checkpoint or goal arrival, holds the player still for 420 frames, and
 *  shows the "not enough rings" message if short of the target. */
void Task_SpStageWatch(void) {
  struct SpStagePlayer *p = &gUnknown_03005690;
  struct SpStageCheckpoint *cp = &gUnknown_030055E0;

  if (cp->kind == 2) {
    cp->timer = 0x1A4;
    p->flags |= 1;
    p->end = 0x40;
    gCurTask->main = CODE(Task_SpStageCheckpointWait);
    if (gUnknown_03005028 > gUnknown_03005078) {
      CreateSpStageMessage(2);
    }
  }

  if (cp->kind == 1) {
    cp->timer = 0x1A4;
    p->flags |= 1;
    p->end = 0x80;
    gCurTask->main = CODE(Task_SpStageGoalWait);
    if (gUnknown_03005070 > gUnknown_03005078) {
      CreateSpStageMessage(2);
    }
  }
}

/** Task_SpStageCheckpointWait, 0x08029A20: counts down the 420-frame checkpoint pause, then either resumes play or
 *  fades out if short of the checkpoint ring target. */
void Task_SpStageCheckpointWait(void) {
  struct SpStagePlayer *p = &gUnknown_03005690;
  struct SpStageCheckpoint *cp = &gUnknown_030055E0;

  if (--cp->timer <= 0) {
    if (gUnknown_03005028 <= gUnknown_03005078) {
      cp->kind = 0;
      p->flags &= ~1;
      SpStageClearSharedAnims();
      gCurTask->main = CODE(Task_SpStageWatch);
    } else {
      gStageFlags |= 0x20;
      gCurTask->main = CODE(Task_SpStageFadeOut);
    }
  }
}

/** Task_SpStageFadeOut, 0x08029A94: fades the screen to white over 64 frames, then clears all tasks and transitions to
 *  the emerald scene or special stage results. */
void Task_SpStageFadeOut(void) {
  struct SpStageCheckpoint *cp = &gUnknown_030055E0;

  cp->blend += 0x40;
  gBldRegs.bldCnt = 0x3F9F;
  gBldRegs.bldAlpha = 0;
  gBldRegs.bldY = cp->blend >> 8;

  if (cp->blend > 0xFFF) {
    gBldRegs.bldAlpha = 0x10;
    TasksDestroyInPriorityRange(0, 0xFFFF);
    gBackgroundsCopyQueueCursor = gBackgroundsCopyQueueIndex;
    gBgSpritesCount = 0;
    gVramGraphicsCopyCursor = gVramGraphicsCopyQueueIndex;
    gBldRegs.bldCnt |= 0x3F1F;

    if (cp->kind == 2) {
      CreateSpecialStageResults(0);
    } else if (gUnknown_03005154 <= gUnknown_03005078) {
      CreateSpecialStageEmeraldScene();
    } else {
      CreateSpecialStageResults(0);
    }
  }
}

/** CreateSpStageTunnel, 0x08029B44: sets up the special stage display layers, copies and draws the four tunnel quarters
 *  and sky background, starts the tunnel scroll task, and spawns the two palette animation tasks. */
void CreateSpStageTunnel(void) {
  struct SpStageBg *bg = &gUnknown_03005780;

  gDispCnt = 0x1C40;
  gBgCntRegs[1] = 0x201;
  gBgCntRegs[2] = 0x5806;
  gBgCntRegs[3] = 0x1C0B;

  bg->baseX = 136;
  bg->baseY = 32;
  bg->unkE = 0;
  bg->x = 0;
  bg->unk10 = 0;
  bg->y = 0;
  bg->unk8 = 0;
  bg->unkC = 0;

  gBgScrollRegs[3][0] = (bg->baseX - bg->x) / 8;
  gBgScrollRegs[3][1] = (bg->baseY + bg->y) / 8;
  gBgScrollRegs[2][0] = 136;
  gBgScrollRegs[2][1] = 32;

  gUnknown_03005630 = gUnknown_0847FF34;
  gUnknown_030055A0 = gUnknown_0847FF74;
  gUnknown_03005740 = gUnknown_0847FFB4;
  gUnknown_03005800 = gUnknown_0847FFF4;
  gUnknown_030057A0 = gUnknown_0847FEF4;

  DrawBackground(&gUnknown_03005630);
  DrawBackground(&gUnknown_030055A0);
  DrawBackground(&gUnknown_03005740);
  DrawBackground(&gUnknown_03005800);
  DrawBackground(&gUnknown_030057A0);

  TaskCreate(CODE(Task_SpStageTunnelStart), 0, 0x1200, 0, NULL);

  sub_800CF04(0x2000, gUnknown_08480034[gCurrentLevel] + 832, 0, NULL);
  sub_800CF04(0x2000, gUnknown_08480034[gCurrentLevel] + 832, 1, NULL);
}

/** Task_SpStageTunnel, 0x08029CAC: shifts the tunnel and background opposite the player's position and advances the
 *  tunnel's 16-frame animation by the player's forward speed. */
void Task_SpStageTunnel(void) {
  struct SpStageBg *bg = &gUnknown_03005780;
  struct Background *q0 = &gUnknown_03005630;
  struct Background *q1 = &gUnknown_030055A0;
  struct Background *q2 = &gUnknown_03005740;
  struct Background *q3 = &gUnknown_03005800;
  struct SpStagePlayer *p = &gUnknown_03005690;

  bg->x = (-((p->x / 134) * 32)) >> 8;
  bg->y = (-((p->y / 94) * 32)) >> 8;

  if (bg->y < -32) bg->y = -32;
  if (bg->y > 32) bg->y = 32;
  if (bg->x < -32) bg->x = -32;
  if (bg->x > 32) bg->x = 32;

  gBgScrollRegs[3][0] = (bg->baseX - bg->x) / 8;
  gBgScrollRegs[3][1] = (bg->baseY + bg->y) / 8;
  gBgScrollRegs[2][0] = bg->baseX - bg->x;
  gBgScrollRegs[2][1] = bg->baseY + bg->y;

  bg->frame = ((p->speed >> 9) + (u8)bg->frame) & 63;

  q0->tilemapId = (bg->frame / 4) + 55;
  q1->tilemapId = (bg->frame / 4) + 55;
  q2->tilemapId = (bg->frame / 4) + 55;
  q3->tilemapId = (bg->frame / 4) + 55;

  q0->flags &= ~8;

  DrawBackground(q0);
  DrawBackground(q1);
  DrawBackground(q2);
  DrawBackground(q3);
}

/** SpStageCreateControlTasks, 0x0802D128: creates the special stage music/timer task and the pause-button watcher. */
void SpStageCreateControlTasks(void) {
  TaskCreate(CODE(Task_SpStageStartMusic), 0, 0x1000, 0, NULL);
  TaskCreate(CODE(Task_SpStagePauseCheck), 0, 0x1000, 0, NULL);
}

/** SpStageCreatePlayer, 0x0802D160: initializes the special stage player state and sprite for the selected character
 *  and creates the player task. */
void SpStageCreatePlayer(void) {
  s16 character = gSelectedCharacter;
  struct Task *t;

  SpStagePlayerInitState(character);
  SpStagePlayerInitSprite(character);
  t = TaskCreate(CODE(Task_SpStagePlayerFly), 1, 0x1100, 0, NULL);
  *(u8 *)TASK_DATA(t) = character;
}

/** SpStageCreateSpawner, 0x0802D1A8: creates the special stage object spawner task with zeroed cursors. */
void SpStageCreateSpawner(void) {
  struct Task *t = TaskCreate(CODE(Task_SpStageSpawner), sizeof(struct SpSpawnerData), 0x1400, 0, NULL);
  struct SpSpawnerData *d = TASK_DATA(t);
  d->unk2 = 0;
  d->unk4 = 0;
  d->unk6 = 0;
}

/** Task_SpStageStartMusic, 0x0802D1DC: resets the checkpoint timer to 240 frames, switches to the start hold task, and
 *  starts the special stage BGM. */
void Task_SpStageStartMusic(void) {
  struct SpStageCheckpoint *cp = &gUnknown_030055E0;
  cp->kind = 0;
  cp->timer = 240;
  cp->blend = 0;
  gCurTask->main = CODE(Task_SpStageHolding);
  m4aSongNumStart(42);
}

/** Task_SpStageHolding, 0x0802D208: counts down the 240-frame title card hold, then releases the player and switches to
 *  the checkpoint/goal watcher. */
void Task_SpStageHolding(void) {
  struct SpStagePlayer *p = &gUnknown_03005690;
  struct SpStageCheckpoint *cp = &gUnknown_030055E0;

  if (--cp->timer <= 0) {
    gCurTask->main = CODE(Task_SpStageWatch);
    p->flags &= ~1;
    SpStageClearSharedAnims();
  }
}

/** Task_SpStageTunnelStart, 0x0802D28C: clears blend registers, initializes tunnel frame state, runs one tunnel update,
 *  and switches to Task_SpStageTunnel. */
void Task_SpStageTunnelStart(void) {
  struct SpStageBg *bg = &gUnknown_03005780;
  gBldRegs.bldCnt = 0;
  gBldRegs.bldY = 0;
  bg->frame = 0;
  bg->unk13 = 8;
  Task_SpStageTunnel();
  gCurTask->main = CODE(Task_SpStageTunnel);
}

/** SpStageClearSharedAnims, 0x0802D530: clears the 16-entry shared sprite animation cache. */
void SpStageClearSharedAnims(void) {
  s32 i;
  for (i = 0; i < 16; i++) {
    gUnknown_030056F0[i][0] = 0;
    gUnknown_030056F0[i][1] = 0;
  }
}

/** SpStageAllocDepthMatrix, 0x0802D55C: finds or allocates an OAM affine matrix slot (1..16, or 17 if full) for a
 *  given object depth. */
u8 SpStageAllocDepthMatrix(s16 depth) {
  u8 i;

  for (i = 0; i < 16; i++) {
    if (gUnknown_03005670[i] == 0x7FFF) {
      gUnknown_03005670[i] = depth;
      break;
    }
    if (gUnknown_03005670[i] == depth) {
      break;
    }
  }
  i++;
  return i;
}

/** SpStagePlayRingSound, 0x0802D5BC: plays the special stage ring collection sound panned left on odd counts and right
 *  on even counts. */
void SpStagePlayRingSound(void) {
  if (gUnknown_03005078 & 1) {
    MPlayStart(&gUnknown_020025C0, &gUnknown_087B66AC);
    m4aMPlayImmInit(&gUnknown_020025C0);
    m4aMPlayVolumeControl(&gUnknown_020025C0, 0xFFFF, 128);
    m4aMPlayPanpotControl(&gUnknown_020025C0, 0xFFFF, -64);
  } else {
    MPlayStart(&gUnknown_02002580, &gUnknown_087B66AC);
    m4aMPlayImmInit(&gUnknown_02002580);
    m4aMPlayVolumeControl(&gUnknown_02002580, 0xFFFF, 128);
    m4aMPlayPanpotControl(&gUnknown_02002580, 0xFFFF, 64);
  }
}

/** Task_SpStageDestroySelf, 0x0802D63C: destroys the current special stage helper task. */
void Task_SpStageDestroySelf(void) {
  TaskDestroy(gCurTask);
}

/** Task_SpStagePauseCheck, 0x0802D650: opens the special stage pause menu when Start is pressed outside endings and
 *  demos. */
void Task_SpStagePauseCheck(void) {
  if (!(gStageFlags & 0x20) && (gPressedKeys & 8) && !(gStageFlags & 0x40)) {
    CreateSpecialStagePauseMenu();
  }
}
