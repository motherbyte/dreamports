// What a load of the original's reads where the console has no memory, for a twin of a load through a pointer that can
// lead there, as one left over in memory a game reuses does. Nothing answers at those addresses, from 0x4000 up to the
// work memory at 0x02000000 and from 0x10000000 up, and the bus still holds what the processor is fetching as the load
// runs, which is the original's own code a little after the load. The reference emulator works it out in GBALoadBad
// (mGBA 0.10.5, src/gba/memory.c), from the two instructions it has fetched ahead: in ARM code the word two after the
// load, and in Thumb code the halfword two after it, twice over, or beside the one between in the fast work memory, the
// BIOS and the sprites' list. A load right after a DMA reads what the DMA last moved instead, which a twin can't know.
// Such a pointer can also lead past the end of a work memory, whose bytes come again and again to the end of its 16 MB:
// every 256 KB from 0x02000000 and every 32 KB from 0x03000000. A Dreamport has each once, so the load reads it there.

#include "gba.h"

// where the console has nothing to read
static int empty(uint32_t address) { return (address >= 0x4000u && address < GBA_EWRAM) || address >= 0x10000000u; }

// where the memory at `address` is, an address past a work memory's end leading back into it
static uint32_t seat(uint32_t address) {
  switch (address >> 24) {
  case 0x02: return GBA_EWRAM | (address & 0x3FFFFu);
  case 0x03: return 0x03000000u | (address & 0x7FFFu);
  default: return address;
  }
}

// a halfword of the code at `at`: the player's copy in the cartridge's addresses, and the memory at `at` anywhere else
static uint32_t code16(uint32_t at) {
  if (at >= GBA_CARTRIDGE && at < 0x0E000000u) {
    at &= 0x1FFFFFFu;
    return at + 1 < kit_copy_size ? (uint32_t)kit_copy[at] | (uint32_t)kit_copy[at + 1] << 8 : 0;
  }
  return *(const volatile uint16_t *)(uintptr_t)(at & ~1u);
}

// what the bus holds as the instruction at `pc` loads, with `pc`'s lowest bit set for Thumb code: the processor has
// fetched the next two, the second as the load runs
static uint32_t bus_at(uint32_t pc) {
  if (!(pc & 1)) return code16(pc + 8) | code16(pc + 10) << 16;
  pc &= ~1u;
  uint32_t between = code16(pc + 2), after = code16(pc + 4);
  switch (pc >> 24) {
  case 0x00: case 0x07: return after << 16 | between;
  // as the emulator has it, by which half of its word the program counter, two halfwords on, is in
  case 0x03: return pc & 2 ? after << 16 | between : after | between << 16;
  default: return after | after << 16;
  }
}

uint32_t gba_load32(uint32_t address, uint32_t pc) {
  uint32_t value = empty(address) ? bus_at(pc) : *(const volatile uint32_t *)(uintptr_t)(seat(address) & ~3u);
  unsigned turn = (address & 3) * 8;
  return turn ? value >> turn | value << (32 - turn) : value;
}

uint32_t gba_load16(uint32_t address, uint32_t pc) {
  uint32_t value = empty(address) ? bus_at(pc) >> (address & 2) * 8 & 0xFFFF : *(const volatile uint16_t *)(uintptr_t)(seat(address) & ~1u);
  return address & 1 ? value >> 8 | value << 24 : value;
}

uint32_t gba_load8(uint32_t address, uint32_t pc) {
  return empty(address) ? bus_at(pc) >> (address & 3) * 8 & 0xFF : *(const volatile uint8_t *)(uintptr_t)seat(address);
}
