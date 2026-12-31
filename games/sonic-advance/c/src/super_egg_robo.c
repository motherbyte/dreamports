// Super Egg Robo (Moon Zone final boss) body hierarchy, part updates, and constructors.
#include "super_egg_robo.h"
#include "bg_anim.h"
#include "boss_collision.h"
#include "boss_transform.h"
#include "core.h"
#include "save.h"
void m4aSongNumStart(u16 n);
void m4aSongNumStop(u16 n);
#include "stage.h"
#include "stage_init.h"
#include "stage_objects.h"

#define MOVESTATE_DEAD 0x80
#define MAP_ENTITY_STATE_MINUS_TWO (-2)

extern const s16 gSineTable[];
extern const u8 gSuperEggRoboPartSides[];

extern u16 gInput;
extern u8 gOamMatrixIndex;
extern u16 gStageFlags;
extern struct BgAffineReg gBgAffineRegs[2];

s32 UpdateSpriteAnimation_BG(struct Sprite *s);
void DisplaySprite_BG(struct Sprite *s);
void TransformSprite(struct Sprite *s, struct SpriteTransformData *transform);
void sa2__sub_8003EE4(u16 angle, s16 scaleX, s16 scaleY, s16 pivotX, s16 pivotY, s16 screenX, s16 screenY,
                      struct BgAffineReg *affine);
s32 Div(s32 num, s32 denom);

void Task_SuperEggRoboMain(void);
void TaskDestructor_MoonBossPart(struct Task *t);
void SuperEggRoboSpawnProjectile(s32 qX, s32 qY, u32 kind);
void SuperEggRoboSpawnLaser(s32 qX, s32 qY);
u32 SuperEggRoboHeadLaserEffect(s32 sx, s32 sy, u32 angle, struct BossSpriteExt *part);

struct SuperEggRobo {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ u8 unkC[0x38];
  /* 0x44 */ s32 qOffsetX;
  /* 0x48 */ s32 qOffsetY;
  /* 0x4C */ s16 unk4C;
  /* 0x4E */ s16 unk4E;
  /* 0x50 */ s16 unk50;
  /* 0x52 */ s16 unk52;
  /* 0x54 */ s16 unk54;
  /* 0x56 */ s16 unk56;
  /* 0x58 */ u32 flags;
  /* 0x5C */ u32 readyMask;
  /* 0x60 */ s32 originX;
  /* 0x64 */ s32 originY;
  /* 0x68 */ s8 hp;
  /* 0x69 */ s8 hitTimer;
  /* 0x6A */ u8 unk6A;
  /* 0x6B */ u8 unk6B;
  /* 0x6C */ u16 unk6C;
  /* 0x6E */ s8 state;
  /* 0x6F */ s8 nextState;
};

struct SuperEggRoboTable {
  /* 0x00 */ struct SuperEggRobo *boss;
  /* 0x04 */ struct BossSpriteExt *parts[18];
};

extern struct SuperEggRoboTable gSuperEggRoboTable;

/** SuperEggRoboInitParts, 0x080504A8: initializes Super Egg Robo's stats and builds its 18-part articulated skeleton.
 *  (each part's number and flags go through the table: the console's compiler forgets the constants it holds every
 *  thousand instructions, and only this way does it do so where the original's did) */
