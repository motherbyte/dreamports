// The Moon Zone's Super Egg Robo main body state machine, foot/torso ground collision, defeat debris, physics helpers,
// and boss part task helpers.
#include "core.h"
#include "sprite.h"
#include "stage_init.h"
#include "task.h"
#include "super_egg_robo_extra.h"
#include "time.h"

// (for the console's time: a remainder by the BIOS's stub at 0x080997E8, its swi and its way back)
#ifdef MATCHING
#define MOD_TIME(num, denom)
#else
#define MOD_TIME(num, denom)                                                                                      \
  do {                                                                                                            \
    if (gba_clock_swi(0x080997E8, 6, (u32)(num), (u32)(denom), 0, NULL) == 0) TIME(0x080997EA, 0x080997EC, BACK); \
  } while (0)
#endif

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
  TIME(0x0804CF54, 0x0804CF60, 0x08006C35, IW, IW);
  VramFree(s->graphics.dest);
  TIME(0x0804CF62, 0x0804CF64, BACK);
}

/** MoonBoss_ApplyPartVelocity, 0x0804CF6C: integrates a Moon Zone boss part's velocity into its fixed-point
 *  position. */
void MoonBoss_ApplyPartVelocity(struct MoonBossPart *part) {
  part->qX += part->speedX;
  part->qY += part->speedY;
}

// the time of the frame the fight ends in, white all over: the ending saves in it with the interrupts off, and a save
// keeps DISPSTAT, whose H-blank bit the time decides, so all that comes before it there says its time
#ifdef MATCHING
#define ENDING_TIME(...)
#else
#define ENDING_TIME(...)            \
  do {                              \
    if (ends) TIME(__VA_ARGS__);    \
  } while (0)
#endif

/** Task_SuperEggRoboMain, 0x0804FE20: updates Super Egg Robo's movement, ground check, attack state machine, ring
 *  drops, defeat fade to white, and transition into the true ending. */
