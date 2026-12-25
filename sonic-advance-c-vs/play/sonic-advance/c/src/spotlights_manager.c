// The manager of Secret Base act 1's two spotlight beams: the screen dark outside their windows, and how they fade and
// go once the player is past them.
#include "core.h"
#include "spotlight.h"
#include "secret_base.h"
#include "stage.h"
#include "stage_init.h"
#include "task.h"

// how far along the act its two beams shine: they fade from the first, and are gone past the second
#define SPOTLIGHTS_FADE_X 1368
#define SPOTLIGHTS_GONE_X 1488

/** What the manager keeps: its beams' tasks, and how dark the screen outside them is, with 8 bits of fraction. */
struct SpotlightsManager {
  /* 0x00 */ struct Task *beamA;
  /* 0x04 */ struct Task *beamB;
  /* 0x08 */ s16 qBlend;
};

void Task_801796C(void);
void Task_SpotlightsManagerMain(void);
void TaskDestructor_SpotlightsManager(struct Task *t);

/** CreateSpotlightsManager, 0x080177B4: Secret Base act 1's two beams and the dark around them, unless the player
 *  starts past where they fade, from a checkpoint. It says whether it made them. */
bool32 CreateSpotlightsManager(void) {
  if (gStagePlayer.spawnX > SPOTLIGHTS_FADE_X) {
    return FALSE;
  } else {
    struct Task *t = TaskCreate(CODE(Task_SpotlightsManagerMain), sizeof(struct SpotlightsManager), 0x2000, 0,
                                CODE(TaskDestructor_SpotlightsManager));
    struct SpotlightsManager *manager = TASK_DATA(t);
    struct SpotlightBeam *beam;

    manager->qBlend = 0x1000;

    manager->beamA = CreateSpotlightBeamTask();
    beam = TASK_DATA(manager->beamA);
    beam->unk6 = 60;
    beam->unk8 = 200;
    beam->unk0 = 0;
    beam->unk2 = 0x40;
    beam->unk4 = 0x800;
    beam->bg = 2;
    beam->unkB = 0x20;

    manager->beamB = CreateSpotlightBeamTask();
    beam = TASK_DATA(manager->beamB);
    beam->unk6 = 200;
    beam->unk8 = 240;
    beam->unk0 = 0;
    beam->unk2 = 8;
    beam->unk4 = 0x400;
    beam->bg = 3;
    beam->unkB = 0x10;

    // darken everything but the backdrop where the windows don't light it
    gBldRegs.bldCnt = 0x3FDF;
    gBldRegs.bldY = manager->qBlend >> 8;
  }
  return TRUE;
}

/** 0x08017874, Task_SpotlightsManagerMain: the two windows on, lit inside and dark outside, the dark coming in by a
 *  quarter a frame to half, until the player passes the beams, when they fade, or dies or the stage ends them, when
 *  they go at once. */
void Task_SpotlightsManagerMain(void) {
  struct SpotlightsManager *manager = TASK_DATA(gCurTask);

  gDispCnt |= 0x6000;
  gWinRegs[4] = 0x1F1F;
  gWinRegs[5] = 0x3F;

  manager->qBlend -= 64;
  if (manager->qBlend < 0x800) manager->qBlend = 0x800;
  gBldRegs.bldY = manager->qBlend >> 8;

  if ((gStagePlayer.x >> 8) > SPOTLIGHTS_FADE_X) {
    gCurTask->main = CODE(Task_801796C);
  } else if ((gStagePlayer.moveState & 0x80) || gDestroySpotlights) {
    TaskDestroy(manager->beamA);
    TaskDestroy(manager->beamB);
    TaskDestroy(gCurTask);
  }
}

/** 0x08017920, Task_801796C: the dark faded out by a quarter a frame, and the beams and the manager gone once it's
 *  out, or once the player is further on, dies, or the stage ends them. */
void Task_801796C(void) {
  struct SpotlightsManager *manager = TASK_DATA(gCurTask);

  manager->qBlend -= 64;
  if (manager->qBlend < 0) {
    TaskDestroy(manager->beamA);
    TaskDestroy(manager->beamB);
    TaskDestroy(gCurTask);
    return;
  }

  if ((gStagePlayer.x >> 8) > SPOTLIGHTS_GONE_X || (gStagePlayer.moveState & 0x80) || gDestroySpotlights) {
    TaskDestroy(manager->beamA);
    TaskDestroy(manager->beamB);
    TaskDestroy(gCurTask);
    return;
  }

  gBldRegs.bldY = manager->qBlend >> 8;
}

/** 0x080179A8, TaskDestructor_SpotlightsManager: the windows off, no blend, the windows' edges back to nothing, and no
 *  lines copied at each H-blank. */
void TaskDestructor_SpotlightsManager(struct Task *t) {
  gDispCnt &= ~0x6000;
  gBldRegs.bldCnt = 0;
  gBldRegs.bldY = 0;
  gWinRegs[0] = 0;
  gWinRegs[2] = 0;
  gWinRegs[1] = 0;
  gWinRegs[3] = 0;
  gFlags &= ~FLAGS_EXECUTE_HBLANK_COPY;
}
