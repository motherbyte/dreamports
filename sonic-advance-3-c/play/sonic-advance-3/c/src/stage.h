// What a stage keeps for the game's other screens, as far as the C here reads it.
#ifndef STAGE_H
#define STAGE_H
#include "save.h"

/** The colours a game plays in: those for a Game Boy Advance's own dark screen. */
#define COLORS_GBA 0

struct StageData {
  /* 0x00 */ u8 language;
  /* 0x01 */ u8 difficulty;
  /* 0x02 */ u8 unk2;
  /* 0x03 */ u8 gameMode;
  /* 0x04 */ u8 unk4;
  /* 0x05 */ u8 unk5;
  /* 0x06 */ u8 playerIndex;
  /* 0x07 */ u8 unk7;
  /* 0x08 */ u8 colorSetting;
  /* 0x09 */ u8 zone;
  /* 0x0A */ u8 act;
  /* 0x0B */ u8 warpId;
  /* 0x0C */ u8 unkC;
  /* 0x0D */ u8 unkD;
  /* 0x0E */ u16 currentLevel;
  /* 0x10 */ u16 unk10;
  /* 0x12 */ u16 nextMapIndex;
  /* 0x14 */ struct ButtonConfig buttonConfig;
  /* 0x1C */ u32 timer;
  /* 0x20 */ u8 filler20[0x8E];
  /* 0xAE */ u16 levelTimer;
};

extern struct StageData gStageData;

#endif
