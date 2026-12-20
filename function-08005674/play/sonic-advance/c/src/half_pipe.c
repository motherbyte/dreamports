// The half pipes: a stretch of ground at one end of a curve that holds a character running across it fast enough,
// so that past it they ride up the curve as high as their speed takes them, until they slow down or jump. The start
// of a pipe holds a character running right, and its end one running left.
#include "core.h"
#include "bouncers.h"
#include "stage_objects.h"
#include "task.h"

extern const s16 gSineTable[];

/** A pipe's task: its entity, where it is in the stage, the stretch that holds a character, in pixels, where the
 *  held character's feet were, in 256ths of a pixel, and its entity's `x` to put back. */
struct HalfPipe {
  /* 0x00 */ struct MapEntity *me;
  /* 0x04 */ s32 worldX;
  /* 0x08 */ s32 worldY;
  /* 0x0C */ s32 left;
  /* 0x10 */ s32 right;
  /* 0x14 */ s32 top;
  /* 0x18 */ s32 bottom;
  /* 0x1C */ s32 groundY;
  /* 0x20 */ u8 unk20;   // set to 0, and never read
  /* 0x21 */ u8 meX;
};

#define MOVESTATE_IN_AIR 0x2
#define MOVESTATE_4 0x4
#define MOVESTATE_DEAD 0x80
// the character is held to a half pipe
#define MOVESTATE_IN_PIPE 0x8000
// how a character looks running, and riding up a pipe, higher and higher
#define CHARSTATE_WALK 4
#define CHARSTATE_PIPE_LOW 24
#define CHARSTATE_PIPE_MIDDLE 25
#define CHARSTATE_PIPE_HIGH 26
// how high up the pipe a character has to be for each look, in 256ths of a pixel
#define PIPE_LOW (8 << 8)
#define PIPE_MIDDLE (24 << 8)
#define PIPE_HIGH (48 << 8)
// the jump button, as the player has set it
#define BUTTON_JUMP gUnknown_030060E0[0]
// how fast a character has to run across a pipe for it to hold them, in 256ths of a pixel a frame
#define PIPE_SPEED 0x240
// how far past the stretch the curve goes, in pixels
#define PIPE_CURVE 672
// how far a held character can move up or down in a frame, in 256ths of a pixel
#define PIPE_MOST_STEP (6 << 8)
// how far a pipe can be from the camera before it goes, in pixels: further on the side its curve is
#define PIPE_REACH 128
#define PIPE_CURVE_REACH 800

/** A number without its sign. */
#define ABS(n) ((n) < 0 ? -(n) : (n))
/** A character running slower than a pipe's speed, either way. */
#define TOO_SLOW(speed) ((speed) >= 0 && (speed) < 2 * PIPE_SPEED - 1)
/** A character that looks like it's riding up a pipe. */
#define LOOKS_IN_PIPE(charState) \
  ((charState) == CHARSTATE_PIPE_LOW || (charState) == CHARSTATE_PIPE_MIDDLE || (charState) == CHARSTATE_PIPE_HIGH)

/** Task_HalfPipeStart, 0x0804D144: each character in the stretch, on the ground and running right fast enough, held
 *  to the pipe; one held and past it to the right ridden up its curve, or let go once slower or jumping. Off the
 *  screen it goes, letting go of the character. */
