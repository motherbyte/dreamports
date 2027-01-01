// The link cable once a frame: this console's packet made ready to send, the others' last ones checked and handed to
// the game, and the link started and stopped.
#include "core.h"
#include "multi_sio.h"
#ifndef MATCHING
#include "link.h"
#endif

#define SIO_MULTI_PARENT 8
// as many as the packet's words, without the four spare bytes at its end
#define PACKET_HALFWORDS 12u
// timer 3's count for one halfword of a packet from each console, with its control at 0
#define MULTI_SIO_TIMER_COUNT 0xBBBC
#define TIMER_ON 0xC0
#define REG_TM3CNT 0x10C

/** The serial port's control, in multi-player mode, with the halfword to send after it. */
struct SioMultiCnt {
  /* 0x00 */ u16 baudRate : 2;
  u16 si : 1;
  u16 sd : 1;
  u16 id : 2;
  u16 error : 1;
  u16 enable : 1;
  u16 unused8 : 4;
  u16 mode : 2;
  u16 intrEnable : 1;
  u16 unused15 : 1;
  /* 0x02 */ u16 data;
};

/** A packet, with the flags of its first four bytes one by one. */
struct MultiSioPacketBits {
  /* 0x00 */ u8 frameCounter;
  /* 0x01 */ u8 recvErrorFlags : 4;
  u8 loadRequest : 1;
  u8 downloadSuccessFlag : 1;
  u8 loadSuccessFlag : 1;
  u8 reserved : 1;
  /* 0x02 */ u16 checkSum;
  /* 0x04 */ u16 data[12];
};

/** The start of the link's work area, with the flags of its byte 0x08 one by one. */
struct MultiSioAreaHead {
  /* 0x00 */ u8 type;
  /* 0x01 */ u8 state;
  /* 0x02 */ u8 connectedFlags;
  /* 0x03 */ u8 recvSuccessFlags;
  /* 0x04 */ u8 syncRecvFlag[4];
  /* 0x08 */ u8 downloadSuccessFlags : 4;
  u8 loadEnable : 1;
  u8 loadRequest : 1;
  u8 loadSuccessFlag : 1;
  u8 startFlag : 1;
  /* 0x09 */ u8 unk9[3];
};

/** What the code that sends a whole program over the link keeps, of which only one flag is used here. */
struct Sio32MultiLoadArea {
  /* 0x00 */ u8 type;
  /* 0x01 */ u8 state;
  /* 0x02 */ u8 unk2;
  /* 0x03 */ u8 downloadSuccessFlag;
};

extern struct Sio32MultiLoadArea gSio32MultiLoadArea;

#define AREA (*(struct MultiSioAreaHead *)&gMultiSioArea)
#define PACKET(buffer) ((struct MultiSioPacketBits *)(buffer))

#ifdef MATCHING
#define READ_SIOCNT(cnt) ((cnt) = *(struct SioMultiCnt *)(0x04000000 + REG_SIOCNT))
#define SIO_INTR_OFF() (((struct SioMultiCnt *)(0x04000000 + REG_SIOCNT))->intrEnable = 0)
#define SIO_SEND_START() (((struct SioMultiCnt *)(0x04000000 + REG_SIOCNT))->enable = 1)
#else
#define READ_SIOCNT(cnt) (*(u32 *)&(cnt) = (u32)REG_READ16(REG_SIOCNT) | (u32)REG_READ16(REG_SIOCNT + 2) << 16)
#define SIO_INTR_OFF() REG_WRITE16(REG_SIOCNT, REG_READ16(REG_SIOCNT) & ~SIO_INTR_ENABLE)
#define SIO_SEND_START() REG_WRITE16(REG_SIOCNT, REG_READ16(REG_SIOCNT) | SIO_ENABLE)
// The console's cycles, which decide what a transfer that comes meanwhile is part of: from the main loop's call to where
// the packets that came in change places, and from there to where the next one is ready, longer with each whole packet
// and in the lead, which has its timer to start again.
#define CYCLES_TO_CHECK 170
#define CYCLES_TO_READY(whole, leads) (2396 + ((whole) ? 90 : 0) + 240 * (whole) + ((leads) ? 8 : 0))
#endif

