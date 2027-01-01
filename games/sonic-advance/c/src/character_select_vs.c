// The character select in a game over the link, once this player has picked: waiting for the others, handing the
// choice back when someone quicker has the same character, and going on once every console has a different one.
#include "core.h"
#include "save.h"
#include "sprite.h"
#include "stage.h"
#include "task.h"
#include "time.h"
#include "time_link.h"
#include "time_memset.h"
#include "ui.h"

#define IS_MULTI_PLAYER (gGameMode > 1)
#define SIO_PARENT 0x80
// how many frames a console may say nothing before the link counts as lost
#define MAX_SILENT_FRAMES 180

// what a console says of this screen: choosing, picked, everyone has picked, and how far each player's save goes
#define PACKET_CHOOSING 0x20
#define PACKET_PICKED 0x21
#define PACKET_ALL_PICKED 0x22
#define PACKET_LEVELS 0x23

/** What the consoles send each other here: what it is, the character, and how many levels their save has open. */
struct CharSelectPacket {
  /* 0x00 */ u16 kind;
  /* 0x02 */ u8 character;
  /* 0x03 */ u8 unlockedLevels;
  /* 0x04 */ u8 filler4[16];
};

#define gCharSelectSend (*(struct CharSelectPacket *)gMultiSioSend)
#define gCharSelectRecv ((struct CharSelectPacket *)gMultiSioRecv)

/** This console's place on the link, 0 to 3, as its serial port says it. */
#ifdef MATCHING
struct SioMultiCntBits {
  u32 baudRate : 2;
  u32 si : 1;
  u32 sd : 1;
  u32 id : 2;
  u32 error : 1;
  u32 enable : 1;
  u32 unused : 6;
  u32 intrEnable : 1;
};
#define SIO_MULTI_ID (((volatile struct SioMultiCntBits *)0x04000128)->id)
#else
#define SIO_MULTI_ID ((u32)((REG_READ16(REG_SIOCNT) >> 4) & 3))
#endif

/** The character select's own task: its fade, its other tasks, and which character the wheel is on. */
struct CharSelect_3C {
  /* 0x00 */ struct StrcUi_805423C strc0;
  /* 0x0C */ struct Task *taskC;    // the four character sprites
  /* 0x10 */ struct Task *task10;
  /* 0x14 */ struct Task *task14;   // the two pictures
  /* 0x18 */ struct Task *task18;
  /* 0x1C */ struct Task *task1C;
  /* 0x20 */ struct Task *task20;   // the background's sprite
  /* 0x24 */ u32 unk24;
  /* 0x28 */ s16 unk28;
  /* 0x2A */ s8 unk2A;
  /* 0x2B */ s8 unk2B;
  /* 0x2C */ u8 unk2C;
  /* 0x2D */ u8 unk2D;
  /* 0x2E */ u8 unk2E;
  /* 0x2F */ u8 unk2F;
  /* 0x30 */ u8 filler30[9];
  /* 0x39 */ u8 unk39;
};

/** The character the wheel is on. */
#define WHEEL_CHARACTER(select) ((u32)(0x300 & (select)->unk28) >> 8)

extern u8 gMultiplayerConnections;
/** The most levels any console's save has open, which the course select offers. */
extern u8 gUnknown_03005140;

void LinkCommunicationError(void);
void sub_805A9A4(void);
void Task_805A060(void);
void Task_805A54C(void);
void Task_805A798(void);

/** Task_805A54C, 0x0805A518: this player's character picked: B gives it back, and so does a console before this one
 *  on the link with the same one. The first console says when all have a different one, and then each keeps who has
 *  which. */
