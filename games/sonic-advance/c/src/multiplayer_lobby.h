// What the lobby and the results of a linked game share: the check that every console still answers, the strip each
// player has, and the letters of their names.
#ifndef MULTIPLAYER_LOBBY_H
#define MULTIPLAYER_LOBBY_H
#include "core.h"
#include "multiplayer.h"
#include "stage.h"
#include "task.h"

#define DISPLAY_WIDTH 240
#define NUM_NAME_LETTERS 6
#define STRIP_HEIGHT 40
#define UIGFX_LETTERS 0
#define UIGFX_LETTER_COLOURS 60
#define LETTER_TILES 224
/** How many frames in a row a console may say nothing before the link is given up. */
#define MAX_MISSED_FRAMES 180

#ifdef MATCHING
/** The link's control register, for this console's place on the link. */
struct SioMultiCntBits {
  u16 baudRate : 2;
  u16 si : 1;
  u16 sd : 1;
  u16 id : 2;
  u16 error : 1;
  u16 enable : 1;
  u16 unused : 8;
  u16 data;
};
#define SIO_MULTI_ID (((volatile struct SioMultiCntBits *)0x04000128)->id)
#else
#define SIO_MULTI_ID SIO_ID()
#endif

/** Whether the console `id` is in the game. */
#define PLAYER_CONNECTED(id) ((gMultiplayerConnections >> (id)) & 1)
/** Letters 0x70 to 0x89 are drawn a line lower. */
#define LETTER_HANGS(c) ((u8)((c) - 0x70) < 26)

/** Leaves the function for the link's error screen when a console of the game has said nothing for too long. */
#define CHECK_LINK()                                                     \
  if (gGameMode > 1) {                                                   \
    u32 id;                                                              \
    for (id = 0; id < MAX_PLAYERS; id++) {                               \
      if (!PLAYER_CONNECTED(id)) break;                                  \
      if (!(gMultiSioStatusFlags & SIO_RECEIVED(id))) {                  \
        if (gMultiplayerMissingHeartbeats[id]++ > MAX_MISSED_FRAMES) {   \
          TasksDestroyInPriorityRange(0, 0xFFFF);                        \
          gBackgroundsCopyQueueCursor = gBackgroundsCopyQueueIndex;      \
          gBgSpritesCount = 0;                                           \
          gVramGraphicsCopyCursor = gVramGraphicsCopyQueueIndex;         \
          LinkCommunicationError();                                      \
          return;                                                        \
        }                                                                \
      } else {                                                           \
        gMultiplayerMissingHeartbeats[id] = 0;                           \
      }                                                                  \
    }                                                                    \
  }

/** One of the menus' sets of tiles: the tiles, their colours, and where a picture made of them is. */
struct UiGraphics {
  /* 0x00 */ const u8 *tiles;
  /* 0x04 */ const u16 *palette;
  /* 0x08 */ s32 unk8;
  /* 0x0C */ s32 unkC;
  /* 0x10 */ s32 unk10;
  /* 0x14 */ s32 unk14;
  /* 0x18 */ s32 unk18;
};

extern const struct UiGraphics gUiGraphics[];
extern u8 gMultiplayerConnections;
extern u8 gUnknown_03005008[MAX_PLAYERS];   // which of the save's players each console's is

void LinkCommunicationError(void);

#endif
