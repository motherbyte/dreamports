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

/** InputRecorderResetRecordHead, 0x0804CC60: records from the tape's start. */
void InputRecorderResetRecordHead(void) { gInputRecorderHeads.record = 0; }

/** InputRecorderResetPlaybackHead, 0x0804CC6C: reads from the tape's start. */
void InputRecorderResetPlaybackHead(void) { gInputRecorderHeads.playback = 0; }

/** InputRecorderReset, 0x0804CC78: a tape's room, with the demo's buttons unpacked into it, and the task that gives it
 *  back. The recorder is off until its caller says. */
void InputRecorderReset(void) {
  TIME(0x0804CC78, 0x0804CC8A, 0x08006A89, IW);
  gInputRecorderHeads.mode = RECORDER_DISABLED;
  gInputRecorderTapeBuffer = EwramMalloc(TAPE_LENGTH * sizeof(u16));

  TIME(0x0804CC8C, 0x0804CC96, 0x080997F1, IW, IW);
  LZ77UnCompWram(gInputPlaybackData, gInputRecorderTapeBuffer);
  TIME(0x0804CC98, 0x0804CCA8, 0x08001589);
  TaskCreate(CODE(Task_InputRecorder), 0, 0x2000, 0, CODE(InputRecorderEject));
  gInputRecorderHeads.record = 0;
  gInputRecorderHeads.playback = 0;
  TIME(0x0804CCAA, 0x0804CCB4, BACK, IW, IW);
}

/** InputRecorderRead, 0x0804CCCC: the next frame's buttons, or none once the tape is over. */
u16 InputRecorderRead(void) {
  TIME(0x0804CCCC, 0x0804CCD4, gInputRecorderHeads.playback < TAPE_LENGTH ? 0x0804CCE5 : 0x0804CCD7, IW);
  if (gInputRecorderHeads.playback < TAPE_LENGTH) {
    TIME(0x0804CCE4, 0x0804CCF2, BACK, IW, EW, IW);
    return gInputRecorderTapeBuffer[gInputRecorderHeads.playback++];
  }
  TIME(0x0804CCD6, 0x0804CCD8, 0x0804CCF3);
  TIME(0x0804CCF2, 0x0804CCF2, BACK);
  return 0;
}

/** InputRecorderWrite, 0x0804CCF8: a frame's buttons, until the tape is full. */
void InputRecorderWrite(u16 input) {
  if (gInputRecorderHeads.record < TAPE_LENGTH) gInputRecorderTapeBuffer[gInputRecorderHeads.record++] = input;
}

/** Task_InputRecorder, 0x0804CD28: the tape's task does nothing on each frame. */
void Task_InputRecorder(void) { TIME(0x0804CD28, 0x0804CD28, BACK); }

/** InputRecorderEject, 0x0804CD2C: the task over, the tape's room goes back and the recorder is off. */
void InputRecorderEject(struct Task *t) {
  EwramFree(gInputRecorderTapeBuffer);

  gInputRecorderHeads.mode = RECORDER_DISABLED;
  gInputRecorderHeads.record = 0;
  gInputRecorderHeads.playback = 0;
}

/** LZ77UnCompWram, 0x080997F0: the BIOS's LZ77 decompression to the work memory (swi 0x11). */
void LZ77UnCompWram(const void *src, void *dest) {
#ifdef MATCHING
  asm("swi 17\n\tbx lr");
#else
  const u8 *in = (const u8 *)src;
  u32 size = in[1] | in[2] << 8 | (u32)in[3] << 16;
  gba_stack_swi(17, GBA_STACK_NONE);
  // the emulator unpacks it at once, and stalls for as long as the console's BIOS takes
  gba_lz77(in, 0x0A000000u - (u32)src, dest, size);
  if (gba_clock_swi(0x080997F0, 17, (u32)src, (u32)dest, 0, NULL) == 0) TIME(0x080997F2, 0x080997F2, BACK);
#endif
}
