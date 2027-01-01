// The input recorder: a tape of the buttons held on each frame of an act, 2,048 of them, unpacked from the cartridge
// for the title screen's demos, and read or written one a frame. Nothing in the game keeps what it records.
#include "core.h"
#include "malloc.h"
#include "task.h"
#include "time.h"

#define TAPE_LENGTH 0x800
#define RECORDER_DISABLED 0

/** All of the recorder, whose mode core.h has: where on the tape it reads and writes. */
struct RecorderHeads {
  /* 0x00 */ s32 playback;
  /* 0x04 */ s32 record;
  /* 0x08 */ u8 mode;
};

extern struct RecorderHeads gInputRecorderHeads;
extern u16 *gInputRecorderTapeBuffer;

void *EwramMalloc(u32 size);
void EwramFree(void *space);
#ifdef MATCHING
void LZ77UnCompWram(const void *src, void *dest) __attribute__((naked));
#else
#include "stack.h"
void LZ77UnCompWram(const void *src, void *dest);
#endif
void InputRecorderResetRecordHead(void);
void InputRecorderResetPlaybackHead(void);
void InputRecorderReset(void);
void Task_InputRecorder(void);
void InputRecorderEject(struct Task *t);

/** InputRecorderResetRecordHead, 0x08007D20: records from the tape's start. */
void InputRecorderResetRecordHead(void) { gInputRecorderHeads.record = 0; }

/** InputRecorderResetPlaybackHead, 0x08007D2C: reads from the tape's start. */
void InputRecorderResetPlaybackHead(void) { gInputRecorderHeads.playback = 0; }

/** InputRecorderReset, 0x08007D38: a tape's room, with the demo's buttons unpacked into it, and the task that gives it
 *  back. The recorder is off until its caller says. */
void InputRecorderReset(void) {
  TIME(0x08007D38, 0x08007D4A, 0x08007B41, IW);
  gInputRecorderHeads.mode = RECORDER_DISABLED;
  gInputRecorderTapeBuffer = EwramMalloc(TAPE_LENGTH * sizeof(u16));

  TIME(0x08007D4C, 0x08007D56, 0x08097125, IW, IW);
  LZ77UnCompWram(gInputPlaybackData, gInputRecorderTapeBuffer);
  TIME(0x08007D58, 0x08007D68, 0x080025E5);
  TaskCreate(CODE(Task_InputRecorder), 0, 0x2000, 0, CODE(InputRecorderEject));
  gInputRecorderHeads.record = 0;
  gInputRecorderHeads.playback = 0;
  TIME(0x08007D6A, 0x08007D74, BACK, IW, IW);
}

/** InputRecorderRead, 0x08007D8C: the next frame's buttons, or none once the tape is over. */
u16 InputRecorderRead(void) {
  TIME(0x08007D8C, 0x08007D96, gInputRecorderHeads.playback < TAPE_LENGTH ? 0x08007DA5 : 0x08007D99, IW);
  if (gInputRecorderHeads.playback < TAPE_LENGTH) {
    TIME(0x08007DA4, 0x08007DB4, BACK, IW, EW, IW);
    return gInputRecorderTapeBuffer[gInputRecorderHeads.playback++];
  }
  TIME(0x08007D98, 0x08007D9A, 0x08007DB3);
  TIME(0x08007DB2, 0x08007DB4, BACK);
  return 0;
}

/** InputRecorderWrite, 0x08007DBC: a frame's buttons, until the tape is full. */
void InputRecorderWrite(u16 input) {
  if (gInputRecorderHeads.record < TAPE_LENGTH) gInputRecorderTapeBuffer[gInputRecorderHeads.record++] = input;
}

/** Task_InputRecorder, 0x08007DEC: the tape's task does nothing on each frame. */
void Task_InputRecorder(void) { TIME(0x08007DEC, 0x08007DEC, BACK); }

/** InputRecorderEject, 0x08007DF0: the task over, the tape's room goes back and the recorder is off. */
void InputRecorderEject(struct Task *t) {
  EwramFree(gInputRecorderTapeBuffer);

  gInputRecorderHeads.mode = RECORDER_DISABLED;
  gInputRecorderHeads.record = 0;
  gInputRecorderHeads.playback = 0;
}

/** LZ77UnCompWram, 0x08097124: the BIOS's LZ77 decompression to the work memory (swi 0x11). */
void LZ77UnCompWram(const void *src, void *dest) {
#ifdef MATCHING
  asm("swi 17\n\tbx lr");
#else
  const u8 *in = (const u8 *)src;
  u32 size = in[1] | in[2] << 8 | (u32)in[3] << 16;
  gba_stack_swi(17, GBA_STACK_NONE);
  // the emulator unpacks it at once, and stalls for as long as the console's BIOS takes
  gba_lz77(in, 0x0A000000u - (u32)src, dest, size);
  if (gba_clock_swi(0x08097124, 17, (u32)src, (u32)dest, 0, NULL) == 0) TIME(0x08097126, 0x08097126, BACK);
#endif
}