void SuperEggRoboInitParts(struct SuperEggRobo *boss, struct MapEntity *me) {
  struct SuperEggRoboTable *tbl;
  struct BossSpriteExt *part;
  struct BossAnimDesc desc;
  struct BossAnimDesc desc2;
  s32 i;

  boss->originX = 0;
  boss->originY = (me->y * 8) + (boss->base.regionY << 8);
  boss->qOffsetX = -0x10000;
  boss->qOffsetY = -0x3600;
  boss->unk4C = 0;
  boss->unk4E = 0;
  boss->unk50 = 0;
  boss->unk52 = 0;
  boss->flags = 0x00400002;
  boss->readyMask = 0;
  boss->unk54 = 0;
  boss->unk56 = 0;
  boss->unk6C = 240;
  boss->hp = 8;
  boss->hp -= gLoadedSaveGame.difficultyLevel << 1;
  boss->hitTimer = 0;
  boss->unk6A = 36;
  boss->unk6B = 54;
  boss->state = 0;
  boss->nextState = 0;

  tbl = &gSuperEggRoboTable;
  i = 0;
  part = tbl->parts[i] = CreateSuperEggRoboBody(boss, 0, 0, 21);
  tbl->parts[i]->base.unk0 = i;

  i++;
  part = tbl->parts[i] = CreateSuperEggRoboHead(part, 0x400, -0x1C00, 22);
  tbl->parts[i]->base.unk0 = i;

  i++;
  part = tbl->parts[i] = CreateSuperEggRoboUpperArm(tbl->parts[0], 0xB00, -0x1700, 15);
  tbl->parts[i]->base.unk0 = i;
  tbl->parts[i]->base.s.frameFlags &= ~0x3000;
  tbl->parts[i]->base.s.frameFlags |= 0x1000;

  i++;
  part = tbl->parts[i] = CreateSuperEggRoboJoint(part, 0, 0x1400, 16);
  tbl->parts[i]->base.unk0 = i;
  tbl->parts[i]->base.s.frameFlags &= ~0x3000;
  tbl->parts[i]->base.s.frameFlags |= 0x1000;

  i++;
  part = tbl->parts[i] = CreateSuperEggRoboForearm(part, 0, 0x1200, 15);
  tbl->parts[i]->base.unk0 = i;
  tbl->parts[i]->base.s.frameFlags &= ~0x3000;
  tbl->parts[i]->base.s.frameFlags |= 0x1000;

  i++;
  part = tbl->parts[i] = CreateSuperEggRoboJoint(part, 0, 0x1200, 16);
  tbl->parts[i]->base.unk0 = i;
  tbl->parts[i]->base.s.frameFlags &= ~0x3000;
  tbl->parts[i]->base.s.frameFlags |= 0x1000;

  i++;
  part = tbl->parts[i] = CreateSuperEggRoboHand(part, 0, 0x800, 14);
  tbl->parts[i]->base.unk0 = i;
  tbl->parts[i]->base.s.frameFlags &= ~0x3000;
  tbl->parts[i]->base.s.frameFlags |= 0x1000;

  i++;
  part = tbl->parts[i] = CreateSuperEggRoboUpperArm(tbl->parts[0], -0x500, -0x1900, 27);
  tbl->parts[i]->base.unk0 = i;

  i++;
  part = tbl->parts[i] = CreateSuperEggRoboJoint(part, 0, 0x1400, 28);
  tbl->parts[i]->base.unk0 = i;

  i++;
  part = tbl->parts[i] = CreateSuperEggRoboForearm(part, 0, 0x1200, 27);
  tbl->parts[i]->base.unk0 = i;

  i++;
  part = tbl->parts[i] = CreateSuperEggRoboJoint(part, 0, 0x1200, 28);
  tbl->parts[i]->base.unk0 = i;

  i++;
  part = tbl->parts[i] = CreateSuperEggRoboHand(part, 0, 0x800, 26);
  tbl->parts[i]->base.unk0 = i;

  desc.anim = 0x29B;
  desc.variant = 0;
  desc.tiles = VramMalloc(16);
  i++;
  part = tbl->parts[i] = CreateSuperEggRoboThigh(tbl->parts[0], 0x200, 0x500, &desc, 20);
  tbl->parts[i]->base.unk0 = i;
  tbl->parts[i]->unk76 = 0xE000;
  tbl->parts[i]->unk72 = 0x100;
  tbl->parts[i]->base.s.frameFlags &= ~0x3000;
  tbl->parts[i]->base.s.frameFlags |= 0x1000;

  desc.anim = 0x29D;
  desc.variant = 0;
  desc.tiles = VramMalloc(9);
  {
    struct BossSpriteExt *knee = CreateSuperEggRoboKnee(part, 0, 0, &desc, 19);
    knee->base.s.frameFlags &= ~0x3000;
    knee->base.s.frameFlags |= 0x1000;
  }

  desc.anim = 0x29C;
  desc.variant = 0;
  desc.tiles = VramMalloc(64);
  i++;
  part = tbl->parts[i] = CreateSuperEggRoboShin(part, -0x900, 0xC00, &desc, 18);
  tbl->parts[i]->base.unk0 = i;
  tbl->parts[i]->base.s.frameFlags &= ~0x3000;
  tbl->parts[i]->base.s.frameFlags |= 0x1000;

  desc.anim = 0x29B;
  desc.variant = 2;
  desc.tiles = VramMalloc(16);
  i++;
  part = tbl->parts[i] = CreateSuperEggRoboFoot(part, 0x300, 0x1B00, &desc, 17);
  tbl->parts[i]->base.unk0 = i;
  tbl->parts[i]->base.s.frameFlags &= ~0x3000;
  tbl->parts[i]->base.s.frameFlags |= 0x1000;

  desc2.anim = 0x29B;
  desc2.variant = 1;
  desc2.tiles = VramMalloc(16);
  i++;
  part = tbl->parts[i] = CreateSuperEggRoboThigh(tbl->parts[0], -0x600, 0x500, &desc2, 23);
  tbl->parts[i]->base.unk0 = i;
  tbl->parts[i]->unk76 = 0x2000;
  tbl->parts[i]->unk72 = 0xFF00;

  desc2.anim = 0x29C;
  desc2.variant = 1;
  desc2.tiles = VramMalloc(64);
  i++;
  part = tbl->parts[i] = CreateSuperEggRoboShin(part, -0x900, 0xB00, &desc2, 22);
  tbl->parts[i]->base.unk0 = i;

  desc2.anim = 0x29B;
  desc2.variant = 3;
  desc2.tiles = VramMalloc(16);
  i++;
  part = tbl->parts[i] = CreateSuperEggRoboFoot(part, 0x300, 0x1B00, &desc2, 24);
  tbl->parts[i]->base.unk0 = i;

  if (gInput == 250) {
    boss->flags |= 0x80000000;
  }
}

/** Task_SuperEggRoboBody, 0x08050854: updates Super Egg Robo's rotating BG torso, checks body collision, and leans torso angle by state. */
void Task_SuperEggRoboBody(void) {
  struct BossSpriteExt *part = TASK_DATA(gCurTask);
  struct SuperEggRobo *boss = gSuperEggRoboTable.boss;
  struct PlayerSprite2 *s = &part->base.s;
  struct StagePlayer *p = &gStagePlayer;
  struct StageCamera *cam = &gStageCamera;
  s32 worldX, worldY;
  s32 screenX, screenY;

  part->base.unk50 = part->unk60 + ((boss->originX << 8) + boss->qOffsetX);
  part->base.unk54 = part->unk64 + ((boss->originY << 8) + boss->qOffsetY);
  part->unk70 = part->unk76;

  worldX = part->base.unk50 >> 8;
  screenX = worldX - cam->x;
  worldY = part->base.unk54 >> 8;
  screenY = worldY - cam->y;

  if ((s16)p->unk1C == 0 && !(boss->flags & 0x80)) {
    Coll_Player_Boss_Hitbox1(s, worldX, worldY, p);
  }

  s->x = 128;
  s->y = 128;
  s->frameFlags = (s->frameFlags & ~0x18000) | 0x10000;
  UpdateSpriteAnimation_BG((struct Sprite *)s);
  DisplaySprite_BG((struct Sprite *)s);
  sa2__sub_8003EE4(part->unk70 >> 6, 256, 256, 124, 128, screenX, screenY, &gBgAffineRegs[0]);

  switch (boss->state) {
    case 4:
    case 5: {
      u16 target = (u16)(((s16)(gSuperEggRoboTable.parts[2]->unk76 - 0x4000)) >> 2);
      if (boss->state == 4) {
        StepAngleToward(&part->unk76, target, 64);
      } else {
        part->unk76 = target;
      }
      break;
    }
    case 6:
    case 7: {
      u16 target = (u16)(((s16)(gSuperEggRoboTable.parts[7]->unk76 - 0x4000)) >> 2);
      if (boss->state == 6) {
        StepAngleToward(&part->unk76, target, 64);
      } else {
        part->unk76 = target;
      }
      break;
    }
    case 0:
      StepAngleToward(&part->unk76, 0x800, 128);
      break;
    case 1:
      StepAngleToward(&part->unk76, 0xF800, 128);
      break;
    case 13:
      StepAngleToward(&part->unk76, 0, 128);
      break;
    case 14:
      StepAngleToward(&part->unk76, 0x4000, 512);
      break;
    default:
      StepAngleToward(&part->unk76, 0, 128);
      break;
  }
}

