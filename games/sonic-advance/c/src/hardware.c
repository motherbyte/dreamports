// The console's hardware as the twins reach it in a Dreamport, where the kit is the hardware: nothing here is a twin,
// and the console's own compiler builds none of it.
#ifndef MATCHING
#include "console.h"
#include "core.h"
#include "clock.h"
#include "console_registers.h"
#include "stack.h"
#include "wide_front.h"

// Where the console has an address, in a Dreamport: the work memory and the cartridge are at their own addresses, and
// so are the colours, the video memory and the sprites' list, the kit's (gba.h). Each memory shows again all through
// its stretch of addresses, as on the console, and the cartridge in each of its three. NULL for anywhere else, and for
// the cartridge when it's written to: the console's DMA reads nothing there and writes nothing.
static u8 *console_at(u32 address, int writing) {
  switch (address >> 24) {
  case 0x02: return (u8 *)(0x02000000 + (address & 0x3FFFF));
  case 0x03: return (u8 *)(0x03000000 + (address & 0x7FFF));
  case 0x05: return (u8 *)gba_pal + (address & 0x3FF);
  case 0x06: {
    u32 at = address & 0x1FFFF;
    return (u8 *)gba_vram + (at >= 0x18000 ? at - 0x8000 : at);
  }
  case 0x07: return (u8 *)gba_oam + (address & 0x3FF);
  case 0x08: case 0x09: case 0x0A: case 0x0B: case 0x0C: case 0x0D:
    if (writing || (address & 0x1FFFFFF) >= gba_rom_size) return NULL;
    return (u8 *)(0x08000000 + (address & 0x1FFFFFF));
  default: return NULL;
  }
}

// the console's address of a pointer into the save's flash, which the kit keeps elsewhere, for the console's stack
u8 *console_flash(void);
static uint32_t console_address(uint32_t pointer) {
  uint32_t flash = (uint32_t)(uintptr_t)console_flash();
  return pointer - flash < 0x10000u ? 0x0E000000u + (pointer - flash) : pointer;
}

// ---------------------------------------------------------------------------------------------------------------
// The registers. The display's are the kit's, gba_io, written through gba_write so the kit draws with them. The rest,
// the interrupts', the DMA channels', the timers', the sound's, the link cable's and the buttons', are kept beside them,
// as the console keeps them, by how far each is from 0x04000000.
enum {
  IO_DISPSTAT = 0x004, IO_VCOUNT = 0x006, IO_SOUNDBIAS = 0x088, IO_KEYINPUT = 0x130, IO_RCNT = 0x134, IO_IE = 0x200,
  IO_IF = 0x202, IO_IME = 0x208, IO_SIOCNT = 0x128, IO_TM3CNT = 0x10C,
  STAT_VBLANK = 0x0001, STAT_HBLANK = 0x0002, STAT_VCOUNT = 0x0004, STAT_VBLANK_IRQ = 0x0008, STAT_HBLANK_IRQ = 0x0010,
  STAT_VCOUNT_IRQ = 0x0020, IRQ_VBLANK = 0x0001, IRQ_HBLANK = 0x0002, IRQ_VCOUNT = 0x0004, LINES = 228,
};
// where they are, which the function check asks for before it gives a twin the original's (twin-worker.mjs)
const u32 console_registers_at = 0x04000000;
// the buttons held this frame, a bit each as KEYINPUT has them when they're down; the line being drawn; whether the
// V-blank is on, as the main loop's wait for its end reads it
static u16 console_keys;
static int console_line = LINES - 1, console_in_vblank;
// how many interrupts are being seen to: their handlers change the display's status, which isn't looking for the end
static int console_handling;

void console_set_keys(u16 keys) { console_keys = keys; }

// whether the console's time is power-on's, which the clock keeps, until the game first waits for a frame
static int console_timed;
// whether it's the V-blank's work's, from the frame's end the game waited for until the blank lines are over, and
// which of the console's frames ends next
static int console_blank_timed;

// where the line count is, a line on: time goes on while the game waits for a line by reading it from memory. On
// power-on, it's the line the console's time has reached
u32 console_vcount_at(void) {
  if (console_timed) {
    console_io[IO_VCOUNT >> 1] = gba_clock_vcount();
    return (u32)&console_io[IO_VCOUNT >> 1];
  }
  // with no clock going, as in the function check, the line stays where the call started, as the check gives it in
  // console_io and holds the original's: the console's own doesn't move in a call there either
  if (!gba_clock_running()) return (u32)&console_io[IO_VCOUNT >> 1];
  console_line = (console_line + 1) % LINES;
  console_io[IO_VCOUNT >> 1] = (u16)console_line;
  return (u32)&console_io[IO_VCOUNT >> 1];
}


u16 console_read16(u32 at) {
  if (at == IO_DISPSTAT && console_blank_timed) {
    // in the V-blank's work, the blank lines are over when the console's time says: lines 160 to 226
    u16 line = gba_clock_vcount();
    u16 status = (line >= 160 && line < 227 ? STAT_VBLANK : 0) | ((gba_io[IO_DISPSTAT >> 1] >> 8) == line ? STAT_VCOUNT : 0)
      | (gba_clock_hblank() ? STAT_HBLANK : 0);
    if (!(status & STAT_VBLANK) && !console_handling) {
      console_blank_timed = 0;
      console_in_vblank = 0;
    }
    return (gba_io[IO_DISPSTAT >> 1] & ~7) | status;
  }
  if (at == IO_DISPSTAT) {
    // in the V-blank as the frame's time says, or as the console was when the function check gives its registers in
    // console_io, which play never writes there, the display's being the kit's
    u16 status = (console_in_vblank || (console_io[IO_DISPSTAT >> 1] & STAT_VBLANK) ? STAT_VBLANK : 0)
      | ((gba_io[IO_DISPSTAT >> 1] >> 8) == console_line ? STAT_VCOUNT : 0)
      // in a line's H-blank as the console's time says, where it's kept: a read of the whole register, as the save's
      // keeps it, has the instructions before it told first
      | (gba_clock_running() && gba_clock_hblank() ? STAT_HBLANK : 0);
    // the V-blank's end comes as soon as the game looks for it: the frame's drawing waits for the game's next step. An
    // interrupt's handler only changes the register, as the V-blank's own does at its start
    if (!console_handling) console_in_vblank = 0;
    return (gba_io[IO_DISPSTAT >> 1] & ~7) | status;
  }
  // with no clock going, as in the function check, the line the call started on, as console_vcount_at gives it; with
  // one, the line the console's time is on, which in a line's H-blank is still that line, as its interrupt reads it
  if (at == IO_VCOUNT) return gba_clock_running() ? gba_clock_vcount() : console_io[IO_VCOUNT >> 1];
  if (at == IO_KEYINPUT) return ~console_keys & 0x3FF;
  if (at == IO_SIOCNT) return gba_link_control(console_io[IO_SIOCNT >> 1]);
  if (at < sizeof gba_io) return gba_io[at >> 1];
  return at < sizeof console_io ? console_io[at >> 1] : 0;
}