void Task_805A54C(void) {
  struct CharSelectPacket *packet;
  struct CharSelectPacket *send;
  u32 i;
  u8 picked[NUM_CHARACTERS] = { 0 };
  struct CharSelect_3C *select = TASK_DATA(gCurTask);

  TIME(0x0805A518, 0x0805A52C, 0x0809B325u);
  TIME_MEMSET(TRUE, sizeof(picked));
  TIME(0x0805A52E, 0x0805A540, !IS_MULTI_PLAYER ? 0x0805A5D9u : 0x0805A543u, IW, IW, IW);
  if (IS_MULTI_PLAYER) {
    TIME_LINK(0x0805A542, 0x0805A5C0, 0x0805A5D6, 0x0805A5D8);
    for (i = 0; i < 4 && ((gMultiplayerConnections >> i) & 1); i++) {
      if (!(gMultiSioStatusFlags & (1 << i))) {
        if (gMultiplayerMissingHeartbeats[i]++ > MAX_SILENT_FRAMES) {
          TasksDestroyInPriorityRange(0, 0xFFFF);
          gBackgroundsCopyQueueCursor = gBackgroundsCopyQueueIndex;
          gBgSpritesCount = 0;
          gVramGraphicsCopyCursor = gVramGraphicsCopyQueueIndex;
          LinkCommunicationError();
          return;
        }
      } else {
        gMultiplayerMissingHeartbeats[i] = 0;
      }
    }
  }

  TIME(0x0805A5D8, 0x0805A5E2, !(B_BUTTON & gPressedKeys) ? 0x0805A609u : 0x0805A5E5u, IW);
  if (B_BUTTON & gPressedKeys) {
    select->task1C->flags &= ~TASK_INACTIVE;
    gCurTask->main = CODE(Task_805A060);
    TIME(0x0805A5E4, 0x0805A5F6, 0x0805A755u, IW, IW, IW, IW, IW);
    TIME(0x0805A754, 0x0805A762, BACK);
    return;
  }

  packet = &gCharSelectRecv[0];
  TIME(0x0805A608, 0x0805A610, packet->kind != PACKET_ALL_PICKED ? 0x0805A659u : 0x0805A613u, IW);
  if (packet->kind == PACKET_ALL_PICKED) {
    TIME(0x0805A612, 0x0805A620, 0x0805A623u);
    for (i = 0; i < 4; i++) {
      TIME(0x0805A622, 0x0805A62A, !((gMultiplayerConnections >> i) & 1) ? 0x0805A633u : 0x0805A62Du, IW);
      if ((gMultiplayerConnections >> i) & 1) {
        packet = &gCharSelectRecv[i];
        gMultiplayerCharacters[i] = packet->character;
        TIME(0x0805A62C, 0x0805A630, 0x0805A633u, IW, IW);
      }
      TIME(0x0805A632, 0x0805A638, i + 1 < 4 ? 0x0805A623u : 0x0805A63Bu);
    }
    gCurTask->main = CODE(Task_805A798);
    TIME(0x0805A63A, 0x0805A640, 0x0805A755u, IW, IW);
    TIME(0x0805A754, 0x0805A762, BACK);
    return;
  }

  TIME(0x0805A658, 0x0805A66C, 0x0805A66Fu);
  for (i = 0; i < 4; i++) {
#ifndef MATCHING
    TIME(0x0805A66E, 0x0805A67A, !((gMultiplayerConnections >> i) & 1) ? 0x0805A6BBu : 0x0805A67Du, IW);
    if ((gMultiplayerConnections >> i) & 1) TIME(0x0805A67C, 0x0805A686, i == SIO_MULTI_ID ? 0x0805A6BBu : 0x0805A689u,
                                                 0x04000128u);
#endif
    if (((gMultiplayerConnections >> i) & 1) && i != SIO_MULTI_ID) {
      packet = &gCharSelectRecv[i];
#ifndef MATCHING
      TIME(0x0805A688, 0x0805A68E, packet->kind != PACKET_PICKED ? 0x0805A6BBu : 0x0805A691u, IW);
      if (packet->kind == PACKET_PICKED) TIME(0x0805A690, 0x0805A69C, packet->character != WHEEL_CHARACTER(select) ?
                                              0x0805A6BBu : 0x0805A69Fu, IW, IW);
      if (packet->kind == PACKET_PICKED && packet->character == WHEEL_CHARACTER(select)) TIME(0x0805A69E, 0x0805A6A6, i
                                                                                              >= SIO_MULTI_ID ?
                                                                                              0x0805A6BBu : 0x0805A6A9u,
                                                                                              0x04000128u);
#endif
      if (packet->kind == PACKET_PICKED && packet->character == WHEEL_CHARACTER(select) && i < SIO_MULTI_ID) {
        select->task1C->flags &= ~TASK_INACTIVE;
        gCurTask->main = CODE(Task_805A060);
        TIME(0x0805A6A8, 0x0805A6B8, 0x0805A6BBu, IW, IW, IW, IW, IW);
      }
    }
    TIME(0x0805A6BA, 0x0805A6C0, i + 1 < 4 ? 0x0805A66Fu : 0x0805A6C3u);
  }

  TIME(0x0805A6C2, 0x0805A6CC, !(gMultiSioStatusFlags & SIO_PARENT) ? 0x0805A743u : 0x0805A6CFu, IW);
  if (gMultiSioStatusFlags & SIO_PARENT) {
    TIME(0x0805A6CE, 0x0805A6E8, 0x0805A6EBu, IW, IW, IW, IW);
    send = &gCharSelectSend;
    send->kind = PACKET_ALL_PICKED;
    send->character = WHEEL_CHARACTER(select);
    for (i = 0; i < 4; i++) {
      TIME(0x0805A6EA, 0x0805A6F4, !((gMultiplayerConnections >> i) & 1) ? 0x0805A713u : 0x0805A6F7u);
      if ((gMultiplayerConnections >> i) & 1) {
        packet = &gCharSelectRecv[i];
        TIME(0x0805A6F6, 0x0805A6FC, packet->kind != PACKET_PICKED ? 0x0805A739u : 0x0805A6FFu, IW);
        if (packet->kind != PACKET_PICKED) {
          send->kind = PACKET_PICKED;
          TIME(0x0805A738, 0x0805A73C, 0x0805A755u, IW);
          break;
        }
        TIME(0x0805A6FE, 0x0805A710, picked[packet->character] >= 1 ? 0x0805A73Fu : 0x0805A713u, IW, IW, IW);
        if (++picked[packet->character] > 1) {
          send->kind = PACKET_PICKED;
          TIME(0x0805A73E, 0x0805A740, 0x0805A755u, IW);
          break;
        }
      }
#ifndef MATCHING
      TIME(0x0805A712, 0x0805A718, i + 1 < 4 ? 0x0805A6EBu : 0x0805A71Bu);
      if (i + 1 >= 4) TIME(0x0805A71A, 0x0805A71A, 0x0805A755u);
#endif
    }
  } else {
    send = &gCharSelectSend;
    send->kind = PACKET_PICKED;
    send->character = WHEEL_CHARACTER(select);
    TIME(0x0805A742, 0x0805A752, 0x0805A755u, IW, IW, IW);
  }
  TIME(0x0805A754, 0x0805A762, BACK);
}

