// The link cable, in the console's 32-bit mode: 32 KB from the console with the cartridge to all the others at once.
#ifndef SIO32_MULTI_LOAD_H
#define SIO32_MULTI_LOAD_H
#include "console.h"

/** What the code keeps. */
struct Sio32MultiLoadArea {
  /* 0x00 */ u8 type;
  /* 0x01 */ u8 state;
  /* 0x02 */ u8 frameCounter;
  /* 0x03 */ u8 downloadSuccessFlag;
  /* 0x04 */ u32 *datap;
  /* 0x08 */ s32 dataCounter;
  /* 0x0C */ u32 checkSum;
  /* 0x10 */ u32 checkSumTmp;
  /* 0x14 */ s32 checkSumCounter;
};

extern struct Sio32MultiLoadArea gSio32MultiLoadArea;

u32 Sio32MultiLoadMain(u32 *progressCounterp);
void Sio32MultiLoadIntr(void);
void Sio32MultiLoadInit(u32 type, void *datap);

#endif
