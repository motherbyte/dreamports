// The spin dash, its dust and what the camera does in the air, in C.
#include "stage_init.h"
#include "sprite.h"
#include "malloc.h"
#include "time.h"
#include "time_told.h"

struct MP2KPlayerState;
void m4aMPlayImmInit(struct MP2KPlayerState *mplayInfo);
void m4aMPlayPitchControl(struct MP2KPlayerState *mplayInfo, u16 trackBits, s16 pitch);

/** A player of the stage's sound, and the song each sound is, as the cartridge lists them. */
struct SpindashMPlayEntry {
  /* 0x00 */ struct MP2KPlayerState *info;
  /* 0x04 */ void *track;
  /* 0x08 */ u8 unk8;
  /* 0x0A */ u16 unkA;
};

struct SpindashSongEntry {
  /* 0x00 */ const void *header;
  /* 0x04 */ u16 ms;
  /* 0x06 */ u16 me;
};

extern const struct SpindashMPlayEntry gStageMPlayTable[];
extern const struct SpindashSongEntry gStageSongTable[];
// how fast a spin dash lets go, by how far it was revved: on land and under water
extern const s16 gUnknown_084A7084[];
extern const s16 gUnknown_084A7096[];

void PlayerSetHeight(struct StagePlayer *p, s32 height);
void PlayerClampToStageBounds(struct StagePlayer *p);
void PlayerFloorCollision(struct StagePlayer *p);
void PlayerUpdateAirInput(struct StagePlayer *p);
void PlayerUpdateAirTimer(struct StagePlayer *p);
struct Task *PlayerCreateSpindashDust(void);
void Task_SpindashDust(void);
void Task_SpindashDustRevved(void);
void TaskDestructor_SpindashDust(struct Task *t);

/** PlayerCreateSpindashDust, 0x08040614: the dust a spin dash kicks up, a sprite task of its own. */
struct Task *PlayerCreateSpindashDust(void) {
  struct Task *t = TaskCreate(CODE(Task_SpindashDust), sizeof(struct Sprite), 0x4001, 0, CODE(TaskDestructor_SpindashDust));
  struct Sprite *s = TASK_DATA(t);

  s->graphics.dest = VramMalloc(20);
  s->graphics.size = 0;
  s->graphics.anim = 746;
  s->variant = 0;
  s->prevVariant = 0xFF;
  s->oamFlags = 0x200;
  s->qAnimDelay = 0;
  s->animSpeed = 16;
  s->palId = 0;
  s->frameFlags = 0x2000;
  return t;
}

/** Task_SpindashDust, 0x08040698: a frame of the spin dash's dust at the player's feet, gone once the dash is let go or the player is: the
 *  bigger dust, and its own task, once the dash is revved past two. */
void Task_SpindashDust(void) {
  struct StagePlayer *p = &gStagePlayer;
  struct Sprite *s;
  struct StageCamera *cam;
  s32 offsetY;
  u32 dashing;

#ifndef MATCHING
  TIME(0x08040698, 0x080406A0, p->spriteTask == NULL ? 0x080406B1u : 0x080406A3u, IW);
  if (p->spriteTask != NULL) TIME(0x080406A2, 0x080406AE, (p->moveState & 0x480) == 0x400 ? 0x080406C5u : 0x080406B1u,
                                  IW);
#endif
  if (p->spriteTask == NULL || (dashing = p->moveState & 0x480) != 0x400) {
    TIME(0x080406B0, 0x080406B6, 0x08001621u, IW);
    TaskDestroy(gCurTask);
    TIME(0x080406B8, 0x080406B8, 0x0804077Du);
    TIME(0x0804077C, 0x08040780, BACK);
    return;
  }

  s = TASK_DATA(gCurTask);
  TIME(0x080406C4, 0x080406DA, (s16)p->unk16 <= 0x200 ? 0x080406F7u : 0x080406DDu, IW, IW, IW);
  if ((s16)p->unk16 > 0x200) {
    TIME(0x080406DC, 0x080406F4, 0x080406F7u, IW, IW, IW, IW, IW);
    s->graphics.anim = 747;
    s->variant = 0;
    s->prevVariant = 0xFF;
    gCurTask->main = CODE(Task_SpindashDustRevved);
  }

  cam = &gStageCamera;
  offsetY = p->unkF;
#ifndef MATCHING
  TIME(0x080406F6, 0x08040706, !(gStageFlags & 0x80) ? 0x0804070Bu : 0x08040709u, IW, IW);
  if (gStageFlags & 0x80) TIME(0x08040708, 0x08040708, 0x0804070Bu);
#endif
  if (gStageFlags & 0x80) offsetY = -offsetY;
  s->x = (p->x >> 8) - cam->x;
  s->y = (p->y >> 8) + offsetY - cam->y;

  TIME(0x0804070A, 0x08040728, p->moveState & 1 ? 0x08040749u : 0x0804072Bu, IW, IW, IW, IW, IW, IW, IW);
  if (!(p->moveState & 1)) {
    TIME(0x0804072A, 0x0804072E, 0x0804074Fu, IW);
    s->frameFlags |= 0x400;
  } else {
    TIME(0x08040748, 0x0804074C, 0x0804074Fu, IW);
    s->frameFlags &= ~0x400;
  }

  TIME(0x0804074E, 0x08040758, !(gStageFlags & 0x80) ? 0x08040769u : 0x0804075Bu, IW, IW);
  if (gStageFlags & 0x80) {
    TIME(0x0804075A, 0x08040762, 0x0804076Fu, IW);
    s->frameFlags |= 0x800;
  } else {
    TIME(0x08040768, 0x0804076C, 0x0804076Fu, IW);
    s->frameFlags &= ~0x800;
  }

  TIME(0x0804076E, 0x08040774, 0x080034CDu, IW);
  UpdateSpriteAnimation(s);
  TIME(0x08040776, 0x0804077A, 0x08004159u);
  DisplaySprite(s);
  TIME(0x0804077C, 0x08040780, BACK);
}

