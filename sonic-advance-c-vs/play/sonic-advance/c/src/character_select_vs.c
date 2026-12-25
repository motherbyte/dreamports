// The character select in a game over the link, once this player has picked: waiting for the others, handing the
// choice back when someone quicker has the same character, and going on once every console has a different one.
#include "core.h"
#include "save.h"
#include "sprite.h"
#include "stage.h"
#include "task.h"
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

  if (IS_MULTI_PLAYER) {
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

  if (B_BUTTON & gPressedKeys) {
    select->task1C->flags &= ~TASK_INACTIVE;
    gCurTask->main = CODE(Task_805A060);
    return;
  }

  packet = &gCharSelectRecv[0];
  if (packet->kind == PACKET_ALL_PICKED) {
    for (i = 0; i < 4; i++) {
      if ((gMultiplayerConnections >> i) & 1) {
        packet = &gCharSelectRecv[i];
        gMultiplayerCharacters[i] = packet->character;
      }
    }
    gCurTask->main = CODE(Task_805A798);
    return;
  }

  for (i = 0; i < 4; i++) {
    if (((gMultiplayerConnections >> i) & 1) && i != SIO_MULTI_ID) {
      packet = &gCharSelectRecv[i];
      if (packet->kind == PACKET_PICKED && packet->character == WHEEL_CHARACTER(select) && i < SIO_MULTI_ID) {
        select->task1C->flags &= ~TASK_INACTIVE;
        gCurTask->main = CODE(Task_805A060);
      }
    }
  }

  if (gMultiSioStatusFlags & SIO_PARENT) {
    send = &gCharSelectSend;
    send->kind = PACKET_ALL_PICKED;
    send->character = WHEEL_CHARACTER(select);
    for (i = 0; i < 4; i++) {
      if ((gMultiplayerConnections >> i) & 1) {
        packet = &gCharSelectRecv[i];
        if (packet->kind != PACKET_PICKED) {
          send->kind = PACKET_PICKED;
          break;
        }
        if (++picked[packet->character] > 1) {
          send->kind = PACKET_PICKED;
          break;
        }
      }
    }
  } else {
    send = &gCharSelectSend;
    send->kind = PACKET_PICKED;
    send->character = WHEEL_CHARACTER(select);
  }
}

/** Task_805A798, 0x0805A764: everyone has picked: each console says how many levels its save has open, and the most
 *  of them is kept as the screen goes on. If the first console says someone gave theirs back, choosing starts again. */
void Task_805A798(void) {
  struct CharSelectPacket *packet;
  struct CharSelectPacket *send;
  u32 i;
  u32 j;
  struct CharSelect_3C *select = TASK_DATA(gCurTask);

  if (IS_MULTI_PLAYER) {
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
  if (packet->kind == PACKET_LEVELS) {
    gUnknown_03005140 = 0;
    for (j = 0; j < 4; j++) {
      if ((gMultiplayerConnections >> j) & 1) {
        packet = &gCharSelectRecv[j];
        gUnknown_03005140 = packet->unlockedLevels < gUnknown_03005140 ? gUnknown_03005140 : packet->unlockedLevels;
        if (!(gMultiSioStatusFlags & SIO_PARENT)) {
          gMultiplayerCharacters[j] = packet->character;
        }
      }
    }
    sub_805A9A4();
    return;
  }

  if (packet->kind == PACKET_PICKED) {
    send = &gCharSelectSend;
    send->kind = PACKET_CHOOSING;
    select->task1C->flags &= ~TASK_INACTIVE;
    gCurTask->main = CODE(Task_805A060);
    return;
  }

  if (gMultiSioStatusFlags & SIO_PARENT) {
    send = &gCharSelectSend;
    send->kind = PACKET_LEVELS;
    send->character = WHEEL_CHARACTER(select);
    send->unlockedLevels = gLoadedSaveGame.unlockedLevels[send->character];
    for (j = 0; j < 4; j++) {
      if (((gMultiplayerConnections >> j) & 1) && j != 0) {
        packet = &gCharSelectRecv[j];
        gMultiplayerCharacters[j] = packet->character;
        if (packet->kind != PACKET_ALL_PICKED) {
          send->kind = PACKET_ALL_PICKED;
          if (B_BUTTON & gPressedKeys) {
            send->kind = PACKET_PICKED;
          }
          break;
        }
      }
    }
  } else {
    send = &gCharSelectSend;
    send->kind = PACKET_ALL_PICKED;
    send->character = WHEEL_CHARACTER(select);
    send->unlockedLevels = gLoadedSaveGame.unlockedLevels[send->character];
  }
}
