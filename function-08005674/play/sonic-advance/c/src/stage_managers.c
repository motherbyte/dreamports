// Player spawning, player state reset, rings scatter, rings manager, and entities manager setup in C.
#include "malloc.h"
#include "stage_init.h"
#include "time.h"

extern const s16 gUnknown_084A6DEC[][2];
extern const s16 gUnknown_084A6E34[][4][2];
extern struct PlayerSpriteInfo gUnknown_03005BE0;
extern struct PlayerSpriteInfo gUnknown_03005B90;
extern struct PlayerSpriteInfo gUnknown_03005C30;
extern struct PlayerSpriteInfo gUnknown_03005B40;
extern const u32 *const gUnknown_080B7F4C[];
extern const u32 *const gUnknown_080B7F94[];
extern const u32 *const gUnknown_080B7FDC[];
extern const u32 *const gUnknown_080B8024[];
extern const void *gUnknown_02033008;
extern const u32 *gUnknown_0203300C;

void Task_RingsScatterMulti(void);
void TaskDestructor_RingsScatter(struct Task *t);
void EwramFree(void *p);
void Task_RingsManager(void);
void TaskDestructor_RingsManager(struct Task *t);
void Task_EntitiesManager(void);
void TaskDestructor_EntitiesManager(struct Task *t);

#define SIO_ID ((REG_READ32(REG_SIOCNT) << 26) >> 30)