void MultiSioSendDataSet(void *send, u32 loadRequest);
u32 MultiSioRecvDataCheck(void *recv);
void MultiSioStart(void);
void MultiSioStop(void);

/** MultiSioMain, 0x08000420: the link's work for a frame. Until the console knows its place on the link it waits for
 *  the cable to be ready, and the first console takes the lead and starts the first send. From then on the packets that
 *  came in are checked and the next one made ready. Gives back who was heard, who is on the link, and the errors. */
u32 MultiSioMain(void *send, void *recv, u32 loadRequest) {
  struct SioMultiCnt cnt;

  READ_SIOCNT(cnt);
  switch (gMultiSioArea.state) {
    case 0:
      if (!cnt.id) {
        if (!cnt.sd || cnt.enable) break;
        if (!cnt.si && gMultiSioArea.sendBufCounter == 13) {
          REG_WRITE16(REG_IME, 0);
          REG_WRITE16(REG_IE, REG_READ16(REG_IE) & ~INTR_FLAG_SERIAL);
          REG_WRITE16(REG_IE, REG_READ16(REG_IE) | INTR_FLAG_TIMER3);
          REG_WRITE16(REG_IME, 1);
          SIO_INTR_OFF();
          REG_WRITE16(REG_IF, INTR_FLAG_SERIAL | INTR_FLAG_TIMER3);
          REG_WRITE32(REG_TM3CNT, MULTI_SIO_TIMER_COUNT);
          gMultiSioArea.type = SIO_MULTI_PARENT;
          SIO_SEND_START();
        }
      }
      gMultiSioArea.state = 1;
      // and straight on to the first packet
    case 1:
      MultiSioRecvDataCheck(recv);
      MultiSioSendDataSet(send, loadRequest);
      break;
  }

  ++gMultiSioArea.sendFrameCounter;
  return AREA.recvSuccessFlags | AREA.loadEnable << 4 | AREA.loadRequest << 5 | AREA.loadSuccessFlag << 6
         | (AREA.type == SIO_MULTI_PARENT) << 7 | AREA.connectedFlags << 8 | (gMultiSioArea.hardError != 0) << 12
         | (cnt.id >= 4) << 13;
}

/** MultiSioSendDataSet, 0x08000538: the next packet to send: its number, its flags, the game's twenty bytes and the
 *  checksum of it all. The console in the lead stops its timer meanwhile, and starts it again once told to send. */
void MultiSioSendDataSet(void *send, u32 loadRequest) {
  s32 checkSum = 0;
  s32 i;

  PACKET(gMultiSioArea.nextSendBufp)->loadRequest = loadRequest;
  PACKET(gMultiSioArea.nextSendBufp)->downloadSuccessFlag = gSio32MultiLoadArea.downloadSuccessFlag;
  PACKET(gMultiSioArea.nextSendBufp)->loadSuccessFlag = AREA.loadSuccessFlag;
  PACKET(gMultiSioArea.nextSendBufp)->frameCounter = gMultiSioArea.sendFrameCounter;
  PACKET(gMultiSioArea.nextSendBufp)->recvErrorFlags = gMultiSioArea.connectedFlags ^ gMultiSioArea.recvSuccessFlags;
  PACKET(gMultiSioArea.nextSendBufp)->checkSum = 0;
  CpuCopy32(send, &gMultiSioArea.nextSendBufp[2], sizeof(gMultiSioSend));
  for (i = 0; i < PACKET_HALFWORDS; ++i) checkSum += gMultiSioArea.nextSendBufp[i];
  PACKET(gMultiSioArea.nextSendBufp)->checkSum = ~checkSum;
#ifndef MATCHING
  gba_link_wait_on(CYCLES_TO_READY(__builtin_popcount(gMultiSioArea.recvSuccessFlags), gMultiSioArea.type));
#endif
  if (gMultiSioArea.type) REG_WRITE16(REG_TM3CNT_H, 0);
  gMultiSioArea.sendBufCounter = -1;
  if (gMultiSioArea.type && AREA.startFlag) {
    REG_WRITE16(REG_TM3CNT_H, TIMER_ON);
#ifndef MATCHING
    gba_link_timer();
#endif
  }
}

