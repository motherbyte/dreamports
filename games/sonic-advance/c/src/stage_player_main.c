// The player's own task each frame: its buttons, its moves by character, its sprites and its item timers, in C.
#include "stage_init.h"
#include "extra_hooks.h"
#include "time.h"

struct MP2KPlayerState;
extern struct MP2KPlayerState gMPlayInfo_BGM;
void m4aMPlayTempoControl(struct MP2KPlayerState *mplayInfo, u16 tempo);
void m4aSongNumStop(u16 n);

void Task_PlayerDied(void);
void PlayerTailsMove(struct StagePlayer *p);
void PlayerKnucklesMove(struct StagePlayer *p);
void PlayerAmyMove(struct StagePlayer *p);
void PlayerHandleInputs(struct StagePlayer *p);
void sa2__sub_802486C(struct StagePlayer *p, struct PlayerSpriteInfo *psi);
void sa2__sub_8024B10(struct StagePlayer *p, struct PlayerSpriteInfo *psi);
void sa2__sub_8024F74(struct StagePlayer *p, struct PlayerSpriteInfo *psi);

#ifdef MATCHING
struct PlayerSioBits {
  u16 baudRate : 2;
  u16 si : 1;
  u16 sd : 1;
  u16 id : 2;
  u16 error : 1;
  u16 enable : 1;
  u16 unused_11_8 : 4;
  u16 mode : 2;
  u16 ifEnable : 1;
  u16 unused_15 : 1;
  u16 data;
};
#define PLAYER_SIO_ID (((volatile struct PlayerSioBits *)0x04000128)->id)
#else
#define PLAYER_SIO_ID ((u32)((REG_READ16(REG_SIOCNT) >> 4) & 3))
#endif

/** Task_PlayerMain, 0x080454D8: the player's own task each frame: its death, or its buttons, water and moves, then its
 *  sprites and the timers of the items it has. */
