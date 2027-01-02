// Secret Base's tracks: a stretch that carries the characters along it, each with its own state.
#include "core.h"
#include "stage_objects.h"
#include "task.h"
#include "time_calls.h"
#include "time_track.h"
#include "time.h"

/** The track's task: its entity, its sprite, and for the player and the partner each, how long they wait, whether
 *  they ride it, and where they are on it. */
struct Track {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct Sprite s;
  /* 0x3C */ u8 wait[2];
  /* 0x3E */ u8 kind;
  /* 0x3F */ u8 riding[2];
  /* 0x44 */ s32 unk44[2];
  /* 0x4C */ s32 unk4C[2];
  /* 0x54 */ s32 offsetX;
  /* 0x58 */ s32 offsetY;
  /* 0x5C */ s32 unk5C[2];
  /* 0x64 */ s32 unk64[2];
  /* 0x6C */ u8 unk6C;
};

// the sound of a character taken by a track
#define SE_TRACK 202
#define MOVESTATE_FACING_LEFT 0x1
#define MOVESTATE_IN_AIR 0x2
#define MOVESTATE_4 0x4
#define MOVESTATE_DEAD 0x80
#define MOVESTATE_100000 0x100000
#define MOVESTATE_IA_OVERRIDE 0x400000
// the character held by an object, which nothing else can then take
#define ITEM_EFFECT_HELD 0x80
#define CHARSTATE_SPINATTACK 5
// the player or the partner, picked field by field as the original does, never through a pointer
#ifdef MATCHING
#define RIDER(i) ((i) != 0 ? gStagePartner : gStagePlayer)
#else
#define RIDER(i) (*((i) != 0 ? &gStagePartner : &gStagePlayer))
#endif
// whether the track has a character, each a bit of its last number
#define TRACK_HAS(track, i) (((track)->unk6C >> (i)) & 1)

s32 Div(s32 num, s32 denom);
void Player_TransitionCancelFlyingAndBoost(struct StagePlayer *p);
void PlayerSetHeight(struct StagePlayer *p, s32 height);

/** The character curled up, 6 pixels wide and 14 high from its middle. */
#define TRACK_CURL_UP(p)       \
  {                            \
    PlayerSetHeight((p), 14);  \
    (p)->unkE = 6;             \
    (p)->unkF = 14;            \
  }

void Task_Track(void);

/** CreateEntity_Track, 0x08093F3C: the track's task for its entity, run in the order its fourth number gives, of the
 *  kind its third says, with nobody on it, its start as far from its entity as its first two numbers say, in tiles,
 *  and each character's wait the fourth. */
void CreateEntity_Track(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t = TaskCreate(CODE(Task_Track), sizeof(struct Track), me->d[3] | 0x2000, 0, NULL);
  struct Track *track = TASK_DATA(t);

  TIME(0x08093F3C, 0x08093F7A, 0x08001589u, EW);

  track->base.regionX = regionX;
  track->base.regionY = regionY;
  track->base.me = me;
  track->base.meX = me->x;
  track->base.id = id;

  track->kind = me->d[2];
  track->riding[0] = 0;
  track->unk44[0] = 0;
  track->unk4C[0] = 0;
  track->unk5C[0] = 0;
  track->unk64[0] = 0;
  track->riding[1] = 0;
  track->unk44[1] = 0;
  track->unk4C[1] = 0;
  track->unk5C[1] = 0;
  track->unk64[1] = 0;

  track->offsetX = (s8)me->d[0] * 8;
  track->offsetY = (s8)me->d[1] * 8;

  track->unk6C = 0;
  track->wait[0] = me->d[3];
  track->wait[1] = me->d[3];

  SET_MAP_ENTITY_INITIALIZED(me);
  TIME(0x08093F7C, 0x08093FFC, BACK, IW, IW, IW, IW, EW, IW, IW, EW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, EW, IW,
       EW, IW, IW, EW, IW, EW, IW, EW);
}

/** Task_Track, 0x08094010: the track carrying each character on it. A character within 10 pixels of its entity, and
 *  not on a later track already, is taken curled up; then each frame puts them one step further along its way, of as
 *  many steps as its kind says, and lets them go in the air at its end. It goes once it's off the screen with nobody
 *  on it. */
