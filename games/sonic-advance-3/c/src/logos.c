// The makers' logos, over the runners in their meadow: the first of the intro's scenes.
#include "core.h"
#include "stage.h"
#include "task.h"
#include "time.h"

#define SCENE_SEGA 1
#define SCENE_SONIC_TEAM 2

/** A scene of the intro, as its task keeps it. */
struct IntroScene {
  /* 0x000 */ u8 filler0[0x128];
  /* 0x128 */ u16 scene;
  /* 0x12A */ u8 filler12A[0xA];
  /* 0x134 */ s16 unk134;
  /* 0x136 */ s16 unk136;
  /* 0x138 */ s16 unk138;
  /* 0x13A */ s16 unk13A;
  /* 0x13C */ s16 unk13C;
  /* 0x13E */ s16 unk13E;
  /* 0x140 */ s16 unk140;
  /* 0x142 */ s16 unk142;
  /* 0x144 */ s16 unk144;
  /* 0x146 */ s16 unk146;
  /* 0x148 */ s16 unk148;
  /* 0x14A */ s16 unk14A;
  /* 0x14C */ u8 filler14C[0x24];
};

void Task_LogosStart(void);
void TaskDestructor_IntroScene(struct Task *t);

/** CreateLogos, 0x080A1D14: the task of one of the intro's scenes that have the meadow, with the screen black until it
 *  starts. Start leaves the intro once the logos have been seen. */
void CreateLogos(s16 scene) {
  struct IntroScene *intro;

  TIME(0x080A1D14, 0x080A1D2E, 0x080BCB6D);
  intro = TASK_DATA(TaskCreate(CODE(Task_LogosStart), sizeof(struct IntroScene), 0x1000, 0, CODE(TaskDestructor_IntroScene)));
  TIME(0x080A1D30, 0x080A1D44, scene != SCENE_SEGA && scene != SCENE_SONIC_TEAM ? 0x080A1D5D : 0x080A1D47, IW);
  if (scene == SCENE_SEGA || scene == SCENE_SONIC_TEAM) {
    gStageData.unk7 = 0;
    TIME(0x080A1D46, 0x080A1D4A, 0x080A1D61);
  } else {
    gStageData.unk7 = 1;
    TIME(0x080A1D5C, 0x080A1D5E, 0x080A1D61);
  }
  intro->unk134 = -240;
  intro->unk136 = 140;
  intro->unk138 = 0;
  intro->unk13A = 0;
  intro->unk13C = 0;
  intro->unk13E = 0;
  intro->unk140 = 0;
  intro->unk142 = -48;
  intro->unk144 = 16;
  intro->unk146 = 16;
  intro->unk148 = 0;
  intro->unk14A = 0;
  intro->scene = scene;
  gBldRegs.bldCnt = 0xFF;
  gBldRegs.bldAlpha = 0;
  gBldRegs.bldY = 0x10;
  TIME(0x080A1D60, 0x080A1DE2, BACK, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
}
