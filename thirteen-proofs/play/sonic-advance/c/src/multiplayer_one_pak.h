// A multiplayer game over one cartridge, as its two files share it.
#ifndef MULTIPLAYER_ONE_PAK_H
#define MULTIPLAYER_ONE_PAK_H
#include "background.h"
#include "core.h"
#include "multiplayer.h"
#include "multiplayer_mode_select.h"
#include "save.h"
#include "stage.h"
#include "stage_init.h"
#include "task.h"

void m4aSongNumStart(u16 song);
void m4aMPlayAllStop(void);
void m4aSoundVSyncOn(void);
void m4aSoundVSyncOff(void);
void MultiSioStart(void);
void MultiSioStop(void);
u32 MultiSioMain(void *send, void *recv, u32 loadRequest);
void LinkCommunicationError(void);
void CreateMultiplayerSinglePakResultsScreen(u32 mode);

/** Leaves everything for the screen that says the link failed. */
#define LINK_ERROR()                                         \
  {                                                          \
    TasksDestroyInPriorityRange(0, 0xFFFF);                  \
    gBackgroundsCopyQueueCursor = gBackgroundsCopyQueueIndex; \
    gBgSpritesCount = 0;                                     \
    gVramGraphicsCopyCursor = gVramGraphicsCopyQueueIndex;   \
    LinkCommunicationError();                                \
  }
/** The same, with the sound's own interrupt back first. */
#define LINK_ERROR_WITH_SOUND()                              \
  {                                                          \
    TasksDestroyInPriorityRange(0, 0xFFFF);                  \
    gBackgroundsCopyQueueCursor = gBackgroundsCopyQueueIndex; \
    gBgSpritesCount = 0;                                     \
    gVramGraphicsCopyCursor = gVramGraphicsCopyQueueIndex;   \
    gFlags &= ~0x4000;                                       \
    gFlags &= ~0x8000;                                       \
    m4aSoundVSyncOn();                                       \
    LinkCommunicationError();                                \
  }

void OnePakLinkOpens(void);

#endif
