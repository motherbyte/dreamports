// Egg Rocket coming apart: a stage of the rocket shakes loose, drops away below the screen with nuts and bolts flying,
// and the camera settles on the next stage. Also the shake when the rocket first lifts off.
// Sources: SAT-R/sa1 at fdd8956, src/game/egg_rocket_transitions.c.
#include "core.h"
#include "bosses.h"
#include "malloc.h"
#include "sprite.h"
#include "stage.h"
#include "stage_init.h"
#include "task.h"
#include "egg_rocket_transitions.h"

#define PseudoRandom32() (gPseudoRandom = (gPseudoRandom * 0x196225) + 0x3C6EF35F)
#define ABS(n) ((n) >= 0 ? (n) : -(n))
// a random number from `min` to `max`, when the gap between them is one less than a power of two
#define RANDOM_BETWEEN(min, max) ((PseudoRandom32() & (-(min) + (max))) + (min))
// a random number from nothing to `span`, one less than a power of two, to add to `min`: the original works the span
// out from `min` itself
#define RANDOM_OFFSET(min, span) (PseudoRandom32() & (-(min) + (min) + (span)))
#define SIN(angle) (gSineTable[(angle)])
#define COS(angle) (gSineTable[(angle) + 256])
// a whole number from 256ths
#define I(n) ((n) >> 8)

// the middle of the screen and its bottom, down from its top
#define DISPLAY_CENTER_Y 80
// the player's state when the buttons do nothing
#define MOVESTATE_IGNORE_INPUT 0x200000
// the stage's flags: its background's colours change, and its clock counts down
#define STAGE_FLAG_BACKGROUND_PALETTES 1
#define STAGE_FLAG_TIMER_REVERSED 4
// the camera's flags
#define CAMERA_FLAG_4000 0x4000
#define CAMERA_FLAG_8000 0x8000
// five minutes on the clock, in frames
#define FIVE_MINUTES (5 * 60 * 60)
// a second and five seconds, in frames
#define ONE_SECOND 60
#define FIVE_SECONDS (5 * 60)
// the game with one player
#define GAME_MODE_SINGLE_PLAYER 0
// the sounds: the rocket's stage coming loose, and an explosion
#define SE_STAGE_SEPARATION 173
#define SE_EXPLOSION 144
// how the shake moves the screen: by a random amount, down
#define SCREENSHAKE_RANDOM_VALUE 0x10
#define SCREENSHAKE_VERTICAL 0x80
// the place of these tasks among the tasks, and of the debris
#define TRANSITION_PRIORITY 0x4000
#define DEBRIS_PRIORITY 0x2000
// the background the rocket is drawn on
#define ROCKET_BG 2
// below the rocket's picture on its background, where nothing is drawn
#define EMPTY_ROW_Y (DISPLAY_HEIGHT + 80)
// how far above the camera the debris starts
#define DEBRIS_ABOVE 32
// how fast the debris falls faster, in 256ths of a pixel a frame, and the frames it lasts at least
#define DEBRIS_GRAVITY 40
#define DEBRIS_FRAMES 0x100
// where the camera stops going down once the second and the third stage have gone
#define CAMERA_MAX_Y_SECOND (58 * 96)
#define CAMERA_MAX_Y_THIRD (34 * 96)
// where the camera stops going left at the launch
#define CAMERA_MIN_X_LAUNCH 0x422

// the camera's lift, how far down it is drawn from where it is, its flags, the player's held buttons, the clock, the
// frames the stage has run and the part of the rocket the player has reached
#define shiftY unkE
#define cameraFlags unk26
#define heldInput unk38
#define gCourseTime gUnknown_03005034
#define gStageTime gUnknown_03005120
#define gRocketStage gUnknown_03005148

extern const s16 gSineTable[];
extern const u16 gEggXDebrisAnims[8];
extern const u8 gEggXDebrisVariants[8];
extern const u8 gEggXDebrisTiles[8];

/** Three pieces of debris thrown up from above the screen, drawn in front of everything, each one of the eight
 *  kinds at random, somewhere across the screen, at a random angle. */