void Task_SuperEggRoboMain(void) {
  struct SuperEggRobo *boss = TASK_DATA(gCurTask);

#ifndef MATCHING
  bool32 ends = boss->state == 14 && (boss->flags & 0x80) && boss->timer - 120 >= 16 << 2;
#endif

  ENDING_TIME(0x0804FE20, 0x0804FE38, (boss->flags & 0x400000) ? 0x0804FE69 : 0x0804FE3B, IW, IW, IW);
  if (!(boss->flags & 0x400000)) {
    ENDING_TIME(0x0804FE3A, 0x0804FE40, (boss->flags & 2) ? 0x0804FE43 : 0x0804FE5D);
    if (boss->flags & 2) {
      ENDING_TIME(0x0804FE42, 0x0804FE46, 0x080523F1);
      SuperEggRobo_IntegrateMotion(boss);
      ENDING_TIME(0x0804FE48, 0x0804FE4C, 0x08052435);
      SuperEggRobo_ApplyGravity(boss);
      ENDING_TIME(0x0804FE4E, 0x0804FE52, 0x080523C5);
      SuperEggRobo_UpdateAirborne(boss);
      ENDING_TIME(0x0804FE54, 0x0804FE54, 0x0804FE69);
    } else {
      ENDING_TIME(0x0804FE5C, 0x0804FE60, 0x080523A1);
      SuperEggRobo_UpdateGrounded(boss);
      ENDING_TIME(0x0804FE62, 0x0804FE66, 0x080523F1);
      SuperEggRobo_IntegrateMotion(boss);
    }
  }
  ENDING_TIME(0x0804FE68, 0x0804FE74, 0x0804FE79, IW);
  ENDING_TIME(0x0804FE78, 0x0804FE80, 0x0804FFE1, ROM);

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
      ENDING_TIME(0x0804FFE0, 0x0804FFE8, (boss->flags & 2) ? 0x0805002D : 0x0804FFEB, IW);
      if (!(boss->flags & 2)) {
        boss->accelX = -16;
        ENDING_TIME(0x0804FFEA, 0x0804FFFE, boss->speedX < -0x600 ? 0x08050001 : 0x08050009, IW, IW);
        if (boss->speedX < -0x600) {
          boss->speedX = -0x600;
          boss->accelX = 0;
          ENDING_TIME(0x08050000, 0x08050006, 0x08050009, IW, IW);
        }
        ENDING_TIME(0x08050008, 0x0805000E, boss->qX <= -0x7800 ? 0x08050011 : 0x0805002D, IW);
        if (boss->qX <= -0x7800) {
          boss->speedX = 0;
          ENDING_TIME(0x08050010, 0x08050012, 0x0805002D, IW);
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
#ifndef MATCHING
    ENDING_TIME(0x0805002C, 0x08050034, 0x08050037, IW);
    ENDING_TIME(0x08050036, 0x08050046, 0x0805004B, IW);
    ENDING_TIME(0x0805004A, 0x0805004E, bldY > 16 ? 0x08050051 : 0x08050053);
    if (bldY > 16) ENDING_TIME(0x08050050, 0x08050050, 0x08050053);
    ENDING_TIME(0x08050052, 0x0805005E, boss->fadeStarted == 0 ? 0x08050061 : 0x08050079, IW);
#endif
    if (bldY > 16) bldY = 16;

    if (boss->fadeStarted == 0) {
      gDispCnt &= 0x7FFF;
      gWinRegs[5] = 0x3F3F;
      gBldRegs.bldCnt = 0xBF;
      gBldRegs.bldY = bldY;
      ENDING_TIME(0x08050060, 0x08050076, 0x08050079, IW, IW, IW, IW, IW);
    }

    if (bldY == 16) {
      ENDING_TIME(0x08050078, 0x08050082, 0x08001955);
      TasksDestroyInPriorityRange(0, 0xFFFF);
      gBackgroundsCopyQueueCursor = gBackgroundsCopyQueueIndex;
      gBgSpritesCount = 0;
      gVramGraphicsCopyCursor = gVramGraphicsCopyQueueIndex;
      ENDING_TIME(0x08050084, 0x0805009C, 0x080670C5, IW, IW, IW, IW, IW);
#ifndef MATCHING
      {
        extern void sa_ach_moon_cleared(void);
        sa_ach_moon_cleared();
      }
#endif
      CreateTrueEnding();
      ENDING_TIME(0x0805009E, 0x0805009E, 0x0805014F);
      ENDING_TIME(0x0805014E, 0x08050152, BACK);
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

#ifndef MATCHING
// the time of a foot's test for scraping the ground, `later` after the first foot's, up to where dust may rise
static void time_scrape(struct SuperEggRobo *boss, s32 clearance, s32 odd, u32 later) {
  u32 done = 0x0805029F + later;

  if (clearance > 0) return;
  TIME(0x0805024A + later, 0x08050256 + later, boss->state == 1 ? done : 0x08050259 + later, IW);
  if (boss->state == 1) return;
  TIME(0x08050258 + later, 0x08050262 + later, (gUnknown_03005120 & 1) != odd ? done : 0x08050265 + later, IW);
}
#endif

/** SuperEggRobo_CheckGround, 0x08050160: checks ground clearance under Super Egg Robo's two feet and torso, spawning
 *  braking dust puffs when either foot scrapes the ground, and returns the minimum clearance in pixels. */
s32 SuperEggRobo_CheckGround(struct SuperEggRobo *boss) {
  // the original keeps a few values in one variable where their uses don't meet: `minFoot2` is the first foot's height
  // until the second foot's clearance, `y1` the second foot's angle until its height, and `x` the torso's height last
  s32 x, heel2, minFoot1, minFoot2, resTorso, minFeet;

  {
    struct SuperEggRoboLimb *limb = gUnknown_030061F0.parts[14];
    u16 angle1 = limb->angle;
    u16 angle2 = gUnknown_030061F0.parts[13]->angle;
    s32 y2, res1;

    x = limb->qX >> 8;
    x += gUnknown_03005120 << 3;
    TIME(0x08050160, 0x08050196, x - 72 > 0xA7F ? 0x08050199 : 0x080501A9, IW, IW, IW, IW, IW, IW);
    if (x - 72 > 0xA7F) {
      x -= 72;
      TIME(0x08050198, 0x080501A2, 0x080997E9);
      MOD_TIME(x, 2688);
      x = Mod(x, 2688) + 72;
      TIME(0x080501A4, 0x080501A6, 0x080501A9);
    }

    {
      s32 baseY = limb->qY >> 8;
      s32 dy = ((-SIN_Q8(angle1) * 0x1000 + COS_Q8(angle1) * 0x900) >> 16) + 6;
      minFoot2 = baseY + dy;
    }
    TIME(0x080501A8, 0x080501EE, 0x080401E9, IW, ROM, ROM);
    res1 = sa2__sub_801F100(minFoot2, x + 16, 1, 8, CODE(sa2__sub_801EC3C));

    {
      s32 baseY = limb->qY >> 8;
      s32 dy = ((SIN_Q8(angle2) * 0x1500 + COS_Q8(angle2) * 0x800) >> 16) + 6;
      y2 = baseY + dy;
    }
    TIME(0x080501F0, 0x0805023A, 0x080401E9, IW, ROM, ROM);
    minFoot1 = sa2__sub_801F100(y2, x + 21, 1, 8, CODE(sa2__sub_801EC3C));
    TIME(0x0805023C, 0x08050240, minFoot1 > res1 ? 0x08050243 : 0x08050245);
#ifndef MATCHING
    if (minFoot1 > res1) TIME(0x08050242, 0x08050242, 0x08050245);
#endif
    if (minFoot1 > res1) minFoot1 = res1;
#ifndef MATCHING
    TIME(0x08050244, 0x08050248, minFoot1 > 0 ? 0x0805029F : 0x0805024B);
    time_scrape(boss, minFoot1, 1, 0);
#endif

    if (minFoot1 <= 0 && boss->state != 1 && (gUnknown_03005120 & 1) != 0) {
      gPseudoRandom = gPseudoRandom * 0x196225 + 0x3C6EF35F;
      TIME(0x08050264, 0x0805027A, (gPseudoRandom & 0x30000) == 0 ? 0x0805027D : 0x0805029F, IW, 0x196225, IW);
      if ((gPseudoRandom & 0x30000) == 0) {
        s32 dustX = limb->qX >> 8;
        struct Task *t;

        TIME(0x0805027C, 0x08050286, y2 >= minFoot2 ? 0x0805028B : 0x08050289, IW);
#ifndef MATCHING
        if (y2 < minFoot2) TIME(0x08050288, 0x08050288, 0x0805028B);
#endif
        TIME(0x0805028A, 0x08050290, 0x0804046D);
        t = CreateBrakingDustEffect(dustX, ((y2 >= minFoot2) ? y2 : minFoot2) - 2);
        ((struct SuperEggRoboDust *)TASK_DATA(t))->moveX = -4;
        TIME(0x08050292, 0x0805029C, 0x0805029F, IW, IW);
      }
    }
  }

  {
    struct SuperEggRoboLimb *limb = gUnknown_030061F0.parts[17];
    s32 y1 = limb->angle;
    u16 angle2 = gUnknown_030061F0.parts[16]->angle;
    s32 y2;

    x = limb->qX >> 8;
    x += gUnknown_03005120 << 3;
    TIME(0x0805029E, 0x080502C6, x - 72 > 0xA7F ? 0x080502C9 : 0x080502D9, IW, IW, IW, IW, IW, IW);
    if (x - 72 > 0xA7F) {
      x -= 72;
      TIME(0x080502C8, 0x080502D2, 0x080997E9);
      MOD_TIME(x, 2688);
      x = Mod(x, 2688) + 72;
      TIME(0x080502D4, 0x080502D6, 0x080502D9);
    }

    {
      s32 baseY = limb->qY >> 8;
      s32 dy = ((-SIN_Q8((u32)y1) * 0x1000 + COS_Q8((u32)y1) * 0x900) >> 16) + 6;
      y1 = baseY + dy;
    }
    TIME(0x080502D8, 0x0805031C, 0x080401E9, IW, ROM, ROM);
    heel2 = sa2__sub_801F100(y1, x + 16, 1, 8, CODE(sa2__sub_801EC3C));

    {
      s32 baseY = limb->qY >> 8;
      s32 dy = ((SIN_Q8(angle2) * 0x1500 + COS_Q8(angle2) * 0x800) >> 16) + 6;
      y2 = baseY + dy;
    }
    TIME(0x0805031E, 0x08050368, 0x080401E9, IW, ROM, ROM);
    minFoot2 = sa2__sub_801F100(y2, x + 21, 1, 8, CODE(sa2__sub_801EC3C));
    TIME(0x0805036A, 0x0805036E, minFoot2 > heel2 ? 0x08050371 : 0x08050373);
#ifndef MATCHING
    if (minFoot2 > heel2) TIME(0x08050370, 0x08050370, 0x08050373);
#endif
    if (minFoot2 > heel2) minFoot2 = heel2;
#ifndef MATCHING
    TIME(0x08050372, 0x08050374, minFoot2 > 0 ? 0x080503CB : 0x08050377);
    time_scrape(boss, minFoot2, 0, 0x0000012C);
#endif

    if (minFoot2 <= 0 && boss->state != 1 && (gUnknown_03005120 & 1) == 0) {
      gPseudoRandom = gPseudoRandom * 0x196225 + 0x3C6EF35F;
      TIME(0x08050390, 0x080503A6, (gPseudoRandom & 0x30000) == 0 ? 0x080503A9 : 0x080503CB, IW, 0x196225, IW);
      if ((gPseudoRandom & 0x30000) == 0) {
        s32 dustX = limb->qX >> 8;
        struct Task *t;

        TIME(0x080503A8, 0x080503B2, y2 >= y1 ? 0x080503B7 : 0x080503B5, IW);
#ifndef MATCHING
        if (y2 < y1) TIME(0x080503B4, 0x080503B4, 0x080503B7);
#endif
        TIME(0x080503B6, 0x080503BC, 0x0804046D);
        t = CreateBrakingDustEffect(dustX, ((y2 >= y1) ? y2 : y1) - 2);
        ((struct SuperEggRoboDust *)TASK_DATA(t))->moveX = -4;
        TIME(0x080503BE, 0x080503C8, 0x080503CB, IW, IW);
      }
    }
  }

  {
    struct SuperEggRoboLimb *limb = gUnknown_030061F0.parts[0];
    u16 angle1 = limb->angle;
    s32 cosVal = COS_Q8(angle1);
    s32 sinVal = SIN_Q8(angle1);
    s32 torsoX;

    x = (limb->qY >> 8) + (((sinVal * 0x1B00) - (cosVal * 0x1600)) >> 16);
    torsoX = (limb->qX >> 8) + (((cosVal * 0x1B00) + (sinVal * 0x1600)) >> 16) + (gUnknown_03005120 << 3);

    TIME(0x080503CA, 0x08050442, torsoX - 72 > 0xA7F ? 0x08050445 : 0x08050455, IW, IW, ROM, ROM, IW, IW, IW);
    if (torsoX - 72 > 0xA7F) {
      torsoX -= 72;
      TIME(0x08050444, 0x0805044E, 0x080997E9);
      MOD_TIME(torsoX, 2688);
      torsoX = Mod(torsoX, 2688) + 72;
      TIME(0x08050450, 0x08050452, 0x08050455);
    }

    TIME(0x08050454, 0x08050462, 0x080401E9);
    resTorso = sa2__sub_801F100(x, torsoX, 1, 8, CODE(sa2__sub_801EC3C));
    // the second foot's first reading is still in its register through that call, which leaves it on the stack
    (void)heel2;
  }

  minFeet = minFoot2;
  TIME(0x08050464, 0x08050468, minFeet > minFoot1 ? 0x0805046B : 0x0805046D);
#ifndef MATCHING
  if (minFeet > minFoot1) TIME(0x0805046A, 0x0805046A, 0x0805046D);
#endif
  if (minFeet > minFoot1) minFeet = minFoot1;
  TIME(0x0805046C, 0x0805046E, resTorso > minFeet ? 0x08050471 : 0x08050473);
#ifndef MATCHING
  if (resTorso > minFeet) TIME(0x08050470, 0x08050470, 0x08050473);
#endif
  minFeet = resTorso > minFeet ? minFeet : resTorso;
  TIME(0x08050472, 0x08050482, BACK);
  return minFeet;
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
  s32 dist;

  TIME(0x080523A0, 0x080523A6, 0x08050161);
  dist = SuperEggRobo_CheckGround(boss);
  TIME(0x080523A8, 0x080523AA, dist <= 3 ? 0x080523AD : 0x080523B7);
  if (dist <= 3) {
    boss->speedY = dist << 8;
    TIME(0x080523AC, 0x080523B4, 0x080523BF, IW);
  } else {
    boss->flags |= 2;
    TIME(0x080523B6, 0x080523BC, 0x080523BF, IW, IW);
  }
  TIME(0x080523BE, 0x080523C2, BACK);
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
  TIME(0x080523F0, 0x08052432, BACK, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
}

/** SuperEggRobo_ApplyGravity, 0x08052434: applies gravity (16 subpixels/frame^2) to Super Egg Robo's vertical
 *  velocity. */
void SuperEggRobo_ApplyGravity(struct SuperEggRobo *boss) {
  boss->speedY += 16;
}
