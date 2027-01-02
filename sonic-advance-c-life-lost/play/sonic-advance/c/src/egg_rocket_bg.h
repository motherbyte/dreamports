// The twins of Egg Rocket Zone act 1's background and the H-blank callback that fades its sky in, declared for the
// table that calls them by their addresses (main.c).
#ifndef EGG_ROCKET_BG_H
#define EGG_ROCKET_BG_H
#include "console.h"

void StageBgUpdate_Zone6Act1(s32 x, s32 y);
void HBlankCallback_803FA1C(u8 vcount);

#endif