/** MultiSioRecvDataCheck, 0x08000608: the packets that came in: each whole one whose checksum is right goes to the
 *  game's copy, and its place is emptied. Whoever was ever heard counts as on the link, and the lead console's packet
 *  says what it asks of the rest. Gives back who was heard, a bit a console. */
u32 MultiSioRecvDataCheck(void *recv) {
#ifdef MATCHING
  // the code in the fast work memory, which MultiSioInit copied there
  u32 (*recvBufChange)(void) = (u32 (*)(void))gMultiSioRecvFuncBuf;
#endif
  s32 checkSum;
  vu32 unused = 0;
  u8 synced[4];
  s32 i, j;

#ifdef MATCHING
  *(u32 *)synced = recvBufChange();
#else
  (void)unused;
  gba_link_wait(CYCLES_TO_CHECK);
  *(u32 *)synced = MultiSioRecvBufChange();
#endif
  gMultiSioArea.recvSuccessFlags = 0;
  for (i = 0; i < 4; ++i) {
    checkSum = 0;
    for (j = 0; j < PACKET_HALFWORDS; ++j) checkSum += gMultiSioArea.recvCheckBufp[i][j];
    if (synced[i]) {
      if ((s16)checkSum == -1) {
        gMultiSioArea.recvSuccessFlags |= 1 << i;
        AREA.downloadSuccessFlags |= PACKET(gMultiSioArea.recvCheckBufp[i])->downloadSuccessFlag << i;
        CpuCopy32(&((u8 *)gMultiSioArea.recvCheckBufp[i])[4], &((u8 *)recv)[i * 20], 20);
      }
    }
    CpuFill32(0, &((u8 *)gMultiSioArea.recvCheckBufp[i])[4], 20);
  }

  gMultiSioArea.connectedFlags |= gMultiSioArea.recvSuccessFlags;
  if (gMultiSioArea.recvSuccessFlags & 1) {
    if (gMultiSioArea.type == SIO_MULTI_PARENT) {
      if (gMultiSioArea.recvSuccessFlags & 3) {
        if (gMultiSioArea.recvSuccessFlags == gMultiSioArea.connectedFlags) AREA.loadEnable = 1;
      }
      if ((AREA.downloadSuccessFlags & 0xE) == (AREA.connectedFlags & 0xE)) AREA.loadSuccessFlag = 1;
    } else {
      AREA.loadSuccessFlag |= PACKET(gMultiSioArea.recvCheckBufp[0])->loadSuccessFlag;
    }
    AREA.loadRequest |= PACKET(gMultiSioArea.recvCheckBufp[0])->loadRequest;
  }
  return gMultiSioArea.recvSuccessFlags;
}

/** MultiSioStart, 0x08000774: the console in the lead may start sending. */
void MultiSioStart(void) {
  if (gMultiSioArea.type) AREA.startFlag = 1;
}

/** MultiSioStop, 0x08000790: the link stopped, with its interrupts, its timer and what was left to answer. */
void MultiSioStop(void) {
  REG_WRITE16(REG_IME, 0);
  REG_WRITE16(REG_IE, REG_READ16(REG_IE) & ~(INTR_FLAG_SERIAL | INTR_FLAG_TIMER3));
  REG_WRITE16(REG_IME, 1);
  REG_WRITE16(REG_SIOCNT, SIO_MULTI_MODE | MULTI_SIO_BAUD_RATE_NO);
  REG_WRITE32(REG_TM3CNT, MULTI_SIO_TIMER_COUNT);
  REG_WRITE16(REG_IF, INTR_FLAG_SERIAL | INTR_FLAG_TIMER3);
  AREA.startFlag = 0;
}