#define THROW_DEBRIS_IN_FRONT(camX, camY)                                                                           \
  for (i = 0; i < 3; i++) {                                                                                         \
    struct Task *t;                                                                                                 \
    struct NutsAndBolts *nb;                                                                                        \
    s32 angle, sine;                                                                                                \
    index = RANDOM_BETWEEN(0, 7);                                                                                   \
    t = CreateNutsAndBoltsTask(DEBRIS_PRIORITY, VramMalloc(gEggXDebrisTiles[index]), gEggXDebrisAnims[index],       \
                               gEggXDebrisVariants[index], CODE(TaskDestructor_NutsAndBolts));                      \
    nb = TASK_DATA(t);                                                                                              \
    nb->qUnk30 = ((camX) + (PseudoRandom32() & 0xFF)) << 8;                                                         \
    nb->qUnk34 = (camY) << 8;                                                                                       \
    nb->s.frameFlags = 0x3000;                                                                                      \
    nb->s.oamFlags = SPRITE_OAM_ORDER(31);                                                                          \
    nb->qUnk3E = DEBRIS_GRAVITY;                                                                                    \
    nb->qUnk40 = DEBRIS_FRAMES;                                                                                     \
    angle = PseudoRandom32() & 0x1FF;                                                                               \
    sine = SIN(angle);                                                                                              \
    nb->qUnk3A = sine >> 6;                                                                                         \
    nb->qUnk3A = ABS(nb->qUnk3A);                                                                                   \
    nb->qUnk38 = -(COS(angle) << 8) >> 14;                                                                          \
  }

/** Three more, behind the rocket and thrown twice as fast. */
#define THROW_DEBRIS_BEHIND(camX, camY)                                                                             \
  for (i = 0; i < 3; i++) {                                                                                         \
    struct Task *t;                                                                                                 \
    struct NutsAndBolts *nb;                                                                                        \
    s32 angle, sine, across;                                                                                        \
    index = RANDOM_BETWEEN(0, 7);                                                                                   \
    t = CreateNutsAndBoltsTask(DEBRIS_PRIORITY, VramMalloc(gEggXDebrisTiles[index]), gEggXDebrisAnims[index],       \
                               gEggXDebrisVariants[index], CODE(TaskDestructor_NutsAndBolts));                      \
    nb = TASK_DATA(t);                                                                                              \
    across = RANDOM_OFFSET(camX, 255);                                                                              \
    nb->qUnk30 = ((camX) + across) << 8;                                                                            \
    nb->qUnk34 = (camY) << 8;                                                                                       \
    nb->s.frameFlags = 0;                                                                                           \
    nb->s.oamFlags = SPRITE_OAM_ORDER(16);                                                                          \
    nb->qUnk3E = DEBRIS_GRAVITY;                                                                                    \
    nb->qUnk40 = DEBRIS_FRAMES;                                                                                     \
    angle = RANDOM_BETWEEN(0, 511);                                                                                 \
    sine = SIN(angle);                                                                                              \
    nb->qUnk3A = sine >> 5;                                                                                         \
    nb->qUnk3A = ABS(nb->qUnk3A);                                                                                   \
    nb->qUnk38 = -(COS(angle) << 9) >> 14;                                                                          \
  }

/** The separation's task: its screen shake, where the rocket splits in the stage, how far the upper and the lower
 *  part have moved, in 256ths of a pixel, a countdown and a count of frames. */
struct EggRocketSeparation {
  /* 0x00 */ struct Task *shake;
  /* 0x04 */ s16 worldY;
  /* 0x06 */ u16 qUpperY;
  /* 0x08 */ u16 qLowerY;
  /* 0x0A */ u16 unkA;
  /* 0x0C */ u16 frames;
};

/** CreateEggRocketStageSeparation, 0x08028C54: the task that splits the rocket at a height, the player held still
 *  and the camera let down to it. */
void CreateEggRocketStageSeparation(s16 worldY) {
  struct Task *t = TaskCreate(CODE(Task_8028CE4), sizeof(struct EggRocketSeparation), TRANSITION_PRIORITY, 0, NULL);
  struct EggRocketSeparation *sep = TASK_DATA(t);

  sep->unkA = 0x100;
  sep->worldY = worldY;
  sep->qUpperY = 0;
  sep->qLowerY = 0;

  gStagePlayer.moveState |= MOVESTATE_IGNORE_INPUT;
  gStagePlayer.heldInput = 0;
  gStagePlayer.speedAirX = 0;
  gStagePlayer.speedGroundX = 0;

  gStageCamera.maxY = worldY + DISPLAY_HEIGHT;
}