/** InitPlayer, 0x080421E8: assigns character, player ID, spawn coordinates, and sprite info buffers. */
void InitPlayer(s32 character, s32 level, u32 id, struct StagePlayer *player) {
#ifndef MATCHING
  // where the original's last run starts: a team's place has it start two instructions in
  u32 last = gGameMode == 5 && level != 16 ? 0x080423A6 : 0x080423A2;
#endif
  player->playerId = id;
  player->character = character;
#ifndef MATCHING
  if (gGameMode > 3) TIME(0x080421E8, 0x0804220E, 0x08042235, IW, IW, IW, IW);
#endif

  if (gGameMode <= 3) {
    player->spawnX = gUnknown_084A6DEC[level][0];
    player->spawnY = gUnknown_084A6DEC[level][1];
    TIME(0x080421E8, 0x0804222A, 0x080423A3, IW, IW, IW, IW, ROM, IW, ROM, IW);
  } else if (gGameMode == 4) {
    u32 sioId = SIO_ID;
    player->spawnX = gUnknown_084A6E34[level - 14][sioId][0];
    player->spawnY = gUnknown_084A6E34[level - 14][sioId][1];
    TIME(0x08042234, 0x08042262, 0x080423A3, 0x04000128, ROM, IW, ROM, IW);
  } else if (gGameMode == 5) {
    u32 sioId = SIO_ID;
    TIME(0x08042234, 0x08042236, 0x0804226D);
    if (level == 16) {
      player->spawnX = gUnknown_084A6E34[level - 14][SIO_ID][0];
      TIME(0x0804226C, 0x080422A6, 0x080423A1, 0x04000128, 0x04000128, ROM, IW, 0x04000128, ROM);
      player->spawnY = gUnknown_084A6E34[level - 14][SIO_ID][1];
      // the original's run goes on, split here where the C's ways meet again
      TIME(0x080423A0, 0x080423A0, 0x080423A3, IW);
    } else {
      s32 team = (s32)(gMultiplayerConnections & (0x10 << sioId)) >> (sioId + 4);
      s32 count = 0;
      u32 i;
      TIME(0x0804226C, 0x0804227A, 0x080422B1, 0x04000128);
      // split where the C's loop starts its first time round
      TIME(0x080422B0, sioId != 0 ? 0x080422DE : 0x080422D8, sioId != 0 ? 0x080422E1 : 0x080422F7, IW);
      for (i = 0; i < sioId; i++) {
        if (((s32)(gMultiplayerConnections & (0x10 << i)) >> (i + 4)) == team) {
          count++;
          TIME(0x080422E0, 0x080422F4, i + 1 < sioId ? 0x080422E1 : 0x080422F7);
        }
#ifndef MATCHING
        else {
          TIME(0x080422E0, 0x080422EC, 0x080422F1);
          TIME(0x080422F0, 0x080422F4, i + 1 < sioId ? 0x080422E1 : 0x080422F7);
        }
#endif
      }
      if (team == 0) {
        count = -count;
      }
#ifndef MATCHING
      else {
        TIME(0x080422F6, 0x080422F8, 0x080422FD);
      }
#endif
      player->spawnX = gUnknown_084A6E34[level - 14][team][0] + count * 24;
      player->spawnY = gUnknown_084A6E34[level - 14][team][1];
      TIME(team == 0 ? 0x080422F6 : 0x080422FC, 0x08042322, 0x080423A7, ROM, IW, ROM, IW);
    }
  } else {
    TIME(0x08042234, 0x08042236, 0x0804226D);
    TIME(0x0804226C, 0x0804226E, 0x0804232D);
    switch ((s32)SIO_ID) {
      case 0:
        TIME(0x0804232C, 0x0804233E, 0x08042353, 0x04000128);
        player->spawnX = 232;
        TIME(0x08042352, 0x08042360, 0x080423A1, IW);
        player->spawnY = 0x33D;
        // the original's run goes on, split here where the C's ways meet again
        TIME(0x080423A0, 0x080423A0, 0x080423A3, IW);
        break;
      case 1:
        TIME(0x0804232C, 0x08042336, 0x08042369, 0x04000128);
        player->spawnX = 0x631;
        TIME(0x08042368, 0x08042376, 0x080423A1, IW);
        player->spawnY = 0x39E;
        TIME(0x080423A0, 0x080423A0, 0x080423A3, IW);
        break;
      case 2:
        TIME(0x0804232C, 0x0804233A, 0x08042349, 0x04000128);
        TIME(0x08042348, 0x0804234A, 0x08042381);
        player->spawnX = 232;
        TIME(0x08042380, 0x08042390, 0x080423A1, IW);
        player->spawnY = 348;
        TIME(0x080423A0, 0x080423A0, 0x080423A3, IW);
        break;
      case 3:
        TIME(0x0804232C, 0x0804233A, 0x08042349, 0x04000128);
        TIME(0x08042348, 0x0804234E, 0x08042393);
        player->spawnX = 0x631;
        player->spawnY = 0x117;
        TIME(0x08042392, 0x080423A0, 0x080423A3, IW, IW);
        break;
    }
  }

  player->unk6C = 0;
  player->unk4C = 0;
  if (id == 0) {
    player->bodySprite = &gUnknown_03005BE0;
    player->tailSprite = &gUnknown_03005B90;
    TIME(last, 0x080423BC, 0x080423DB, IW, IW, IW, IW);
    TIME(0x080423DA, 0x080423E8, BACK);
  } else {
    TIME(last, 0x080423B2, 0x080423D1, IW, IW);
    player->bodySprite = &gUnknown_03005C30;
    player->tailSprite = &gUnknown_03005B40;
    TIME(0x080423D0, 0x080423E8, BACK, IW, IW);
  }
}