/** Task_SuperEggRoboHead, 0x08050A54: updates Super Egg Robo's head, handles Super Sonic hits/damage/defeat, hit flash, and head laser/nose attacks. */
void Task_SuperEggRoboHead(void) {
  struct BossSpriteExt *part = TASK_DATA(gCurTask);
  struct BossSpriteExt *parent = (struct BossSpriteExt *)part->base.unk8;
  struct SuperEggRobo *boss = gSuperEggRoboTable.boss;
  struct PlayerSprite2 *s = &part->base.s;
  struct SpriteTransformData *tr = &part->base.transform;
  struct StagePlayer *p = &gStagePlayer;
  struct StageCamera *cam = &gStageCamera;
  s32 screenX, screenY;

  part->unk60 = (part->unk68 * ((s16)gSineTable[(parent->unk70 >> 6) + 0x100] >> 6) -
                 part->unk6C * ((s16)gSineTable[parent->unk70 >> 6] >> 6)) >>
                8;
  part->unk64 = (part->unk68 * ((s16)gSineTable[parent->unk70 >> 6] >> 6) +
                 part->unk6C * ((s16)gSineTable[(parent->unk70 >> 6) + 0x100] >> 6)) >>
                8;
  part->base.unk50 = part->unk60 + parent->base.unk50;
  part->base.unk54 = part->unk64 + parent->base.unk54;
  part->unk70 = part->unk76 + parent->unk70;
  screenX = (part->base.unk50 >> 8) - cam->x;
  screenY = (part->base.unk54 >> 8) - cam->y;

  if ((s8)p->unk3E != 0 &&
      sub_800C0E0((struct Sprite *)s, part->base.unk50 >> 8, part->base.unk54 >> 8, &gStagePlayer)) {
    if (!(boss->flags & 0x80) && boss->hitTimer <= 0) {
      boss->hitTimer = 32;
      p->unk3E = 0;
      gStagePlayer.unk1C = 8;
      gStagePlayer.speedAirX = -0x200;
      gStagePlayer.speedGroundX = -0x200;
      if (--boss->hp <= 0) {
        u32 prevScore;
        gDispCnt &= 0xDFFF;
        gBldRegs.bldCnt = 0;
        gFlags &= ~4;
        boss->state = 13;
        boss->nextState = 13;
        boss->unk4C = 0x180;
        boss->unk4E = -0x100;
        boss->flags |= 0x80;
        boss->unk54 = 0;
        gStageFlags |= 1;
        prevScore = gUnknown_03005030;
        gUnknown_03005030 = prevScore + 1000;
        if (Div(gUnknown_03005030, 50000) != Div(prevScore, 50000) && gGameMode == 0) {
#ifndef MATCHING
          // with the bugs fixed the lives stop at 255, where the cartridge's go round to 0 (fixes.js lifeMore)
          extern int sa_fixes_life_more(int lives);
          gUnknown_03005024 = sa_fixes_life_more(gUnknown_03005024);
#else
          gUnknown_03005024++;
#endif
        }
      }
    }
  } else if ((s16)p->unk1C == 0 && !(boss->flags & 0x80)) {
    Coll_Player_Boss_Hitbox1(s, part->base.unk50 >> 8, part->base.unk54 >> 8, p);
  }

  s->frameFlags &= ~0x180;
  if (!(boss->flags & 0x80) || boss->hitTimer != 0) {
    if (!(gStagePlayer.moveState & MOVESTATE_DEAD)) {
      gDispCnt &= 0x7FFF;
      gWinRegs[5] = 0;
      gBldRegs.bldCnt = 0;
      gBldRegs.bldY = 0;
    }
    if (boss->hitTimer != 0) {
      if (!(gUnknown_03005120 & 2)) {
        s->frameFlags |= 0x100;
        gDispCnt |= 0x8000;
        gWinRegs[5] = 0x3F1F;
        gBldRegs.bldCnt = 0xBF;
        gBldRegs.bldY = 16;
      }
      boss->hitTimer--;
    }
  }

  tr->x = screenX;
  tr->y = screenY;
  tr->rotation = part->unk70 >> 6;
  s->frameFlags &= ~0x1F;
  s->frameFlags |= (u8)((gOamMatrixIndex++) | 0x20);
  UpdateSpriteAnimation((struct Sprite *)s);
  TransformSprite((struct Sprite *)s, tr);
  DisplaySprite((struct Sprite *)s);

  switch (boss->state) {
    case 2:
    case 3:
      StepAngleToward(&part->unk76, 0, 512);
      break;
    case 10:
      if (StepAngleToward(&part->unk76, 0xF000, 512)) {
        boss->readyMask |= (1 << (s16)part->base.unk0);
      }
      break;
    case 11:
      gDispCnt &= 0xDFFF;
      if (part->base.unk4 == 0) {
        s->graphics.anim = 0x299;
        s->variant = 1;
        s->prevVariant = 0xFF;
        m4aSongNumStart(155);
      }
      if (part->base.unk4 == 10) {
        m4aSongNumStop(155);
      }
      if (part->base.unk4 > 15) {
        boss->readyMask |= (1 << (s16)part->base.unk0);
        gBldRegs.bldCnt = 0;
        gFlags &= ~4;
        s->graphics.anim = 0x299;
        s->variant = 0;
        s->prevVariant = 0xFF;
      } else {
        u16 ang = (u16)(((256 - ((s16)gSineTable[(((part->base.unk4 << 10) >> 6) & 0x3FF) + 0x100] >> 6)) << 5) + 0x5C00);
        if (!(gStagePlayer.moveState & MOVESTATE_DEAD)) {
          if (!SuperEggRoboHeadLaserEffect(screenX, screenY, ang, part)) {
            gFlags &= ~4;
          }
        }
        part->base.unk4++;
      }
      break;
    case 12:
      if ((part->base.unk4 & 7) == 0) {
        s32 lx = part->base.unk50 - (part->base.unk4 << 10) - 0x6400;
        if (lx < -0x2000) {
          boss->readyMask |= (1 << (s16)part->base.unk0);
        } else {
          SuperEggRoboSpawnLaser(lx, boss->originY << 8);
        }
      }
      part->base.unk4++;
      break;
    case 13:
      StepAngleToward(&part->unk76, 0x1800, 256);
      break;
    case 14:
      StepAngleToward(&part->unk76, 0x2000, 256);
      break;
    default:
      StepAngleToward(&part->unk76, 0, 256);
      break;
  }
}

