// The arrows at the edge of a multiplayer round's screen: one for each other player who is out of it, pointing at them,
// bigger and quicker the nearer they are.
#include "stage_init.h"
#include "multiplayer.h"
#include "sprite.h"
#include "task.h"
#include "time_calls.h"
#include "time_mp_indicators.h"

#define INDICATOR_VRAM (OBJ_VRAM0 + 0x2500)
#define ANIM_INDICATOR 767
#define GAME_MODE_SINGLE_PAK 6
// turned and sized, in a box twice its size, in front of the stage
#define INDICATOR_FLAGS 0x40060
#define SPRITE_FLAG_MATRIX 0x1F

#define SCREEN_WIDTH 240
#define SCREEN_HEIGHT 160
#define SCREEN_CENTER_X (SCREEN_WIDTH / 2)
#define SCREEN_CENTER_Y (SCREEN_HEIGHT / 2)

// a whole turn is 1024
#define ONE_TURN 0x3FF
#define TURN_RIGHT 0
#define TURN_DOWN 256
#define TURN_LEFT 512
#define TURN_UP 768

#define ABS(value) ((value) >= 0 ? (value) : -(value))
#define SIN(angle) (gSineTable[(angle)] >> 6)
#define COS(angle) (gSineTable[(angle) + 256] >> 6)

// squares of distances: nearer than the first the arrow is at its biggest, farther than the second at its smallest
#define NEAR 0x10000
#define FAR 0x6000000

/** An arrow: whose it is, how it's turned and sized, and its sprite. */
struct OpponentIndicator {
  /* 0x00 */ u8 playerId;
  /* 0x04 */ struct MpTransform transform;
  /* 0x10 */ struct Sprite s;
};

extern const s16 gSineTable[];
extern u8 gUnknown_0300504C;   // the next of the console's matrices a turned sprite takes

s32 Div(s32 num, s32 denom);
s16 sa2__sub_8004418(s16 y, s16 x);
void TransformSprite(struct Sprite *s, struct MpTransform *transform);
void CreateOpponentPositionIndicator(u8 id);
void sa2__Task_801951C(void);
void TaskDestructor_OpponentPositionIndicator(struct Task *t);

/** CreateOpponentPositionIndicator, 0x080157C4: the arrow for a player, in the colours of their character, or of their
 *  place on the link in a round from a single cartridge. */
void CreateOpponentPositionIndicator(u8 id) {
#ifndef MATCHING
  TIME(0x080157C4, 0x080157DA, 0x08001589u);
#endif
  struct Task *t = TaskCreate(CODE(sa2__Task_801951C), sizeof(struct OpponentIndicator), 0x2001, 0,
                              CODE(TaskDestructor_OpponentPositionIndicator));
  struct OpponentIndicator *indicator = TASK_DATA(t);
  struct Sprite *s;
  struct MpTransform *transform;

  indicator->playerId = id;

  s = &indicator->s;
  transform = &indicator->transform;
  s->graphics.dest = (void *)INDICATOR_VRAM;
  s->oamFlags = SPRITE_OAM_ORDER(1);
  s->graphics.size = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = -1;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  TIME(0x080157DC, 0x08015814, gGameMode == GAME_MODE_SINGLE_PAK ? 0x0801584Du : 0x08015817u, IW, IW, IW, IW, IW, IW,
       IW, IW, IW, IW);
  if (gGameMode != GAME_MODE_SINGLE_PAK) {
    TIME(0x08015816, 0x08015822, 0x08015853u, IW, IW);
    s->palId = gMultiplayerCharacters[id];
  } else {
    TIME(0x0801584C, 0x08015850, 0x08015853u, IW);
    s->palId = id;
  }
  s->hitboxes[0].index = -1;
  s->frameFlags = INDICATOR_FLAGS;
  s->graphics.anim = ANIM_INDICATOR;
  s->variant = 0;
  transform->width = 0x100;
  transform->height = 0x100;
  transform->rotation = 0;
  TIME(0x08015852, 0x0801587A, BACK, IW, IW, IW, IW, IW, IW, IW);
}

// (for the console's time: the line's sides, halved as far as they are by now)
#define ARROW_TIME                                                                                                   \
  (TIME_IF(ARROW_RIGHTWARD, stepX >= 0) | TIME_IF(ARROW_DOWNWARD, stepY >= 0)                                        \
   | TIME_IF(ARROW_ACROSS_SMALL, ABS(stepX) < 2) | TIME_IF(ARROW_DOWN_SMALL, ABS(stepY) < 2)                         \
   | TIME_IF(ARROW_FAR_ACROSS, ABS(stepX) >= 128) | TIME_IF(ARROW_FAR_DOWN, ABS(stepY) >= 128)                       \
   | TIME_IF(ARROW_RIGHT_OF, stepX > 0) | TIME_IF(ARROW_BELOW, stepY > 0))
