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

/** MultiSioMain, 0x08006D54: the link's work for a frame. Until the console knows its place on the link it waits for
 *  the cable to be ready, and the first console takes the lead and starts the first send. From then on the packets that
 *  came in are checked and the next one made ready. Gives back who was heard, who is on the link, and the errors. */
u32 MultiSioMain(void *send, void *recv, u32 loadRequest) {
  struct SioMultiCnt cnt;

  READ_SIOCNT(cnt);
#ifndef MATCHING
  if (gMultiSioArea.state) TIME(0x08006D54, 0x08006D70, 0x08006DE5, 0x04000128, IW);
  else {
    TIME(0x08006D54, 0x08006D6C, 0x08006D7D, 0x04000128, IW);
    TIME(0x08006D7C, 0x08006D84, cnt.id ? 0x08006DDF : 0x08006D87);
  }
#endif
  switch (gMultiSioArea.state) {
    case 0:
      if (!cnt.id) {
        TIME(0x08006D86, 0x08006D8E, !cnt.sd || cnt.enable ? 0x08006DF3 : 0x08006D91);
        if (!cnt.sd || cnt.enable) break;
#ifndef MATCHING
        TIME(0x08006D90, 0x08006D9C, cnt.si ? 0x08006DDF : 0x08006D9F);
        if (!cnt.si) TIME(0x08006D9E, 0x08006DA2, gMultiSioArea.sendBufCounter == 13 ? 0x08006DA5 : 0x08006DDF, IW);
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
          TIME(0x08006DA4, 0x08006DDC, 0x08006DDF, 0x04000208, 0x04000200, 0x04000200, 0x04000200, 0x04000200, 0x04000208,
               0x04000129, 0x04000129, 0x04000202, TM3, IW, 0x04000128, 0x04000128);
        }
      }
      gMultiSioArea.state = 1;
      TIME(0x08006DDE, 0x08006DE2, 0x08006DE5, IW);
      // and straight on to the first packet
    case 1:
      TIME(0x08006DE4, 0x08006DE8, 0x08006F3D);
      MultiSioRecvDataCheck(recv);
      TIME(0x08006DEA, 0x08006DF0, 0x08006E6D);
      MultiSioSendDataSet(send, loadRequest);
      break;
  }
#ifndef MATCHING
  if (AREA.type == SIO_MULTI_PARENT) {
    TIME(0x08006DF2, 0x08006E18, 0x08006E1B, IW, IW, IW, IW, IW, IW);
    TIME(0x08006E1A, 0x08006E20, 0x08006E41);
  } else {
    TIME(0x08006DF2, 0x08006E18, 0x08006E3D, IW, IW, IW, IW, IW, IW);
    TIME(0x08006E3C, 0x08006E3E, 0x08006E41);
  }
  TIME(0x08006E40, 0x08006E46, gMultiSioArea.hardError ? 0x08006E49 : 0x08006E4F, IW);
  if (gMultiSioArea.hardError) TIME(0x08006E48, 0x08006E4C, 0x08006E4F);
  // (its place on the link is 0 to 3)
  TIME(0x08006E4E, 0x08006E56, 0x08006E5F);
  TIME(0x08006E5E, 0x08006E6A, BACK);
#endif

  ++gMultiSioArea.sendFrameCounter;
  return AREA.recvSuccessFlags | AREA.loadEnable << 4 | AREA.loadRequest << 5 | AREA.loadSuccessFlag << 6
         | (AREA.type == SIO_MULTI_PARENT) << 7 | AREA.connectedFlags << 8 | (gMultiSioArea.hardError != 0) << 12
         | (cnt.id >= 4) << 13;
}