void console_write16(u32 at, u16 value) {
  // the console's time takes what decides it: the DMA channels', the timers', the sound's and WAITCNT
  // and the interrupts' and the display's status, which decide when it takes one
  // but timer 3's while the console is on a cable, whose transfers it paces (kit/gba/c/link.c)
  if (gba_linked() && (at & ~2u) == IO_TM3CNT) console_io[at >> 1] = value;
  else if ((at >= 0x80 && at < 0x88) || (at >= 0xB0 && at < 0xE0) || (at >= 0x100 && at < 0x110) || at == 0x204 || at == IO_DISPSTAT
      || at == IO_IE || at == IO_IF || at == IO_IME)
    gba_clock_written(0x04000000u + at, value);
  // the display's status is the kit's, which the clock reads too
  // and its three lowest bits, which the console sets itself, stay as they are
  if (at == IO_DISPSTAT) gba_write(at, (value & ~7) | (gba_io[IO_DISPSTAT >> 1] & 7));
  else if (at < sizeof gba_io) gba_write(at, value);
  else if (at == IO_IF) console_io[IO_IF >> 1] &= ~value;   // a 1 says an interrupt was seen to
  else if (at < sizeof console_io) console_io[at >> 1] = value;
}

// ---------------------------------------------------------------------------------------------------------------
// The four DMA channels, each given its three words as the console takes them. A channel starts only as its switch
// goes on: a start while it's on already is no start. One asked to start at the V-blank, at each line's H-blank or at
// the sound's time waits, on, which is also what a size that spills into the control asks for; the V-blank and the
// lines run those (console_vblank, console_hblank) and the sound's never run here, as the sound is the kit's. One to
// start now runs at once, each address going up, down or nowhere as its control says, and is then off unless it
// repeats. A value of the Dreamport's own, as a fill's is, is read where it is, as the console reads its stack.
struct console_dma { u32 src, dest, count; u16 control; const u8 *own; u8 *into; int none; };
static struct console_dma dma[4];
// what the channels last moved, which a register no one can read gives a DMA in its place, as the bus still holds it:
// a halfword twice over, or a word. A channel's first unit gets what the processor was fetching then instead, which
// the Dreamport has only where a twin says it (console_dma3_into), and elsewhere it gets what the last channel moved
static u32 dma_bus;
// what a channel last moved, which one with no source moves again: a source below the work memory, 0x02000000, as it
// was written, is none, and each of its units is the last one any channel read (mGBA 0.10.5's dma.c)
static u32 dma_moved;

// A register as a DMA reads it from 0x04000000 on, by how far it is from there, as mGBA 0.10.5's GBAIORead has it and
// GBATEK's table of the registers agrees: one a game can read, as the processor reads it; the control of a channel as
// it is; the sound's, but SOUNDCNT_H, X and BIAS, 0 while the sound is off; a few unused ones and the channels'
// counts 0; and any other, written only or not there at all, what the bus holds. A timer's count is what the Dreamport
// keeps in its place, the last written, where the console's goes on with its time.
static u16 dma_read_register(u32 at) {
  switch (at) {
  case 0x10: case 0x12: case 0x14: case 0x16: case 0x18: case 0x1A: case 0x1C: case 0x1E: case 0x20: case 0x22:
  case 0x24: case 0x26: case 0x28: case 0x2A: case 0x2C: case 0x2E: case 0x30: case 0x32: case 0x34: case 0x36:
  case 0x38: case 0x3A: case 0x3C: case 0x3E: case 0x40: case 0x42: case 0x44: case 0x46: case 0x4C: case 0x54:
  case 0xA0: case 0xA2: case 0xA4: case 0xA6: case 0xB0: case 0xB2: case 0xB4: case 0xB6: case 0xBC: case 0xBE:
  case 0xC0: case 0xC2: case 0xC8: case 0xCA: case 0xCC: case 0xCE: case 0xD4: case 0xD6: case 0xD8: case 0xDA:
    return (u16)dma_bus;
  case 0xB8: case 0xC4: case 0xD0: case 0xDC: case 0x20A:
  case 0x66: case 0x6A: case 0x6E: case 0x76: case 0x7A: case 0x7E: case 0x86: case 0x8A: case 0x136: case 0x142:
  case 0x15A: case 0x206: case 0x302:
    return 0;
  case 0x60: case 0x62: case 0x64: case 0x68: case 0x6C: case 0x70: case 0x72: case 0x74: case 0x78: case 0x7C:
  case 0x80:
    if (!(console_read16(0x84) & 0x80)) return 0;
    return console_read16(at);
  case 0x00: case 0x02: case 0x04: case 0x06: case 0x08: case 0x0A: case 0x0C: case 0x0E: case 0x48: case 0x4A:
  case 0x50: case 0x52: case 0x82: case 0x84: case 0x88: case 0x90: case 0x92: case 0x94: case 0x96: case 0x98:
  case 0x9A: case 0x9C: case 0x9E: case 0xBA: case 0xC6: case 0xD2: case 0xDE: case 0x100: case 0x102: case 0x104:
  case 0x106: case 0x108: case 0x10A: case 0x10C: case 0x10E: case 0x120: case 0x122: case 0x124: case 0x126:
  case 0x128: case 0x12A: case 0x130: case 0x132: case 0x134: case 0x140: case 0x154: case 0x156: case 0x158:
  case 0x200: case 0x202: case 0x204: case 0x208: case 0x300:
    return console_read16(at);
  case 0x150: case 0x152:
    // the link's receive register, read, says it was
    console_io[0x158 >> 1] &= ~2;
    return console_read16(at);
  case 0x800: case 0x802:
    // the memory's control, which the console shows again at 0x04000800 and the emulator keeps at 0x210
    return console_io[(at - 0x800 + 0x210) >> 1];
  default:
    return (u16)dma_bus;
  }
}

