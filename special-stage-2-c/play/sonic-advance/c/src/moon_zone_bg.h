// The twins of The Moon Zone's scrolling space background and its HBlank/VBlank scroll callbacks, declared for the
// table that calls them by their addresses (main.c).
#ifndef MOON_ZONE_BG_H
#define MOON_ZONE_BG_H
#include "console.h"

void StageBgUpdate_Zone7Act2(s32 x, s32 y);
void VBlankCallback_803F8EC(void);
void HBlankCallback_803F8F8(u8 vcount);

#endif
