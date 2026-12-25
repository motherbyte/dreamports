// The screen that asks for a multiplayer game's kind, one Game Pak or one each, and the wait for the players after it.
#ifndef MULTIPLAYER_MODE_SELECT_H
#define MULTIPLAYER_MODE_SELECT_H
#include "background.h"
#include "console.h"
#include "multiplayer.h"
#include "sprite.h"

enum PakMode { PAK_MODE_MULTI, PAK_MODE_SINGLE, NUM_PAK_MODES };

/** The screen's task: its background, its pictures, how far its title has moved, the mode picked and its fade, and what
 *  each player's console has sent lately, a bit a frame: that it is ready, and that it is there but silent. */
struct ModeSelect {
  /* 0x000 */ struct Background bg;
  /* 0x040 */ struct Sprite s[3];
  /* 0x0D0 */ struct Sprite pressStart;
  /* 0x100 */ u8 filler100[0xF0];
  /* 0x1F0 */ void (*unk1F0)(void);
  /* 0x1F4 */ u8 filler1F4[4];
  /* 0x1F8 */ s32 unk1F8;
  /* 0x1FC */ s32 qScroll;
  /* 0x200 */ s16 unk200;
  /* 0x202 */ u8 unk202;
  /* 0x203 */ u8 mode;
  /* 0x204 */ u8 unk204;
  /* 0x205 */ u8 unk205;
  /* 0x206 */ u8 starting;
  /* 0x207 */ u8 unk207;
  /* 0x208 */ s16 qFade;
  /* 0x20A */ u8 leaving;
  /* 0x20B */ u8 ready[MAX_PLAYERS];
  /* 0x20F */ u8 silent[MAX_PLAYERS];
  /* 0x213 */ u8 filler213;
  /* 0x214 */ s32 seed;
  /* 0x218 */ u8 unk218;
  /* 0x219 */ u8 filler219[3];
};

void CreateMultiplayerModeSelectScreen(void);
void Task_800E648(void);
void sub_800E798(void);
void Task_MultiplayerModeSelectScreenInit(void);
void sub_800FD9C(struct SioIdPacket *packet);

#endif