/** Task_SuperEggRoboUpperArm, 0x08050F80: updates either upper arm segment of Super Egg Robo and animates punch/sweep poses. */
void Task_SuperEggRoboUpperArm(void) {
  struct BossSpriteExt *part = TASK_DATA(gCurTask);
  struct BossSpriteExt *parent = (struct BossSpriteExt *)part->base.unk8;
  struct SuperEggRobo *boss = gSuperEggRoboTable.boss;
  struct PlayerSprite2 *s = &part->base.s;
  struct SpriteTransformData *tr = &part->base.transform;
  struct StageCamera *cam = &gStageCamera;
  s32 screenX, screenY;

  part->unk60 = (part->unk68 * ((s16)gSineTable[(parent->unk70 >> 6) + 0x100] >> 6) -
                 part->unk6C * ((s16)gSineTable[parent->unk70 >> 6] >> 6)) >>
                8;
  part->unk64 = (part->unk68 * ((s16)gSineTable[parent->unk70 >> 6] >> 6) +
                 part->unk6C * ((s16)gSineTable[(parent->unk70 >> 6) + 0x100] >> 6)) >>
                8;
  part->base.unk50 = part->unk60 + parent->base.unk50;
  part->base.unk54 = part->unk64 + parent->base.unk54;
  part->unk70 = part->unk76 + parent->unk70;
  screenX = (part->base.unk50 >> 8) - cam->x;
  screenY = (part->base.unk54 >> 8) - cam->y;
  tr->x = screenX;
  tr->y = screenY;
  s->frameFlags &= ~0x1F;
  s->frameFlags |= (u8)((gOamMatrixIndex++) | 0x20);
  UpdateSpriteAnimation((struct Sprite *)s);
  TransformSprite((struct Sprite *)s, tr);
  DisplaySprite((struct Sprite *)s);

  switch (boss->state) {
    case 2:
      StepAngleToward(&part->unk76, 0, 256);
      break;
    case 3:
      if (gSuperEggRoboPartSides[(s16)part->base.unk0] & 1) {
        StepAngleToward(&part->unk76, 0x1000, 512);
      } else {
        StepAngleToward(&part->unk76, 0x2000, 512);
      }
      break;
    case 4:
      if (gSuperEggRoboPartSides[(s16)part->base.unk0] & 1) {
        u16 target = 0x6000;
        StepAngleToward(&part->unk76, target, 256);
        if (part->unk76 == target) {
          if (part->base.unk4++ > 29) {
            boss->readyMask |= (1 << (s16)part->base.unk0);
          }
        }
      }
      break;
    case 5:
      if (gSuperEggRoboPartSides[(s16)part->base.unk0] & 1) {
        s32 t = part->base.unk4;
        s32 cosVal;
        s32 delta;
        u16 ang, target;
        if (t > 16) {
          t = 16;
        }
        ang = t << 10;
        cosVal = (s16)gSineTable[(ang >> 6) + 0x100] >> 6;
        delta = ((u16)(256 - cosVal)) << 6;
        target = 0x5800 - delta;
        StepAngleToward(&part->unk76, target, 2048);
        if (part->base.unk4++ > 75) {
          boss->readyMask |= (1 << (s16)part->base.unk0);
        }
      }
      break;
    case 6:
      if (!(gSuperEggRoboPartSides[(s16)part->base.unk0] & 1)) {
        u16 target = 0x6000;
        StepAngleToward(&part->unk76, target, 256);
        if (part->unk76 == target) {
          if (part->base.unk4++ > 29) {
            boss->readyMask |= (1 << (s16)part->base.unk0);
          }
        }
      }
      break;
    case 7:
      if (!(gSuperEggRoboPartSides[(s16)part->base.unk0] & 1)) {
        s32 t = part->base.unk4;
        s32 cosVal;
        s32 delta;
        u16 ang, target;
        if (t > 16) {
          t = 16;
        }
        ang = t << 10;
        cosVal = (s16)gSineTable[(ang >> 6) + 0x100] >> 6;
        delta = ((u16)(256 - cosVal)) << 6;
        target = 0x6000 - delta;
        StepAngleToward(&part->unk76, target, 2048);
        if (part->base.unk4++ > 75) {
          boss->readyMask |= (1 << (s16)part->base.unk0);
        }
      }
      break;
    case 8:
    case 9:
      if (StepAngleToward(&part->unk76, 0xF000, 256)) {
        if (boss->unk54++ > 59) {
          boss->readyMask |= (1 << (s16)part->base.unk0);
        }
      }
      break;
    case 13:
      StepAngleToward(&part->unk76, 0xD000, 1024);
      break;
    case 14:
      StepAngleToward(&part->unk76, 0xF000, 256);
      break;
    default:
      StepAngleToward(&part->unk76, 0, 256);
      break;
  }
}

/** Task_SuperEggRoboForearm, 0x08051310: updates either forearm segment of Super Egg Robo and animates its angle per boss state. */
void Task_SuperEggRoboForearm(void) {
  struct BossSpriteExt *part = TASK_DATA(gCurTask);
  struct BossSpriteExt *parent = (struct BossSpriteExt *)part->base.unk8;
  struct SuperEggRobo *boss = gSuperEggRoboTable.boss;
  struct PlayerSprite2 *s = &part->base.s;
  struct SpriteTransformData *tr = &part->base.transform;
  struct StageCamera *cam = &gStageCamera;
  s32 screenX, screenY;

  part->unk60 = (part->unk68 * ((s16)gSineTable[(parent->unk70 >> 6) + 0x100] >> 6) -
                 part->unk6C * ((s16)gSineTable[parent->unk70 >> 6] >> 6)) >>
                8;
  part->unk64 = (part->unk68 * ((s16)gSineTable[parent->unk70 >> 6] >> 6) +
                 part->unk6C * ((s16)gSineTable[(parent->unk70 >> 6) + 0x100] >> 6)) >>
                8;
  part->base.unk50 = part->unk60 + parent->base.unk50;
  part->base.unk54 = part->unk64 + parent->base.unk54;
  part->unk70 = part->unk76 + parent->unk70;
  screenX = (part->base.unk50 >> 8) - cam->x;
  screenY = (part->base.unk54 >> 8) - cam->y;
  tr->x = screenX;
  tr->y = screenY;
  s->frameFlags &= ~0x1F;
  s->frameFlags |= (u8)((gOamMatrixIndex++) | 0x20);
  UpdateSpriteAnimation((struct Sprite *)s);
  TransformSprite((struct Sprite *)s, tr);
  DisplaySprite((struct Sprite *)s);

  switch (boss->state) {
    case 2:
      StepAngleToward(&part->unk76, 0, 256);
      break;
    case 3:
      if (gSuperEggRoboPartSides[(s16)part->base.unk0] & 1) {
        StepAngleToward(&part->unk76, 0x6000, 512);
      } else {
        StepAngleToward(&part->unk76, 0x6800, 512);
      }
      break;
    case 4:
      if (gSuperEggRoboPartSides[(s16)part->base.unk0] & 1) {
        StepAngleToward(&part->unk76, 0x6000, 256);
      }
      break;
    case 5:
      if (gSuperEggRoboPartSides[(s16)part->base.unk0] & 1) {
        StepAngleToward(&part->unk76, 0x1000, 1024);
      }
      break;
    case 6:
      if (!(gSuperEggRoboPartSides[(s16)part->base.unk0] & 1)) {
        StepAngleToward(&part->unk76, 0x6000, 256);
      }
      break;
    case 7:
      if (!(gSuperEggRoboPartSides[(s16)part->base.unk0] & 1)) {
        StepAngleToward(&part->unk76, 0x1000, 1024);
      }
      break;
    case 8:
      StepAngleToward(&part->unk76, 0x4000, 512);
      break;
    case 9: {
      u16 target = 0x4000;
      gPseudoRandom = gPseudoRandom * 0x196225 + 0x3C6EF35F;
      target -= (gPseudoRandom << 12) >> 20;
      StepAngleToward(&part->unk76, target, 4096);
      break;
    }
    case 13:
      StepAngleToward(&part->unk76, 0x2000, 1024);
      break;
    case 14:
      StepAngleToward(&part->unk76, 0x1000, 256);
      break;
    default:
      StepAngleToward(&part->unk76, 0, 256);
      break;
  }
}

