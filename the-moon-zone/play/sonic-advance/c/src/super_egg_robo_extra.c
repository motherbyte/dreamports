// The Moon Zone's Super Egg Robo main body state machine, foot/torso ground collision, defeat debris, physics helpers,
// and boss part task helpers.
#include "core.h"
#include "sprite.h"
#include "stage_init.h"
#include "task.h"
#include "super_egg_robo_extra.h"

void VramFree(void *addr);
s32 Mod(s32 num, s32 denom);
s32 sa2__sub_801F100(s32 y, s32 x, s32 layer, s32 step, s32 (*func)(s32, s32, s32));
s32 sa2__sub_801EC3C(s32 y, s32 x, s32 layer);
struct Task *CreateBrakingDustEffect(s32 x, s32 y);
struct Task *sub_8017540(s32 qX, s32 qY);
void InitBossSpriteBase(void *part, void *param0);
void CreateTrueEnding(void);
void CreateMoonZoneRing(s32 qX, s32 qY);

extern u32 gUnknown_03005120;
extern const s16 gSineTable[];

struct MoonBossPart {
  /* 0x00 */ u8 unk0[0x18];
  /* 0x18 */ struct Sprite s;
  /* 0x48 */ u8 unk48[8];
  /* 0x50 */ s32 qX;
  /* 0x54 */ s32 qY;
  /* 0x58 */ s16 speedX;
  /* 0x5A */ s16 speedY;
  /* 0x5C */ u8 unk5C[4];
};

struct SuperEggRoboLimb {
  /* 0x00 */ u8 unk0[2];
  /* 0x02 */ u8 unk2;
  /* 0x03 */ u8 unk3;
  /* 0x04 */ u32 unk4;
  /* 0x08 */ u8 unk8[0x48];
  /* 0x50 */ s32 qX;
  /* 0x54 */ s32 qY;
  /* 0x58 */ u8 unk58[0x18];
  /* 0x70 */ u16 angle;
};

struct SuperEggRoboParts {
  /* 0x00 */ void *unk0;
  /* 0x04 */ struct SuperEggRoboLimb *parts[18];
};

extern struct SuperEggRoboParts gUnknown_030061F0;

struct SuperEggRobo {
  /* 0x00 */ u8 unk0[0x44];
  /* 0x44 */ s32 qX;
  /* 0x48 */ s32 qY;
  /* 0x4C */ s16 speedX;
  /* 0x4E */ s16 speedY;
  /* 0x50 */ s16 accelX;
  /* 0x52 */ s16 accelY;
  /* 0x54 */ s16 timer;
  /* 0x56 */ s16 unk56;
  /* 0x58 */ u32 flags;
  /* 0x5C */ u32 unk5C;
  /* 0x60 */ s32 baseX;
  /* 0x64 */ s32 baseY;
  /* 0x68 */ s8 unk68;
  /* 0x69 */ s8 fadeStarted;
  /* 0x6A */ u16 unk6A;
  /* 0x6C */ s16 ringTimer;
  /* 0x6E */ s8 state;
  /* 0x6F */ s8 nextState;
};

struct SuperEggRoboNuts {
  /* 0x00 */ u8 unk0[0x10];
  /* 0x10 */ u32 frameFlags;
  /* 0x14 */ u8 unk14[6];
  /* 0x1A */ u16 oamFlags;
};

struct SuperEggRoboDust {
  /* 0x00 */ u8 unk0[4];
  /* 0x04 */ s16 moveX;
};

/** MoonBoss_CreatePartTask, 0x0804CEA8: spawns a Moon Zone boss part task at one priority below the current task and
 *  initializes it through InitBossSpriteBase. */
struct Task *MoonBoss_CreatePartTask(void *param0, TaskMain main, TaskDestructor dtor) {
  struct Task *t = TaskCreate(main, sizeof(struct MoonBossPart), gCurTask->priority + 1, 0, dtor);
  InitBossSpriteBase(TASK_DATA(t), param0);
  return t;
}

/** TaskDestructor_MoonBossPart, 0x0804CF54: frees the sprite tiles of a Moon Zone boss part task. */
void TaskDestructor_MoonBossPart(struct Task *t) {
  struct Sprite *s = &((struct MoonBossPart *)TASK_DATA(t))->s;
  VramFree(s->graphics.dest);
}

