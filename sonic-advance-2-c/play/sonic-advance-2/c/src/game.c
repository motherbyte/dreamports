// The game's own start.
#include "core.h"
#include "sprite.h"
#include "stage.h"
#include "task.h"
#include "save.h"
#include "game.h"
#include "options_screen.h"
#include "time.h"

// what the stages and the races of several keep, emptied here
struct TaskHolder {
  u32 unk0;
  struct Task *task;
};
struct WaterHolder {
  u8 filler0[0x10];
  struct Task *task;
};
struct PlayerHolder {
  u8 filler0[0x8C];
  struct Task *spriteTask;
};
struct CameraHolder {
  u8 filler0[0x5C];
  struct Task *movementTask;
};

extern const struct MapHeader *const gTilemaps[];
extern const struct SpriteTables gSpriteTables;
extern const struct SpriteTables *gRefSpriteTables;
extern u16 gStageFlags;
extern u16 gPrevStageFlags;
extern struct Task *gRingsScatterTask;
extern struct Task *gDummyTask;
extern struct Task *gGameStageTask;
extern struct PlayerHolder gPlayer;
extern struct CameraHolder gCamera;
extern struct TaskHolder gDustEffectBrakingTask;
extern struct WaterHolder gWater;
extern u8 gUnknown_0300543C;
extern u8 gGameMode;
extern struct Task *gEntitiesManagerTask;
extern u8 gSmallAirBubbleCount;
extern u8 gDemoPlayCounter;
extern u8 gDestroySpotlights;
extern struct Task *gMultiplayerPlayerTasks[4];
extern u8 gMultiplayerCharacters[4];
extern u8 gMultiplayerRanks[4];
extern u8 gMultiplayerMissingHeartbeats[4];

/** GameInit, 0x0801A51C: everything the game's screens share emptied, and the save read, if the cartridge has one.
 *  Then the first screen: the language's without a save, or the title's. */
void GameInit(void) {
  u32 i;
  bool32 hasProfile = FALSE;

  gTilemapsRef = gTilemaps;
  gRefSpriteTables = &gSpriteTables;
  gBgOffsetsPrimary = gBgOffsetsBuffer[0];
  gBgOffsetsSecondary = gBgOffsetsBuffer[1];

  gStageFlags = gPrevStageFlags = 0;

  gRingsScatterTask = NULL;
  gDummyTask = NULL;
  gGameStageTask = NULL;
  gPlayer.spriteTask = NULL;
  gCamera.movementTask = NULL;
  gDustEffectBrakingTask.task = NULL;
  gWater.task = NULL;

  gUnknown_0300543C = 0;
  gGameMode = 0;
  gEntitiesManagerTask = NULL;
  gSmallAirBubbleCount = 0;
  gDemoPlayCounter = 0;
  gDestroySpotlights = FALSE;
  TIME(0x0801A51C, 0x0801A580, 0x0801A583, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);

  for (i = 0; i < 4; i++) {
    gMultiplayerPlayerTasks[i] = NULL;
    TIME(0x0801A582, 0x0801A588, i < 3 ? 0x0801A583 : 0x0801A58B, IW);
  }
  TIME(0x0801A58A, 0x0801A592, 0x0801A595);

  for (i = 0; i < 4; i++) {
    gMultiplayerCharacters[i] = 0;
    gMultiplayerRanks[i] = 0;
    gMultiplayerMissingHeartbeats[i] = 0;
    TIME(0x0801A594, 0x0801A5A4, i < 3 ? 0x0801A595 : 0x0801A5A7, IW, IW, IW);
  }

  TIME(0x0801A5A6, 0x0801A5A8, 0x080723C5);
  SaveInit();
  TIME(0x0801A5AA, 0x0801A5AC, 0x0807241D);
  if (SaveGameExists()) {
    TIME(0x0801A5AE, 0x0801A5B2, 0x0801A5B5);
    TIME(0x0801A5B4, 0x0801A5B6, 0x08072475);
    LoadSaveGame();
    hasProfile = TRUE;
    TIME(0x0801A5B8, 0x0801A5B8, 0x0801A5BB);
  }
#ifndef MATCHING
  else TIME(0x0801A5AE, 0x0801A5B2, 0x0801A5BB);
#endif

  // a game for several from one cartridge, just played
  TIME(0x0801A5BA, 0x0801A5C6, (gFlags & FLAGS_200) ? 0x0801A5C9 : 0x0801A63D, IW);
  if (gFlags & FLAGS_200) {
    TIME(0x0801A5C8, 0x0801A5CA, 0x08081C0D);
    ShowSinglePakResults();
    TIME(0x0801A5CC, 0x0801A5CC, 0x0801A67D);
    TIME(0x0801A67C, 0x0801A680, BACK);
    return;
  }

  TIME(0x0801A63C, 0x0801A644, (gFlags & FLAGS_NO_FLASH_MEMORY) ? 0x0801A647 : 0x0801A651);
  if (gFlags & FLAGS_NO_FLASH_MEMORY) {
    TIME(0x0801A646, 0x0801A648, 0x0808B3FD);
    CreateTitleScreen();
    TIME(0x0801A64A, 0x0801A64C, 0x080724C1);
    LoadCompletedSaveGame();
    TIME(0x0801A64E, 0x0801A64E, 0x0801A67D);
    TIME(0x0801A67C, 0x0801A680, BACK);
    return;
  }

  TIME(0x0801A650, 0x0801A652, hasProfile ? 0x0801A65B : 0x0801A655);
  if (!hasProfile) {
    TIME(0x0801A654, 0x0801A656, 0x08063941);
    CreateNewProfileScreen();
    TIME(0x0801A658, 0x0801A658, 0x0801A67D);
    TIME(0x0801A67C, 0x0801A680, BACK);
    return;
  }

  // started again by its buttons, straight to the title
  TIME(0x0801A65A, 0x0801A662, (gFlags & FLAGS_SKIP_INTRO) ? 0x0801A665 : 0x0801A679);
  if (gFlags & FLAGS_SKIP_INTRO) {
    TIME(0x0801A664, 0x0801A666, 0x0808D41D);
    CreateTitleScreenAndSkipIntro();
    gFlags &= ~FLAGS_SKIP_INTRO;
    TIME(0x0801A668, 0x0801A670, 0x0801A67D, IW, IW);
    TIME(0x0801A67C, 0x0801A680, BACK);
    return;
  }

  TIME(0x0801A678, 0x0801A67A, 0x0808B3FD);
  CreateTitleScreen();
  TIME(0x0801A67C, 0x0801A680, BACK);
}