/** Task_SuperEggRoboHand, 0x080515D0: updates either hand of Super Egg Robo, checks hand collision, and fires projectiles in state 9. */
void Task_SuperEggRoboHand(void) {
  struct BossSpriteExt *part = TASK_DATA(gCurTask);
  struct BossSpriteExt *parent = (struct BossSpriteExt *)part->base.unk8;
  struct SuperEggRobo *boss = gSuperEggRoboTable.boss;
  struct PlayerSprite2 *s = &part->base.s;
  struct SpriteTransformData *tr = &part->base.transform;
  struct StagePlayer *p = &gStagePlayer;
  struct StageCamera *cam = &gStageCamera;
  s32 screenX, screenY;

  part->unk60 = (part->unk68 * ((s16)gSineTable[((parent->unk70 >> 6) & 0x3FF) + 0x100] >> 6) -
                 part->unk6C * ((s16)gSineTable[(parent->unk70 >> 6) & 0x3FF] >> 6)) >>
                8;
  part->unk64 = (part->unk68 * ((s16)gSineTable[(parent->unk70 >> 6) & 0x3FF] >> 6) +
                 part->unk6C * ((s16)gSineTable[((parent->unk70 >> 6) & 0x3FF) + 0x100] >> 6)) >>
                8;
  part->base.unk50 = part->unk60 + parent->base.unk50;
  part->base.unk54 = part->unk64 + parent->base.unk54;
  part->unk70 = part->unk76 + parent->unk70;
  screenX = (part->base.unk50 >> 8) - cam->x;
  screenY = (part->base.unk54 >> 8) - cam->y;

  if ((s16)p->unk1C == 0 && !(boss->flags & 0x80)) {
    u16 ang = ((u16)(part->unk70 - 0x4000) >> 6) & 0x3FF;
    Coll_Player_Boss_Hitbox1(s, (part->base.unk50 >> 8) + ((-(((s16)gSineTable[ang + 0x100] >> 6) * 23 << 8)) >> 16),
                             (part->base.unk54 >> 8) + ((-(((s16)gSineTable[ang] >> 6) * 23 << 8)) >> 16), p);
  }

  tr->x = screenX;
  tr->y = screenY;
  tr->rotation = ((part->unk70 - 0x4000) & 0xFFFF) >> 6;
  s->frameFlags &= ~0x1F;
  s->frameFlags |= (u8)((gOamMatrixIndex++) | 0x20);
  UpdateSpriteAnimation((struct Sprite *)s);
  TransformSprite((struct Sprite *)s, tr);
  DisplaySprite((struct Sprite *)s);

  switch (boss->state) {
    case 2:
      StepAngleToward(&part->unk76, 0x4000, 512);
      break;
    case 3:
      StepAngleToward(&part->unk76, 0, 512);
      break;
    case 8:
      StepAngleToward(&part->unk76, (u16)(-parent->unk70), 512);
      break;
    case 9:
      StepAngleToward(&part->unk76, (u16)(-parent->unk70), 512);
      if ((gUnknown_03005120 & 31) == 0) {
        s32 px = part->base.unk50;
        s32 py = part->base.unk54 + 0x1700;
        gPseudoRandom = gPseudoRandom * 0x196225 + 0x3C6EF35F;
        SuperEggRoboSpawnProjectile(px, py, (gPseudoRandom & 0x30000) == 0 ? 1 : 0);
      }
      break;
    case 13:
      StepAngleToward(&part->unk76, 0xB000, 1024);
      break;
    case 14:
      StepAngleToward(&part->unk76, 0, 256);
      break;
    default:
      StepAngleToward(&part->unk76, 0, 256);
      break;
  }
}

/** Task_SuperEggRoboJoint, 0x080518B4: updates an arm elbow or wrist joint sprite relative to its parent part. */
void Task_SuperEggRoboJoint(void) {
  struct BossSpriteExt *part = TASK_DATA(gCurTask);
  struct BossSpriteExt *parent = (struct BossSpriteExt *)part->base.unk8;
  struct PlayerSprite2 *s = &part->base.s;
  struct StageCamera *cam = &gStageCamera;
  s32 screenX, screenY;

  part->unk60 = (part->unk68 * ((s16)gSineTable[(parent->unk70 >> 6) + 0x100] >> 6) -
                 part->unk6C * ((s16)gSineTable[parent->unk70 >> 6] >> 6)) >>
                8;
  part->unk64 = (part->unk68 * ((s16)gSineTable[parent->unk70 >> 6] >> 6) +
                 part->unk6C * ((s16)gSineTable[(parent->unk70 >> 6) + 0x100] >> 6)) >>
                8;
  part->base.unk50 = part->unk60 + parent->base.unk50;
  part->base.unk54 = part->unk64 + parent->base.unk54;
  part->unk70 = part->unk76 + parent->unk70;
  screenX = (part->base.unk50 >> 8) - cam->x;
  screenY = (part->base.unk54 >> 8) - cam->y;
  s->x = screenX;
  s->y = screenY;
  UpdateSpriteAnimation((struct Sprite *)s);
  DisplaySprite((struct Sprite *)s);
  StepAngleToward(&part->unk76, 0, 256);
}