/** Task_SpindashDustRevved, 0x08040788: the same for the bigger dust of a dash revved past two, back to the small one when the rev
 *  has fallen away. */
void Task_SpindashDustRevved(void) {
  struct StagePlayer *p = &gStagePlayer;
  struct Sprite *s;
  struct StageCamera *cam;
  s32 offsetY;
  u32 dashing;

#ifndef MATCHING
  TIME(0x08040788, 0x08040790, p->spriteTask == NULL ? 0x080407A1u : 0x08040793u, IW);
  if (p->spriteTask != NULL) TIME(0x08040792, 0x0804079E, (p->moveState & 0x480) == 0x400 ? 0x080407B5u : 0x080407A1u,
                                  IW);
#endif
  if (p->spriteTask == NULL || (dashing = p->moveState & 0x480) != 0x400) {
    TIME(0x080407A0, 0x080407A6, 0x08001621u, IW);
    TaskDestroy(gCurTask);
    TIME(0x080407A8, 0x080407A8, 0x0804086Du);
    TIME(0x0804086C, 0x08040870, BACK);
    return;
  }

  s = TASK_DATA(gCurTask);
  TIME(0x080407B4, 0x080407CA, (s16)p->unk16 > 0x200 ? 0x080407E7u : 0x080407CDu, IW, IW, IW);
  if ((s16)p->unk16 <= 0x200) {
    TIME(0x080407CC, 0x080407E4, 0x080407E7u, IW, IW, IW, IW, IW);
    s->graphics.anim = 746;
    s->variant = 0;
    s->prevVariant = 0xFF;
    gCurTask->main = CODE(Task_SpindashDust);
  }

  cam = &gStageCamera;
  offsetY = p->unkF;
#ifndef MATCHING
  TIME(0x080407E6, 0x080407F6, !(gStageFlags & 0x80) ? 0x080407FBu : 0x080407F9u, IW, IW);
  if (gStageFlags & 0x80) TIME(0x080407F8, 0x080407F8, 0x080407FBu);
#endif
  if (gStageFlags & 0x80) offsetY = -offsetY;
  s->x = (p->x >> 8) - cam->x;
  s->y = (p->y >> 8) + offsetY - cam->y;

  TIME(0x080407FA, 0x08040818, p->moveState & 1 ? 0x08040839u : 0x0804081Bu, IW, IW, IW, IW, IW, IW, IW);
  if (!(p->moveState & 1)) {
    TIME(0x0804081A, 0x0804081E, 0x0804083Fu, IW);
    s->frameFlags |= 0x400;
  } else {
    TIME(0x08040838, 0x0804083C, 0x0804083Fu, IW);
    s->frameFlags &= ~0x400;
  }

  TIME(0x0804083E, 0x08040848, !(gStageFlags & 0x80) ? 0x08040859u : 0x0804084Bu, IW, IW);
  if (gStageFlags & 0x80) {
    TIME(0x0804084A, 0x08040852, 0x0804085Fu, IW);
    s->frameFlags |= 0x800;
  } else {
    TIME(0x08040858, 0x0804085C, 0x0804085Fu, IW);
    s->frameFlags &= ~0x800;
  }

  TIME(0x0804085E, 0x08040864, 0x080034CDu, IW);
  UpdateSpriteAnimation(s);
  TIME(0x08040866, 0x0804086A, 0x08004159u);
  DisplaySprite(s);
  TIME(0x0804086C, 0x08040870, BACK);
}