/** Task_805A798, 0x0805A764: everyone has picked: each console says how many levels its save has open, and the most
 *  of them is kept as the screen goes on. If the first console says someone gave theirs back, choosing starts again. */
void Task_805A798(void) {
  struct CharSelectPacket *packet;
  struct CharSelectPacket *send;
  u32 i;
  u32 j;
  struct CharSelect_3C *select = TASK_DATA(gCurTask);

  TIME(0x0805A764, 0x0805A77E, !IS_MULTI_PLAYER ? 0x0805A819u : 0x0805A781u, IW, IW, IW);
  if (IS_MULTI_PLAYER) {
    TIME_LINK(0x0805A780, 0x0805A800, 0x0805A816, 0x0805A818);
    for (i = 0; i < 4 && ((gMultiplayerConnections >> i) & 1); i++) {
      if (!(gMultiSioStatusFlags & (1 << i))) {
        if (gMultiplayerMissingHeartbeats[i]++ > MAX_SILENT_FRAMES) {
          TasksDestroyInPriorityRange(0, 0xFFFF);
          gBackgroundsCopyQueueCursor = gBackgroundsCopyQueueIndex;
          gBgSpritesCount = 0;
          gVramGraphicsCopyCursor = gVramGraphicsCopyQueueIndex;
          LinkCommunicationError();
          return;
        }
      } else {
        gMultiplayerMissingHeartbeats[i] = 0;
      }
    }
  }

  packet = &gCharSelectRecv[0];
  TIME(0x0805A818, 0x0805A820, packet->kind != PACKET_LEVELS ? 0x0805A885u : 0x0805A823u, IW);
  if (packet->kind == PACKET_LEVELS) {
    TIME(0x0805A822, 0x0805A830, 0x0805A833u, IW);
    gUnknown_03005140 = 0;
    for (j = 0; j < 4; j++) {
      TIME(0x0805A832, 0x0805A83E, !((gMultiplayerConnections >> j) & 1) ? 0x0805A863u : 0x0805A841u, IW);
      if ((gMultiplayerConnections >> j) & 1) {
        packet = &gCharSelectRecv[j];
#ifndef MATCHING
        TIME(0x0805A840, 0x0805A848, packet->unlockedLevels >= gUnknown_03005140 ? 0x0805A84Du : 0x0805A84Bu, IW, IW);
        if (packet->unlockedLevels < gUnknown_03005140) TIME(0x0805A84A, 0x0805A84A, 0x0805A84Du);
        TIME(0x0805A84C, 0x0805A858, gMultiSioStatusFlags & SIO_PARENT ? 0x0805A863u : 0x0805A85Bu, IW, IW);
#endif
        gUnknown_03005140 = packet->unlockedLevels < gUnknown_03005140 ? gUnknown_03005140 : packet->unlockedLevels;
        if (!(gMultiSioStatusFlags & SIO_PARENT)) {
          TIME(0x0805A85A, 0x0805A860, 0x0805A863u, IW, IW);
          gMultiplayerCharacters[j] = packet->character;
        }
      }
      TIME(0x0805A862, 0x0805A868, j + 1 < 4 ? 0x0805A833u : 0x0805A86Bu);
    }
    TIME(0x0805A86A, 0x0805A86C, 0x0805A971u);
    sub_805A9A4();
    TIME(0x0805A86E, 0x0805A86E, 0x0805A95Fu);
    TIME(0x0805A95E, 0x0805A966, BACK);
    return;
  }

  TIME(0x0805A884, 0x0805A886, packet->kind != PACKET_PICKED ? 0x0805A8B1u : 0x0805A889u);
  if (packet->kind == PACKET_PICKED) {
    TIME(0x0805A888, 0x0805A8A0, 0x0805A95Fu, IW, IW, IW, IW, IW, IW);
    TIME(0x0805A95E, 0x0805A966, BACK);
    send = &gCharSelectSend;
    send->kind = PACKET_CHOOSING;
    select->task1C->flags &= ~TASK_INACTIVE;
    gCurTask->main = CODE(Task_805A060);
    return;
  }

  TIME(0x0805A8B0, 0x0805A8BA, !(gMultiSioStatusFlags & SIO_PARENT) ? 0x0805A93Fu : 0x0805A8BDu, IW);
  if (gMultiSioStatusFlags & SIO_PARENT) {
    TIME(0x0805A8BC, 0x0805A8E2, 0x0805A8E5u, IW, IW, IW, IW, IW, IW);
    send = &gCharSelectSend;
    send->kind = PACKET_LEVELS;
    send->character = WHEEL_CHARACTER(select);
    send->unlockedLevels = gLoadedSaveGame.unlockedLevels[send->character];
    for (j = 0; j < 4; j++) {
#ifndef MATCHING
      TIME(0x0805A8E4, 0x0805A8F0, !((gMultiplayerConnections >> j) & 1) ? 0x0805A935u : 0x0805A8F3u, IW);
      if ((gMultiplayerConnections >> j) & 1) TIME(0x0805A8F2, 0x0805A8F4, j == 0 ? 0x0805A935u : 0x0805A8F7u);
#endif
      if (((gMultiplayerConnections >> j) & 1) && j != 0) {
        packet = &gCharSelectRecv[j];
        TIME(0x0805A8F6, 0x0805A904, packet->kind == PACKET_ALL_PICKED ? 0x0805A935u : 0x0805A907u, IW, IW, IW);
        gMultiplayerCharacters[j] = packet->character;
        if (packet->kind != PACKET_ALL_PICKED) {
          send->kind = PACKET_ALL_PICKED;
          TIME(0x0805A906, 0x0805A914, !(B_BUTTON & gPressedKeys) ? 0x0805A95Fu : 0x0805A917u, IW, IW);
          if (B_BUTTON & gPressedKeys) {
            TIME(0x0805A916, 0x0805A91A, 0x0805A95Fu, IW);
            send->kind = PACKET_PICKED;
          }
          break;
        }
      }
#ifndef MATCHING
      TIME(0x0805A934, 0x0805A93A, j + 1 < 4 ? 0x0805A8E5u : 0x0805A93Du);
      if (j + 1 == 4) TIME(0x0805A93C, 0x0805A93C, 0x0805A95Fu);
#endif
    }
  } else {
    TIME(0x0805A93E, 0x0805A95C, 0x0805A95Fu, IW, IW, IW, IW, IW, IW);
    send = &gCharSelectSend;
    send->kind = PACKET_ALL_PICKED;
    send->character = WHEEL_CHARACTER(select);
    send->unlockedLevels = gLoadedSaveGame.unlockedLevels[send->character];
  }
  TIME(0x0805A95E, 0x0805A966, BACK);
}