/** Task_SuperEggRoboThigh, 0x080519B4: updates either thigh segment of Super Egg Robo and tracks defeat completion. */
void Task_SuperEggRoboThigh(void) {
  struct BossSpriteExt *part = TASK_DATA(gCurTask);
  struct BossSpriteExt *parent = (struct BossSpriteExt *)part->base.unk8;
  struct SuperEggRobo *boss = gSuperEggRoboTable.boss;
  struct PlayerSprite2 *s = &part->base.s;
  struct SpriteTransformData *tr = &part->base.transform;
  struct StageCamera *cam = &gStageCamera;
  s32 screenX, screenY;

  part->unk60 = (part->unk68 * ((s16)gSineTable[(parent->unk70 >> 6) + 0x100] >> 6) -
                 part->unk6C * ((s16)gSineTable[parent->unk70 >> 6] >> 6)) >>
                8;
  part->unk64 = (part->unk68 * ((s16)gSineTable[parent->unk70 >> 6] >> 6) +
                 part->unk6C * ((s16)gSineTable[(parent->unk70 >> 6) + 0x100] >> 6)) >>
                8;
  part->base.unk50 = part->unk60 + parent->base.unk50;
  part->base.unk54 = part->unk64 + parent->base.unk54;
  part->unk70 = part->unk76 + parent->unk70;
  screenX = (part->base.unk50 >> 8) - cam->x;
  screenY = (part->base.unk54 >> 8) - cam->y;
  tr->x = screenX;
  tr->y = screenY;
  tr->rotation = part->unk70 >> 6;
  s->frameFlags &= ~0x1F;
  s->frameFlags |= (u8)((gOamMatrixIndex++) | 0x20);
  UpdateSpriteAnimation((struct Sprite *)s);
  TransformSprite((struct Sprite *)s, tr);
  DisplaySprite((struct Sprite *)s);

  switch (boss->state) {
    case 2:
    case 3:
      StepAngleToward(&part->unk76, 0, 512);
      break;
    case 4:
      StepAngleToward(&part->unk76, parent->unk76, 256);
      break;
    case 5:
      if (!(gSuperEggRoboPartSides[(s16)part->base.unk0] & 1)) {
        StepAngleToward(&part->unk76, 0xE800, 512);
      }
      break;
    case 6:
      break;
    case 7:
      if (gSuperEggRoboPartSides[(s16)part->base.unk0] & 1) {
        StepAngleToward(&part->unk76, 0xE800, 512);
      }
      break;
    case 0:
      StepAngleToward(&part->unk76, 0x1000, 128);
      break;
    case 13:
      StepAngleToward(&part->unk76, 0x4000, 512);
      if (boss->hitTimer == 0 && part->unk76 == 0x4000) {
        boss->readyMask |= (1 << (s16)part->base.unk0);
      }
      break;
    case 14:
      StepAngleToward(&part->unk76, 0xE800, 256);
      break;
    default:
      StepAngleToward(&part->unk76, 0, 128);
      break;
  }
}

/** Task_SuperEggRoboShin, 0x08051C10: updates either shin segment of Super Egg Robo and animates knee bend by boss state. */
void Task_SuperEggRoboShin(void) {
  struct BossSpriteExt *part = TASK_DATA(gCurTask);
  struct BossSpriteExt *parent = (struct BossSpriteExt *)part->base.unk8;
  struct SuperEggRobo *boss = gSuperEggRoboTable.boss;
  struct PlayerSprite2 *s = &part->base.s;
  struct SpriteTransformData *tr = &part->base.transform;
  struct StageCamera *cam = &gStageCamera;
  s32 screenX, screenY;

  part->unk60 = (part->unk68 * ((s16)gSineTable[(parent->unk70 >> 6) + 0x100] >> 6) -
                 part->unk6C * ((s16)gSineTable[parent->unk70 >> 6] >> 6)) >>
                8;
  part->unk64 = (part->unk68 * ((s16)gSineTable[parent->unk70 >> 6] >> 6) +
                 part->unk6C * ((s16)gSineTable[(parent->unk70 >> 6) + 0x100] >> 6)) >>
                8;
  part->base.unk50 = part->unk60 + parent->base.unk50;
  part->base.unk54 = part->unk64 + parent->base.unk54;
  part->unk70 = part->unk76 + parent->unk70;
  screenX = (part->base.unk50 >> 8) - cam->x;
  screenY = (part->base.unk54 >> 8) - cam->y;
  tr->x = screenX;
  tr->y = screenY;
  tr->rotation = part->unk70 >> 6;
  s->frameFlags &= ~0x1F;
  s->frameFlags |= (u8)((gOamMatrixIndex++) | 0x20);
  UpdateSpriteAnimation((struct Sprite *)s);
  TransformSprite((struct Sprite *)s, tr);
  DisplaySprite((struct Sprite *)s);

  switch (boss->state) {
    case 2:
      StepAngleToward(&part->unk76, 0, 512);
      break;
    case 8:
    case 9:
      StepAngleToward(&part->unk76, 0, 512);
      break;
    case 0:
      StepAngleToward(&part->unk76, 0x2000, 128);
      break;
    case 1:
      StepAngleToward(&part->unk76, 0xE000, 128);
      break;
    case 13:
      StepAngleToward(&part->unk76, 0, 1024);
      break;
    case 14:
      StepAngleToward(&part->unk76, 0x1800, 256);
      break;
    default:
      StepAngleToward(&part->unk76, 0x2000, 256);
      break;
  }
}