/** MoonBoss_ApplyPartVelocity, 0x0804CF6C: integrates a Moon Zone boss part's velocity into its fixed-point
 *  position. */
void MoonBoss_ApplyPartVelocity(struct MoonBossPart *part) {
  part->qX += part->speedX;
  part->qY += part->speedY;
}

/** Task_SuperEggRoboMain, 0x0804FE20: updates Super Egg Robo's movement, ground check, attack state machine, ring
 *  drops, defeat fade to white, and transition into the true ending. */
void Task_SuperEggRoboMain(void) {
  struct SuperEggRobo *boss = TASK_DATA(gCurTask);

  if (!(boss->flags & 0x400000)) {
    if (boss->flags & 2) {
      SuperEggRobo_IntegrateMotion(boss);
      SuperEggRobo_ApplyGravity(boss);
      SuperEggRobo_UpdateAirborne(boss);
    } else {
      SuperEggRobo_UpdateGrounded(boss);
      SuperEggRobo_IntegrateMotion(boss);
    }
  }

  switch (boss->state) {
    case 2:
      if (!(boss->flags & 2)) {
        boss->nextState++;
      }
      break;
    case 3:
      if (boss->timer++ > 59) {
        boss->nextState++;
      }
      break;
    case 9:
      if (boss->timer++ > 299) {
        boss->unk56 = 0;
        boss->nextState++;
      }
      break;
    case 4:
    case 5:
    case 6:
    case 7:
    case 8:
    case 10:
    case 11:
      if (boss->unk5C != 0) {
        boss->nextState++;
      }
      break;
    case 12:
      if (boss->unk5C != 0) {
        boss->unk56++;
        if (boss->unk56 <= 3) {
          boss->nextState = 11;
        } else {
          boss->nextState = 3;
        }
      }
      break;
    case 0:
      if (boss->qX <= 0x19FFF) {
        boss->qY = -0x8000;
        boss->speedY = 0;
        boss->speedX = 0x400;
      } else {
        boss->accelX = -16;
        boss->nextState = 1;
      }
      break;
    case 1:
      if (boss->qX <= 0x19FFF) {
        boss->accelX = 0;
        boss->speedX = 0;
        boss->qX = 0x1A000;
        boss->nextState = 2;
      } else {
        boss->speedX = (boss->speedX < -0x200) ? -0x200 : boss->speedX;
      }
      break;
    case 13:
      if (boss->unk5C != 0) {
        boss->nextState = 14;
      }
      break;
    case 14:
      if (!(boss->flags & 2)) {
        boss->accelX = -16;
        if (boss->speedX < -0x600) {
          boss->speedX = -0x600;
          boss->accelX = 0;
        }
        if (boss->qX <= -0x7800) {
          boss->speedX = 0;
        }
      }
      break;
    default:
      boss->speedX = 0;
      boss->accelX = 0;
      break;
  }

  if (boss->flags & 0x80) {
    s32 bldY = boss->timer - 120;
    if (bldY < 0) bldY = 0;
    bldY >>= 2;
    if (bldY > 16) bldY = 16;

    if (boss->fadeStarted == 0) {
      gDispCnt &= 0x7FFF;
      gWinRegs[5] = 0x3F3F;
      gBldRegs.bldCnt = 0xBF;
      gBldRegs.bldY = bldY;
    }

    if (bldY == 16) {
      TasksDestroyInPriorityRange(0, 0xFFFF);
      gBackgroundsCopyQueueCursor = gBackgroundsCopyQueueIndex;
      gBgSpritesCount = 0;
      gVramGraphicsCopyCursor = gVramGraphicsCopyQueueIndex;
      CreateTrueEnding();
      return;
    }

    SuperEggRobo_SpawnDefeatDebris(boss);
    boss->timer++;
    if (boss->timer < 0) {
      boss->timer--;
    }
  } else if (boss->state > 1) {
    boss->ringTimer--;
    if (boss->ringTimer <= 0) {
      boss->ringTimer = 240;
      CreateMoonZoneRing((boss->baseX << 8) + boss->qX - 0x1500, (boss->baseY << 8) + boss->qY - 0xA00);
    }
  }

  if (boss->state != boss->nextState) {
    s32 i;
    for (i = 0; i < 18; i++) {
      struct SuperEggRoboLimb *part = gUnknown_030061F0.parts[i];
      part->unk2 = 0;
      part->unk4 = 0;
    }
    boss->unk5C = 0;
    boss->timer = 0;
    boss->state = boss->nextState;
  }
}

