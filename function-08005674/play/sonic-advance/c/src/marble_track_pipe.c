// The marble track's drop pipes: a point that catches a character who comes within 12 pixels of it and lets them
// fall straight down, pulled to its middle in Secret Base and Chao Hunt B, until they've fallen as far or as long as
// its entity says, or a later pipe of the same run takes them. Pipes of a run carry a number each, and a character
// caught by one is let go of by the earlier ones.
#include "core.h"
#include "stage_init.h"
#include "stage_objects.h"
#include "task.h"
#include "marble_track_pipe.h"

// how much faster a character falls each frame, in 256ths of a pixel, and how fast they're pulled to its middle
#define PIPE_GRAVITY 42
#define PIPE_PULL 0x80
// how far from the pipe, in pixels, it catches a character
#define PIPE_REACH 12
// the zone whose pipes pull to their middle, by its number counted from 0, and the Chao Hunt course whose pipes do too
#define ZONE_SECRET_BASE 1
#define LEVEL_CHAO_HUNT_B 15
// the number a character carries when no pipe has them
#define PIPE_NONE 0x7F
#define SE_SPRING 170
#define MOVESTATE_4 0x4
#define MOVESTATE_DEAD 0x80
#define MOVESTATE_IA_OVERRIDE 0x400000
// a character a pipe carries, which nothing else can then take
#define ITEM_EFFECT_TELEPORT 0x80

/** The pipe's task: its entity, a sprite it never shows, how far each character has fallen and for how many frames,
 *  the most frames and pixels it carries them, which characters it has, each a bit, and its number in its run. */
struct MarbleTrackPipe {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct Sprite s;
  /* 0x3C */ s32 unk3C[2];
  /* 0x44 */ u16 unk44[2];
  /* 0x48 */ u16 unk48;
  /* 0x4A */ s16 unk4A;
  /* 0x4C */ u8 unk4C;
  /* 0x4D */ u8 unk4D;
};

// whether the pipe has a character, each a bit of its number
#define GET_BIT(x, n) (((x) >> (n)) & 1)
#define SET_BIT(x, n) ((x) |= (1 << (n)))
#define CLEAR_BIT(x, n) ((x) &= ~(1 << (n)))

void PlayerSetHeight(struct StagePlayer *p, s32 height);

/** The character as wide and as high from its middle as said. It's a loop that runs once, as the original's was,
 *  which the console's compiler needs to make the same code after it. */
#define SET_HEIGHT(p, width, height) \
  do {                               \
    PlayerSetHeight((p), (height));  \
    (p)->unkE = (width);             \
    (p)->unkF = (height);            \
  } while (0)

/** CreateEntity_MarbleTrack_Pipe, 0x08082588: the pipe's task for its entity on the map, run after the tasks before
 *  it by its number in its run, with nobody in it: from its entity, how far down it carries a character, its number
 *  in its run, and three times its third number as the frames it carries them. */
void CreateEntity_MarbleTrack_Pipe(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t = TaskCreate(CODE(Task_MarbleTrack_Unk), sizeof(struct MarbleTrackPipe), 0x2000 + (s8)me->d[1], 0,
                              NULL);
  struct MarbleTrackPipe *pipe = TASK_DATA(t);

  pipe->base.regionX = regionX;
  pipe->base.regionY = regionY;
  pipe->base.me = me;
  pipe->base.meX = me->x;
  pipe->base.id = id;

  pipe->unk48 = me->d[2] * 3;
  pipe->unk4C = 0;
  pipe->unk44[0] = 0;
  pipe->unk3C[0] = 0;
  pipe->unk44[1] = 0;
  pipe->unk3C[1] = 0;
  pipe->unk4A = (s8)me->d[0] * 8;
  pipe->unk4D = me->d[1];

  SET_MAP_ENTITY_INITIALIZED(me);
}

/** Task_MarbleTrack_Unk, 0x08082650: the pipe carrying each character alive in it, falling ever faster, pulled to its
 *  middle a half pixel a frame in Secret Base and Chao Hunt B, until a later pipe has them or the frames or the fall
 *  it allows are over, when it lets them go if no other pipe has them since. It catches a character an earlier pipe
 *  of its run carries, or anyone when its number is 0, who comes within 12 pixels of it, and holds them still, with a
 *  spring's sound. A character who dies is let go of. It goes once it's off the screen with nobody in it. */