static void dma_run(struct console_dma *d) {
  static const int step[4] = { 1, -1, 0, 1 };
  u32 count = d->count, wide = d->control >> 10 & 1 ? 4 : 2, i, b;
  int from_step = step[d->control >> 7 & 3] * (int)wide, to_step = step[d->control >> 5 & 3] * (int)wide;
  // a count of none is the most the channel takes
  if (count == 0) count = d == &dma[3] ? 0x10000 : 0x4000;
  for (i = 0; i < count; i++) {
    u32 at = d->src + i * from_step;
    const u8 *from = d->own ? d->own + (int)i * from_step : console_at(at, 0);
    u8 *to = d->into ? d->into + (int)i * to_step : console_at(d->dest + i * to_step, 1);
    // past the cartridge's end the console reads what its bus is left holding: each halfword the address's own, halved
    u8 bus[4];
    if (d->none) {
      for (b = 0; b < wide; b++) bus[b] = (u8)(dma_moved >> (8 * b));
      from = bus;
    }
    if (from == NULL && at >> 24 >= 0x08 && at >> 24 <= 0x0D) {
      for (b = 0; b < wide; b += 2) { bus[b] = (u8)((at + b) >> 1); bus[b + 1] = (u8)((at + b) >> 9); }
      from = bus;
    }
    // and from 0x04000000 on, the hardware's registers, each halfword as a DMA reads it
    if (from == NULL && at >> 24 == 0x04) {
      for (b = 0; b < wide; b += 2) {
        u16 v = dma_read_register((at + b) & 0x00FFFFFEu);
        bus[b] = (u8)v;
        bus[b + 1] = (u8)(v >> 8);
      }
      from = bus;
    }
    if (from != NULL && !d->none) dma_moved = wide == 4 ? (u32)(from[0] | from[1] << 8 | from[2] << 16 | (u32)from[3] << 24) : (u32)(from[0] | from[1] << 8) * 0x10001u;
    if (from != NULL) dma_bus = wide == 4 ? (u32)(from[0] | from[1] << 8 | from[2] << 16 | (u32)from[3] << 24) : (u32)(from[0] | from[1] << 8) * 0x10001u;
    if (from != NULL && to != NULL) for (b = 0; b < wide; b++) to[b] = from[b];
    // a register is written as the processor writes one, a halfword at a time
    else if (from != NULL && !d->into && (d->dest + i * to_step) >> 24 == 0x04) {
      u32 reg = (d->dest + i * to_step) & 0x00FFFFFE;
      for (b = 0; b < wide; b += 2) {
        u16 v = (u16)(from[b] | from[b + 1] << 8);
        int true_value;
        // a layer's scroll from a line's effect that said where it really is, for the widescreen view (extras.c)
        if (!d->own && reg + b >= 0x10 && reg + b < 0x20 && sa_wide_line_true_at(at + b, v, &true_value))
          gba_write_true(reg + b, v, true_value);
        else
          console_write16(reg + b, v);
      }
    }
  }
  // a repeating channel goes on from where it got to, its destination back where it started if its control says so
  if (!d->own) d->src += count * from_step;
  if ((d->control >> 5 & 3) != 3) d->dest += count * to_step;
  if (!(d->control & 0x0200) || !(d->control >> 12 & 3)) d->control &= ~0x8000;
  console_io[(0xBA + 12 * (d - dma)) >> 1] = d->control;
}

/** The H-blank's copy the frame is drawn with, for the widescreen view (extras.c): where channel 0 reads, the register
 *  it writes and how many halfwords a line, while it repeats at each line's H-blank; 0 when it doesn't. */
int console_hblank_copy(u32 *src, u32 *dest, u32 *halfwords) {
  const struct console_dma *d = &dma[0];
  if (!(d->control & 0x8000) || (d->control >> 12 & 3) != 2 || d->own) return 0;
  *src = d->src;
  *dest = d->dest;
  *halfwords = d->count;
  return 1;
}

// the console's time: a channel's three words as the processor writes them, a value of the Dreamport's own read from
// where the console has its stack
static void dma_timed(u32 n, u32 src, int own, u32 dest, u32 control) {
  u32 at = 0x040000B0u + 12 * (n & 3);
  if (own) src = 0x03007F00u;
  gba_clock_written(at, (u16)src);
  gba_clock_written(at + 2, (u16)(src >> 16));
  gba_clock_written(at + 4, (u16)dest);
  gba_clock_written(at + 6, (u16)(dest >> 16));
  gba_clock_written(at + 8, (u16)control);
  gba_clock_written(at + 10, (u16)(control >> 16));
}

static void dma_start(u32 n, u32 src, const u8 *own, u32 dest, u8 *into, u32 control) {
  struct console_dma *d = &dma[n & 3];
  if (!into) dma_timed(n, src, own != NULL, dest, control);
  u16 was = d->control;
  u32 wide;
  d->control = (u16)(control >> 16) & (n == 3 ? 0xFFE0 : 0xF7E0);
  // the control as the processor reads it back, on while the channel is, as the console's is
  console_io[(0xBA + 12 * (n & 3)) >> 1] = d->control;
  if (!(d->control & 0x8000) || (was & 0x8000)) return;
  wide = d->control >> 10 & 1 ? 4 : 2;
  // a channel's address registers keep 28 bits, so the top four of an address are lost as it's written: a source of
  // 0x48136049 reads the cartridge at 0x08136048. mGBA 0.10.5's dma.c and GBATEK agree on it for DMA3's two and the
  // other channels' sources. DMA0's source and the other channels' destinations at 0x08000000 and up, which GBATEK
  // has at 27 bits and mGBA makes a source of 0 or leaves where they were, are taken as they come, as no game's are
  d->src = src & 0x0FFFFFFFu & ~(wide - 1);
  d->own = own;
  d->none = own == NULL && src < 0x02000000u;
  d->into = into;
  d->dest = dest & 0x0FFFFFFFu & ~(wide - 1);
  d->count = control & (n == 3 ? 0xFFFF : 0x3FFF);
  if (!(d->control >> 12 & 3)) dma_run(d);
}

