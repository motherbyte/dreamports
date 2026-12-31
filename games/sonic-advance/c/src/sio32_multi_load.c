// The link cable, in the console's 32-bit mode, as its maker gives it to games: 32 KB from one console to the others.
#include "sio32_multi_load.h"
#include "multi_sio.h"
#include "multiplayer.h"

#define SIO_32BIT_MODE 0x1000
#define SIO_SCK_IN 0x0001
#define SIO_IN_SCK_256K 0x0000
// timer 3, with its control in the top half, and how often it has the next word sent
#define REG_TM3CNT 0x10C
#define TIMER_1CLK 0x00
#define TIMER_INTR_ENABLE 0x40
#define TIMER_ENABLE 0x80
#define TIMER_COUNT (0x10000 - (64 * 32 + 1000 + 256))
#define NUM_WORDS (0x8000 / 4)
/** What comes before the first word. */
#define SYNC_DATA 0xFEFEFEFE
// in frames
#define MODE_WAIT_FRAMES 6
#define TIMEOUT_FRAMES 140

#ifdef MATCHING
typedef volatile unsigned long long vu64;
/** The serial port's four halfwords emptied at once. */
#define CLEAR_SERIAL_DATA() (*(vu64 *)0x04000120 = 0)
#else
#define CLEAR_SERIAL_DATA() (REG_WRITE32(REG_SIOMULTI0, 0), REG_WRITE32(REG_SIOMULTI0 + 4, 0))
#endif

/** Sio32MultiLoadMain, 0x080079E8: a frame of it: the wait until all are in the mode, its start, how far it is, kept at
 *  `progressCounterp`, and its end, with the serial port back as the packets need it. 1 once it has ended. */
u32 Sio32MultiLoadMain(u32 *progressCounterp) {
  s32 dataCounter, dataCounterBak;
  s32 i, ii;
  switch (gSio32MultiLoadArea.state) {
    case 0:
      if (gSio32MultiLoadArea.type || gSio32MultiLoadArea.frameCounter)
        gSio32MultiLoadArea.state = 1;
      break;
    case 1:
      if (gSio32MultiLoadArea.type == SIO_SCK_IN) {
        if (gSio32MultiLoadArea.frameCounter < MODE_WAIT_FRAMES)
          break;
      } else
        REG_WRITE16(REG_SIOCNT, SIO_32BIT_MODE);
      REG_WRITE32(REG_SIOMULTI0, 0);
      REG_WRITE16(REG_IF, INTR_FLAG_SERIAL | INTR_FLAG_TIMER3);
      if (gSio32MultiLoadArea.type == SIO_SCK_IN) {
        REG_WRITE16(REG_SIOCNT, REG_READ16(REG_SIOCNT) | (SIO_ENABLE));
        REG_WRITE32(REG_TM3CNT, TIMER_COUNT | ((TIMER_1CLK | TIMER_INTR_ENABLE | TIMER_ENABLE) << 16));
        REG_WRITE16(REG_IME, 0);
        REG_WRITE16(REG_IE, REG_READ16(REG_IE) | (INTR_FLAG_TIMER3));
        REG_WRITE16(REG_IME, 1);
      } else {
        REG_WRITE16(REG_SIOCNT, REG_READ16(REG_SIOCNT) | (SIO_INTR_ENABLE | SIO_ENABLE));
        REG_WRITE16(REG_IME, 0);
        REG_WRITE16(REG_IE, REG_READ16(REG_IE) | (INTR_FLAG_SERIAL));
        REG_WRITE16(REG_IME, 1);
      }
      gSio32MultiLoadArea.frameCounter = 0;
      gSio32MultiLoadArea.state = 2;
      break;
    case 2:
      dataCounter = gSio32MultiLoadArea.dataCounter;
      dataCounterBak = dataCounter;
      if (dataCounter > NUM_WORDS)
        dataCounter = NUM_WORDS;
      else if (dataCounter < 0)
        dataCounter = 0;
      if (progressCounterp)
        *progressCounterp = dataCounter;
      if (gSio32MultiLoadArea.type != SIO_SCK_IN) {
        while (gSio32MultiLoadArea.checkSumCounter < dataCounter)
          gSio32MultiLoadArea.checkSumTmp += ((s32 *)gSio32MultiLoadArea.datap)[gSio32MultiLoadArea.checkSumCounter++];
        if (dataCounterBak > NUM_WORDS)
          if ((gSio32MultiLoadArea.checkSum += gSio32MultiLoadArea.checkSumTmp) == -1u)
            gSio32MultiLoadArea.downloadSuccessFlag = 1;
      }
      if (dataCounterBak > NUM_WORDS
        || gSio32MultiLoadArea.frameCounter == TIMEOUT_FRAMES)
        gSio32MultiLoadArea.state = 3;
      break;
    case 3:
      REG_WRITE16(REG_IME, 0);
      REG_WRITE16(REG_IE, REG_READ16(REG_IE) & ~(INTR_FLAG_SERIAL | INTR_FLAG_TIMER3));
      REG_WRITE16(REG_IME, 1);
      REG_WRITE16(REG_SIOCNT, SIO_32BIT_MODE);
      REG_WRITE32(REG_SIOCNT, SIO_MULTI_MODE);
      REG_WRITE32(REG_SIOCNT, SIO_MULTI_MODE | MULTI_SIO_BAUD_RATE_NO);
      CLEAR_SERIAL_DATA();
      if (gSio32MultiLoadArea.type)
        REG_WRITE32(REG_TM3CNT, 0);
      REG_WRITE16(REG_IF, INTR_FLAG_SERIAL | INTR_FLAG_TIMER3);
      if (!gSio32MultiLoadArea.type)
        return 1;
      gSio32MultiLoadArea.frameCounter = 0;
      gSio32MultiLoadArea.state = 4;
      break;
    case 4:
      if (gSio32MultiLoadArea.frameCounter >= 3)
        return 1;
      break;
  }
  ++gSio32MultiLoadArea.frameCounter;
  return 0;
}