/** TaskDestructor_SpindashDust, 0x08040878: the dust gone, its tiles given back. */
void TaskDestructor_SpindashDust(struct Task *t) {
  struct Sprite *s = TASK_DATA(t);

  VramFree(s->graphics.dest);
}

/** PlayerCheckJump, 0x08044070: the spin dash: crouched, the jump button starts it; while down is held each press revs it
 *  higher and the rev falls slowly away; let go, the player rolls off at the speed it reached. Then the edges of the
 *  level and the floor. */
s32 PlayerCheckJump(struct StagePlayer *p) {
  TIME(0x08044070, 0x08044080, (p->moveState & 0x400) ? 0x080440CDu : 0x08044083u, IW);
  if (!(p->moveState & 0x400)) {
    TIME(0x08044082, 0x0804408C, (s8)p->unk40 != 2 ? 0x0804409Bu : 0x0804408Fu, IW);
    if ((s8)p->unk40 == 2)
      TIME(0x0804408E, 0x08044098, !(p->unk3A & gUnknown_030060E0[0]) ? 0x0804409Bu : 0x080440A5u, IW, IW);
    if ((s8)p->unk40 != 2 || !(p->unk3A & gUnknown_030060E0[0])) {
      TIME(0x0804409A, 0x0804409C, 0x080441FFu);
      TIME(0x080441FE, 0x08044202, BACK);
      return 0;
    }

    p->unk40 = 6;
    TIME(0x080440A4, 0x080440AC, 0x080977E5u, IW);
    m4aSongNumStart(109);
    TIME(0x080440AE, 0x080440B0, 0x08040615u);
    PlayerCreateSpindashDust();
    p->moveState |= 0x400;
#ifdef MATCHING
    {
      // the rev starts from a zero of its own, as the console's compiler wrote it, where this one would store the
      // register the test above left at zero
      s16 none;
      asm("mov %0, #0" : "=r"(none));
      p->unk16 = none;
    }
#else
    p->unk16 = 0;
#endif
    TIME(0x080440B2, 0x080440C2, 0x08045139u, IW, IW, IW);
    PlayerSetHeight(p, 9);
    p->unkE = 6;
    p->unkF = 9;
    TIME(0x080440C4, 0x080440CA, 0x080441F1u, IW, IW);
  } else {
    TIME(0x080440CC, 0x080440D4, p->unk38 & 0x80 ? 0x08044145u : 0x080440D7u, IW);
    if (!(p->unk38 & 0x80)) {
      s32 speed;

      p->moveState &= ~0x400;
#ifndef MATCHING
      TIME(0x080440D6, 0x080440E4, p->moveState & 0x2000 ? 0x080440F5u : 0x080440E7u, IW);
      if (!(p->moveState & 0x2000)) TIME(0x080440E6, 0x080440E8, 0x080440F7u);
      else TIME(0x080440F4, 0x080440F4, 0x080440F7u);
      TIME(0x080440F6, 0x08044110, p->playerId != 0 ? 0x08044119u : 0x08044113u, IW, ROM, IW);
      if (p->playerId == 0) TIME(0x08044112, 0x08044116, 0x08044119u, IW);
      TIME(0x08044118, 0x08044120, !(p->moveState & 1) ? 0x08044125u : 0x08044123u, IW);
      if (p->moveState & 1) TIME(0x08044122, 0x08044122, 0x08044125u);
#endif
      speed = !(p->moveState & 0x2000) ? gUnknown_084A7084[(s16)p->unk16 >> 8] : gUnknown_084A7096[(s16)p->unk16 >> 8];

      if (p->playerId == 0) {
        gStageCamera.unk1C = 10;
      }

      if (p->moveState & 1) {
        speed = -speed;
      }

      p->speedGroundX = speed;
      p->moveState |= 4;
      TIME(0x08044124, 0x08044130, 0x080977E5u, IW, IW);
      m4aSongNumStart(110);
      p->unk40 = 5;
      TIME(0x08044132, 0x0804413A, 0x080441E5u, IW);
    } else {
      s16 rev = p->unk16;
      s16 before = rev;

      TIME(0x08044144, 0x0804414C, before == 0 ? 0x0804415Du : 0x0804414Fu, IW);
      if (before != 0) {
        rev = before - ((rev << 3) >> 8);
        TIME(0x0804414E, 0x08044158, rev > 0 ? 0x0804415Du : 0x0804415Bu);
        if (rev <= 0) {
          TIME(0x0804415A, 0x0804415A, 0x0804415Du);
          rev = 0;
        }
      }

      TIME(0x0804415C, 0x08044166, (s8)p->unk40 == 7 ? 0x0804416Du : 0x08044169u, IW);
      if ((s8)p->unk40 != 7) {
        TIME(0x08044168, 0x0804416A, 0x0804416Du, IW);
        p->unk40 = 6;
      }
      TIME(0x0804416C, 0x08044176, !(p->unk3A & gUnknown_030060E0[0]) ? 0x080441E3u : 0x08044179u, IW, IW);

      if (p->unk3A & gUnknown_030060E0[0]) {
        struct MP2KPlayerState *info;

        TIME(0x08044178, 0x0804417C, 0x080977E5u);
        m4aSongNumStart(109);
        info = gStageMPlayTable[gStageSongTable[109].ms].info;
        TIME(0x0804417E, 0x08044198, 0x080979D5u, ROM, ROM);
        m4aMPlayImmInit(info);
        TIME(0x0804419A, 0x080441A8, 0x080987F5u);
        m4aMPlayPitchControl(info, 0xFFFF, rev & ~0x7F);

        TIME(0x080441AA, 0x080441B0, gGameMode == 6 ? 0x080441C9u : 0x080441B3u, IW);
        if (gGameMode != 6) {
#ifndef MATCHING
          TIME(0x080441B2, 0x080441BE, p->character == 0 ? 0x080441C5u : 0x080441C1u, IW);
          if (p->character != 0) TIME(0x080441C0, 0x080441C2, p->character != 2 ? 0x080441C9u : 0x080441C5u);
#endif
          if (p->character == 0 || p->character == 2) {
            TIME(0x080441C4, 0x080441C6, 0x080441C9u, IW);
            p->unk40 = 7;
          }
        }

        rev += 0x200;
#ifndef MATCHING
        TIME(0x080441C8, 0x080441DC, rev >= 0x800 ? 0x080441E1u : 0x080441DFu);
        if (rev < 0x800) TIME(0x080441DE, 0x080441DE, 0x080441E1u);
        TIME(0x080441E0, 0x080441E0, 0x080441E3u);
#endif
        rev = rev > 0x800 ? rev : 0x800;
      }
      TIME(0x080441E2, 0x080441E2, 0x080441E5u, IW);
      p->unk16 = rev;
    }

    TIME(0x080441E4, 0x080441E8, 0x08047239u);
    PlayerUpdateAirInput(p);
    TIME(0x080441EA, 0x080441EE, 0x0804724Du);
    PlayerUpdateAirTimer(p);
  }

  TIME(0x080441F0, 0x080441F4, 0x08043E8Du);
  PlayerClampToStageBounds(p);
  TIME(0x080441F6, 0x080441FA, 0x0804386Du);
  PlayerFloorCollision(p);
  TIME(0x080441FC, 0x080441FC, 0x080441FFu);
  TIME(0x080441FE, 0x08044202, BACK);
  return 1;
}

