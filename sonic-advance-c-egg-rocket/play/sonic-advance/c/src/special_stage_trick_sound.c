// A trick's own tune in a special stage, on the third sound player, and the stage's song coming back after it.
#include "special_stage.h"

struct MP2KPlayerState {
  /* 0x00 */ const void *songHeader;
  /* 0x04 */ u32 status;
};
struct SpMPlayTableEntry {
  struct MP2KPlayerState *info;
  u32 unk4;
  u32 unk8;
};
struct SpSongTableEntry {
  const void *header;
  u16 ms;
  u16 me;
};

extern const struct SpMPlayTableEntry gStageMPlayTable[];
extern const struct SpSongTableEntry gStageSongTable[];
extern struct MP2KPlayerState gMPlayInfo_SE3;
extern const u8 gUnknown_087B2E3C[]; // the tune

void MPlayStart(struct MP2KPlayerState *mplayInfo, const void *songHeader);
void m4aSongNumStartOrContinue(u16 n);
void m4aMPlayVolumeControl(struct MP2KPlayerState *mplayInfo, u16 trackBits, u16 volume);
void m4aMPlayFadeIn(struct MP2KPlayerState *mplayInfo, u16 speed);

/** What the task waits for: the player the tune's on, what it played before, the song that stops the tune from being
 *  asked for again, and the song to go back to. */
struct SpStageTrickSound {
  /* 0x00 */ struct MP2KPlayerState *info;
  /* 0x04 */ const void *songHeader;
  /* 0x08 */ u16 song;
  /* 0x0A */ u16 resumeSong;
};

void Task_SpStageTrickSoundInit(void);
void Task_SpStageTrickSound(void);

/** Task_SpStageTrickSoundInit, 0x08025868: the wait starts a frame after the tune does. */
void Task_SpStageTrickSoundInit(void) { gCurTask->main = CODE(Task_SpStageTrickSound); }

/** Task_SpStageTrickSound, 0x0802587C: once the tune's over, the stage's song goes on, fading in, and other sounds can
 *  play again. */
void Task_SpStageTrickSound(void) {
  struct SpStageTrickSound *sound = TASK_DATA(gCurTask);
  u32 status = sound->info->status;

  if ((s32)status < 0 || (status & 0xFFFF) == 0) {
    struct MP2KPlayerState *info;

    m4aSongNumStartOrContinue(sound->resumeSong);
    info = gStageMPlayTable[gStageSongTable[sound->resumeSong].ms].info;
    m4aMPlayVolumeControl(info, 0xFF, 4);
    m4aMPlayFadeIn(info, 4);
    TaskDestroy(gCurTask);
    gUnknown_03005730 = 0;
  }
}

/** CreateSpStageTrickSoundTask, 0x08025950: starts the trick's tune, unless its player already has songA, and the wait
 *  to go back to songB. */
void CreateSpStageTrickSoundTask(u16 songA, u16 songB) {
  struct MP2KPlayerState *info = gStageMPlayTable[3].info;
  const void *songHeader = info->songHeader;

  if (songHeader != gStageSongTable[songA].header) {
    struct Task *t = TaskCreate(CODE(Task_SpStageTrickSoundInit), sizeof(struct SpStageTrickSound), 0x3000, 0, NULL);
    struct SpStageTrickSound *sound = TASK_DATA(t);

    sound->info = info;
    sound->songHeader = songHeader;
    sound->song = songA;
    sound->resumeSong = songB;

    gUnknown_03005730 = 0xFF;
    MPlayStart(&gMPlayInfo_SE3, gUnknown_087B2E3C);
  }
}