#define SIN_Q8(a) ((s32)(gSineTable[(a) >> 6] >> 6))
#define COS_Q8(a) ((s32)(gSineTable[((a) >> 6) + 256] >> 6))

/** SuperEggRobo_CheckGround, 0x08050160: checks ground clearance under Super Egg Robo's two feet and torso, spawning
 *  braking dust puffs when either foot scrapes the ground, and returns the minimum clearance in pixels. */
s32 SuperEggRobo_CheckGround(struct SuperEggRobo *boss) {
  s32 minFoot1, minFoot2, resTorso;

  {
    struct SuperEggRoboLimb *limb = gUnknown_030061F0.parts[14];
    u16 angle1 = limb->angle;
    u16 angle2 = gUnknown_030061F0.parts[13]->angle;
    s32 x = limb->qX >> 8;
    s32 y1, y2, res1, res2;

    x += gUnknown_03005120 << 3;
    if (x - 72 > 0xA7F) {
      x -= 72;
      x = Mod(x, 2688) + 72;
    }

    {
      s32 baseY = limb->qY >> 8;
      s32 dy = ((-SIN_Q8(angle1) * 0x1000 + COS_Q8(angle1) * 0x900) >> 16) + 6;
      y1 = baseY + dy;
    }
    res1 = sa2__sub_801F100(y1, x + 16, 1, 8, CODE(sa2__sub_801EC3C));

    {
      s32 baseY = limb->qY >> 8;
      s32 dy = ((SIN_Q8(angle2) * 0x1500 + COS_Q8(angle2) * 0x800) >> 16) + 6;
      y2 = baseY + dy;
    }
    res2 = sa2__sub_801F100(y2, x + 21, 1, 8, CODE(sa2__sub_801EC3C));

    minFoot1 = res2;
    if (minFoot1 > res1) minFoot1 = res1;

    if (minFoot1 <= 0 && boss->state != 1 && (gUnknown_03005120 & 1) != 0) {
      gPseudoRandom = gPseudoRandom * 0x196225 + 0x3C6EF35F;
      if ((gPseudoRandom & 0x30000) == 0) {
        s32 dustX = limb->qX >> 8;
        struct Task *t = CreateBrakingDustEffect(dustX, ((y2 >= y1) ? y2 : y1) - 2);
        ((struct SuperEggRoboDust *)TASK_DATA(t))->moveX = -4;
      }
    }
  }

  {
    struct SuperEggRoboLimb *limb = gUnknown_030061F0.parts[17];
    u16 angle1 = limb->angle;
    u16 angle2 = gUnknown_030061F0.parts[16]->angle;
    s32 x = limb->qX >> 8;
    s32 y1, y2, res1, res2;

    x += gUnknown_03005120 << 3;
    if (x - 72 > 0xA7F) {
      x -= 72;
      x = Mod(x, 2688) + 72;
    }

    {
      s32 baseY = limb->qY >> 8;
      s32 dy = ((-SIN_Q8(angle1) * 0x1000 + COS_Q8(angle1) * 0x900) >> 16) + 6;
      y1 = baseY + dy;
    }
    res1 = sa2__sub_801F100(y1, x + 16, 1, 8, CODE(sa2__sub_801EC3C));

    {
      s32 baseY = limb->qY >> 8;
      s32 dy = ((SIN_Q8(angle2) * 0x1500 + COS_Q8(angle2) * 0x800) >> 16) + 6;
      y2 = baseY + dy;
    }
    res2 = sa2__sub_801F100(y2, x + 21, 1, 8, CODE(sa2__sub_801EC3C));

    minFoot2 = res2;
    if (minFoot2 > res1) minFoot2 = res1;

    if (minFoot2 <= 0 && boss->state != 1 && (gUnknown_03005120 & 1) == 0) {
      gPseudoRandom = gPseudoRandom * 0x196225 + 0x3C6EF35F;
      if ((gPseudoRandom & 0x30000) == 0) {
        s32 dustX = limb->qX >> 8;
        struct Task *t = CreateBrakingDustEffect(dustX, ((y2 >= y1) ? y2 : y1) - 2);
        ((struct SuperEggRoboDust *)TASK_DATA(t))->moveX = -4;
      }
    }
  }

  {
    struct SuperEggRoboLimb *limb = gUnknown_030061F0.parts[0];
    u16 angle1 = limb->angle;
    s32 cosVal = COS_Q8(angle1);
    s32 sinVal = SIN_Q8(angle1);
    s32 y1 = (limb->qY >> 8) + (((sinVal * 0x1B00) - (cosVal * 0x1600)) >> 16);
    s32 x = (limb->qX >> 8) + (((cosVal * 0x1B00) + (sinVal * 0x1600)) >> 16) + (gUnknown_03005120 << 3);

    if (x - 72 > 0xA7F) {
      x -= 72;
      x = Mod(x, 2688) + 72;
    }

    resTorso = sa2__sub_801F100(y1, x, 1, 8, CODE(sa2__sub_801EC3C));
  }

  {
    s32 minFeet = minFoot2;
    if (minFeet > minFoot1) minFeet = minFoot1;
    if (resTorso > minFeet) resTorso = minFeet;
    return resTorso;
  }
}

