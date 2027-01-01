// The player's save, as the game keeps it in memory and as its sectors of the cartridge's flash chip do.
#ifndef SAVE_H
#define SAVE_H
#include "console.h"

typedef u8 bool8;
typedef u16 bool16;

enum { LANG_JAPANESE, LANG_ENGLISH, LANG_GERMAN, LANG_FRENCH, LANG_SPANISH, LANG_ITALIAN, NUM_LANGUAGES };

#define PLAYER_NAME_LENGTH 6
#define PLAYER_NAME_END 0xFFFF
// the letters a name can have
#define NUM_NAME_LETTERS 270
#define NUM_ZONES 7
#define NUM_ZONES_UNLOCKED 9
#define NUM_MULTIPLAYER_SCORES 10
#define MAX_COURSE_TIME 36000
#define PLAYERCHAR_NONE -1
// the characters a save has from its start, each a bit, and all of them
#define NEWGAME_CHARACTERS 0x05
#define ALL_CHARACTERS 0x1F

struct ButtonConfig {
  /* 0x00 */ u16 jump;
  /* 0x02 */ u16 attack;
  /* 0x04 */ u16 trick;
  /* 0x06 */ u16 filler6;  // the console's compiler fills every struct to four bytes, and a computer's doesn't
};

/** A course's time, and the two characters who made it. */
struct TimeRecord {
  /* 0x00 */ u8 character1;  // or PLAYERCHAR_NONE
  /* 0x01 */ u8 character2;
  /* 0x02 */ u16 time;
};

/** Another player met over the link cable, and how the races with them went. */
struct VsRecord {
  /* 0x00 */ u32 playerId;
  /* 0x04 */ u16 playerName[PLAYER_NAME_LENGTH];
  /* 0x10 */ bool8 slotFilled;
  /* 0x11 */ u8 wins;
  /* 0x12 */ u8 losses;
  /* 0x13 */ u8 draws;
};

/** The same in a sector, where its values are in another order. */
struct VsRecordSaved {
  /* 0x00 */ u8 slotFilled;
  /* 0x01 */ u8 wins;
  /* 0x02 */ u8 draws;
  /* 0x03 */ u8 losses;
  /* 0x04 */ u32 playerId;
  /* 0x08 */ u16 playerName[PLAYER_NAME_LENGTH];
};

struct SaveGame {
  /* 0x000 */ u32 playerId;
  /* 0x004 */ u16 playerName[PLAYER_NAME_LENGTH];
  /* 0x010 */ u8 unlockedCharacters;
  /* 0x011 */ u8 unlockedZones;
  /* 0x012 */ u8 continueZone;
  /* 0x013 */ u8 unk13;
  /* 0x014 */ u16 chaoCount[NUM_ZONES];
  /* 0x022 */ u8 specialKeys[NUM_ZONES];
  /* 0x029 */ u8 unlockedStages[9];
  /* 0x032 */ u8 collectedEmeralds;
  /* 0x033 */ u8 unlockFlags;
  /* 0x034 */ u16 unk34;
  /* 0x036 */ u8 unk36;
  /* 0x037 */ u8 collectedMedals[9][4];
  /* 0x05B */ u8 unk5B;
  /* 0x05C */ u8 unk5C;
  /* 0x05D */ u8 unk5D;
  /* 0x05E */ u16 unk5E;
  /* 0x060 */ u8 vsWins;
  /* 0x061 */ u8 vsLosses;
  /* 0x062 */ u8 vsDraws;
  /* 0x063 */ u8 unk63;
  /* 0x064 */ struct VsRecord vsRecords[NUM_MULTIPLAYER_SCORES];
  /* 0x12C */ struct TimeRecord timeRecords[NUM_ZONES][4][5];
  /* 0x35C */ struct ButtonConfig buttonConfig;
  /* 0x364 */ u8 difficulty;
  /* 0x365 */ bool8 disableTimeLimit;
  /* 0x366 */ u8 language;
  /* 0x367 */ u8 unk367;
};

/** What starts each sector: a number that says it's this game's, and how many times the save had been written. */
struct SaveSectorHeader {
  /* 0x00 */ u32 security;
  /* 0x04 */ u32 version;
};
#define SECTOR_SECURITY_NUM 0x47544E4C
#define NUM_SAVE_SECTORS 16

struct SaveSectorData {
  /* 0x000 */ struct SaveSectorHeader header;
  /* 0x008 */ u32 playerId;
  /* 0x00C */ u16 playerName[PLAYER_NAME_LENGTH];
  /* 0x018 */ u8 unk18;
  /* 0x019 */ u8 unlockedCharacters;
  /* 0x01A */ u8 unlockedZones;
  /* 0x01B */ u8 continueZone;
  /* 0x01C */ u8 unk1C;
  /* 0x01E */ u16 chaoCount[NUM_ZONES];
  /* 0x02C */ u8 specialKeys[NUM_ZONES];
  /* 0x033 */ u8 unlockedStages[9];
  /* 0x03C */ u8 collectedEmeralds;
  /* 0x03D */ u8 unlockFlags;
  /* 0x03E */ u8 collectedMedals[9][4];
  /* 0x062 */ u16 unk62;
  /* 0x064 */ u8 vsWins;
  /* 0x065 */ u8 vsDraws;
  /* 0x066 */ u8 vsLosses;
  /* 0x067 */ u8 unk67;
  /* 0x068 */ struct VsRecordSaved vsRecords[NUM_MULTIPLAYER_SCORES];
  /* 0x130 */ struct TimeRecord timeRecords[NUM_ZONES][4][5];
  /* 0x360 */ u8 jumpButton;
  /* 0x361 */ u8 attackButton;
  /* 0x362 */ u8 trickButton;
  /* 0x363 */ u8 filler363;
  /* 0x364 */ u8 difficulty;
  /* 0x365 */ bool8 disableTimeLimit;
  /* 0x366 */ u8 language;
  /* 0x367 */ u8 unk367;
  /* 0x368 */ u32 checksum;
};

/** The save the game plays on. */
extern struct SaveGame gLoadedSaveGame;
/** The save as it was last read or written. */
extern struct SaveGame gLastWrittenSaveGame;
extern struct SaveSectorData gSaveSectorData;

void ClearSave(struct SaveGame *save, u32 playerId);
void ValidateSave(struct SaveGame *save);
void ValidateSaveSector(struct SaveSectorData *sector, u32 playerId);
u32 GetSaveSectorChecksum(struct SaveSectorData *sector);
void NewSaveGame(u32 playerId);
void LoadCompletedSaveGame(void);
s16 LoadSaveGame(void);
bool16 SaveGameExists(void);

#endif