/** Task_SuperEggRoboFoot, 0x08051E04: updates either foot segment of Super Egg Robo and levels the foot angle by boss state. */
void Task_SuperEggRoboFoot(void) {
  struct BossSpriteExt *part = TASK_DATA(gCurTask);
  struct BossSpriteExt *parent = (struct BossSpriteExt *)part->base.unk8;
  struct SuperEggRobo *boss = gSuperEggRoboTable.boss;
  struct PlayerSprite2 *s = &part->base.s;
  struct SpriteTransformData *tr = &part->base.transform;
  struct StageCamera *cam = &gStageCamera;
  s32 screenX, screenY;

  part->unk60 = (part->unk68 * ((s16)gSineTable[(parent->unk70 >> 6) + 0x100] >> 6) -
                 part->unk6C * ((s16)gSineTable[parent->unk70 >> 6] >> 6)) >>
                8;
  part->unk64 = (part->unk68 * ((s16)gSineTable[parent->unk70 >> 6] >> 6) +
                 part->unk6C * ((s16)gSineTable[(parent->unk70 >> 6) + 0x100] >> 6)) >>
                8;
  part->base.unk50 = part->unk60 + parent->base.unk50;
  part->base.unk54 = part->unk64 + parent->base.unk54;
  part->unk70 = part->unk76 + parent->unk70;
  screenX = (part->base.unk50 >> 8) - cam->x;
  screenY = (part->base.unk54 >> 8) - cam->y;
  tr->x = screenX;
  tr->y = screenY;
  tr->rotation = part->unk70 >> 6;
  s->frameFlags &= ~0x1F;
  s->frameFlags |= (u8)((gOamMatrixIndex++) | 0x20);
  UpdateSpriteAnimation((struct Sprite *)s);
  TransformSprite((struct Sprite *)s, tr);
  DisplaySprite((struct Sprite *)s);

  switch (boss->state) {
    case 4:
    case 5:
    case 6:
    case 7:
      if (part->unk70 <= 0xFFF) {
        StepAngleToward(&part->unk76, (u16)(-part->unk70), 256);
      } else {
        StepAngleToward(&part->unk76, 0, 256);
      }
      break;
    case 0:
    case 11:
    case 12:
      StepAngleToward(&part->unk76, 0xE000, 256);
      break;
    case 13:
      StepAngleToward(&part->unk76, 0xF800, 1024);
      break;
    case 14:
      StepAngleToward(&part->unk76, 0, 256);
      break;
    case 2:
    case 3:
      break;
    default:
      StepAngleToward(&part->unk76, 0, 256);
      break;
  }
}

/** Task_SuperEggRoboKnee, 0x08051FF8: updates the knee cap sprite attached to Super Egg Robo's right thigh. */
void Task_SuperEggRoboKnee(void) {
  struct BossSpriteExt *part = TASK_DATA(gCurTask);
  struct BossSpriteExt *parent = (struct BossSpriteExt *)part->base.unk8;
  struct PlayerSprite2 *s = &part->base.s;
  struct StageCamera *cam = &gStageCamera;
  s32 screenX, screenY;

  part->base.unk50 = part->unk60 + parent->base.unk50;
  part->base.unk54 = part->unk64 + parent->base.unk54;
  part->unk70 = part->unk76 + parent->unk70;
  screenX = (part->base.unk50 >> 8) - cam->x;
  screenY = (part->base.unk54 >> 8) - cam->y;
  s->x = screenX;
  s->y = screenY;
  UpdateSpriteAnimation((struct Sprite *)s);
  DisplaySprite((struct Sprite *)s);
  StepAngleToward(&part->unk76, 0, 256);
}

/** CreateEntity_SuperEggRobo, 0x0805230C: spawns Super Egg Robo's controller task and initializes its skeleton. */
void CreateEntity_SuperEggRobo(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t;
  struct SuperEggRobo *boss;

  if (gGameMode > 1) {
    SET_MAP_ENTITY_INITIALIZED(me);
    return;
  }

  t = TaskCreate(CODE(Task_SuperEggRoboMain), sizeof(struct SuperEggRobo), 0x2000, 0, NULL);
  boss = TASK_DATA(t);
  boss->base.regionX = regionX;
  boss->base.regionY = regionY;
  boss->base.me = me;
  boss->base.meX = me->x;
  boss->base.id = id;
  SET_MAP_ENTITY_INITIALIZED(me);

  SuperEggRoboInitParts(boss, me);
  gSuperEggRoboTable.boss = boss;
}

/** CreateSuperEggRoboHead, 0x08052440: creates Super Egg Robo's head part task attached to the torso. */
struct BossSpriteExt *CreateSuperEggRoboHead(struct BossSpriteExt *parent, s32 qX, s32 qY, u32 order) {
  struct BossAnimDesc desc;
  struct Task *t;
  struct BossSpriteExt *part;

  desc.anim = 0x299;
  desc.variant = 0;
  desc.tiles = VramMalloc(64);
  t = CreateBossSpriteExtTask(&desc, CODE(Task_SuperEggRoboHead), CODE(TaskDestructor_MoonBossPart));
  part = TASK_DATA(t);
  part->base.unk8 = (s32)parent;
  part->unk68 = qX;
  part->unk6C = qY;
  part->unk72 = 0xFFC0;
  part->base.s.oamFlags = SPRITE_OAM_ORDER(order);
  part->base.s.frameFlags = 0x2000;
  return part;
}

/** CreateSuperEggRoboUpperArm, 0x080524BC: creates one upper arm segment task for Super Egg Robo. */
struct BossSpriteExt *CreateSuperEggRoboUpperArm(struct BossSpriteExt *parent, s32 qX, s32 qY, u32 order) {
  struct BossAnimDesc desc;
  struct Task *t;
  struct BossSpriteExt *part;

  desc.anim = 0x2A2;
  desc.variant = 0;
  desc.tiles = (void *)0x06012E00;
  t = CreateBossSpriteExtTask(&desc, CODE(Task_SuperEggRoboUpperArm), NULL);
  part = TASK_DATA(t);
  part->base.unk8 = (s32)parent;
  part->unk68 = qX;
  part->unk6C = qY;
  part->unk76 = 0;
  part->unk72 = 128;
  part->base.s.oamFlags = SPRITE_OAM_ORDER(order);
  part->base.s.frameFlags = 0x2040;
  part->base.transform.width = 384;
  part->base.transform.height = 384;
  return part;
}

/** CreateSuperEggRoboJoint, 0x08052544: creates an elbow or wrist joint segment task for Super Egg Robo. */
struct BossSpriteExt *CreateSuperEggRoboJoint(struct BossSpriteExt *parent, s32 qX, s32 qY, u32 order) {
  struct BossAnimDesc desc;
  struct Task *t;
  struct BossSpriteExt *part;