void Task_PlayerMain(void) {
  struct StagePlayer *p = &gStagePlayer;

  TIME(0x080454D8, 0x080454E4, (p->moveState & 0x80) ? 0x080454E7u : 0x0804559Du, IW);
  if (p->moveState & 0x80) {
    struct StageCamera *cam = &gStageCamera;
    gCurTask->main = CODE(Task_PlayerDied);
    p->unk40 = 1;
    p->speedAirX = 0;
    p->unk1C = 2;
    p->itemEffect = 0;
    p->moveState &= ~0x20;
    p->moveState &= ~0x8;
    p->unk28 = 0;
    cam->unk26 |= 3;
    TIME(0x080454E6, 0x08045524, gGameMode <= 1 ? 0x08045527u : 0x08045531u, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW,
         IW, IW);
    if (gGameMode <= 1) {
      gStageFlags |= 1;
      TIME(0x08045526, 0x0804552E, 0x08045531u, IW, IW);
    }

    p->bodySprite->s.frameFlags &= ~0x3000;
    p->bodySprite->s.frameFlags |= 0x1000;
    p->unk54 = 0x100;
    p->unk56 = 0x100;
    TIME(0x08045530, 0x08045552, 0x080978B1u, IW, IW, IW, IW, IW);
    m4aSongNumStop(28);
    TIME(0x08045554, 0x08045558, 0x080978B1u);
    m4aSongNumStop(27);
    TIME(0x0804555A, 0x0804555E, 0x080978B1u);
    m4aSongNumStop(120);

    TIME(0x08045560, 0x0804556C, (s8)p->unk5A < 0 ? 0x0804556Fu : 0x08045595u, IW);
    if ((s8)p->unk5A < 0) {
      TIME(0x0804556E, 0x0804556E, 0x08045575u);
      m4aSongNumStart(192);
      TIME(0x08045574, 0x08045574, 0x080455FDu);
    } else {
      TIME(0x08045594, 0x08045594, 0x0804559Bu);
      m4aSongNumStart(119);
      TIME(0x0804559A, 0x0804559A, 0x080455FDu);
    }
  } else {
    TIME(0x0804559C, 0x080455A0, 0x08045CC9u);
    PlayerHandleInputs(p);
    TIME(0x080455A2, 0x080455A6, 0x08044A39u);
    PlayerWaterUpdate(p);
#ifndef MATCHING
    sa_boost_state(p);
    sa_rush_state(p);
#endif

    TIME(0x080455A8, 0x080455BA, (p->moveState & 0x400000) ? 0x080455FDu : 0x080455BDu, IW);
    if (!(p->moveState & 0x400000)) {
      TIME(0x080455BC, 0x080455C8, p->character == 1 ? 0x080455E7u : 0x080455CBu, IW);
      if (p->character > 1) {
        TIME(0x080455CA, 0x080455CC, 0x080455D5u);
        TIME(0x080455D4, 0x080455D6, p->character == 2 ? 0x080455EFu : 0x080455D9u);
        if (p->character != 2) {
          TIME(0x080455D8, 0x080455DA, p->character == 3 ? 0x080455F7u : 0x080455DDu);
          if (p->character != 3) TIME(0x080455DC, 0x080455DC, 0x080455FDu);
        }
      } else if (p->character < 1) {
        TIME(0x080455CA, 0x080455D0, p->character == 0 ? 0x080455DFu : 0x080455D3u);
        if (p->character != 0) TIME(0x080455D2, 0x080455D2, 0x080455FDu);
      }
      switch (p->character) {
        case 0:
#ifndef MATCHING
          if (sa_trick_step(p)) break;
#endif
          TIME(0x080455DE, 0x080455E2, 0x08047379u);
          PlayerUpdateMovementState(p);
          TIME(0x080455E4, 0x080455E4, 0x080455FDu);
          break;
        case 1:
          TIME(0x080455E6, 0x080455EA, 0x08047B6Du);
          PlayerTailsMove(p);
          TIME(0x080455EC, 0x080455EC, 0x080455FDu);
          break;
        case 2:
          TIME(0x080455EE, 0x080455F2, 0x08048FCDu);
          PlayerKnucklesMove(p);
          TIME(0x080455F4, 0x080455F4, 0x080455FDu);
          break;
        case 3:
          TIME(0x080455F6, 0x080455FA, 0x08049779u);
          PlayerAmyMove(p);
          break;
      }
    }
  }

  TIME(0x080455FC, 0x08045602, 0x08045FD5u, IW);
  sa2__sub_802486C(p, p->bodySprite);
  TIME(0x08045604, 0x0804560A, 0x080462C9u, IW);
  sa2__sub_8024B10(p, p->bodySprite);
  TIME(0x0804560C, 0x08045612, 0x08046AC1u, IW);
  sa2__sub_8024F74(p, p->tailSprite);

  TIME(0x08045614, 0x0804561A, (s8)p->unk40 == 15 ? 0x0804562Bu : 0x0804561Du, IW);
  if ((s8)p->unk40 != 15) {
    TIME(0x0804561C, 0x08045624, (s16)p->unk1C > 0 ? 0x08045627u : 0x0804562Bu, IW, IW);
    if ((s16)p->unk1C > 0) {
      p->unk1C--;
      TIME(0x08045626, 0x08045628, 0x0804562Bu, IW);
    }
  }

  TIME(0x0804562A, 0x0804562E, p->itemEffect == 0 ? 0x080456D1u : 0x08045631u, IW);
  if (p->itemEffect != 0) {
    TIME(0x08045630, 0x08045636, (p->itemEffect & 4) ? 0x08045639u : 0x08045657u);
    if (p->itemEffect & 4) {
      --p->unk20;
      TIME(0x08045638, 0x08045642, p->unk20 == 0 ? 0x08045645u : 0x08045657u, IW, IW);
      if (p->unk20 == 0) {
        TIME(0x08045644, 0x08045648, 0x0804564Fu);
        m4aMPlayTempoControl(&gMPlayInfo_BGM, 0x100);
        p->itemEffect &= ~4;
        TIME(0x0804564E, 0x08045654, 0x08045657u, IW, IW);
      }
    }

    TIME(0x08045656, 0x0804565E, (p->itemEffect & 0x10) ? 0x08045661u : 0x0804567Fu, IW);
    if (p->itemEffect & 0x10) {
      --p->unk20;
      TIME(0x08045660, 0x0804566A, p->unk20 == 0 ? 0x0804566Du : 0x0804567Fu, IW, IW);
      if (p->unk20 == 0) {
        TIME(0x0804566C, 0x08045670, 0x08045677u);
        m4aMPlayTempoControl(&gMPlayInfo_BGM, 0x100);
        p->itemEffect &= ~0x10;
        TIME(0x08045676, 0x0804567C, 0x0804567Fu, IW, IW);
      }
    }

    TIME(0x0804567E, 0x08045686, (p->itemEffect & 2) ? 0x08045689u : 0x080456A3u, IW);
    if (p->itemEffect & 2) {
      --p->unk1E;
      TIME(0x08045688, 0x08045692, p->unk1E == 0 ? 0x08045695u : 0x080456A3u, IW, IW);
      if (p->unk1E == 0) {
        p->itemEffect &= ~2;
        TIME(0x08045694, 0x080456A0, 0x080978B1u, IW, IW);
        m4aSongNumStop(28);
      }
    }

    TIME(0x080456A2, 0x080456AA, (p->itemEffect & 0x20) ? 0x080456ADu : 0x080456D1u, IW);
    if (p->itemEffect & 0x20) {
      --p->unk24;
      TIME(0x080456AC, 0x080456B6, p->unk24 == 0 ? 0x080456B9u : 0x080456D1u, IW, IW);
      if (p->unk24 == 0) {
        p->itemEffect &= ~0x20;
        gDispCnt &= ~0x8000;
        gWinRegs[5] = 0x3F;
        TIME(0x080456B8, 0x080456CE, 0x080456D1u, IW, IW, IW, IW, IW);
      }
    }
  }
  TIME(0x080456D0, 0x080456D4, BACK);
}

