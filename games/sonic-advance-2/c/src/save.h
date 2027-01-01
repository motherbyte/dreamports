// The player's save, as the game keeps it in memory and as its sectors of the cartridge's flash chip do.
#ifndef SAVE_H
#define SAVE_H
#include "console.h"

typedef u8 bool8;
typedef u16 bool16;

enum { SONIC, CREAM, TAILS, KNUCKLES, AMY, NUM_CHARACTERS };
enum { LANG_JAPANESE = 1, LANG_ENGLISH, LANG_GERMAN, LANG_FRENCH, LANG_SPANISH, LANG_ITALIAN };
#define NUM_LANGUAGES 6

#define PLAYER_NAME_LENGTH 6
#define PLAYER_NAME_END 0xFFFF
#define NUM_TIME_ZONES 7
#define NUM_TIME_ACTS 3
#define NUM_TIMES 3
#define NUM_TIME_RECORDS (NUM_TIME_ZONES * NUM_TIME_ACTS * NUM_CHARACTERS * NUM_TIMES)
#define NUM_MULTIPLAYER_SCORES 10
#define MAX_COURSE_TIME 36000

struct ButtonConfig {
  /* 0x00 */ u16 jump;
  /* 0x02 */ u16 attack;
  /* 0x04 */ u16 trick;
  /* 0x06 */ u16 filler6;  // the console's compiler fills every struct to four bytes, and a computer's doesn't
};

struct TimeRecords {
  u16 table[NUM_CHARACTERS][NUM_TIME_ZONES][NUM_TIME_ACTS][NUM_TIMES];
};

/** Another player met over the link cable, and how the races with them went. */
struct MultiplayerScore {
  /* 0x00 */ u32 playerId;
  /* 0x04 */ u16 playerName[PLAYER_NAME_LENGTH];
  /* 0x10 */ bool8 slotFilled;
  /* 0x11 */ u8 wins;
  /* 0x12 */ u8 losses;
  /* 0x13 */ u8 draws;
};

struct SaveGame {
  /* 0x000 */ u32 id;
  /* 0x004 */ u8 difficultyLevel;
  /* 0x005 */ bool8 timeLimitDisabled;
  /* 0x006 */ u8 language;
  /* 0x007 */ u8 unlockedLevels[NUM_CHARACTERS];
  /* 0x00C */ u8 chaosEmeralds[NUM_CHARACTERS];
  /* 0x011 */ bool8 soundTestUnlocked;
  /* 0x012 */ bool8 bossTimeAttackUnlocked;
  /* 0x013 */ u8 unlockedCharacters;
  /* 0x014 */ bool8 chaoGardenUnlocked;
  /* 0x015 */ bool8 completedCharacters[NUM_CHARACTERS];
  /* 0x01A */ u8 extraZoneStatus;
  /* 0x01B */ bool8 extraEndingCreditsPlayed;
  /* 0x01C */ u8 multiplayerWins;
  /* 0x01D */ u8 multiplayerLoses;
  /* 0x01E */ u8 multiplayerDraws;
  /* 0x020 */ u16 playerName[PLAYER_NAME_LENGTH];
  /* 0x02C */ struct ButtonConfig buttonConfig;
  /* 0x034 */ struct TimeRecords timeRecords;
  /* 0x2AC */ struct MultiplayerScore multiplayerScores[NUM_MULTIPLAYER_SCORES];
  /* 0x374 */ u32 score;
};

/** What starts each sector: a number that says it's this game's, and how many times the save had been written. */
struct SaveSectorHeader {
  u32 security;
  u32 version;
};
#define SECTOR_SECURITY_NUM 0x4547474D
#define NUM_SAVE_SECTORS 10

struct SaveSectorData {
  struct SaveSectorHeader header;
  u32 unk8;
  u16 playerName[PLAYER_NAME_LENGTH];
  u8 language;
  u8 gamePlayOptions;
  u8 completions;
  u8 unlocks;
  u8 jumpControl;
  u8 attackControl;
  u8 trickControl;
  u8 unlockedLevels[NUM_CHARACTERS];
  u8 chaosEmeralds[NUM_CHARACTERS];
  u8 multiplayerWins;
  u8 multiplayerLoses;
  u8 multiplayerDraws;
  struct TimeRecords timeRecords;
  struct MultiplayerScore multiplayerScores[NUM_MULTIPLAYER_SCORES];
  u32 id;
  u32 score;
  u32 checksum;
};

extern struct SaveGame *gLastWrittenSaveGame;
extern struct SaveGame *gLoadedSaveGame;
extern struct SaveSectorData *gSaveSectorDataBuffer;

void SaveInit(void);
bool16 SaveGameExists(void);
s16 LoadSaveGame(void);
void LoadCompletedSaveGame(void);

#endif