/** A timer's register written through a pointer to where the console has it: the console's time takes it at its store. */
void console_timer_wrote(const volatile u16 *at) { gba_clock_written((u32)(uintptr_t)at, *at); }

void console_dma(u32 n, u32 src, u32 dest, u32 control) { dma_start(n, src, NULL, dest, NULL, control); }
void console_dma_own(u32 n, const void *src, u32 dest, u32 control) { dma_start(n, 0, (const u8 *)src, dest, NULL, control); }
void console_dma3(u32 src, u32 dest, u32 control) { dma_start(3, src, NULL, dest, NULL, control); }
void console_dma3_own(const void *src, u32 dest, u32 control) { dma_start(3, 0, (const u8 *)src, dest, NULL, control); }
/** DMA channel 3 copying into a value of the Dreamport's own, as a twin's local is where the console's function has
 *  its stack: the channel starts, or doesn't, as the console's does, and what it copies lands there. */
// `fetching` is where the original's processor is fetching as the channel starts: the bus holds that halfword, twice
// over, so a first unit from a register nobody can read gets it, and the units after it what the channel last moved
void console_dma3_into(u32 src, void *dest, u32 control, u32 fetching) {
  const u8 *op = fetching ? console_at(fetching, 0) : NULL;
  if (op != NULL) dma_bus = (u32)(op[0] | op[1] << 8) * 0x10001u;
  dma_start(3, src, NULL, 0, (u8 *)dest, control);
}

/** A halfword stored at an address of the console's, as its processor stores one: at the address with its lowest bit
 *  dropped, in whichever memory is there, and nowhere for the cartridge. */
void console_store16(u32 at, u16 value) {
  u8 *to = console_at(at & ~1u, 1);
  if (to != NULL) { to[0] = (u8)value; to[1] = (u8)(value >> 8); }
}
/** A halfword loaded from an address of the console's, its lowest bit dropped, in whichever memory shows there: each
 *  shows again all through its stretch of addresses, so one past the work memory's end reads its start. */
u16 console_load16(u32 at) {
  const u8 *from = console_at(at & ~1u, 0);
  if (from == NULL) from = (const u8 *)(at & ~1u);
  return (u16)(from[0] | from[1] << 8);
}
/** A byte loaded the same way. */
u8 console_load8(u32 at) {
  const u8 *from = console_at(at, 0);
  return from != NULL ? *from : *(const u8 *)at;
}
/** A channel stopped as the console's library stops one: its timing, its request and its repeat off, then its switch,
 *  each store as the console's time takes it. */
void console_dma_stop(u32 n) {
  struct console_dma *d = &dma[n & 3];
  u32 at = 0x040000BAu + 12 * (n & 3);
  d->control &= ~(0x3000 | 0x0800 | 0x0200);
  gba_clock_written(at, d->control);
  d->control &= ~0x8000;
  gba_clock_written(at, d->control);
}

// the channels waiting for this moment: 1 the V-blank, 2 a line's H-blank
static void dma_at(u32 timing) {
  u32 n;
  for (n = 0; n < 4; n++) {
    if (!(dma[n].control & 0x8000) || (dma[n].control >> 12 & 3) != timing) continue;
    // with the console's time going, a line's H-blank starts a channel only once the processor's store has switched
    // it on, which the clock takes at that instruction: the C asks for it as it does the run's work, before the clock
    // has gone through the run, and an H-blank in between is one the console's channel misses
    if (timing == 2 && gba_clock_running() && !(gba_clock_dma_control((int)n) & 0x8000)) continue;
    dma_run(&dma[n]);
  }
}

void console_vblank_dma3(void) { if ((dma[3].control & 0xB000) == 0x9000) dma_run(&dma[3]); }

// ---------------------------------------------------------------------------------------------------------------
// the stack the cartridge's start sets for interrupts, IWRAM_END - 0x60, on which the BIOS calls the handler
#define CONSOLE_IRQ_STACK 0x03007FA0u

// The interrupts, as the cartridge's own handler takes them (IntrMain, ARM code the engine copies to the fast work
// memory and the BIOS jumps to): of those both enabled and asked for, the first in its order, seen to and then run
// from gIntrTable, one after another while any is left and the master switch is on.
static const u16 intr_order[13] = { 0x00C0, IRQ_VBLANK, IRQ_HBLANK, IRQ_VCOUNT, 0x0008, 0x0010, 0x0020, 0x0100, 0x0200, 0x0400, 0x0800, 0x1000, 0x2000 };

// Whether the console runs Tiny Chao Garden's program, which the game unpacks to the work memory and soft resets into: it
// has an interrupt handler of its own, with an order and a table of its own (garden_crt0.c), and says itself when the
// V-blank's has run, where the cartridge's leaves that to the function it calls.
static int console_garden;
static const u16 garden_order[9] = { 0x0080, IRQ_VBLANK, 0x0020, IRQ_HBLANK, IRQ_VCOUNT, 0x0010, 0x0100, 0x0800, 0x1000 };
extern void (*gUnknown_03002F90[])(void);
static void console_intr_checked(u16 value);

// With the console's time going, its clock raises the display's and the timers' interrupts and takes them where the
// console does, and the cartridge's code runs from it (console_intr_main): these are for a build without it.
void console_interrupt(u16 flags) {
  if (gba_clock_running()) return;
  console_io[IO_IF >> 1] |= flags;
  for (;;) {
    u16 pending = console_io[IO_IE >> 1] & console_io[IO_IF >> 1];
    u32 i;
    if (!(console_io[IO_IME >> 1] & 1) || !pending) return;
    if (console_garden) {
      for (i = 0; i < 8 && !(pending & garden_order[i]); i++) {}
      console_io[IO_IF >> 1] &= ~(pending & garden_order[i]);
      if (i == 1) console_intr_checked(IRQ_VBLANK);
    } else {
      for (i = 0; i < 12 && !(pending & intr_order[i]); i++) {}
      console_io[IO_IF >> 1] &= ~(pending & intr_order[i]);
    }
    console_handling++;
    gba_stack_interrupt(CONSOLE_IRQ_STACK, GBA_CLOCK_BIOS_BACK);
    TWIN(console_garden ? gUnknown_03002F90[i] : gIntrTable[i])();
    gba_stack_interrupted();
    console_handling--;
  }
}