/** PlayerHandleInputs, 0x08045CC8: the buttons the player holds and has just pressed, from the pad, swapped about while
 *  the player is confused in multiplayer, and kept in the history of the buttons. */
void PlayerHandleInputs(struct StagePlayer *p) {
  u8 r0, r1, r2;
  u16 input;

  TIME(0x08045CC8, 0x08045CD4, gGameMode <= 1 ? 0x08045D01u : 0x08045CD7u, IW);
  if (gGameMode > 1)
    TIME(0x08045CD6, 0x08045CE6, PLAYER_SIO_ID == gStageCamera.unk3A ? 0x08045D01u : 0x08045CE9u, 0x04000128u, IW);
  if (gGameMode > 1 && PLAYER_SIO_ID != gStageCamera.unk3A) {
    p->unk38 = 0;
    input = 0;
    TIME(0x08045CE8, 0x08045CF0, 0x0804D109u, IW);
    RecordInputHistory(0);
    TIME(0x08045CF2, 0x08045CF2, 0x08045D8Bu);
  } else {
    input = p->unk38;

    TIME(0x08045D00, 0x08045D0C, (p->moveState & 0x200000) ? 0x08045D85u : 0x08045D0Fu, IW, IW);
    if (!(p->moveState & 0x200000)) {
      p->unk38 = gInput;

      TIME(0x08045D0E, 0x08045D18, gGameMode > 1 ? 0x08045D1Bu : 0x08045D6Fu, IW, IW, IW);
      if (gGameMode > 1 && (p->itemEffect & 0x40)) {
        r2 = (p->unk38 & 0xF0) >> 4;
        r1 = (gUnknown_03005120 + p->unk22) & 3;
        TIME(0x08045D1A, 0x08045D28, 0x08045D2Bu, IW);
        TIME(0x08045D2A, 0x08045D3E, r1 == 0 ? 0x08045D41u : 0x08045D43u, IW, IW);
        if (r1 == 0) {
          r1 = 1;
          TIME(0x08045D40, 0x08045D40, 0x08045D43u);
        }

        r2 <<= r1;
        r0 = (r2 >> 4) | r2;
        r2 = r0 << 4;

        p->unk38 = (p->unk38 & ~0xF0) | r2;
        TIME(0x08045D42, 0x08045D60, p->unk22 == 1 ? 0x08045D63u : 0x08045D6Fu, IW, IW);
        if (--p->unk22 == 0) {
          p->itemEffect &= ~0x40;
          TIME(0x08045D62, 0x08045D6C, 0x08045D6Fu, IW, IW);
        }
      } else if (gGameMode > 1) {
        TIME(0x08045D1A, 0x08045D28, 0x08045D6Fu, IW);
      }
      TIME(0x08045D6E, 0x08045D72, 0x0804D109u, IW);
      RecordInputHistory(p->unk38);
      TIME(0x08045D74, 0x08045D74, 0x08045D8Bu);
    } else {
      TIME(0x08045D84, 0x08045D88, 0x0804D109u);
      RecordInputHistory(0);
    }
  }

  input ^= p->unk38;
  input &= p->unk38;
  p->unk3A = input;

  TIME(0x08045D8A, 0x08045D9A, (p->unk38 & 0x30) ? 0x08045D9Du : 0x08045DA3u, IW, IW);
  if (p->unk38 & 0x30) {
    p->unk38 &= ~0xC0;
    TIME(0x08045D9C, 0x08045DA0, 0x08045DA3u, IW);
  }

  TIME(0x08045DA2, 0x08045DAA, (p->unk3A & 0x30) ? 0x08045DADu : 0x08045DB3u, IW);
  if (p->unk3A & 0x30) {
    p->unk3A &= ~0xC0;
    TIME(0x08045DAC, 0x08045DB0, 0x08045DB3u, IW);
  }
  TIME(0x08045DB2, 0x08045DB6, BACK);
}