/** MultiSioSendDataSet, 0x08006E6C: the next packet to send: its number, its flags, the game's twenty bytes and the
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
  TIME(0x08006E6C, 0x08006EE2, 0x080997E1, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW,
       IW, IW);
  CpuCopy32(send, &gMultiSioArea.nextSendBufp[2], sizeof(gMultiSioSend));
  TIME(0x080997E2, 0x080997E2, BACK);
  TIME(0x08006EE4, 0x08006EE6, 0x08006EE9, IW);
  for (i = 0; i < PACKET_HALFWORDS; ++i) {
    checkSum += gMultiSioArea.nextSendBufp[i];
    TIME(0x08006EE8, 0x08006EF2, i < 11 ? 0x08006EE9 : 0x08006EF5, IW);
  }
  PACKET(gMultiSioArea.nextSendBufp)->checkSum = ~checkSum;
  TIME(0x08006EF4, 0x08006F00, gMultiSioArea.type ? 0x08006F03 : 0x08006F09, IW, IW, IW);
#ifndef MATCHING
  // what the cable carries up to now is still the last packet's: in the lead up to where its timer stops, which starts no
  // transfer after, and elsewhere up to the store that makes the next one ready
  if (gMultiSioArea.type) TIME(0x08006F02, 0x08006F04, 0x08006F07);
  else TIME(0x08006F08, 0x08006F0A, 0x08006F0D);
  gba_link_wait(0);
#endif
  if (gMultiSioArea.type) REG_WRITE16(REG_TM3CNT_H, 0);
#ifndef MATCHING
  if (gMultiSioArea.type) {
    TIME(0x08006F06, 0x08006F06, 0x08006F09, TM3);
    TIME(0x08006F08, 0x08006F0A, 0x08006F0D);
  }
#endif
  gMultiSioArea.sendBufCounter = -1;
  TIME(0x08006F0C, 0x08006F12, gMultiSioArea.type ? 0x08006F15 : 0x08006F25, IW, IW);
#ifndef MATCHING
  if (gMultiSioArea.type) TIME(0x08006F14, 0x08006F1C, AREA.startFlag ? 0x08006F1F : 0x08006F25, IW);
#endif
  if (gMultiSioArea.type && AREA.startFlag) {
    REG_WRITE16(REG_TM3CNT_H, TIMER_ON);
    TIME(0x08006F1E, 0x08006F22, 0x08006F25, TM3);
#ifndef MATCHING
    gba_link_timer();
#endif
  }
  TIME(0x08006F24, 0x08006F28, BACK);
}

/** MultiSioRecvDataCheck, 0x08006F3C: the packets that came in: each whole one whose checksum is right goes to the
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
  TIME(0x08006F3C, 0x08006F52, 0x08099845);
  TIME(0x08099844, 0x08099844, 0x03004F70);
  *(u32 *)synced = MultiSioRecvBufChange();
#endif
  gMultiSioArea.recvSuccessFlags = 0;
  TIME(0x08006F54, 0x08006F6A, 0x08006F6D, IW);
  for (i = 0; i < 4; ++i) {
    checkSum = 0;
    TIME(0x08006F6C, 0x08006F7A, 0x08006F7D, IW);
    for (j = 0; j < PACKET_HALFWORDS; ++j) {
      checkSum += gMultiSioArea.recvCheckBufp[i][j];
      TIME(0x08006F7C, 0x08006F86, j < 11 ? 0x08006F7D : 0x08006F89, IW);
    }
    TIME(0x08006F88, 0x08006F90, synced[i] ? 0x08006F93 : 0x08006FDF, IW);
    if (synced[i]) {
      TIME(0x08006F92, 0x08006F9C, (s16)checkSum == -1 ? 0x08006F9F : 0x08006FDF);
      if ((s16)checkSum == -1) {
        gMultiSioArea.recvSuccessFlags |= 1 << i;
        AREA.downloadSuccessFlags |= PACKET(gMultiSioArea.recvCheckBufp[i])->downloadSuccessFlag << i;
        TIME(0x08006F9E, 0x08006FDC, 0x080997E1, IW, IW, IW, IW, IW, IW, IW);
        CpuCopy32(&((u8 *)gMultiSioArea.recvCheckBufp[i])[4], &((u8 *)recv)[i * 20], 20);
        TIME(0x080997E2, 0x080997E2, BACK);
      }
    }
    TIME(0x08006FDE, 0x08006FF0, 0x080997E1, IW);
    CpuFill32(0, &((u8 *)gMultiSioArea.recvCheckBufp[i])[4], 20);
    TIME(0x080997E2, 0x080997E2, BACK);
    TIME(0x08006FF2, 0x08006FF6, i < 3 ? 0x08006F6D : 0x08006FF9);
  }

  gMultiSioArea.connectedFlags |= gMultiSioArea.recvSuccessFlags;
  TIME(0x08006FF8, 0x0800700C, gMultiSioArea.recvSuccessFlags & 1 ? 0x0800700F : 0x08007095, IW, IW, IW);
  if (gMultiSioArea.recvSuccessFlags & 1) {
    TIME(0x0800700E, 0x08007012, gMultiSioArea.type == SIO_MULTI_PARENT ? 0x08007015 : 0x08007059, IW);
    if (gMultiSioArea.type == SIO_MULTI_PARENT) {
      TIME(0x08007014, 0x0800701A, 0x0800701D);
      if (gMultiSioArea.recvSuccessFlags & 3) {
        TIME(0x0800701C, 0x08007022, gMultiSioArea.recvSuccessFlags == gMultiSioArea.connectedFlags ? 0x08007025 : 0x0800702D);
        if (gMultiSioArea.recvSuccessFlags == gMultiSioArea.connectedFlags) {
          AREA.loadEnable = 1;
          TIME(0x08007024, 0x0800702A, 0x0800702D, IW, IW);
        }
      }
#ifndef MATCHING
      TIME(0x0800702C, 0x0800703E, (AREA.downloadSuccessFlags & 0xE) == (AREA.connectedFlags & 0xE) ? 0x08007041 : 0x08007079,
           IW, IW);
      if ((AREA.downloadSuccessFlags & 0xE) == (AREA.connectedFlags & 0xE)) {
        TIME(0x08007040, 0x08007044, 0x08007077);
        TIME(0x08007076, 0x08007076, 0x08007079, IW);
      }
#endif
      if ((AREA.downloadSuccessFlags & 0xE) == (AREA.connectedFlags & 0xE)) AREA.loadSuccessFlag = 1;
    } else {
      AREA.loadSuccessFlag |= PACKET(gMultiSioArea.recvCheckBufp[0])->loadSuccessFlag;
      TIME(0x08007058, 0x08007074, 0x08007077, IW, IW, IW);
      TIME(0x08007076, 0x08007076, 0x08007079, IW);
    }
    AREA.loadRequest |= PACKET(gMultiSioArea.recvCheckBufp[0])->loadRequest;
    TIME(0x08007078, 0x08007092, 0x08007095, IW, IW, IW, IW);
  }
  TIME(0x08007094, 0x080070A4, BACK, IW);
  return gMultiSioArea.recvSuccessFlags;
}

/** MultiSioStart, 0x080070A8: the console in the lead may start sending. */
void MultiSioStart(void) {
  if (gMultiSioArea.type) AREA.startFlag = 1;
}

/** MultiSioStop, 0x080070C0: the link stopped, with its interrupts, its timer and what was left to answer. */
void MultiSioStop(void) {
  REG_WRITE16(REG_IME, 0);
  REG_WRITE16(REG_IE, REG_READ16(REG_IE) & ~(INTR_FLAG_SERIAL | INTR_FLAG_TIMER3));
  REG_WRITE16(REG_IME, 1);
  REG_WRITE16(REG_SIOCNT, SIO_MULTI_MODE | MULTI_SIO_BAUD_RATE_NO);
  REG_WRITE32(REG_TM3CNT, MULTI_SIO_TIMER_COUNT);
  REG_WRITE16(REG_IF, INTR_FLAG_SERIAL | INTR_FLAG_TIMER3);
  AREA.startFlag = 0;
}