/** Sio32MultiLoadIntr, 0x08007BCC: a word sent, or one taken, and the sum of them all last. The timer runs it on the console
 *  that sends, and the serial port on the others. */
void Sio32MultiLoadIntr(void) {
  u32 recvTmp = REG_READ32(REG_SIOMULTI0);
  if (gSio32MultiLoadArea.type != SIO_SCK_IN)
    REG_WRITE16(REG_SIOCNT, REG_READ16(REG_SIOCNT) | (SIO_ENABLE));
  if (gSio32MultiLoadArea.type == SIO_SCK_IN) {
    REG_WRITE16(REG_TM3CNT_H, 0);
    if (gSio32MultiLoadArea.dataCounter < 0)
      REG_WRITE32(REG_SIOMULTI0, SYNC_DATA);
    else if (gSio32MultiLoadArea.dataCounter < NUM_WORDS)
      REG_WRITE32(REG_SIOMULTI0, gSio32MultiLoadArea.datap[gSio32MultiLoadArea.dataCounter]);
    else
      REG_WRITE32(REG_SIOMULTI0, gSio32MultiLoadArea.checkSum);
  } else {
    if (gSio32MultiLoadArea.dataCounter < 0) {
      if (recvTmp != SYNC_DATA)
        --gSio32MultiLoadArea.dataCounter;
    } else if (gSio32MultiLoadArea.dataCounter < NUM_WORDS)
      gSio32MultiLoadArea.datap[gSio32MultiLoadArea.dataCounter] = recvTmp;
    else
      gSio32MultiLoadArea.checkSum = recvTmp;
  }
  if (gSio32MultiLoadArea.dataCounter < NUM_WORDS + 3) {
    ++gSio32MultiLoadArea.dataCounter;
    if (gSio32MultiLoadArea.type == SIO_SCK_IN) {
      REG_WRITE16(REG_SIOCNT, REG_READ16(REG_SIOCNT) | (SIO_ENABLE));
      REG_WRITE16(REG_TM3CNT_H, TIMER_1CLK | TIMER_INTR_ENABLE | TIMER_ENABLE);
    }
  }
}

/** Sio32MultiLoadInit, 0x08007C94: ready to send what is at `datap`, with its sum, or to take it there. */
void Sio32MultiLoadInit(u32 type, void *datap) {
  s32 checkSum = 0;
  s32 i;
  REG_WRITE16(REG_IME, 0);
  REG_WRITE16(REG_IE, REG_READ16(REG_IE) & ~(INTR_FLAG_SERIAL | INTR_FLAG_TIMER3));
  REG_WRITE16(REG_IME, 1);
  CpuFill32(0, &gSio32MultiLoadArea, sizeof(gSio32MultiLoadArea));
  REG_WRITE32(REG_SIOCNT, SIO_MULTI_MODE | MULTI_SIO_BAUD_RATE_NO);
  gSio32MultiLoadArea.datap = datap;
  gSio32MultiLoadArea.dataCounter = -1;
  if (type) {
    REG_WRITE32(REG_TM3CNT, 0);
    gSio32MultiLoadArea.type = SIO_SCK_IN;
    for (i = 0; i < NUM_WORDS; ++i)
      checkSum += ((s32 *)datap)[i];
    gSio32MultiLoadArea.checkSum = ~checkSum;
    REG_WRITE16(REG_SIOCNT, SIO_32BIT_MODE);
    REG_WRITE16(REG_SIOCNT, SIO_32BIT_MODE | SIO_SCK_IN | SIO_IN_SCK_256K);
  }
}