/** PlayerResetSpriteBuffers, 0x080423F4: resets a player's physics, timers, animation state, and character union. */
void PlayerResetSpriteBuffers(struct StagePlayer *p) {
  u16 keys;
  s32 i;
  u32 *ptr;
#ifndef MATCHING
  // whether the run went on through the saved time's two stores, where the test of the character's run then starts
  int kept = 0;
#endif

  p->x = p->spawnX << 8;
  p->y = p->spawnY << 8;
  keys = gUnknown_030060E0[0];
  keys |= gUnknown_030060E0[1];
  p->unk38 = keys;
  p->unk3A = keys;
  p->speedAirX = 0;
  p->speedAirY = 0;
  p->speedGroundX = 0;
  p->moveState = 0x200000;
  p->unk14 = 0;
  p->unkE = 6;
  p->unkF = 14;
  p->unk15 = 120;
  p->unk16 = 0;
  p->unk19 = 0;
  p->unk18 = 0;
  p->unk27 = 1;
  p->unk2C = 0x480;
  p->unk30 = 8;
  p->unk34 = 96;
  p->unk40 = 0;
  p->unk41 = 0;
  p->anim = 0xFFFF;
  p->variant = -1;
  p->unk1C = 0;
  p->unk1E = 0;
  p->unk20 = 0;
  p->unk22 = 0;
  p->unk28 = 0;
  p->itemEffect = 0;
  p->unk1A = 0;
  p->unk46 = 360;
  p->unk52 = 0;
  p->unk50 = 0;
  p->unk56 = 0x100;
  p->unk54 = 0x100;
  p->unk58 = 0;
  p->unk3D = 0;
  p->unk3E = 0;
  p->unk3F = 0;
  p->unk5A = 30;
  p->unk5B = 60;
  p->unk5C = 10;

  ptr = (u32 *)p->unk6D;
  i = 3;
  do {
    *ptr++ = 0;
#ifndef MATCHING
    // the last time round, the run goes on past the loop, and is timed below
    if (i == 3) {
      TIME(0x080423F4, 0x080424D6, 0x080424CF, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW,
           IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW,
           IW, IW);
    } else if (i != 0) {
      TIME(0x080424CE, 0x080424D6, 0x080424CF, IW);
    }
#endif
  } while (i-- != 0);

  p->unk6D[0] = 127;

  if (p->playerId == 0 && gGameMode <= 1) {
    if (gUnknown_03005034 > 0x8C9F) {
      gUnknown_03004FE4 = 0;
      gUnknown_03005034 = 0;
      p->unk4C = 0;
      TIME(0x080424CE, 0x08042508, 0x0804252F, IW, IW, IW, IW, IW, IW, IW, IW);
    } else {
      TIME(0x080424CE, 0x080424FC, 0x08042525, IW, IW, IW, IW, IW);
      gUnknown_03004FE4 = p->unk4C;
      gUnknown_03005034 = p->unk4C;
#ifndef MATCHING
      kept = 1;
#endif
    }
  }
#ifndef MATCHING
  else if (p->playerId != 0) {
    TIME(0x080424CE, 0x080424EA, 0x0804252F, IW, IW, IW);
  } else {
    TIME(0x080424CE, 0x080424F2, 0x0804252F, IW, IW, IW, IW);
  }
  {
    // the test of the character: 1 goes first, then above 1, then 0, and a negative one goes past them all
    s8 c = p->character;
    u32 to = c == 1 ? 0x08042538 : c > 1 ? 0x0804253C : c == 0 ? 0x08042540 : 0x08042542;
    u32 next = c == 1 ? 0x08042563 : c > 1 ? 0x08042549 : c == 0 ? 0x08042553 : 0x0804258F;
    if (kept) {
      TIME(0x08042524, to, next, IW, IW, IW, IW);
    } else {
      TIME(0x0804252E, to, next, IW);
    }
  }
#endif

  switch (p->character) {
    case 0:
      p->charState.sonic.unk80 = 0;
      p->charState.sonic.unk82 = 0;
      p->charState.sonic.unk84 = 0;
      TIME(0x08042552, 0x08042560, 0x0804258F, IW, IW, IW);
      break;
    case 1:
      p->charState.tails.unk80 = 0;
      p->charState.tails.unk84 = 0;
      p->charState.tails.unk81 = 0;
      TIME(0x08042562, 0x08042572, 0x0804258F, IW, IW, IW);
      break;
    case 2:
      TIME(0x08042548, 0x0804254A, 0x08042575);
      p->charState.knuckles.unk80 = 0;
      p->charState.knuckles.unk81 = 0;
      p->charState.knuckles.unk82 = 0;
      TIME(0x08042574, 0x08042584, 0x0804258F, IW, IW, IW);
      break;
    case 3:
      TIME(0x08042548, 0x0804254E, 0x08042587);
      p->charState.amy.unk80 = 0;
      // the original's run goes on to the return, split here where the C's ways meet again
      TIME(0x08042586, 0x0804258C, 0x0804258F, IW);
      break;
#ifndef MATCHING
    default:
      if (p->character > 3) TIME(0x08042548, 0x08042550, 0x0804258F);
      break;
#endif
  }
  TIME(0x0804258E, 0x0804258E, BACK);
}

