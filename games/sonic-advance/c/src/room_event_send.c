// What a console tells the others in a multiplayer game, sent and received: one thing at a time goes out in the packet
// of the round, and a console's bit in the packet turns over each time, until every other console has turned its own copy
// of the bit too.
#include "stage_init.h"
#include "multiplayer.h"
#include "task.h"

// how many the ring holds, a power of two
#define ROOM_EVENTS 16
// what a packet of the round says it is
#define SIO_KIND_ROUND 0x1000
// each console's bit in the packet, which turns over with each thing told
#define EVENT_BIT(id) (0x1000 << (id))
#define SEND_PRIORITY 0xFFFE
#define RECEIVE_PRIORITY 1

/** One thing to tell the others: what it is, and what its kind needs said. */
struct RoomEvent {
  /* 0x00 */ u8 type;
  /* 0x01 */ u8 data[7];
};

/** What a console does with one of the things it is told, from the packet and who sent it. */
typedef void (*RoomEventHandler)(union SioPacket *recv, u8 id);

extern u8 gUnknown_03005000;                          // the next of the ring to send
extern u8 gUnknown_03005014;                          // the next place to write
extern struct RoomEvent gUnknown_030050A0[ROOM_EVENTS];
/** What to do with each kind, from the first after ROOM_EVENT_NONE. */
extern const RoomEventHandler gRoomEventHandlers[];

void Task_MultiplayerEventMgr_Send(void);
void Task_MultiplayerEventMgr_Receive(void);
struct Task *CreateMultiplayerSendEventMgr(void);
struct Task *CreateMultiplayerReceiveEventMgr(void);

/** Task_MultiplayerEventMgr_Send, 0x080179E4: the next thing to tell put in the packet to send, once every console
 *  linked has answered the last one, or nothing when there is none. */
void Task_MultiplayerEventMgr_Send(void) {
  u8 id = SIO_ID();
  struct SioRoundPacket *send = &gSioSend.round;
  u32 bit = send->unk8 & EVENT_BIT(id);
  u8 i;

  for (i = 0; i < MAX_PLAYERS && ((gMultiplayerConnections >> i) & 1); i++) {
    struct SioRoundPacket *recv;

    if (!(gMultiSioStatusFlags & SIO_RECEIVED(i))) {
      return;
    }
    recv = &gSioRecv[i].round;
    if (recv->kind == SIO_KIND_ROUND && (bit == 0) != !(recv->unk8 & EVENT_BIT(id))) {
      return;
    }
  }

  if (gUnknown_03005014 == gUnknown_03005000) {
    DMA3_FILL16(0, &gSioSend.round.eventType, 6);
  } else {
    DMA3_COPY16(&gUnknown_030050A0[gUnknown_03005000], &gSioSend.round.eventType, 6);
    gUnknown_03005000 = (gUnknown_03005000 + 1) & (ROOM_EVENTS - 1);
    send->unk8 ^= EVENT_BIT(id);
  }
}

/** Task_MultiplayerEventMgr_Receive, 0x08017B08: what each of the other consoles tells done here, once: its bit is then
 *  turned over in the packet to send, which answers it. */
void Task_MultiplayerEventMgr_Receive(void) {
  u8 id = SIO_ID();
  struct SioRoundPacket *send = &gSioSend.round;
  u8 i;

  for (i = 0; i < MAX_PLAYERS; i++) {
    union SioPacket *recv;

    if (i == id) {
      continue;
    }
    if (!((gMultiplayerConnections >> i) & 1)) {
      break;
    }
    if (!(gMultiSioStatusFlags & SIO_RECEIVED(i))) {
      continue;
    }

    recv = &gSioRecv[i];
    if (recv->round.kind == SIO_KIND_ROUND && (recv->round.unk8 & EVENT_BIT(i)) != (send->unk8 & EVENT_BIT(i))) {
      if ((u8)(recv->round.eventType - 1) < ROOM_EVENT_CHAO_COLLECTED) {
        CALL(gRoomEventHandlers[recv->round.eventType - 1])(recv, i);
      }
      send->unk8 ^= EVENT_BIT(i);
    }
  }
}

/** CreateMultiplayerSendEventMgr, 0x080181AC: the task that sends, with both packets and the ring emptied. */
struct Task *CreateMultiplayerSendEventMgr(void) {
  struct Task *t = TaskCreate(CODE(Task_MultiplayerEventMgr_Send), 0, SEND_PRIORITY, 0, NULL);

  DMA3_FILL32(0, gMultiSioSend, sizeof(gMultiSioSend));
  DMA3_FILL32(0, gMultiSioRecv, sizeof(gMultiSioRecv));
  DMA3_FILL32(0, gUnknown_030050A0, sizeof(gUnknown_030050A0));
  gUnknown_03005014 = gUnknown_03005000 = 0;
  return t;
}

/** CreateMultiplayerReceiveEventMgr, 0x08018230: the task that receives, with both packets and the ring emptied. */
struct Task *CreateMultiplayerReceiveEventMgr(void) {
  struct Task *t = TaskCreate(CODE(Task_MultiplayerEventMgr_Receive), 0, RECEIVE_PRIORITY, 0, NULL);

  DMA3_FILL32(0, gMultiSioSend, sizeof(gMultiSioSend));
  DMA3_FILL32(0, gMultiSioRecv, sizeof(gMultiSioRecv));
  DMA3_FILL32(0, gUnknown_030050A0, sizeof(gUnknown_030050A0));
  gUnknown_03005000 = 0;
  gUnknown_03005014 = 0;
  return t;
}
