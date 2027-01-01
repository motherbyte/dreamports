// Tiny Chao Garden, as the game starts it from its main menu.
#ifndef TINY_CHAO_H
#define TINY_CHAO_H
#include "core.h"

/** The registers `resetFlags` says put back, and the program at 0x02000000 from its start. */
void SoftResetExram(u32 resetFlags);
void LoadTinyChaoGarden(void);

#endif
