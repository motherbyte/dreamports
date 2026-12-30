// What a load of the original's reads where the console has no memory (bus.c, kit/gba/c/README.md, Where the console
// has no memory), in a header of its own, so a twin's file can include it with the original's own headers.
#ifndef DREAMPORTS_GBA_BUS_H
#define DREAMPORTS_GBA_BUS_H

#include <stdint.h>

/** What the original's load of a word, a halfword or a byte at `address`, by its instruction at `pc`, leaves in the
 *  processor's register, for a twin of a load that can reach where the console has no memory, through a pointer left
 *  over in memory a game reuses: from 0x4000 up to the work memory and from 0x10000000 up, what the bus still holds,
 *  the original's code a little after the load, as mGBA 0.10.5 works it out, past the end of a work memory the same
 *  memory again, as the console repeats it to the end of its 16 MB, and anywhere else the memory at `address`, as the
 *  C's own load reads it. `pc` has its lowest bit set for Thumb code, as an address bx takes does, and
 *  the code is read from the player's copy in the cartridge's addresses and from the memory at `pc` anywhere else. As
 *  on the console, a halfword at an odd address comes turned round by a byte, and a word by its address's two low bits. */
uint32_t gba_load32(uint32_t address, uint32_t pc);
uint32_t gba_load16(uint32_t address, uint32_t pc);
uint32_t gba_load8(uint32_t address, uint32_t pc);

#endif
