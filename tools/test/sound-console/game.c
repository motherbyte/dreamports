// A program of the project's own for npm run test:sound-console: a game that is its own sound engine, and gives the
// kit's sound hardware the registers it writes and each frame's samples for the two FIFOs. Each frame does one thing.
#include "gba.h"
#include "clock.h"

static int frame;
static int8_t loud[224], quiet[224];
static uint64_t from;

// on the kit's clock, a wave note at the slowest pitch, whose steps come 16,384 cycles apart, the first of them loud and
// the second silent, started 100 cycles into the 100th step of the frame that starts at `start` and stopped at `stop`
static void wave_note(uint64_t start, uint64_t stop) {
  gba_clock_resume(start + 10 * 256);
  gba_sound_console_write(0x81, 0x44);
  gba_sound_console_write(0x70, 0x40);   // the wave's samples, written to the bank that isn't playing
  gba_sound_console_write(0x90, 0xF0);
  for (int i = 1; i < 16; i++) gba_sound_console_write(0x90 + i, 0x00);
  gba_sound_console_write(0x70, 0x80);
  gba_sound_console_write(0x73, 0x20);
  gba_sound_console_write(0x74, 0x00);
  gba_clock_resume(start + 100 * 256 + 100);
  gba_sound_console_write(0x75, 0x80);
  gba_clock_resume(stop);
  gba_sound_console_write(0x70, 0x00);
}

void game_start(void) {
  for (int i = 0; i < 224; i++) loud[i] = 64;
  gba_sound_console();
  // the sound on, FIFO A at full volume to both sides, the bias at its middle
  gba_sound_console_write(0x84, 0x80);
  gba_sound_console_write(0x82, 0x04);
  gba_sound_console_write(0x83, 0x03);
  gba_sound_console_write(0x88, 0x00);
  gba_sound_console_write(0x89, 0x02);
}

void game_step(uint16_t keys) {
  (void)keys;
  // frame 0: FIFO A holds 64. Frame 1: no samples given. Frame 2: the first square wave, loud, to both sides.
  // Frame 3: the sound switched off. Frame 4: on the kit's clock, the sound on again and a square wave started at the
  // mix's 400th step and stopped at its 700th, as a voice the sound library starts and a later call stops in one frame.
  // Frames 5 and 6: a wave note stopped 8 cycles before its second step, and one stopped 8 cycles after it.
  if (frame == 0) gba_sound_console_samples(loud, quiet, 224);
  if (frame == 2) {
    gba_sound_console_write(0x80, 0x77);
    gba_sound_console_write(0x81, 0x11);
    gba_sound_console_write(0x62, 0x80);
    gba_sound_console_write(0x63, 0xF0);
    gba_sound_console_write(0x64, 0x00);
    gba_sound_console_write(0x65, 0x87);
  }
  if (frame == 3) gba_sound_console_write(0x84, 0x00);
  if (frame == 4) {
    gba_clock_start();
    from = gba_clock_now() & ~(uint64_t)255;
    gba_sound_console_fifo(from);
    gba_sound_console_write(0x84, 0x80);
    gba_sound_console_write(0x80, 0x77);
    gba_sound_console_write(0x81, 0x11);
    gba_sound_console_write(0x62, 0x80);
    gba_sound_console_write(0x64, 0x00);
    gba_clock_resume(from + 400 * 256 + 100);
    gba_sound_console_write(0x63, 0xF0);
    gba_sound_console_write(0x65, 0x87);
    // stopped as the sound library's CgbOscOff does: the envelope at 0 and the voice started again
    gba_clock_resume(from + 700 * 256 + 100);
    gba_sound_console_write(0x63, 0x08);
    gba_sound_console_write(0x65, 0x80);
  }
  // a note's first step comes its period and 24 cycles after the write that starts it, and its second a period later:
  // 124 cycles into the frame's 228th step. A frame's sound is 1,097 steps
  if (frame == 5) wave_note(from + 1097 * 256, from + (1097 + 228) * 256 + 116);
  if (frame == 6) wave_note(from + 2 * 1097 * 256, from + (2 * 1097 + 228) * 256 + 132);
  frame++;
}