// The cartridge's interrupt code, IntrMain, as the console runs it from its copy in the fast work memory, where the
// BIOS jumps: each interrupt in its order looked for among those enabled and raised, three ARM instructions each, up to
// the first that is, which is acknowledged in IF, and its function from gIntrTable called, which goes back to the BIOS.
static void console_intr_main(void) {
  static const u32 reaches_ie = 0x04000200;
  u16 pending = console_io[IO_IE >> 1] & gba_clock_interrupts(), seen;
  u32 i, at[2];
  for (i = 0; i < 12 && !(pending & intr_order[i]); i++) {}
  gba_clock_run_arm(0x030004B0, i < 12 ? 0x030004D0 + 12 * i : 0x0300055C, 0x03000560, &reaches_ie, 1);
  seen = pending & intr_order[i];
  console_io[IO_IF >> 1] &= ~seen;
  gba_clock_written(0x04000000u + IO_IF, seen);
  at[0] = 0x04000000u + IO_IF;
  at[1] = 0x03000470u + 4 * i;
  gba_clock_run_arm(0x03000560, 0x03000570, (u32)(uintptr_t)gIntrTable[i], at, 2);
  console_handling++;
  gba_stack_interrupt(CONSOLE_IRQ_STACK, GBA_CLOCK_BIOS_BACK);
  TWIN(gIntrTable[i])();
  gba_stack_interrupted();
  console_handling--;
}

// The same of the garden's, from its copy at 0x03000000: three instructions for each interrupt too, but one more after
// the first, for the cartridge's own, and one more for the V-blank, which it says it has seen to.
static void console_garden_intr_main(void) {
  static const u32 reaches_ie = 0x04000200, reaches_check = 0x03FFFFF8;
  static const u8 ends[9] = { 0x24, 0x34, 0x40, 0x4C, 0x58, 0x64, 0x70, 0x7C, 0x84 };
  u16 pending = console_io[IO_IE >> 1] & gba_clock_interrupts(), seen;
  u32 i, at[2];
  for (i = 0; i < 8 && !(pending & garden_order[i]); i++) {}
  gba_clock_run_arm(0x03000000, 0x03000014, 0x03000018, &reaches_ie, 1);
  gba_clock_arm_skip(0x03000018);
  if (i == 0) {
    gba_clock_run_arm(0x0300001C, 0x03000024, 0x03000088, NULL, 0);
  } else {
    gba_clock_run_arm(0x0300001C, 0x0300002C, 0x03000030, NULL, 0);
    if (i == 1) {
      console_intr_checked(IRQ_VBLANK);
      gba_clock_run_arm(0x03000030, 0x03000034, 0x03000088, &reaches_check, 1);
    } else {
      gba_clock_arm_skip(0x03000030);
      gba_clock_run_arm(0x03000034, 0x03000000 + ends[i], 0x03000088, NULL, 0);
    }
  }
  seen = pending & garden_order[i];
  console_io[IO_IF >> 1] &= ~seen;
  gba_clock_written(0x04000000u + IO_IF, seen);
  at[0] = 0x04000000u + IO_IF;
  at[1] = (u32)(uintptr_t)&gUnknown_03002F90[i];
  gba_clock_run_arm(0x03000088, 0x03000098, (u32)(uintptr_t)gUnknown_03002F90[i], at, 2);
  console_handling++;
  gba_stack_interrupt(CONSOLE_IRQ_STACK, GBA_CLOCK_BIOS_BACK);
  TWIN(gUnknown_03002F90[i])();
  gba_stack_interrupted();
  console_handling--;
}

// The link cable's interrupts, the port's and timer 3's, which the kit's cable raises between two frames: the function
// the cartridge's handler runs for them, the first in its order.
static void console_link_interrupt(u16 flags) {
  (void)flags;
  console_handling++;
  gba_stack_interrupt(CONSOLE_IRQ_STACK, GBA_CLOCK_BIOS_BACK);
  TWIN(gIntrTable[0])();
  gba_stack_interrupted();
  console_handling--;
}

// the halfword where the game's interrupt functions say which they saw to, which the BIOS's waits look for
static u16 console_intr_check(void) { return *(vu16 *)0x03007FF8; }
static void console_intr_checked(u16 value) { *(vu16 *)0x03007FF8 = value; }

// The V-blank: the line count at its first line, its DMA, then its interrupt as the display's status asks for it.
static void console_vblank(void) {
  console_line = 160;
  console_io[IO_VCOUNT >> 1] = 160;
  console_in_vblank = 1;
  dma_at(1);
  if (gba_io[IO_DISPSTAT >> 1] & STAT_VBLANK_IRQ) console_interrupt(IRQ_VBLANK);
  if ((gba_io[IO_DISPSTAT >> 1] & STAT_VCOUNT_IRQ) && (gba_io[IO_DISPSTAT >> 1] >> 8) == 160) console_interrupt(IRQ_VCOUNT);
}

// After each line the kit draws: its H-blank DMA and interrupt, and the next line's count and its interrupt.
void console_hblank(int y) {
  console_line = y;
  console_io[IO_VCOUNT >> 1] = (u16)y;
  dma_at(2);
  if (gba_io[IO_DISPSTAT >> 1] & STAT_HBLANK_IRQ) console_interrupt(IRQ_HBLANK);
  console_line = y + 1;
  console_io[IO_VCOUNT >> 1] = (u16)(y + 1);
  if ((gba_io[IO_DISPSTAT >> 1] & STAT_VCOUNT_IRQ) && (gba_io[IO_DISPSTAT >> 1] >> 8) == console_line) console_interrupt(IRQ_VCOUNT);
}