void Task_HalfPipeStart(void) {
  struct HalfPipe *pipe = TASK_DATA(gCurTask);
  s32 i = 0;

  do {
    struct StagePlayer *p = PLAYER(i);
    s32 x = p->x >> 8;
    s32 y = p->y >> 8;

    if (pipe->worldX > gStageCamera.x + (240 + PIPE_REACH) || pipe->worldX < gStageCamera.x - PIPE_CURVE_REACH
        || pipe->worldY > gStageCamera.y + (160 + PIPE_REACH) || pipe->worldY < gStageCamera.y - PIPE_REACH) {
      p->moveState &= ~MOVESTATE_IN_PIPE;

      SET_MAP_ENTITY_NOT_INITIALIZED(pipe->me, pipe->meX);
      TaskDestroy(gCurTask);
      return;
    }

    if (pipe->left <= x && x < pipe->right && pipe->top <= y && y < pipe->bottom) {
      if (p->speedAirX > +PIPE_SPEED) {
        if (!(p->moveState & MOVESTATE_IN_AIR) && (s8)p->unk3E == 0) {
          p->moveState |= MOVESTATE_IN_PIPE;
          pipe->groundY = p->y + (p->unkF << 8);
        } else {
          p->moveState &= ~MOVESTATE_IN_PIPE;
        }
      } else {
        p->moveState &= ~MOVESTATE_IN_PIPE;
      }
    } else if ((p->moveState & MOVESTATE_IN_PIPE) && pipe->right <= x) {
      s16 speed;

      if (p->moveState & MOVESTATE_DEAD) {
        return;
      }

      speed = p->speedAirX + PIPE_SPEED - 1;
      if (TOO_SLOW(speed) || (p->unk3A & BUTTON_JUMP)) {
        p->moveState &= ~MOVESTATE_IN_PIPE;

        if (LOOKS_IN_PIPE(p->unk40)) {
          p->unk40 = CHARSTATE_WALK;
        }
      } else if (p->speedAirX >= +PIPE_SPEED) {
        sub_804D4A0(x - pipe->right, pipe->groundY, p);
      }
    }
  } while (++i < (s8)gUnknown_03005088);
}

/** Task_HalfPipeEnd, 0x0804D2D4: the start's task the other way round, for a character running left, with the
 *  curve to the left of the stretch. */
void Task_HalfPipeEnd(void) {
  struct HalfPipe *pipe = TASK_DATA(gCurTask);
  s32 i = 0;

  do {
    struct StagePlayer *p = PLAYER(i);
    s32 x = p->x >> 8;
    s32 y = p->y >> 8;

    if (pipe->worldX > gStageCamera.x + (240 + PIPE_CURVE_REACH) || pipe->worldX < gStageCamera.x - PIPE_REACH
        || pipe->worldY > gStageCamera.y + (160 + PIPE_REACH) || pipe->worldY < gStageCamera.y - PIPE_REACH) {
      p->moveState &= ~MOVESTATE_IN_PIPE;

      SET_MAP_ENTITY_NOT_INITIALIZED(pipe->me, pipe->meX);
      TaskDestroy(gCurTask);
      return;
    }

    if (pipe->left <= x && x < pipe->right && pipe->top <= y && y < pipe->bottom) {
      if (p->speedAirX < -PIPE_SPEED) {
        if (!(p->moveState & MOVESTATE_IN_AIR) && (s8)p->unk3E == 0) {
          p->moveState |= MOVESTATE_IN_PIPE;
          pipe->groundY = p->y + (p->unkF << 8);
        } else {
          p->moveState &= ~MOVESTATE_IN_PIPE;
        }
      } else {
        p->moveState &= ~MOVESTATE_IN_PIPE;
      }
    } else if ((p->moveState & MOVESTATE_IN_PIPE) && x < pipe->left) {
      s16 speed;

      if (p->moveState & MOVESTATE_DEAD) {
        return;
      }

      speed = p->speedAirX + PIPE_SPEED - 1;
      if (TOO_SLOW(speed) || (p->unk3A & BUTTON_JUMP)) {
        p->moveState &= ~MOVESTATE_IN_PIPE;

        if (LOOKS_IN_PIPE(p->unk40)) {
          p->unk40 = CHARSTATE_WALK;
        }
      } else if (p->speedAirX <= -PIPE_SPEED) {
        sub_804D4A0(x - pipe->left + PIPE_CURVE, pipe->groundY, p);
      }
    }
  } while (++i < (s8)gUnknown_03005088);
}

/** sub_804D4A0, 0x0804D46C: the held character `x` pixels along the curve, raised up it by as much as their speed
 *  takes them, on the ground, and looking higher as they go, moved there at most 6 pixels a frame. The curve rises
 *  and falls once, as a turn of the sine's table; a character beyond it stays at the height they went in at. */
