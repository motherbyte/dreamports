// Where the version keeps the console's registers: where the console has them, from 0x04000000, so a pointer to one that
// the game keeps or makes up means what it means there (kit/gba/c/gba.h, GBA_CONSOLE_ADDRESSES). The display's are the
// kit's, gba_io, at the same addresses. The sound library takes them from here too.
#ifndef CONSOLE_REGISTERS_H
#define CONSOLE_REGISTERS_H
#define console_io (*(u16 (*)[0x210])0x04000000)
#endif