// ---------------------------------------------------------------------------------------------------------------
// The sound: the engine is the game's own, run in the console's memory, and the kit is the sound hardware. The engine's
// library says each register it writes (console_wrote): the sound chip's go to the kit as they're written. The two
// FIFOs are the kit's clock's, which the library's DMA registers reach as its runs store them, and which plays each
// FIFO's samples at its timer's overflows, as the console does (gba_sound_console_fifo).
void console_wrote(const volatile void *where, u32 bytes) {
  u32 at = (u32)((const u8 *)where - (const u8 *)console_io), i;
  if (at >= sizeof console_io) return;
  for (i = 0; i < bytes; i++)
    if (at + i >= 0x60 && at + i < 0xA0) gba_sound_console_write((int)(at + i), ((const u8 *)console_io)[at + i]);
  // a FIFO emptied: the control's reset bits, A's and then B's, which the clock's store of it takes, and which read
  // back as 0, as the console's do
  if (at <= 0x83 && at + bytes > 0x82 && (console_io[0x82 >> 1] & 0x8800)) {
    gba_clock_written(0x04000082u, console_io[0x82 >> 1]);
    console_io[0x82 >> 1] &= ~0x8800;
  }
}

// ---------------------------------------------------------------------------------------------------------------
// The BIOS's work, which the game calls through its stubs.

/** VBlankIntrWait's work, for the BIOS library's stub (kit/gba/c/lib/bios): until the V-blank's interrupt has said it
 *  ran, the frame's lines drawn and the V-blank begun. The frame ends here: the kit draws it once the game's step is
 *  over, and the game goes on from here in the next. */
// A frame that ends in the middle of the game's work, as the console's time says: the Dreamport's ends there too, and
// the next starts as any does, with its V-blank and its sound.
static void console_frame_inside(void) {
  kit_wait_frame();
  console_blank_timed = 1;
  console_vblank();
}

// the stubs of the calls the console's time knows, the cartridge's and the garden's program's own (garden_calls.h), whose
// way back the stub says here for the garden
#define WAIT_STUB 0x0809981Cu
#define GARDEN_WAIT_STUB 0x0200DB28u
#define CPU_SET_STUB 0x080997E0u
#define GARDEN_CPU_SET_STUB 0x0200DB08u
#define CPU_FAST_SET_STUB 0x080997DCu
#define GARDEN_CPU_FAST_SET_STUB 0x0200DB04u

void console_vblank_intr_wait(void) {
  // from the game's first wait on, a frame ends at its wait, or inside its work where the console's time says
  gba_clock_on_frame_end(console_frame_inside);
  console_timed = 0;
  console_blank_timed = 0;
  if (gba_clock_running()) {
    // the stub's swi: the BIOS halts the processor until the V-blank's interrupt has run and said so, the frames that
    // end meanwhile ending the Dreamport's, and its function run from inside the wait, as the console's time says
    u32 stub = console_garden ? GARDEN_WAIT_STUB : WAIT_STUB;
    gba_clock_run(stub, stub, stub + 3, NULL, 0);
    gba_clock_swi(stub + 2, 5, 0, 0, 0, NULL);
    if (console_garden) gba_clock_run(stub + 4, stub + 4, GBA_CLOCK_BACK, NULL, 0);
    console_io[IO_IME >> 1] = 1;
    return;
  }
  *(vu16 *)0x03007FF8 &= ~1;
  console_io[IO_IME >> 1] = 1;
  do {
    kit_wait_frame();
    // the console's time goes on to this frame's end, where its V-blank starts. What the game does from here is
    // timed as far as its runs say
    gba_clock_resume(gba_clock_frame_end(gba_clock_frame()));
    console_blank_timed = 1;
    console_vblank();
  } while (!(*(vu16 *)0x03007FF8 & 1));
  *(vu16 *)0x03007FF8 &= ~1;
  // and the swi goes back, its wait's interrupts taken
  gba_stack_swi_back();
}

// where a pointer the game gives the BIOS is: the colours, the video memory and the sprites' list are the kit's, and
// anything else, the work memory, the cartridge or a value of the Dreamport's own, is where it says
static u8 *bios_at(u32 address) {
  return address >> 24 >= 0x05 && address >> 24 <= 0x07 ? console_at(address, 1) : (u8 *)address;
}

// whether an address is the console's: its work memory, its registers and video memory, or the cartridge
static int console_memory(u32 address) {
  return (address >= 0x02000000u && address < 0x02040000u) || (address >= 0x03000000u && address < 0x03008000u)
    || (address >= 0x04000000u && address < 0x08000000u) || (address >= 0x08000000u && address - 0x08000000u < gba_rom_size);
}

/** CpuSet's work, for the BIOS library's stub: `control`'s count of halfwords, or words with bit 26, from `src` to
 *  `dest`, or the one at `src` over all of them with bit 24, as the BIOS copies them, one at a time. */
// CpuSet's work, a halfword or a word at a time, as the console's time reaches each of the BIOS's stores
static struct { u32 from, to, wide, fixed; } cpu_set;
static void cpu_set_unit(u32 i) {
  const u8 *in = bios_at(cpu_set.from + (cpu_set.fixed ? 0 : i * cpu_set.wide));
  u8 *out = bios_at(cpu_set.to + i * cpu_set.wide);
  u32 b;
  for (b = 0; b < cpu_set.wide; b++) out[b] = in[b];
}

void console_cpu_set(const void *src, void *dest, u32 control) {
  u32 count = control & 0x1FFFFF, i;
  cpu_set.wide = control >> 26 & 1 ? 4 : 2;
  cpu_set.fixed = control >> 24 & 1;
  cpu_set.from = (u32)src & ~(cpu_set.wide - 1);
  cpu_set.to = (u32)dest & ~(cpu_set.wide - 1);
  // in the console's time, from the console's addresses: a value of the Dreamport's own, as a fill's, which the C keeps
  // on its own stack outside the console's memory, is where the console's function has its stack
  if (gba_clock_swi(console_garden ? GARDEN_CPU_SET_STUB : CPU_SET_STUB, 0x0B, console_memory((u32)src) ? (u32)src : 0x03007F00u, (u32)dest, control, cpu_set_unit) == 0) {
    if (console_garden) gba_clock_run(GARDEN_CPU_SET_STUB + 2, GARDEN_CPU_SET_STUB + 2, GBA_CLOCK_BACK, NULL, 0);
    return;
  }
  for (i = 0; i < count; i++) cpu_set_unit(i);
}