/** Task_8028CE4, 0x08028CB4: the camera drawn a pixel lower each frame until the split is at the middle of the
 *  screen, then six pieces of debris thrown from above, the screen shaken and the parts set moving. */
void Task_8028CE4(void) {
  struct EggRocketSeparation *sep = TASK_DATA(gCurTask);
  u32 i;
  s32 index;

  if (++gStageCamera.shiftY >= sep->worldY - gStageCamera.y + DISPLAY_CENTER_Y) {
    s16 camX = gStageCamera.x, camY = gStageCamera.y - DEBRIS_ABOVE;

    THROW_DEBRIS_IN_FRONT(camX, camY);
    THROW_DEBRIS_BEHIND(camX, camY);

    sep->shake = CreateScreenShake(0x800, 8, 16, 10, SCREENSHAKE_VERTICAL);
    m4aSongNumStart(SE_STAGE_SEPARATION);
    gCurTask->main = CODE(Task_8028F20);
  }
}

/** Task_8028F20, 0x08028EF0: the two parts drifting apart slowly, the gap between them drawn empty, until they are
 *  four pixels apart and the stage's clock comes round (or at once at the second split). */
void Task_8028F20(void) {
  struct EggRocketSeparation *sep = TASK_DATA(gCurTask);
  s16 upperY;
  s16 lowerY;

  sep->qUpperY += 8;
  sep->qLowerY += 16;

  upperY = sep->worldY + I(sep->qUpperY) - gStageCamera.y;
  lowerY = sep->worldY + I(sep->qLowerY) - gStageCamera.y;

  if ((sep->qUpperY >= 0x400) && ((gRocketStage == 2) || ((-(gStageTime * 2) & 0x1FF) == 0x102))) {
    gCurTask->main = CODE(Task_8029070);
    sep->frames = 0;

    if (gRocketStage == 3) {
      gStageCamera.cameraFlags |= CAMERA_FLAG_4000;
    }

    CALL(CODE(Task_8029070))();
  } else if ((upperY > 0) && (lowerY < DISPLAY_HEIGHT)) {
    if (sep->worldY - gStageCamera.y > 0) {
      sub_80078D4(ROCKET_BG, 0, sep->worldY - gStageCamera.y, gBgScrollRegs[ROCKET_BG][0],
                  gBgScrollRegs[ROCKET_BG][1]);
      sub_8007858(ROCKET_BG, sep->worldY - gStageCamera.y, lowerY, gBgScrollRegs[ROCKET_BG][0], EMPTY_ROW_Y);
    } else {
      sub_8007858(ROCKET_BG, 0, lowerY, gBgScrollRegs[ROCKET_BG][0], EMPTY_ROW_Y);
    }
    sub_80078D4(ROCKET_BG, lowerY, DISPLAY_HEIGHT, gBgScrollRegs[ROCKET_BG][0],
                gBgScrollRegs[ROCKET_BG][1] - I(sep->qLowerY));
  } else {
    gFlags &= ~FLAGS_EXECUTE_HBLANK_COPY;
  }
}

/** Task_8029070, 0x08029040: the parts drifting apart for forty frames more, then the screen shaken for as long as
 *  the lower part takes to fall away. */
