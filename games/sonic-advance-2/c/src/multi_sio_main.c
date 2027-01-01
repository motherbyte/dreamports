// The link cable once a frame: this console's packet made ready to send, the others' last ones checked and handed to
// the game, and the link started and stopped.
#include "core.h"
#include "multi_sio.h"
#ifndef MATCHING
#include "link.h"
#endif
#include "time.h"

#define SIO_MULTI_PARENT 8
// as many as the packet's words, without the four spare bytes at its end
#define PACKET_HALFWORDS 12u
// timer 3's count for one halfword of a packet from each console, with its control at 0
#define MULTI_SIO_TIMER_COUNT 0xBBBC
#define TIMER_ON 0xC0
#define REG_TM3CNT 0x10C
// timer 3 to the console's time (time.h): the cable paces it there (kit/gba/c/link.c), so its stores only take their time,
// which is the fast work memory's
#define TM3 IW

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
#ifndef MATCHING
  if (gMultiSioArea.state) TIME(0x08000420, 0x0800043C, 0x080004B1, 0x04000128, IW);
  else {
    TIME(0x08000420, 0x08000438, 0x08000449, 0x04000128, IW);
    TIME(0x08000448, 0x08000450, cnt.id ? 0x080004AB : 0x08000453);
  }
#endif
  switch (gMultiSioArea.state) {
    case 0:
      if (!cnt.id) {
        TIME(0x08000452, 0x0800045A, !cnt.sd || cnt.enable ? 0x080004BF : 0x0800045D);
        if (!cnt.sd || cnt.enable) break;
#ifndef MATCHING
        TIME(0x0800045C, 0x08000468, cnt.si ? 0x080004AB : 0x0800046B);
        if (!cnt.si) TIME(0x0800046A, 0x0800046E, gMultiSioArea.sendBufCounter == 13 ? 0x08000471 : 0x080004AB, IW);
#endif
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
          TIME(0x08000470, 0x080004A8, 0x080004AB, 0x04000208, 0x04000200, 0x04000200, 0x04000200, 0x04000200, 0x04000208,
               0x04000129, 0x04000129, 0x04000202, TM3, IW, 0x04000128, 0x04000128);
        }
      }
      gMultiSioArea.state = 1;
      TIME(0x080004AA, 0x080004AE, 0x080004B1, IW);
      // and straight on to the first packet
    case 1:
      TIME(0x080004B0, 0x080004B4, 0x08000609);
      MultiSioRecvDataCheck(recv);
      TIME(0x080004B6, 0x080004BC, 0x08000539);
      MultiSioSendDataSet(send, loadRequest);
      break;
  }
#ifndef MATCHING
  if (AREA.type == SIO_MULTI_PARENT) {
    TIME(0x080004BE, 0x080004E4, 0x080004E7, IW, IW, IW, IW, IW, IW);
    TIME(0x080004E6, 0x080004EC, 0x0800050D);
  } else {
    TIME(0x080004BE, 0x080004E4, 0x08000509, IW, IW, IW, IW, IW, IW);
    TIME(0x08000508, 0x0800050A, 0x0800050D);
  }
  TIME(0x0800050C, 0x08000512, gMultiSioArea.hardError ? 0x08000515 : 0x0800051B, IW);
  if (gMultiSioArea.hardError) TIME(0x08000514, 0x08000518, 0x0800051B);
  // (its place on the link is 0 to 3)
  TIME(0x0800051A, 0x08000522, 0x0800052B);
  TIME(0x0800052A, 0x08000536, BACK);
#endif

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
  TIME(0x08000538, 0x080005AE, 0x08097115, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW,
       IW, IW);
  CpuCopy32(send, &gMultiSioArea.nextSendBufp[2], sizeof(gMultiSioSend));
  TIME(0x08097116, 0x08097116, BACK);
  TIME(0x080005B0, 0x080005B2, 0x080005B5, IW);
  for (i = 0; i < PACKET_HALFWORDS; ++i) {
    checkSum += gMultiSioArea.nextSendBufp[i];
    TIME(0x080005B4, 0x080005BE, i < 11 ? 0x080005B5 : 0x080005C1, IW);
  }
  PACKET(gMultiSioArea.nextSendBufp)->checkSum = ~checkSum;
  TIME(0x080005C0, 0x080005CC, gMultiSioArea.type ? 0x080005CF : 0x080005D5, IW, IW, IW);
#ifndef MATCHING
  // what the cable carries up to now is still the last packet's: in the lead up to where its timer stops, which starts no
  // transfer after, and elsewhere up to the store that makes the next one ready
  if (gMultiSioArea.type) TIME(0x080005CE, 0x080005D0, 0x080005D3);
  else TIME(0x080005D4, 0x080005D6, 0x080005D9);
  gba_link_wait(0);
#endif
  if (gMultiSioArea.type) REG_WRITE16(REG_TM3CNT_H, 0);
#ifndef MATCHING
  if (gMultiSioArea.type) {
    TIME(0x080005D2, 0x080005D2, 0x080005D5, TM3);
    TIME(0x080005D4, 0x080005D6, 0x080005D9);
  }