void Task_MarbleTrack_Unk(void) {
  s16 worldX, worldY;
  s16 screenY, screenX;
  struct MarbleTrackPipe *pipe = TASK_DATA(gCurTask);
  struct MapEntity *me = pipe->base.me;
  s32 i;

  worldX = TO_WORLD_POS(pipe->base.meX, pipe->base.regionX);
  worldY = TO_WORLD_POS(me->y, pipe->base.regionY);

  screenX = worldX - gStageCamera.x;
  screenY = worldY - gStageCamera.y;

  i = 0;
  do {
    if (!(PLAYER_AT(i).moveState & MOVESTATE_DEAD)) {
      if (GET_BIT(pipe->unk4C, i)) {
        PLAYER_AT(i).speedAirY += PIPE_GRAVITY;

        PLAYER_AT(i).y += PLAYER_AT(i).speedAirY;
        pipe->unk3C[i] += PLAYER_AT(i).speedAirY;

        if ((gCurrentLevel >> 1 == ZONE_SECRET_BASE) || (gCurrentLevel == LEVEL_CHAO_HUNT_B)) {
          if (PLAYER_AT(i).x < (worldX << 8)) {
            PLAYER_AT(i).x += PIPE_PULL;

            if (PLAYER_AT(i).x > (worldX << 8)) {
              PLAYER_AT(i).x = worldX << 8;
            }
          } else {
            PLAYER_AT(i).x -= PIPE_PULL;

            if (PLAYER_AT(i).x < (worldX << 8)) {
              PLAYER_AT(i).x = worldX << 8;
            }
          }
        }

        if (((s8)PLAYER_AT(i).unk6D[0] > pipe->unk4D)
            || ((++pipe->unk44[i] >= pipe->unk48) || ((pipe->unk3C[i] >> 8) > pipe->unk4A))) {
          if ((s8)PLAYER_AT(i).unk6D[0] == pipe->unk4D) {
            PLAYER_AT(i).unk6D[0] = PIPE_NONE;
            PLAYER_AT(i).moveState &= ~MOVESTATE_IA_OVERRIDE;
            PLAYER_AT(i).itemEffect &= ~ITEM_EFFECT_TELEPORT;
          }
          CLEAR_BIT(pipe->unk4C, i);
        } else {
          PLAYER_AT(i).moveState |= MOVESTATE_IA_OVERRIDE;

          PLAYER_AT(i).speedAirX = 0;
          PLAYER_AT(i).speedGroundX = 0;
          SET_HEIGHT(&PLAYER_AT(i), 6, 14);
          SET_BIT(pipe->unk4C, i);
        }
      } else {
        if (((PLAYER_AT(i).moveState & MOVESTATE_IA_OVERRIDE) && ((s8)PLAYER_AT(i).unk6D[0] < pipe->unk4D))
            || !pipe->unk4D) {
          if ((worldX - PIPE_REACH <= (PLAYER_AT(i).x >> 8)) && (worldX + PIPE_REACH >= (PLAYER_AT(i).x >> 8))
              && (worldY - PIPE_REACH <= (PLAYER_AT(i).y >> 8)) && (worldY + PIPE_REACH >= (PLAYER_AT(i).y >> 8))) {
            pipe->unk44[i] = 0;
            pipe->unk3C[i] = 0;
            PLAYER_AT(i).moveState |= MOVESTATE_4;
            PLAYER_AT(i).moveState |= MOVESTATE_IA_OVERRIDE;

            PLAYER_AT(i).speedAirY = 0;
            PLAYER_AT(i).speedAirX = 0;
            PLAYER_AT(i).speedGroundX = 0;
            SET_HEIGHT(&PLAYER_AT(i), 6, 14);

            m4aSongNumStart(SE_SPRING);

            SET_BIT(pipe->unk4C, i);

            PLAYER_AT(i).unk6D[0] = pipe->unk4D;
            PLAYER_AT(i).itemEffect |= ITEM_EFFECT_TELEPORT;
          }
        }
      }
    } else {
      if (GET_BIT(pipe->unk4C, i)) {
        CLEAR_BIT(pipe->unk4C, i);
        PLAYER_AT(i).moveState &= ~MOVESTATE_IA_OVERRIDE;
      }
    }
  } while (++i < (s8)gUnknown_03005088);

  if (!(pipe->unk4C & 0x3)) {
    if (IS_OUT_OF_CAM_RANGE(screenX, screenY)) {
      s32 i = 0;
      do {
        if ((s8)PLAYER_AT(i).unk6D[0] == pipe->unk4D) {
          if (GET_BIT(pipe->unk4C, i)) {
            PLAYER_AT(i).moveState &= ~MOVESTATE_IA_OVERRIDE;
          }
        }
      } while (++i < (s8)gUnknown_03005088);

      SET_MAP_ENTITY_NOT_INITIALIZED(me, pipe->base.meX);
      TaskDestroy(gCurTask);
      return;
    }
  }
}