void Task_8029070(void) {
  struct EggRocketSeparation *sep = TASK_DATA(gCurTask);
  s16 upperY;
  s16 lowerY;

  sep->qUpperY += 8;
  sep->qLowerY += 16;

  upperY = sep->worldY + I(sep->qUpperY) - gStageCamera.y;
  lowerY = sep->worldY + I(sep->qLowerY) - gStageCamera.y;

  if (sep->frames++ > 40) {
    gCurTask->main = CODE(Task_8029194);
    sep->shake = CreateScreenShake(0x800, 8, 16, -1, SCREENSHAKE_VERTICAL | SCREENSHAKE_RANDOM_VALUE | 0x40);
    sep->frames = 0;
    CALL(CODE(Task_8029194))();
  } else if ((upperY > 0) && (lowerY < DISPLAY_HEIGHT)) {
    if (sep->worldY - gStageCamera.y > 0) {
      sub_80078D4(ROCKET_BG, 0, sep->worldY - gStageCamera.y, gBgScrollRegs[ROCKET_BG][0],
                  gBgScrollRegs[ROCKET_BG][1]);
      sub_8007858(ROCKET_BG, sep->worldY - gStageCamera.y, lowerY, gBgScrollRegs[ROCKET_BG][0], EMPTY_ROW_Y);
    } else {
      sub_8007858(ROCKET_BG, 0, lowerY, gBgScrollRegs[ROCKET_BG][0], EMPTY_ROW_Y);
    }
    sub_80078D4(ROCKET_BG, lowerY, DISPLAY_HEIGHT, gBgScrollRegs[ROCKET_BG][0],
                gBgScrollRegs[ROCKET_BG][1] - I(sep->qLowerY));
  } else {
    gFlags &= ~FLAGS_EXECUTE_HBLANK_COPY;
  }
}

/** Task_8029194, 0x08029164: the lower part falling away fast, six pieces of debris and an explosion every sixteen
 *  frames, until it is below the screen. */
void Task_8029194(void) {
  struct EggRocketSeparation *sep = TASK_DATA(gCurTask);
  s16 upperY;
  s16 lowerY;
  u32 i;
  s32 index;

  sep->qLowerY += 0x200;
  sep->qUpperY += 0x100;
  sep->unkA--;

  upperY = sep->worldY + I(sep->qUpperY) - gStageCamera.y;
  lowerY = sep->worldY + I(sep->qLowerY) - gStageCamera.y;

  if ((sep->frames++ & 0xF) == 0) {
    s16 camX = gStageCamera.x, camY = gStageCamera.y - DEBRIS_ABOVE;

    THROW_DEBRIS_IN_FRONT(camX, camY);
    THROW_DEBRIS_BEHIND(camX, camY);

    m4aSongNumStart(SE_EXPLOSION);
  }

  if (lowerY > DISPLAY_HEIGHT) {
    gCurTask->main = CODE(Task_80294A8);
    CALL(CODE(Task_80294A8))();
  } else if ((upperY > 0) && (lowerY < DISPLAY_HEIGHT)) {
    if (sep->worldY - gStageCamera.y > 0) {
      sub_80078D4(ROCKET_BG, 0, sep->worldY - gStageCamera.y, gBgScrollRegs[ROCKET_BG][0],
                  gBgScrollRegs[ROCKET_BG][1]);
      sub_8007858(ROCKET_BG, sep->worldY - gStageCamera.y, lowerY, gBgScrollRegs[ROCKET_BG][0], EMPTY_ROW_Y);
    } else {
      sub_8007858(ROCKET_BG, 0, lowerY, gBgScrollRegs[ROCKET_BG][0], EMPTY_ROW_Y);
    }
    sub_80078D4(ROCKET_BG, lowerY, DISPLAY_HEIGHT, gBgScrollRegs[ROCKET_BG][0],
                gBgScrollRegs[ROCKET_BG][1] - I(sep->qLowerY));
  } else {
    gFlags &= ~FLAGS_EXECUTE_HBLANK_COPY;
  }
}

/** Task_80294A8, 0x08029478: the camera drawn a pixel higher each frame, debris and explosions as before, until the
 *  split is at the bottom of the screen: then the next part of the stage begins, its clock counting down from five
 *  minutes, and the player is let go. */