#endif
  gMultiSioArea.sendBufCounter = -1;
  TIME(0x080005D8, 0x080005DE, gMultiSioArea.type ? 0x080005E1 : 0x080005F1, IW, IW);
#ifndef MATCHING
  if (gMultiSioArea.type) TIME(0x080005E0, 0x080005E8, AREA.startFlag ? 0x080005EB : 0x080005F1, IW);
#endif
  if (gMultiSioArea.type && AREA.startFlag) {
    REG_WRITE16(REG_TM3CNT_H, TIMER_ON);
    TIME(0x080005EA, 0x080005EE, 0x080005F1, TM3);
#ifndef MATCHING
    gba_link_timer();
#endif
  }
  TIME(0x080005F0, 0x080005F4, BACK);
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
  TIME(0x08000608, 0x0800061E, 0x080971AD);
  TIME(0x080971AC, 0x080971AC, 0x03000750);
  *(u32 *)synced = MultiSioRecvBufChange();
#endif
  gMultiSioArea.recvSuccessFlags = 0;
  TIME(0x08000620, 0x08000636, 0x08000639, IW);
  for (i = 0; i < 4; ++i) {
    checkSum = 0;
    TIME(0x08000638, 0x08000646, 0x08000649, IW);
    for (j = 0; j < PACKET_HALFWORDS; ++j) {
      checkSum += gMultiSioArea.recvCheckBufp[i][j];
      TIME(0x08000648, 0x08000652, j < 11 ? 0x08000649 : 0x08000655, IW);
    }
    TIME(0x08000654, 0x0800065C, synced[i] ? 0x0800065F : 0x080006AB, IW);
    if (synced[i]) {
      TIME(0x0800065E, 0x08000668, (s16)checkSum == -1 ? 0x0800066B : 0x080006AB);
      if ((s16)checkSum == -1) {
        gMultiSioArea.recvSuccessFlags |= 1 << i;
        AREA.downloadSuccessFlags |= PACKET(gMultiSioArea.recvCheckBufp[i])->downloadSuccessFlag << i;
        TIME(0x0800066A, 0x080006A8, 0x08097115, IW, IW, IW, IW, IW, IW, IW);
        CpuCopy32(&((u8 *)gMultiSioArea.recvCheckBufp[i])[4], &((u8 *)recv)[i * 20], 20);
        TIME(0x08097116, 0x08097116, BACK);
      }
    }
    TIME(0x080006AA, 0x080006BC, 0x08097115, IW);
    CpuFill32(0, &((u8 *)gMultiSioArea.recvCheckBufp[i])[4], 20);
    TIME(0x08097116, 0x08097116, BACK);
    TIME(0x080006BE, 0x080006C2, i < 3 ? 0x08000639 : 0x080006C5);
  }

  gMultiSioArea.connectedFlags |= gMultiSioArea.recvSuccessFlags;
  TIME(0x080006C4, 0x080006D8, gMultiSioArea.recvSuccessFlags & 1 ? 0x080006DB : 0x08000761, IW, IW, IW);
  if (gMultiSioArea.recvSuccessFlags & 1) {
    TIME(0x080006DA, 0x080006DE, gMultiSioArea.type == SIO_MULTI_PARENT ? 0x080006E1 : 0x08000725, IW);
    if (gMultiSioArea.type == SIO_MULTI_PARENT) {
      TIME(0x080006E0, 0x080006E6, 0x080006E9);
      if (gMultiSioArea.recvSuccessFlags & 3) {
        TIME(0x080006E8, 0x080006EE, gMultiSioArea.recvSuccessFlags == gMultiSioArea.connectedFlags ? 0x080006F1 : 0x080006F9);
        if (gMultiSioArea.recvSuccessFlags == gMultiSioArea.connectedFlags) {
          AREA.loadEnable = 1;
          TIME(0x080006F0, 0x080006F6, 0x080006F9, IW, IW);
        }
      }
#ifndef MATCHING
      TIME(0x080006F8, 0x0800070A, (AREA.downloadSuccessFlags & 0xE) == (AREA.connectedFlags & 0xE) ? 0x0800070D : 0x08000745,
           IW, IW);
      if ((AREA.downloadSuccessFlags & 0xE) == (AREA.connectedFlags & 0xE)) {
        TIME(0x0800070C, 0x08000710, 0x08000743);
        TIME(0x08000742, 0x08000742, 0x08000745, IW);
      }
#endif
      if ((AREA.downloadSuccessFlags & 0xE) == (AREA.connectedFlags & 0xE)) AREA.loadSuccessFlag = 1;
    } else {
      AREA.loadSuccessFlag |= PACKET(gMultiSioArea.recvCheckBufp[0])->loadSuccessFlag;
      TIME(0x08000724, 0x08000740, 0x08000743, IW, IW, IW);
      TIME(0x08000742, 0x08000742, 0x08000745, IW);
    }
    AREA.loadRequest |= PACKET(gMultiSioArea.recvCheckBufp[0])->loadRequest;
    TIME(0x08000744, 0x0800075E, 0x08000761, IW, IW, IW, IW);
  }
  TIME(0x08000760, 0x08000770, BACK, IW);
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
