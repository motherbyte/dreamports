// What follows Egg X's defeat when the Moon Zone stays closed: the ship blows up as the player runs off, the screen
// fades to white, and the act's results come up before the normal ending.
#include "egg_x_clear.h"
#include "console.h"
#include "core.h"
#include "egg_x.h"
#include "stage.h"
#include "stage_init.h"
#include "task.h"

extern const struct Collision *const gUnknown_084A6DA4[];

u16 CreateStageResults(u16 rings, u32 courseTime);

// the game's next random number
#define RANDOM() (gPseudoRandom = gPseudoRandom * 0x196225 + 0x3C6EF35F)

struct EggXNormalClear {
  /* 0x00 */ u16 interval; // frames between two explosions behind the player, fewer each time
  /* 0x02 */ u16 sinceLast;
  /* 0x04 */ u16 frame;
  /* 0x06 */ u16 timer;
  /* 0x08 */ u8 state;
  /* 0x0A */ u16 unkA[3];
};

/** Task_EggXNormalClear, 0x080388EC: blows Egg X's ship up around the player, who runs off to the right, fades the screen to white and brings up the results. */
void Task_EggXNormalClear(void) {
  struct EggXNormalClear *clear = TASK_DATA(gCurTask);

  if ((++clear->frame & 3) == 0) {
    // how far along the screen it goes, in the register the original's compiler kept it in
#ifdef MATCHING
    register s16 x asm("r10");
#else
    s16 x;
#endif
    s16 y;
    u16 onScreen = (s32)RANDOM() % 240 + gStageCamera.x;
    x = (u16)onScreen;
    y = (s32)RANDOM() % 160 + gStageCamera.y;
    EggXSpawnDebris(x, y);
  }

  if (++clear->sinceLast >= clear->interval) {
    s16 x, y;
    clear->sinceLast = 0;
    clear->interval -= 2;
    if (clear->interval < 4) clear->interval = 4;
    x = (gStagePlayer.x >> 8) - 48;
    y = gStagePlayer.y >> 8;
    EggXSpawnDebris(x, y);
  }

  switch (clear->state) {
    case 0:
      if (clear->timer != 0) {
        clear->timer--;
      } else if (!(gStagePlayer.moveState & 2)) {
        gStagePlayer.unk38 = 0x10;
        gRefCollision = gUnknown_084A6DA4[gCurrentLevel];
        gStageCamera.maxX = gRefCollision->pxWidth;
        clear->state++;
      }
      break;
    case 1:
      if (gStagePlayer.x > 0xBFFFF) {
        gWinRegs[4] = 0x3F3F;
        gWinRegs[0] = 240;
        gWinRegs[2] = 160;
        gBldRegs.bldCnt = 0xBF;
        gBldRegs.bldY = 0;
        gDispCnt |= 0x2000;
        gDispCnt &= ~0x4000;
        clear->timer = 0;
        clear->state++;
      }
      break;
    case 2:
      if (++clear->timer > 128) {
        gStagePlayer.unk38 = 0;
        gStagePlayer.speedAirX = 0;
        gStagePlayer.speedAirY = 0;
        gStagePlayer.speedGroundX = 0;
        gStagePlayer.moveState |= 0x100000;
        TasksDestroyInPriorityRange(0x2000, 0x2FFF);
        CreateStageResults(gUnknown_03004FEC, gUnknown_03005034);
        TaskDestroy(gCurTask);
        gBldRegs.bldCnt &= ~0x10;
      } else {
        gBldRegs.bldY = clear->timer >> 3;
        gStageCamera.unkC = -(clear->timer >> 1);
      }
      break;
  }
}

/** CreateEggXNormalClear, 0x0803A564: starts the ship's last explosions, with the player let go two seconds on. */
void CreateEggXNormalClear(void) {
  struct Task *t = TaskCreate(CODE(Task_EggXNormalClear), sizeof(struct EggXNormalClear), 0x1FFF, 0, NULL);
  struct EggXNormalClear *clear = TASK_DATA(t);

  clear->interval = 32;
  clear->sinceLast = 0;
  clear->frame = 0;
  clear->timer = 120;
  clear->state = 0;
}