// (and where it's drawn)
#define PLACE_TIME                                                                                                   \
  (TIME_IF(ARROW_IS_RIGHT, angle == TURN_RIGHT) | TIME_IF(ARROW_IS_DOWN, angle == TURN_DOWN)                          \
   | TIME_IF(ARROW_IS_LEFT, angle == TURN_LEFT) | TIME_IF(ARROW_IS_UP, angle == TURN_UP)                             \
   | TIME_IF(ARROW_TO_RIGHT, dx > 0) | TIME_IF(ARROW_TO_BELOW, dy > 0) | TIME_IF(ARROW_IN_HEIGHT, y < SCREEN_HEIGHT)  \
   | TIME_IF(ARROW_IN_TOP, y >= 0))

/** sa2__Task_801951C, 0x08015888: the arrow, drawn while its player is out of the screen: where the line from the
 *  screen's middle to them leaves it, turned their way. */
void sa2__Task_801951C(void) {
  struct OpponentIndicator *indicator = TASK_DATA(gCurTask);
  struct Task *t = gMultiplayerPlayerTasks[indicator->playerId];
  struct MpPlayer *player = TASK_DATA(t);
  struct Sprite *s = &indicator->s;
  struct MpTransform *transform = &indicator->transform;
  s16 dx, dy;
  s32 distance;
  s16 angle, x, y;
  s16 stepX, stepY;

  TIME_WALK_FROM(at, 0x08015888);
#ifndef MATCHING
  dx = (u32)(player->x - SCREEN_CENTER_X - gStageCamera.x);
  dy = (u32)(player->y - SCREEN_CENTER_Y - gStageCamera.y);
  TIME_WALK(arrowRuns, at,
            TIME_IF(ARROW_OFF_ACROSS, (u32)(player->x - gStageCamera.x) > SCREEN_WIDTH)
                | TIME_IF(ARROW_ABOVE, player->y - gStageCamera.y < 0)
                | TIME_IF(ARROW_UNDER, player->y - gStageCamera.y > SCREEN_HEIGHT) | TIME_IF(ARROW_ACROSS, dx != 0)
                | TIME_IF(ARROW_DOWN, dy != 0));
#endif
  if (player->x - gStageCamera.x >= 0 && player->x - gStageCamera.x <= SCREEN_WIDTH) {
    if (player->y - gStageCamera.y >= 0) {
      if (player->y - gStageCamera.y <= SCREEN_HEIGHT) {
        return;
      }
    }
  }

  dx = (u32)(player->x - SCREEN_CENTER_X - gStageCamera.x);
  dy = (u32)(player->y - SCREEN_CENTER_Y - gStageCamera.y);

  // both halved until they fit the arc tangent's table
  stepX = dx;
  stepY = dy;
  if (dx != 0 && dy != 0) {
    TIME_WALK(arrowRuns, at, ARROW_TIME);
    while (ABS(stepX) >= 128 || ABS(stepY) >= 128) {
      stepX = stepX / 2;
      stepY = stepY / 2;
      TIME_WALK(arrowRuns, at, ARROW_TIME);
      if (ABS(stepX) < 2) {
        break;
      }
      if (ABS(stepY) < 2) {
        break;
      }
      TIME_WALK(arrowRuns, at, ARROW_TIME);
    }
  }

  TIME_WALK(arrowRuns, at, ARROW_TIME);
  if (ABS(stepX) < 2) {
    if (stepY > 0) {
      angle = TURN_DOWN;
    } else {
      angle = TURN_UP;
    }
  } else if (ABS(stepY) < 2) {
    angle = TURN_LEFT;
    if (stepX > 0) {
      angle = TURN_RIGHT;
    }
  } else {
    angle = sa2__sub_8004418(stepY, stepX);
  }

  transform->rotation = (angle + 256) & ONE_TURN;

  distance = dx * dx + dy * dy;
  TIME_WALK_TO(0x080159CE, arrowRuns, at, 0);
  TIME_WALK(arrowRuns, at, TIME_IF(ARROW_NOT_NEAR, distance >= NEAR) | TIME_IF(ARROW_FAR, distance > FAR), (u32)dx, (u32)dy);
  if (distance < NEAR) {
    s->animSpeed = 0x18;
  } else {
    s->animSpeed = SPRITE_ANIM_SPEED_1;
  }

  if (distance > FAR) {
    transform->width = 0x40;
    transform->height = 0x40;
  } else if (distance < NEAR) {
    transform->width = 0x1E0;
    transform->height = 0x1E0;
  } else {
    s32 nearness = (FAR - distance) >> 16;
    s32 size = Div(nearness * 0x1A0, 0x5FF) + 0x40;
    TIME_DIV(nearness * 0x1A0, 0x5FF);
    TIME_WALK(arrowRuns, at, 0);
    transform->width = size;
    transform->height = size;
  }

#ifndef MATCHING
  y = 0;
  TIME_WALK(arrowRuns, at, PLACE_TIME);
#endif
  if (angle == TURN_RIGHT) {
    y = SCREEN_CENTER_Y;
    x = SCREEN_WIDTH;
  } else if (angle == TURN_DOWN) {
    y = SCREEN_HEIGHT;
    x = SCREEN_CENTER_X;
  } else if (angle == TURN_LEFT) {
    y = SCREEN_CENTER_Y;
    x = 0;
  } else if (angle == TURN_UP) {
    y = 0;
    x = SCREEN_CENTER_X;
  } else if (dx > 0) {
    s16 slope = Div(SIN(angle) * 256, COS(angle));
    y = ((slope * 15) >> 5) + SCREEN_CENTER_Y;
    TIME_DIV(SIN(angle) * 256, COS(angle));
    TIME_WALK(arrowRuns, at, PLACE_TIME);

    if (dy > 0) {
      if (y >= SCREEN_HEIGHT) {
        s32 across;
        y = SCREEN_HEIGHT;
        across = (256 - angle) & ONE_TURN;
        slope = Div(SIN(across) * 256, COS(across));
        TIME_DIV(SIN(across) * 256, COS(across));
        x = ((slope * 5) >> 4) + SCREEN_CENTER_X;
      } else {
        x = SCREEN_WIDTH;
      }
    } else {
      if (y < 0) {
        s32 across;
        y = 0;
        across = (256 - angle) & ONE_TURN;
        slope = Div(SIN(across) * 256, COS(across));
        TIME_DIV(SIN(across) * 256, COS(across));
        x = SCREEN_CENTER_X - ((slope * 5) >> 4);
      } else {
        x = SCREEN_WIDTH;
      }
    }
  } else {
    s16 slope = Div(SIN((angle - 512) & ONE_TURN) * 256, COS((angle - 512) & ONE_TURN));
    y = SCREEN_CENTER_Y - ((slope * 15) >> 5);
    TIME_DIV(SIN((angle - 512) & ONE_TURN) * 256, COS((angle - 512) & ONE_TURN));
    TIME_WALK(arrowRuns, at, PLACE_TIME);

    if (dy > 0) {
      if (y >= SCREEN_HEIGHT) {
        s32 across;
        y = SCREEN_HEIGHT;
        across = (768 - angle) & ONE_TURN;
        slope = Div(SIN(across) * 256, COS(across));
        TIME_DIV(SIN(across) * 256, COS(across));
        x = ((slope * 5) >> 4) + SCREEN_CENTER_X;
      } else {
        x = 0;
      }
    } else {
      if (y < 0) {
        s32 across;
        y = 0;
        across = (768 - angle) & ONE_TURN;
        slope = Div(SIN(across) * 256, COS(across));
        TIME_DIV(SIN(across) * 256, COS(across));
        x = SCREEN_CENTER_X - ((slope * 5) >> 4);
      } else {
        x = 0;
      }
    }
  }

  transform->x = x;
  transform->y = y;
  s->frameFlags &= ~SPRITE_FLAG_MATRIX;
  s->frameFlags |= gUnknown_0300504C++;
  TIME_WALK_TO(0x08015BBE, arrowRuns, at, 0);
  TIME_WALK(arrowRuns, at, 0);
  UpdateSpriteAnimation(s);
  TIME_WALK(arrowRuns, at, 0);
  TransformSprite(s, transform);
  TIME_WALK(arrowRuns, at, 0);
  DisplaySprite(s);
  TIME_WALK(arrowRuns, at, 0);
}

/** TaskDestructor_OpponentPositionIndicator, 0x08015C0C: nothing, as an arrow's tiles have a place of their own. */
void TaskDestructor_OpponentPositionIndicator(struct Task *t) {
}
