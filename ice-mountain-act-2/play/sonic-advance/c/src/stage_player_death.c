// The player's task once they have died: falling off the screen, then a wait, then the life lost alone, or back at the
// last checkpoint in multiplayer.
#include "core.h"
#include "save.h"
#include "stage.h"
#include "stage_init.h"
#include "task.h"
#include "stage_player_death.h"

struct MP2KPlayerState;
extern struct MP2KPlayerState gMPlayInfo_BGM;
void m4aMPlayTempoControl(struct MP2KPlayerState *mplayInfo, u16 tempo);

void HandleLifeLost(void);
void HandleDeath(void);
void Task_PlayerMain(void);
void sa2__sub_802486C(struct StagePlayer *p, struct PlayerSpriteInfo *psi);
void sa2__sub_8024B10(struct StagePlayer *p, struct PlayerSpriteInfo *psi);
void sa2__sub_8024F74(struct StagePlayer *p, struct PlayerSpriteInfo *psi);

/** What the player's task keeps: which player it is, and the frames a dead one still waits. */
struct PlayerTaskData {
  /* 0x00 */ u8 id;
  /* 0x04 */ u32 framesLeft;
};

// the player's rings, and the act's time, in frames
#define gRingCount gUnknown_03004FEC
#define gCourseTime gUnknown_03005034
// the save's switch for playing with no time limit
#define SAVE_TIME_LIMIT_OFF (gLoadedSaveGame.language)
// ten minutes, where the time runs out
#define MAX_COURSE_TIME 36000
// the multiplayer games where a death keeps the rings
#define GAME_MODE_CHAO_HUNT 4
#define GAME_MODE_TEAM_PLAY 5
// the stage's flags: the time counting down, and everything falling upwards
#define STAGE_FLAG_TIMER_REVERSED 0x4
#define STAGE_FLAG_GRAVITY_INVERTED 0x80
// the player's states: under water, and held where it is
#define MOVESTATE_IN_WATER 0x40
#define MOVESTATE_80000000 0x80000000
// which layer a sprite is drawn on
#define SPRITE_FLAG_MASK_PRIORITY 0x3000
// the middle of the screen
#define DISPLAY_CENTER_X 120
#define DISPLAY_CENTER_Y 80
// how far past the screen's edge a dead player falls before it's over
#define DEATH_FALL_MARGIN 80
// how long the game waits once the dead player has gone, in frames
#define DEATH_WAIT_FRAMES 60
// how much faster a falling character goes each frame, in 256ths of a pixel, in the air and under water
#define GRAVITY 42
#define GRAVITY_UNDER_WATER 12

/** Task_PlayerHandleDeath, 0x080452D0: a frame of the wait after the dead player has gone. Once it's over, alone, the
 *  task goes and the life is lost, as a time over when the time ran out with the time limit on, and otherwise with the
 *  rings gone. In multiplayer the player starts again from the last checkpoint, with no rings except where the game
 *  keeps them, the camera on them, the music at its own speed, and gravity the right way up. */
void Task_PlayerHandleDeath(void) {
  struct PlayerTaskData *data = TASK_DATA(gCurTask);
  u32 framesLeft = data->framesLeft;

  if (framesLeft == 0) {
    if (gGameMode <= 1) {
      TaskDestroy(gCurTask);

      if (!SAVE_TIME_LIMIT_OFF
          && (gCourseTime > MAX_COURSE_TIME || ((gStageFlags & STAGE_FLAG_TIMER_REVERSED) && gCourseTime == 0))) {
        HandleDeath();
      } else {
        gRingCount = 0;
        HandleLifeLost();
      }
    } else {
      if (gGameMode != GAME_MODE_CHAO_HUNT && gGameMode != GAME_MODE_TEAM_PLAY) {
        gRingCount = 0;
      }

      PlayerResetSpriteBuffers(&gStagePlayer);
      gStageCamera.x = (gStagePlayer.x >> 8) + gStageCamera.unkC - DISPLAY_CENTER_X;
      gStageCamera.y = (gStagePlayer.y >> 8) + gStageCamera.unkE - DISPLAY_CENTER_Y;
      m4aMPlayTempoControl(&gMPlayInfo_BGM, 256);
      gStagePlayer.moveState = 0;
      gStageFlags &= ~STAGE_FLAG_GRAVITY_INVERTED;

      gStagePlayer.bodySprite->s.frameFlags &= ~SPRITE_FLAG_MASK_PRIORITY;
      gStagePlayer.bodySprite->s.frameFlags |= SPRITE_PRIORITY(2);
      gStagePlayer.tailSprite->s.frameFlags &= ~SPRITE_FLAG_MASK_PRIORITY;
      gStagePlayer.tailSprite->s.frameFlags |= SPRITE_PRIORITY(2);

      // (the camera's flags as the unsigned word they are)
      *(u16 *)&gStageCamera.unk26 &= ~0x3;

      gCurTask->main = CODE(Task_PlayerMain);
    }
  } else {
    framesLeft--;
    data->framesLeft = framesLeft;
  }
}

/** Whether a dead player has fallen far enough past the screen's edge: 80 pixels below it, or above it when gravity
 *  is upside down. One held where it is never has. */
static inline bool32 DeadPlayerLeftScreen(struct StagePlayer *p, struct StageCamera *cam, s32 playerY) {
  if (p->moveState & MOVESTATE_80000000) {
    return FALSE;
  }
  if (!(gStageFlags & STAGE_FLAG_GRAVITY_INVERTED)) {
    if (playerY >= (cam->y << 8) + ((DISPLAY_HEIGHT + DEATH_FALL_MARGIN) << 8) - 1) {
      return TRUE;
    }
  } else {
    if (playerY <= ((cam->y - DEATH_FALL_MARGIN) << 8)) {
      return TRUE;
    }
  }
  return FALSE;
}

/** Task_PlayerDied, 0x080453E4: a frame of the dead player falling: moved by its speed, faster each frame, and drawn.
 *  Once it has left the screen, the wait of 60 frames begins. */
void Task_PlayerDied(void) {
  struct StagePlayer *p = &gStagePlayer;

  struct PlayerSpriteInfo *psi1 = gStagePlayer.bodySprite;
  struct PlayerSpriteInfo *psi2 = gStagePlayer.tailSprite;

  if (DeadPlayerLeftScreen(&gStagePlayer, &gStageCamera, gStagePlayer.y)) {
    struct PlayerTaskData *data = TASK_DATA(gCurTask);
    data->framesLeft = DEATH_WAIT_FRAMES;
    gCurTask->main = CODE(Task_PlayerHandleDeath);
    return;
  }

  // moved by its speed, which turns over with gravity
  {
    p->x += p->speedAirX;

    if ((gStageFlags ^ gUnknown_0300502C) & STAGE_FLAG_GRAVITY_INVERTED) {
      p->speedAirY = -p->speedAirY;
    }

    p->y = (gStageFlags & STAGE_FLAG_GRAVITY_INVERTED) ? p->y - p->speedAirY : p->y + p->speedAirY;
  }
  if (!(p->moveState & MOVESTATE_IN_WATER)) {
    p->speedAirY += GRAVITY;
  } else {
    p->speedAirY += GRAVITY_UNDER_WATER;
  }
  sa2__sub_802486C(p, psi1);
  sa2__sub_8024B10(p, psi1);
  sa2__sub_8024F74(p, psi2);
}