void Task_Track(void) {
  s16 worldX, worldY;
  s16 screenX, screenY;
  struct Track *track = TASK_DATA(gCurTask);
  struct MapEntity *me = track->base.me;
  s32 i;

  worldX = TO_WORLD_POS(track->base.meX, track->base.regionX);
  worldY = TO_WORLD_POS(me->y, track->base.regionY);
  screenX = worldX - gStageCamera.x;
  screenY = worldY - gStageCamera.y;

  i = 0;
  TIME_WALK_FROM(at, 0x08094010);
  do {
#ifndef MATCHING
    s32 riderX = RIDER(i).x >> 8, riderY = RIDER(i).y >> 8;
    u32 choices = TIME_IF(TRACK_RIDE_HAS, TRACK_HAS(track, i)) | TIME_IF(TIME_FIRST, i == 0)
        | TIME_IF(TRACK_RIDE_ALIVE, !(RIDER(i).moveState & MOVESTATE_DEAD))
        | TIME_IF(TRACK_RIDE_RIDES, (s8)RIDER(i).unk6D[0] == track->wait[i])
        | TIME_IF(TRACK_RIDE_EARLY, (s8)RIDER(i).unk6D[0] < track->wait[i])
        | TIME_IF(TRACK_RIDE_ANY_TIME, track->wait[i] == 0) | TIME_IF(TRACK_RIDE_PAST_LEFT, worldX - 10 <= riderX)
        | TIME_IF(TRACK_RIDE_BEFORE_RIGHT, worldX + 10 >= riderX) | TIME_IF(TRACK_RIDE_PAST_TOP, worldY - 10 <= riderY)
        | TIME_IF(TRACK_RIDE_BEFORE_FOOT, worldY + 10 >= riderY);
#endif

    TIME_WALK(trackRideRuns, at, choices, (u32)track->offsetX);
    if (TRACK_HAS(track, i)) {
      if (!(RIDER(i).moveState & MOVESTATE_DEAD)) {
        if ((s8)RIDER(i).unk6D[0] == track->wait[i]) {
          s32 stepX, stepY;
          stepX = Div(track->riding[i] * track->offsetX, track->kind);
          TIME_DIV(track->riding[i] * track->offsetX, track->kind);
          TIME_WALK(trackRideRuns, at, choices, (u32)track->offsetY);
          stepY = Div(track->riding[i] * track->offsetY, track->kind);

          TIME_DIV(track->riding[i] * track->offsetY, track->kind);
          RIDER(i).x = (track->unk44[i] + stepX) << 8;
          RIDER(i).y = (track->unk4C[i] + stepY) << 8;
          RIDER(i).speedAirY = RIDER(i).y - track->unk64[i];
          RIDER(i).speedGroundX = RIDER(i).x - track->unk5C[i];
          RIDER(i).speedAirX = RIDER(i).speedGroundX;
          track->riding[i]++;
          TIME_WALK(trackRideRuns, at,
                    choices | TIME_IF(TRACK_RIDE_ACROSS_THERE, (RIDER(i).x >> 8) == track->unk44[i] + track->offsetX)
                        | TIME_IF(TRACK_RIDE_DOWN_THERE, (RIDER(i).y >> 8) == track->unk4C[i] + track->offsetY));

          if (((RIDER(i).x >> 8) == track->unk44[i] + track->offsetX)
              && ((RIDER(i).y >> 8) == track->unk4C[i] + track->offsetY)) {
            if ((s8)RIDER(i).unk6D[0] == track->wait[i]) {
              RIDER(i).moveState &= ~MOVESTATE_IA_OVERRIDE;
              RIDER(i).moveState |= MOVESTATE_IN_AIR;
              RIDER(i).itemEffect &= ~ITEM_EFFECT_HELD;
            }

            track->unk6C &= ~(1 << i);
          } else {
            Player_TransitionCancelFlyingAndBoost(&RIDER(i));
            RIDER(i).moveState &= ~MOVESTATE_FACING_LEFT;
            RIDER(i).moveState |= MOVESTATE_IA_OVERRIDE;
            RIDER(i).unk40 = CHARSTATE_SPINATTACK;

            TIME_WALK(trackRideRuns, at, choices);
            TRACK_CURL_UP(&RIDER(i));

            track->unk6C |= 1 << i;
          }

          track->unk5C[i] = RIDER(i).x;
          track->unk64[i] = RIDER(i).y;
        } else {
          track->unk6C &= ~(1 << i);
        }
      } else {
        RIDER(i).moveState &= ~MOVESTATE_100000;
        RIDER(i).moveState &= ~MOVESTATE_IA_OVERRIDE;

        track->unk6C &= ~(1 << i);
      }
    } else {
      if (!(RIDER(i).moveState & MOVESTATE_DEAD)) {
        if ((s8)RIDER(i).unk6D[0] < track->wait[i] || track->wait[i] == 0) {
          if ((worldX - 10 <= (RIDER(i).x >> 8)) && (worldX + 10 >= (RIDER(i).x >> 8))
              && (worldY - 10 <= (RIDER(i).y >> 8)) && (worldY + 10 >= (RIDER(i).y >> 8))) {
            track->riding[i] = 0;
            Player_TransitionCancelFlyingAndBoost(&RIDER(i));
            RIDER(i).moveState |= MOVESTATE_4;
            RIDER(i).moveState |= MOVESTATE_IA_OVERRIDE;
            RIDER(i).x = worldX << 8;
            RIDER(i).y = worldY << 8;

            track->unk44[i] = worldX;
            track->unk4C[i] = worldY;

            RIDER(i).speedAirY = 0;
            RIDER(i).speedAirX = 0;
            RIDER(i).speedGroundX = 0;
            RIDER(i).unk40 = CHARSTATE_SPINATTACK;

            TIME_WALK(trackRideRuns, at, choices);
            TRACK_CURL_UP(&RIDER(i));

            TIME_WALK(trackRideRuns, at, choices);
            do {
              m4aSongNumStart(SE_TRACK);
            } while (0);

            track->unk6C |= 1 << i;

            RIDER(i).unk6D[0] = track->wait[i];
            RIDER(i).itemEffect |= ITEM_EFFECT_HELD;
          }
        }
      } else {
        RIDER(i).moveState &= ~MOVESTATE_100000;
      }
    }
    TIME_WALK_TO(0x08094648, trackRideRuns, at, choices);
    TIME_WALK(trackRideRuns, at,
              TIME_IF(TIME_MORE, i + 1 < (s8)gUnknown_03005088) | TIME_IF(TRACK_RIDE_HELD, track->unk6C & 0x3)
                  | TIME_PLACE(worldX, worldY, screenX, screenY));
  } while (++i < (s8)gUnknown_03005088);

  if (!(track->unk6C & 0x3)) {
    if (IS_OUT_OF_CAM_RANGE(screenX, screenY)) {
      SET_MAP_ENTITY_NOT_INITIALIZED(me, track->base.meX);
      TaskDestroy(gCurTask);
      TIME_WALK(trackRideRuns, at, 0);
      return;
    }
  }
}