void sub_804D4A0(s32 x, s32 groundY, struct StagePlayer *p) {
  struct HalfPipe *pipe = TASK_DATA(gCurTask);
  s32 height = 0;
  s32 quarterTurn;
  s32 cosine;
  s32 curve;
  s32 step;
  s32 y;

  if (x >= 0 && x < PIPE_CURVE) {
    s16 speed = (ABS(p->speedAirX) - PIPE_SPEED) >> 2;
    u16 reach;
    s32 along;
    u16 angle;

    if (speed >= 0) {
      if (speed > 0x100) {
        speed = 0x100;
      }
      reach = speed;
    } else {
      reach = 0;
    }

    // how high the character's speed takes them, as a part of the curve's whole height in 256ths
    height = gSineTable[reach] >> 6;

    // a quarter of the sine's table, its turn being 1024, which turns a sine into a cosine
    quarterTurn = 0x100;
    if (height > quarterTurn) {
      height = quarterTurn;
    }

    if (x < PIPE_CURVE / 2) {
      along = x << 15;
    } else {
      along = (x - PIPE_CURVE) << 15;
    }

    angle = along / (PIPE_CURVE / 2);
    angle >>= 6;

    // up to 96 pixels at the curve's middle
    cosine = -gSineTable[angle + quarterTurn];
    curve = (cosine * 3 >> 2) + (48 << 8);
    curve *= height;
    curve >>= 8;
    height = curve;
  }

  if (!(p->moveState & MOVESTATE_4) && (s8)p->unk3E == 0) {
    if ((s8)p->unk40 == CHARSTATE_WALK || LOOKS_IN_PIPE(p->unk40)) {
      if (height < PIPE_LOW) {
        p->unk40 = CHARSTATE_WALK;
      } else if (height < PIPE_MIDDLE) {
        p->unk40 = CHARSTATE_PIPE_LOW;
      } else if (height < PIPE_HIGH) {
        p->unk40 = CHARSTATE_PIPE_MIDDLE;
      } else {
        p->unk40 = CHARSTATE_PIPE_HIGH;
      }
    }
  }

  p->moveState &= ~MOVESTATE_IN_AIR;
  p->speedAirY = 0;

  step = pipe->groundY;
  step -= height;
  step -= p->unkF << 8;
  step -= p->y;

  y = p->y;
  if (step >= -PIPE_MOST_STEP) {
    if (step > PIPE_MOST_STEP) {
      step = PIPE_MOST_STEP;
    }
  } else {
    step = -PIPE_MOST_STEP;
  }

  p->y = y + step;
}

/** The pipe's task for its entity, running `task`, its stretch where the entity's numbers say. */
#define CREATE_HALF_PIPE(task)                                                                \
  {                                                                                           \
    struct Task *t = TaskCreate(CODE(task), sizeof(struct HalfPipe), 0x2000, 0, NULL);        \
    struct HalfPipe *pipe = TASK_DATA(t);                                                     \
    s32 worldX, worldY;                                                                       \
                                                                                              \
    pipe->me = me;                                                                            \
    pipe->meX = me->x;                                                                        \
    pipe->unk20 = 0;                                                                          \
                                                                                              \
    worldX = regionX * 256 + me->x * 8;                                                       \
    worldY = regionY * 256 + me->y * 8;                                                       \
                                                                                              \
    pipe->worldX = worldX;                                                                    \
    pipe->worldY = worldY;                                                                    \
                                                                                              \
    pipe->left = worldX + (s8)me->d[0] * 8;                                                   \
    pipe->top = worldY + (s8)me->d[1] * 8;                                                    \
    pipe->right = pipe->left + me->d[2] * 8;                                                  \
    pipe->bottom = pipe->top + me->d[3] * 8;                                                  \
                                                                                              \
    SET_MAP_ENTITY_INITIALIZED_SIMPLE(me);                                                    \
  }

/** CreateEntity_HalfPipeStart, 0x0804D5CC: the start's task for its entity. */
void CreateEntity_HalfPipeStart(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  CREATE_HALF_PIPE(Task_HalfPipeStart);
}

/** CreateEntity_HalfPipeEnd, 0x0804D664: the end's task for its entity. */
void CreateEntity_HalfPipeEnd(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  CREATE_HALF_PIPE(Task_HalfPipeEnd);
}