  desc.anim = 0x2A2;
  desc.variant = 0;
  desc.tiles = (void *)0x06012E00;
  t = CreateBossSpriteExtTask(&desc, CODE(Task_SuperEggRoboJoint), NULL);
  part = TASK_DATA(t);
  part->base.unk8 = (s32)parent;
  part->unk68 = qX;
  part->unk6C = qY;
  part->base.s.oamFlags = SPRITE_OAM_ORDER(order);
  part->base.s.frameFlags = 0x2000;
  return part;
}

/** CreateSuperEggRoboForearm, 0x080525AC: creates one forearm segment task for Super Egg Robo. */
struct BossSpriteExt *CreateSuperEggRoboForearm(struct BossSpriteExt *parent, s32 qX, s32 qY, u32 order) {
  struct BossAnimDesc desc;
  struct Task *t;
  struct BossSpriteExt *part;

  desc.anim = 0x2A2;
  desc.variant = 0;
  desc.tiles = (void *)0x06012E00;
  t = CreateBossSpriteExtTask(&desc, CODE(Task_SuperEggRoboForearm), NULL);
  part = TASK_DATA(t);
  part->base.unk8 = (s32)parent;
  part->unk72 = 128;
  part->unk68 = qX;
  part->unk6C = qY;
  part->base.s.oamFlags = SPRITE_OAM_ORDER(order);
  part->base.s.frameFlags = 0x2040;
  part->base.transform.width = 320;
  part->base.transform.height = 320;
  return part;
}

/** CreateSuperEggRoboHand, 0x08052628: creates one hand segment task for Super Egg Robo. */
struct BossSpriteExt *CreateSuperEggRoboHand(struct BossSpriteExt *parent, s32 qX, s32 qY, u32 order) {
  struct BossAnimDesc desc;
  struct Task *t;
  struct BossSpriteExt *part;

  desc.anim = 0x2A1;
  desc.variant = 0;
  desc.tiles = (void *)0x06012600;
  t = CreateBossSpriteExtTask(&desc, CODE(Task_SuperEggRoboHand), NULL);
  part = TASK_DATA(t);
  part->base.unk8 = (s32)parent;
  part->unk68 = qX;
  part->unk6C = qY;
  part->base.s.oamFlags = SPRITE_OAM_ORDER(order);
  part->base.s.frameFlags = 0x2000;
  return part;
}

/** CreateSuperEggRoboThigh, 0x08052690: creates one thigh segment task for Super Egg Robo. */
struct BossSpriteExt *CreateSuperEggRoboThigh(struct BossSpriteExt *parent, s32 qX, s32 qY,
                                              const struct BossAnimDesc *desc, u32 order) {
  struct Task *t = CreateBossSpriteExtTask(desc, CODE(Task_SuperEggRoboThigh), CODE(TaskDestructor_MoonBossPart));
  struct BossSpriteExt *part = TASK_DATA(t);
  part->base.unk8 = (s32)parent;
  part->unk68 = qX;
  part->unk6C = qY;
  part->unk76 = 0;
  part->unk72 = 256;
  part->base.s.oamFlags = SPRITE_OAM_ORDER(order);
  part->base.s.frameFlags = 0x2000;
  return part;
}

/** CreateSuperEggRoboKnee, 0x080526F0: creates the knee cap overlay task for Super Egg Robo's right leg. */
struct BossSpriteExt *CreateSuperEggRoboKnee(struct BossSpriteExt *parent, s32 qX, s32 qY,
                                             const struct BossAnimDesc *desc, u32 order) {
  struct Task *t = CreateBossSpriteExtTask(desc, CODE(Task_SuperEggRoboKnee), CODE(TaskDestructor_MoonBossPart));
  struct BossSpriteExt *part = TASK_DATA(t);
  part->base.unk8 = (s32)parent;
  part->unk68 = qX;
  part->unk6C = qY;
  part->unk76 = 0;
  part->unk72 = 0;
  part->base.s.oamFlags = SPRITE_OAM_ORDER(order);
  part->base.s.frameFlags = 0x2000;
  return part;
}

/** CreateSuperEggRoboShin, 0x0805274C: creates one shin segment task for Super Egg Robo. */
struct BossSpriteExt *CreateSuperEggRoboShin(struct BossSpriteExt *parent, s32 qX, s32 qY,
                                             const struct BossAnimDesc *desc, u32 order) {
  struct Task *t = CreateBossSpriteExtTask(desc, CODE(Task_SuperEggRoboShin), CODE(TaskDestructor_MoonBossPart));
  struct BossSpriteExt *part = TASK_DATA(t);
  part->base.unk8 = (s32)parent;
  part->unk68 = qX;
  part->unk6C = qY;
  part->unk76 = 0;
  part->unk72 = 128;
  part->base.s.oamFlags = SPRITE_OAM_ORDER(order);
  part->base.s.frameFlags = 0x2000;
  return part;
}

/** CreateSuperEggRoboFoot, 0x080527A8: creates one foot segment task for Super Egg Robo. */
struct BossSpriteExt *CreateSuperEggRoboFoot(struct BossSpriteExt *parent, s32 qX, s32 qY,
                                             const struct BossAnimDesc *desc, u32 order) {
  struct Task *t = CreateBossSpriteExtTask(desc, CODE(Task_SuperEggRoboFoot), CODE(TaskDestructor_MoonBossPart));
  struct BossSpriteExt *part = TASK_DATA(t);
  part->base.unk8 = (s32)parent;
  part->unk68 = qX;
  part->unk6C = qY;
  part->unk76 = 0;
  part->unk72 = 128;
  part->base.s.oamFlags = SPRITE_OAM_ORDER(order);
  part->base.s.frameFlags = 0x2000;
  return part;
}

/** CreateSuperEggRoboBody, 0x08052804: creates Super Egg Robo's rotating BG torso task. */
struct BossSpriteExt *CreateSuperEggRoboBody(struct SuperEggRobo *boss, s32 qX, s32 qY, u32 order) {
  struct BossAnimDesc desc;
  struct Task *t;
  struct BossSpriteExt *part;

  desc.anim = 0x29A;
  desc.variant = 0;
  desc.tiles = (void *)0x06004040;
  t = CreateBossSpriteExtTask(&desc, CODE(Task_SuperEggRoboBody), NULL);
  part = TASK_DATA(t);
  part->base.unk8 = (s32)boss;
  part->unk60 = qX;
  part->unk64 = qY;
  part->unk72 = 0;
  part->base.s.oamFlags = SPRITE_OAM_ORDER(order);
  part->base.s.frameFlags = 0x2000;
  return part;
}