/** SuperEggRobo_SpawnDefeatDebris, 0x08052084: periodically spawns a random nut/bolt explosion particle around Super
 *  Egg Robo during defeat (every 16 frames, or every 8 frames in state 14). */
bool32 SuperEggRobo_SpawnDefeatDebris(struct SuperEggRobo *boss) {
  bool32 spawned = FALSE;
  u32 t = gUnknown_03005120;

  if ((t & 0xF) == 0 || (boss->state == 14 && (t & 7) == 0)) {
    s32 offX, offY;
    struct Task *task;
    struct SuperEggRoboNuts *nuts;

    gPseudoRandom = gPseudoRandom * 0x196225 + 0x3C6EF35F;
    offX = ((gPseudoRandom << 10) >> 18) - 0x2000;
    gPseudoRandom = gPseudoRandom * 0x196225 + 0x3C6EF35F;
    offY = ((gPseudoRandom << 9) >> 17) - 0x4000;
    task = sub_8017540(boss->qX + (boss->baseX << 8) + offX, boss->qY + (boss->baseY << 8) + offY);
    nuts = TASK_DATA(task);
    nuts->frameFlags = 0x1000;
    nuts->oamFlags = 0x380;
    spawned = TRUE;
  }

  return spawned;
}

/** SuperEggRobo_UpdateGrounded, 0x080523A0: checks Super Egg Robo's ground clearance while grounded, snapping speedY
 *  to the ground if within 3 pixels or marking it airborne. */
void SuperEggRobo_UpdateGrounded(struct SuperEggRobo *boss) {
  s32 dist = SuperEggRobo_CheckGround(boss);
  if (dist <= 3) {
    boss->speedY = dist << 8;
  } else {
    boss->flags |= 2;
  }
}

/** SuperEggRobo_UpdateAirborne, 0x080523C4: checks Super Egg Robo's ground clearance while airborne, landing it and
 *  clearing its vertical velocity when it reaches or passes the floor. */
void SuperEggRobo_UpdateAirborne(struct SuperEggRobo *boss) {
  s32 dist = SuperEggRobo_CheckGround(boss);
  if (dist < 0) {
    boss->qY += dist << 8;
    boss->flags &= ~2;
    boss->speedY = 0;
  }
}

/** SuperEggRobo_IntegrateMotion, 0x080523F0: integrates Super Egg Robo's velocity into its position and its
 *  acceleration into its velocity. */
void SuperEggRobo_IntegrateMotion(struct SuperEggRobo *boss) {
  boss->qX += boss->speedX;
  boss->qY += boss->speedY;
  boss->speedX += boss->accelX;
  boss->speedY += boss->accelY;
}

/** SuperEggRobo_ApplyGravity, 0x08052434: applies gravity (16 subpixels/frame^2) to Super Egg Robo's vertical
 *  velocity. */
void SuperEggRobo_ApplyGravity(struct SuperEggRobo *boss) {
  boss->speedY += 16;
}