// where the build keeps the Dreamport's own values, from the linker, and whether an address is one of them
extern u8 __global_base, __heap_base;
static int own_value(u32 address) {
  return address >= (u32)&__global_base && address < (u32)&__heap_base;
}

/** CpuFastSet's work: words alone, as many as `control` says rounded up to eight, the BIOS's blocks. */
void console_cpu_fast_set(const void *src, void *dest, u32 control) {
  u32 count = ((control & 0x1FFFFF) + 7) & ~7u, i;
  // the BIOS copies nothing from its own memory, which is every address below the work memory. A value of the
  // Dreamport's own, as a fill's, can be kept that low too, between what the build says are its first and last
  if ((u32)src < 0x02000000u && !own_value((u32)src)) return;
  // and a copy to what can't be written, the BIOS or the cartridge, changes nothing
  if (((u32)dest < 0x02000000u || ((u32)dest >= 0x08000000u && (u32)dest < 0x0E000000u)) && !own_value((u32)dest)) return;
  cpu_set.wide = 4;
  cpu_set.fixed = control >> 24 & 1;
  cpu_set.from = (u32)src & ~3u;
  cpu_set.to = (u32)dest & ~3u;
  // in the console's time, as console_cpu_set
  if (gba_clock_swi(console_garden ? GARDEN_CPU_FAST_SET_STUB : CPU_FAST_SET_STUB, 0x0C, console_memory((u32)src) ? (u32)src : 0x03007F00u, (u32)dest, control, cpu_set_unit) == 0) {
    if (console_garden) gba_clock_run(GARDEN_CPU_FAST_SET_STUB + 2, GARDEN_CPU_FAST_SET_STUB + 2, GBA_CLOCK_BACK, NULL, 0);
    return;
  }
  for (i = 0; i < count; i++) cpu_set_unit(i);
}

void AgbMain(void);
static void console_frame_end(void);

/** The cartridge's start, ARM code at 0x08000000: the interrupt handler's address where the BIOS looks for it, and
 *  then AgbMain, which never comes back. The stacks it sets are the console's processor's, which C has none of. From
 *  the console's power-on, or from a soft reset, after which the BIOS leaves each register as it was. */
static void console_cartridge(int reset) {
  // in the console's time: its branch past the header, the processor's modes and stacks, and the interrupt handler's
  // address kept, then a jump to AgbMain in Thumb code
  static const u32 vector[] = { 0x03007FFC };
  gba_clock_run_arm(0x08000000, 0x08000000, 0x080000C0, NULL, 0);
  gba_clock_run_arm(0x080000C0, 0x080000EC, 0x08001495, vector, 1);
  *(u32 *)0x03007FFC = 0x080000FC;
  // the system mode's stack, as the start sets it, with the interrupt handler's address in r0 and AgbMain's in r1,
  // and AgbMain called with lr from its mov lr, pc at 0x080000E8
  gba_stack_addresses(console_address);
  if (reset) gba_stack_reset(0x03007F00);
  else gba_stack_start(0x03007F00);
  gba_stack_reg(0, 0x080000FC);
  gba_stack_reg(1, 0x08001495);
  gba_stack_call(0x080000F0);
  AgbMain();
}

void console_start(void) {
  gba_link_port(console_io, console_link_interrupt);
  console_cartridge(0);
}

/** Tiny Chao Garden's start, ARM code at 0x02000000, as console_cartridge is the cartridge's: its interrupt handler's
 *  address where the BIOS looks for it, and then its main loop, which never comes back. */
void GardenMain(void);
static void console_garden_start(void) {
  static const u32 vector[] = { 0x03007FFC };
  gba_clock_run_arm(0x02000000, 0x02000000, 0x02000020, NULL, 0);
  gba_clock_run_arm(0x02000020, 0x0200004C, 0x02000105, vector, 1);
  *(u32 *)0x03007FFC = 0x0200005C;
  gba_stack_addresses(console_address);
  gba_stack_reset(0x03007F00);
  gba_stack_reg(0, 0x0200005C);
  gba_stack_reg(1, 0x02000105);
  gba_stack_call(0x02000050);
  GardenMain();
}

/** The BIOS's two calls that start the console again, from the library's stub whose first is at `swi`: the registers
 *  `flags` says put back, with the link cable's as the console starts them first, as Sonic Advance asks, the top of the
 *  fast work memory cleared, as the BIOS clears its stacks and its flags there, and the program from its start, the
 *  cartridge's or, with `garden`, the one in the work memory. `r2` and `r3` are what the stub leaves in them. It never
 *  comes back. */
void console_soft_reset(u32 swi, u32 flags, int garden, u32 r2, u32 r3) {
  u32 *at;
  gba_clock_swi(swi, 1, flags, 0, 0, NULL);
  // the BIOS blanks the display whatever it's asked to put back
  console_write16(0, 0x0080);
  if (flags & 0x20) {
    console_io[IO_SIOCNT >> 1] = 0;
    console_io[IO_RCNT >> 1] = 0x8000;
  }
  gba_clock_swi(swi + 2, 0, garden ? 0x02000000 : 0x08000000, 0, 0, NULL);
  for (at = (u32 *)0x03007E00; at < (u32 *)0x03008000; at++) *at = 0;
  gba_stack_reg(2, r2);
  gba_stack_reg(3, r3);
  // the console starts again, its time as from power-on until the program's first wait, and no interrupt seen to
  console_timed = 1;
  console_handling = 0;
  console_blank_timed = 0;
  console_in_vblank = 0;
  gba_clock_on_frame_end(console_frame_end);
  console_garden = garden;
  gba_clock_on_interrupt(garden ? 0x03000000 : 0x030004B0, garden ? console_garden_intr_main : console_intr_main);
  // (the widescreen view's screens before an act start over, as the game does)
  sa_wide_front_reset();
  if (garden) console_garden_start();
  else console_cartridge(1);
}

// A frame of the console's time over: the Dreamport's frame f is the console's f + 1, whose picture shows frame f's
// work, so the console's first frame, before any of the game's, has none of the Dreamport's
static void console_frame_end(void) {
  if (gba_clock_frame() > 1) kit_wait_frame();
}