/** PlayerUpdateAirInput, 0x08047238: the main player keeps the camera from looking up or down a while. */
void PlayerUpdateAirInput(struct StagePlayer *p) {
  TIME(0x08047238, 0x08047244, p->playerId == 0 ? 0x08047247u : 0x0804724Bu, IW);
  if (p->playerId == 0) {
    p->unk15 = 120;
    TIME(0x08047246, 0x0804724A, BACK, IW);
  }
#ifndef MATCHING
  else {
    TIME(0x0804724A, 0x0804724A, BACK);
  }
#endif
}

/** PlayerUpdateAirTimer, 0x0804724C: for the main player, the camera's look up or down eases back to the middle, two
 *  pixels a frame. */
void PlayerUpdateAirTimer(struct StagePlayer *p) {
  TIME(0x0804724C, 0x08047256, p->playerId == 0 ? 0x08047259u : 0x08047275u, IW);
  if (p->playerId == 0) {
    TIME(0x08047258, 0x08047262, gStageCamera.unk22 > 0 ? 0x08047265u : 0x0804726Du, IW, IW);
    if (gStageCamera.unk22 > 0) {
      gStageCamera.unk22 -= 2;
      TIME(0x08047264, 0x08047266, 0x08047273u);
      TIME(0x08047272, 0x08047274, BACK, IW);
    } else if (gStageCamera.unk22 < 0) {
      gStageCamera.unk22 += 2;
      TIME(0x0804726C, 0x08047274, BACK, IW);
    }
#ifndef MATCHING
    else {
      TIME(0x0804726C, 0x0804726E, 0x08047275u);
      TIME(0x08047274, 0x08047274, BACK);
    }
#endif
  }
#ifndef MATCHING
  else {
    TIME(0x08047274, 0x08047274, BACK);
  }
#endif
}