void Task_80294A8(void) {
  struct EggRocketSeparation *sep = TASK_DATA(gCurTask);
  u32 i;
  s32 index;

  gStageCamera.shiftY--;

  if ((sep->frames++ & 0xF) == 0) {
    s16 camX = gStageCamera.x, camY = gStageCamera.y - DEBRIS_ABOVE;

    THROW_DEBRIS_IN_FRONT(camX, camY);
    THROW_DEBRIS_BEHIND(camX, camY);

    m4aSongNumStart(SE_EXPLOSION);
  }

  if (gStageCamera.y <= sep->worldY - DISPLAY_HEIGHT) {
    gStageCamera.shiftY = 0;

    if (gRocketStage > 1) {
      gStageCamera.maxY = CAMERA_MAX_Y_SECOND;
      gStageFlags &= ~STAGE_FLAG_BACKGROUND_PALETTES;

      if (gGameMode == GAME_MODE_SINGLE_PLAYER) {
        gStageFlags |= STAGE_FLAG_TIMER_REVERSED;
        gCourseTime = FIVE_MINUTES;
      }
    }

    if (gRocketStage > 2) {
      gStageCamera.maxY = CAMERA_MAX_Y_THIRD;
      gStageFlags &= ~STAGE_FLAG_BACKGROUND_PALETTES;

      if (gGameMode == GAME_MODE_SINGLE_PLAYER) {
        gStageFlags |= STAGE_FLAG_TIMER_REVERSED;
        gCourseTime = FIVE_MINUTES;
      }
    }

    gStagePlayer.moveState &= ~MOVESTATE_IGNORE_INPUT;
    gStagePlayer.heldInput = 0;

    TaskDestroy(gCurTask);
    gFlags &= ~FLAGS_EXECUTE_HBLANK_COPY;

    gStageCamera.cameraFlags &= ~CAMERA_FLAG_8000;
  } else if (sep->worldY - gStageCamera.y > 0) {
    sub_80078D4(ROCKET_BG, 0, sep->worldY - gStageCamera.y, gBgScrollRegs[ROCKET_BG][0],
                gBgScrollRegs[ROCKET_BG][1]);
    sub_8007858(ROCKET_BG, sep->worldY - gStageCamera.y, DISPLAY_HEIGHT, gBgScrollRegs[ROCKET_BG][0], EMPTY_ROW_Y);
  } else {
    sub_8007858(ROCKET_BG, 0, DISPLAY_HEIGHT, gBgScrollRegs[ROCKET_BG][0], EMPTY_ROW_Y);
  }
}

/** Task_80297E8, 0x080297B8: the launch's long shake counted down, an explosion every sixteen frames, then the clock
 *  set counting down from five minutes and the player let go. */
void Task_80297E8(void) {
  struct EggRocketSeparation *sep = TASK_DATA(gCurTask);

  if ((sep->frames & 0xF) == 0) {
    m4aSongNumStart(SE_EXPLOSION);
  }

  if (--sep->frames == 0) {
    if (gGameMode == GAME_MODE_SINGLE_PLAYER) {
      gStageFlags |= STAGE_FLAG_TIMER_REVERSED;
      gCourseTime = FIVE_MINUTES;
    }

    gStagePlayer.moveState &= ~MOVESTATE_IGNORE_INPUT;
    gStagePlayer.heldInput = 0;

    TaskDestroy(gCurTask);
    return;
  }
}

/** CreateEggRocketLaunchScreenShakeEffect, 0x08029830: the rocket lifting off: a short shake, the player held still
 *  and the camera kept from going back left. */
void CreateEggRocketLaunchScreenShakeEffect(void) {
  struct Task *t = TaskCreate(CODE(Task_80298C0), sizeof(struct EggRocketSeparation), TRANSITION_PRIORITY, 0, NULL);
  struct EggRocketSeparation *sep = TASK_DATA(t);

  sep->frames = ONE_SECOND;

  CreateScreenShake(0x800, 8, 16, 10, SCREENSHAKE_VERTICAL);

  gStageCamera.minX = CAMERA_MIN_X_LAUNCH;
  gStagePlayer.moveState |= MOVESTATE_IGNORE_INPUT;
  gStagePlayer.heldInput = 0;
}

/** Task_80298C0, 0x08029890: a second after the launch begins, the long shake of five seconds started. */
void Task_80298C0(void) {
  struct EggRocketSeparation *sep = TASK_DATA(gCurTask);

  if (--sep->frames == 0) {
    sep->frames = FIVE_SECONDS;
    CreateScreenShake(0x800, 8, 16, FIVE_SECONDS, SCREENSHAKE_VERTICAL | SCREENSHAKE_RANDOM_VALUE);
    gCurTask->main = CODE(Task_80297E8);
  }
}