/** CreateRingsScatterTask, 0x080409C4: spawns the scattered-rings task and initializes its sprite and ring pool. */
void CreateRingsScatterTask(void) {
  struct Task *t;
  struct RingsScatter *rs;
  u16 *rings;

  if (gGameMode > 1) {
    TIME(0x080409C4, 0x080409D4, 0x080409E9, IW);
    TIME(0x080409E8, 0x080409F6, 0x08001589);
    gRingsScatterTask = t = TaskCreate(CODE(Task_RingsScatterMulti), sizeof(struct RingsScatter), 0x2001, 0, CODE(TaskDestructor_RingsScatter));
  } else {
    TIME(0x080409C4, 0x080409CE, 0x080409E5, IW);
    TIME(0x080409E4, 0x080409F6, 0x08001589);
    gRingsScatterTask = t = TaskCreate(CODE(PlayerCollisionDispatch), sizeof(struct RingsScatter), 0x2001, 0, CODE(TaskDestructor_RingsScatter));
  }

  rs = TASK_DATA(t);
  rs->s.x = 0;
  rs->s.y = 0;
  rs->s.graphics.dest = (void *)0x06011D00;
  rs->s.oamFlags = 0x500;
  rs->s.graphics.size = 0;
  rs->s.graphics.anim = 0x2C3;
  rs->s.variant = 0;
  rs->s.animCursor = 0;
  rs->s.qAnimDelay = 0;
  rs->s.prevVariant = 0xFF;
  rs->s.animSpeed = 0x20;
  rs->s.palId = 0;
  rs->s.frameFlags = 0x2000;
  rs->unk336 = 0;

  if (gCurrentLevel != 13) {
    rs->unk334 = 0xE0;
    TIME(0x080409F8, 0x08040A60, 0x08040AAB, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
    rs->unk330 = 18;
  } else {
    TIME(0x080409F8, 0x08040A50, 0x08040A9D, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
    rs->unk334 = 0xE0;
    // the original's run goes on, split here where the C's ways meet again
    TIME(0x08040A9C, 0x08040AA8, 0x08040AAB, IW);
    rs->unk330 = 7;
  }

  rings = rs->rings;
  DMA3_FILL16(0, rings, sizeof(rs->rings));
  TIME(0x08040AAA, 0x08040AC8, BACK, IW, IW, DMA3);
}

/** CreateStageRingsManager, 0x08007D30: spawns the stage rings manager task and decompresses the level's rings layout. */
void CreateStageRingsManager(void) {
  struct Task *t;
  void *buf;
  struct Sprite *s;

  if (gGameMode != 6) {
    TIME(0x08007D30, 0x08007D4C, 0x08001589, IW);
    t = TaskCreate(CODE(Task_RingsManager), sizeof(struct RingsManager), 0x2000, 0, CODE(TaskDestructor_RingsManager));
    TIME(0x08007D4E, 0x08007D64, 0x08006A89, IW, ROM, ROM);
    buf = EwramMalloc((*gUnknown_080B7F4C[gCurrentLevel]) >> 8);
    TIME(0x08007D66, 0x08007D76, 0x080997FD, IW, ROM);
    RLUnCompWram(gUnknown_080B7F4C[gCurrentLevel], buf);
    TIME(0x08007D78, 0x08007D78, 0x08007DC1);
  } else {
    TIME(0x08007D30, 0x08007D3A, 0x08007D91, IW);
    TIME(0x08007D90, 0x08007DA0, 0x08001589);
    t = TaskCreate(CODE(Task_RingsManager), sizeof(struct RingsManager), 0x2000, 0, NULL);
    buf = (void *)(0x0203F000 + ((((*gUnknown_0203300C >> 8) + 3) >> 2) << 4));
    TIME(0x08007DA2, 0x08007DBE, 0x080997FD, EW, (u32)gUnknown_0203300C, EW);
    RLUnCompWram(gUnknown_02033008, buf);
  }

  *(void **)((u8 *)TASK_DATA(t) + 0x30) = buf;
  s = TASK_DATA(t);
  s->x = 0;
  s->y = 0;
  s->graphics.dest = (void *)0x06011D00;
  s->oamFlags = 0x500;
  s->graphics.size = 0;
  s->graphics.anim = 0x2C3;
  s->variant = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = 0x10;
  s->palId = 0;
  s->frameFlags = 0x2000;
  TIME(0x08007DC0, 0x08007E14, BACK, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
}

/** CreateEntitiesManager, 0x08008784: spawns the stage entities manager task and decompresses interactables, items, and enemies. */
void CreateEntitiesManager(void) {
  struct Task *t;
  struct EntitiesManager *em;
  void *buf;

  if (gGameMode != 6) {
    TIME(0x08008784, 0x0800879C, 0x080087B5, IW);
    TIME(0x080087B4, 0x080087BC, 0x08001589);
    t = TaskCreate(CODE(Task_EntitiesManager), sizeof(struct EntitiesManager), 0x2000, 0, CODE(TaskDestructor_EntitiesManager));
  } else {
    TIME(0x08008784, 0x08008792, 0x080087AD, IW);
    TIME(0x080087AC, 0x080087BC, 0x08001589);
    t = TaskCreate(CODE(Task_EntitiesManager), sizeof(struct EntitiesManager), 0x2000, 0, NULL);
  }

  em = TASK_DATA(t);

  if (gGameMode != 6) {
    TIME(0x080087BE, 0x080087E6, 0x08006A89, IW, IW, IW, ROM, ROM);
    buf = EwramMalloc((*gUnknown_080B7F94[gCurrentLevel]) >> 8);
    TIME(0x080087E8, 0x080087F8, 0x080997FD, IW, ROM);
    RLUnCompWram(gUnknown_080B7F94[gCurrentLevel], buf);
    em->IA = buf;

    TIME(0x080087FA, 0x0800880E, 0x08006A89, IW, IW, ROM, ROM);
    buf = EwramMalloc((*gUnknown_080B7FDC[gCurrentLevel]) >> 8);
    TIME(0x08008810, 0x08008820, 0x080997FD, IW, ROM);
    RLUnCompWram(gUnknown_080B7FDC[gCurrentLevel], buf);
    em->items = buf;

    TIME(0x08008822, 0x08008836, 0x08006A89, IW, IW, ROM, ROM);
    buf = EwramMalloc((*gUnknown_080B8024[gCurrentLevel]) >> 8);
    TIME(0x08008838, 0x08008848, 0x080997FD, IW, ROM);
    RLUnCompWram(gUnknown_080B8024[gCurrentLevel], buf);
    em->enemies = buf;
    TIME(0x0800884A, 0x0800884C, 0x08008877, IW);
  } else {
    TIME(0x080087BE, 0x080087D0, 0x08008869, IW, IW);
    buf = (void *)0x0203F000;
    TIME(0x08008868, 0x08008872, 0x080997FD, EW);
    RLUnCompWram(gUnknown_0203300C, buf);
    em->IA = buf;
    // the original's run goes on, split here where the C's ways meet again
    TIME(0x08008874, 0x08008874, 0x08008877, IW);
  }

  em->prevCamX = gStageCamera.x;
  em->prevCamY = gStageCamera.y;
  em->unk10 = 1;
  gEntitiesManagerTask = t;
  TIME(0x08008876, 0x08008894, BACK, IW, IW, IW, IW, IW, IW);
}

/** TaskDestructor_EntitiesManager, 0x08009684: the entities manager gone, its three layouts give back their memory
 *  and none is kept. */
void TaskDestructor_EntitiesManager(struct Task *t) {
  struct EntitiesManager *em = TASK_DATA(t);

  TIME(0x08009684, 0x08009692, 0x08006AE9, IW, IW);
  EwramFree(em->IA);
  TIME(0x08009694, 0x08009698, 0x08006AE9, IW);
  EwramFree(em->items);
  TIME(0x0800969A, 0x0800969E, 0x08006AE9, IW);
  EwramFree(em->enemies);
  gEntitiesManagerTask = NULL;
  TIME(0x080096A0, 0x080096AA, BACK, IW);
}

/** TaskDestructor_RingsManager, 0x0800876C: the rings manager gone, its rings' layout gives back its memory. */
void TaskDestructor_RingsManager(struct Task *t) {
  TIME(0x0800876C, 0x08008778, 0x08006AE9, IW, IW);
  EwramFree(*(void **)((u8 *)TASK_DATA(t) + 0x30));
  TIME(0x0800877A, 0x0800877C, BACK);
}

/** TaskDestructor_RingsScatter, 0x08041FEC: the scattered rings' task gone, none is kept. */
void TaskDestructor_RingsScatter(struct Task *t) {
  gRingsScatterTask = NULL;
  TIME(0x08041FEC, 0x08041FF2, BACK, IW);
}