/** The console from power-on: the link cable's registers as its BIOS leaves them, and the lines' callbacks. */
void console_power_on(void) {
  // the console's time from power-on, which ends power-on's frames where the console's end
  gba_clock_start();
  console_timed = 1;
  gba_clock_on_frame_end(console_frame_end);
  gba_clock_registers(console_io);
  gba_clock_on_interrupt(0x030004B0, console_intr_main);
  gba_clock_on_wait(console_intr_check, console_intr_checked);
  // each swi's way back leaves the BIOS's addresses as the console's code reads them, after any interrupt its wait took
  gba_clock_on_swi_back(gba_stack_swi_back);
  // each line of the picture drawn as the console draws it, when its time reaches the line's H-blank
  gba_clock_on_line(gba_draw_line_now);
  console_io[IO_RCNT >> 1] = 0x8000;
  // the sound's bias in the middle of its 10-bit range, as the console starts it: the sound library keeps it when it
  // sets the bias's rate, so a sample below 0 swings below the middle, rather than clipped at 0
  console_io[IO_SOUNDBIAS >> 1] = 0x200;
  // the display in forced blank, as the BIOS leaves it, until the game first sets it
  gba_io[0] = 0x0080;
  // the kit as the sound hardware of the engine the game runs, its FIFOs on the clock, from the frame the Dreamport's
  // first frame is the console's
  gba_sound_console();
  gba_sound_console_fifo(gba_clock_frame_end(0));
  gba_on_hblank(console_hblank);
}

// The BIOS's division, which the game calls through its two stubs, Div and Mod, the BIOS library's: the quotient and
// the remainder, each rounded toward zero, as the console's BIOS gives them. Where the console's BIOS never comes back, dividing by 0, the
// function check's emulator gives a quotient of 1, or -1 below 0, and the number as the remainder, and the one sum
// that doesn't fit, the lowest number by -1, gives itself and 0: so does this, rather than stop the game, as a call
// with made-up values may divide so, though play never does.
s32 console_div(s32 num, s32 denom) {
  if (denom == 0) return num < 0 ? -1 : 1;
  if (denom == -1 && num == (s32)0x80000000u) return num;
  return num / denom;
}
s32 console_mod(s32 num, s32 denom) {
  if (denom == 0) return num;
  if (denom == -1) return 0;
  return num % denom;
}

// The BIOS's ArcTan2, which the game calls through the BIOS library's stub: the kit's angle, its low 16 bits, as
// the console's BIOS gives it back.
u16 console_arctan2(s32 x, s32 y) {
  return (u16)gba_arctan2(x, y);
}

// The cartridge's flash chip, 64 KB as Sonic Advance's, on the kit's save memory, which the kit keeps for the player.
// It reads as its bytes and takes the chip's commands as writes: two unlock writes, then which command, at 0x5555.
// It names itself as mGBA's does (a Panasonic chip, 0x1B32), and an erase or a write is done at once, so the
// library's wait for it ends on its first look.
enum { FLASH_SIZE = 0x10000, FLASH_SECTOR = 0x1000 };
static u8 flash_id_mode, flash_unlocked, flash_erasing, flash_writing, flash_hidden[2];
// The chip settles after a byte is written, 650 cycles, and after a sector is erased, 30,000, as the reference
// emulator keeps them: a read of that 4 KB stretch gives 0x5F until then, by the console's time, where it's going.
enum { FLASH_PROGRAM_CYCLES = 650, FLASH_ERASE_CYCLES = 30000, FLASH_SETTLING = 0x5F };
static uint64_t flash_settled_at;
static u32 flash_settling;

static void flash_settles(u32 addr, u32 cycles) {
  flash_settling = addr >> 12;
  flash_settled_at = gba_clock_now() + cycles;
}


u8 *console_flash(void) { return gba_save(FLASH_SIZE); }

u8 console_flash_read(const u8 *at) {
  u32 addr = (u32)(at - console_flash()) & (FLASH_SIZE - 1);
  if (gba_clock_running() && addr >> 12 == flash_settling && gba_clock_now() < flash_settled_at) return FLASH_SETTLING;
  return *at;
}

void console_flash_write(u32 addr, u8 data) {
  u8 *flash = console_flash();
  u32 i;
  addr &= FLASH_SIZE - 1;
  if (flash_writing) {
    flash_writing = 0;
    flash[addr] = data;
    flash_settles(addr, FLASH_PROGRAM_CYCLES);
    gba_save_write();
    return;
  }
  if (flash_unlocked == 0) {
    if (addr == 0x5555 && data == 0xAA) flash_unlocked = 1;
    else if (data == 0xF0) flash_unlocked = 0;
    return;
  }
  if (flash_unlocked == 1) {
    flash_unlocked = addr == 0x2AAA && data == 0x55 ? 2 : 0;
    return;
  }
  flash_unlocked = 0;
  if (flash_erasing && data == 0x30) {
    flash_erasing = 0;
    addr &= ~(u32)(FLASH_SECTOR - 1);
    for (i = 0; i < FLASH_SECTOR; i++) flash[addr + i] = 0xFF;
    flash_settles(addr, FLASH_ERASE_CYCLES);
    gba_save_write();
    return;
  }
  if (flash_erasing && data == 0x10 && addr == 0x5555) {
    flash_erasing = 0;
    for (i = 0; i < FLASH_SIZE; i++) flash[i] = 0xFF;
    gba_save_write();
    return;
  }
  flash_erasing = 0;
  if (addr != 0x5555) return;
  if (data == 0x90 && !flash_id_mode) {
    // the chip's name shows where its first two bytes are, until it's told to leave
    flash_id_mode = 1;
    flash_hidden[0] = flash[0], flash_hidden[1] = flash[1];
    flash[0] = 0x32, flash[1] = 0x1B;
  } else if (data == 0xF0 && flash_id_mode) {
    flash_id_mode = 0;
    flash[0] = flash_hidden[0], flash[1] = flash_hidden[1];
  } else if (data == 0x80) {
    flash_erasing = 1;
  } else if (data == 0xA0) {
    flash_writing = 1;
  }
}
#endif
