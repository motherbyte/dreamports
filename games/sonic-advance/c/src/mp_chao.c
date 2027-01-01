// The Chao of the Chao Hunt: each waits at one of its course's eight places until a player touches it, and then
// follows them.
#include "core.h"
#include "task.h"
#include "malloc.h"
#include "stage_init.h"
#include "multiplayer.h"
#include "time_calls.h"
#include "time_mp_chao.h"
#include "time.h"

// the picture of a Chao sitting, and the tiles it takes
#define ANIM_CHAO_SITTING 704
#define TILES_CHAO_SITTING 16
// facing the screen half turned, turning around, thrown up, and flying
#define ANIM_CHAO_FACE_DIAGONAL_R 702
#define ANIM_CHAO_TURN 703
#define ANIM_CHAO_SHOCKED 698
#define ANIM_CHAO_FLY 699
// the sound of a Chao caught
#define SE_CHAO_CAUGHT 163
// a Chao with nobody
#define NOBODY 0xFF
// a sprite facing the other way, and upside down
#define SPRITE_FLIP_X 0x400
#define SPRITE_FLIP_Y 0x800
// the first course of the Chao Hunt, and its last, where the last three places are on a ceiling
#define LEVEL_CHAO_HUNT_A 14
#define LEVEL_CHAO_HUNT_D 17
#define SPAWN_PLACES 8
#define FIRST_PLACE_ON_CEILING 5

#define ABS(value) ((value) >= 0 ? (value) : -(value))
// the sine table, a quarter of a turn further on for the cosine
#define SIN(angle) (gSineTable[(angle)])
#define COS(angle) (gSineTable[(angle) + 0x100])

/** A Chao's task: its sprite, where it is and how fast it goes, how far the player it follows is and which way, its
 *  number, and the player it follows now and the one it followed the frame before. */
struct Chao {
  /* 0x00 */ struct Sprite s;
  /* 0x30 */ s32 qWorldX;
  /* 0x34 */ s32 qWorldY;
  /* 0x38 */ s16 qDistanceToPlayer;
  /* 0x3A */ s16 qSpeedX;
  /* 0x3C */ s16 qSpeedY;
  /* 0x3E */ u16 angle;
  /* 0x40 */ u8 id;
  /* 0x41 */ u8 player;
  /* 0x42 */ u8 playerBefore;
  /* 0x43 */ u8 filler43;
};

// the places a Chao can appear in, for each course
extern const u16 gUnknown_080B8570[][SPAWN_PLACES][2];
extern const s16 gSineTable[];
extern const u16 gPlayerCharacterIdleAnims[];

s32 sa2__sub_801F100(s32 y, s32 x, s32 layer, s32 step, s32 (*func)(s32, s32, s32));
s32 sa2__sub_801EC3C(s32 y, s32 x, s32 layer);
s16 sa2__sub_8004418(s16 y, s16 x);
u16 Sqrt(u32 n);

struct Task *CreateMultiplayerChao(u8 place, u8 id);
void Task_802816C(void);
void Task_FirstChaoFollows(void);
void Task_SecondChaoFollows(void);
void Task_ThirdChaoFollows(void);
void ChaoLetGo(void);
void Task_ChaoFalls(void);
void Task_ChaoLands(void);
bool32 ChaoFlyTo(s16 playerX, s16 playerY);
void TaskDestructor_Chao(struct Task *t);

// two boxes that touch, each with the place it's measured from: either's near edge is inside the other
#define BOX_LEFT(x, box) ((x) + (box).left)
#define BOX_RIGHT(x, box) (BOX_LEFT(x, box) + ((box).right - (box).left))
#define BOX_TOP(y, box) ((y) + (box).top)
#define BOX_BOTTOM(y, box) (BOX_TOP(y, box) + ((box).bottom - (box).top))
#define BOXES_TOUCH(x0, y0, box0, x1, y1, box1)                                                          \
  (((BOX_LEFT(x0, box0) <= BOX_LEFT(x1, box1) && BOX_RIGHT(x0, box0) >= BOX_LEFT(x1, box1))              \
    || (BOX_LEFT(x0, box0) >= BOX_LEFT(x1, box1) && BOX_RIGHT(x1, box1) >= BOX_LEFT(x0, box0)))          \
   && ((BOX_TOP(y0, box0) <= BOX_TOP(y1, box1) && BOX_BOTTOM(y0, box0) >= BOX_TOP(y1, box1))             \
       || (BOX_TOP(y0, box0) >= BOX_TOP(y1, box1) && BOX_BOTTOM(y1, box1) >= BOX_TOP(y0, box0))))

/** CreateMultiplayerChao, 0x08028004: a Chao sitting at one of its course's places, standing on the ground or, in the
 *  last course's last places, upside down on the ceiling. */
struct Task *CreateMultiplayerChao(u8 place, u8 id) {
#ifndef MATCHING
  TIME(0x08028004, 0x0802802A, 0x08001589u);
#endif
  struct Task *t = TaskCreate(CODE(Task_802816C), sizeof(struct Chao), 0x2000, 0, CODE(TaskDestructor_Chao));
  struct Chao *chao = TASK_DATA(t);
  struct Sprite *s = &chao->s;
  s16 x, y;

  s->frameFlags = SPRITE_PRIORITY(2);

  x = gUnknown_080B8570[gCurrentLevel - LEVEL_CHAO_HUNT_A][place][0];
#ifndef MATCHING
  TIME(0x0802802C, 0x08028056, gCurrentLevel != LEVEL_CHAO_HUNT_D ? 0x08028089u : 0x08028059u, IW, IW, IW, ROM, IW);
  if (gCurrentLevel == LEVEL_CHAO_HUNT_D) TIME(0x08028058, 0x0802805A, place < FIRST_PLACE_ON_CEILING ? 0x08028089u :
                                               0x0802805Du);
  if (gCurrentLevel == LEVEL_CHAO_HUNT_D && place >= FIRST_PLACE_ON_CEILING) TIME(0x0802805C, 0x08028076, 0x080280A3u,
                                                                                  IW, IW, ROM);
  else TIME(0x08028088, 0x080280A0, 0x080280A3u, IW, ROM);
#endif
  if (gCurrentLevel == LEVEL_CHAO_HUNT_D && place >= FIRST_PLACE_ON_CEILING) {
    s->frameFlags |= SPRITE_FLIP_Y;
    s->frameFlags |= SPRITE_PRIORITY(2);
    y = gUnknown_080B8570[gCurrentLevel - LEVEL_CHAO_HUNT_A][place][1] + 16;
  } else {
    y = gUnknown_080B8570[gCurrentLevel - LEVEL_CHAO_HUNT_A][place][1] - 16;
  }

  chao->id = id;
  chao->player = NOBODY;
  chao->playerBefore = -1;
  chao->qWorldX = x << 8;
  chao->qWorldY = y << 8;
  chao->qDistanceToPlayer = 0;
  chao->angle = 0;

  s->x = (chao->qWorldX >> 8) - gStageCamera.x;
  s->y = (chao->qWorldY >> 8) - gStageCamera.y;
  TIME(0x080280A2, 0x080280EC, 0x08006B55u, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  s->graphics.dest = VramMalloc(TILES_CHAO_SITTING);
  s->oamFlags = SPRITE_OAM_ORDER(16 - id);
  s->graphics.size = 0;
  s->graphics.anim = ANIM_CHAO_SITTING;
  s->variant = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = -1;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;

  TIME(0x080280EE, 0x0802812E, BACK, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  return t;
}

// (for the console's time: what each choice came to, with `index` the player looked at and `here` what their box did)
#define CHAO_TIME(index, here)                                                                                       \
  (TIME_IF(CHAO_WAITS_FREE, chao->player == NOBODY) | TIME_IF(CHAO_WAITS_FIRST, chao->id == 0)                         \
   | TIME_IF(CHAO_WAITS_SECOND, chao->id == 1) | TIME_IF(CHAO_WAITS_ANYONE, gMultiplayerPlayerTasks[0] != NULL)        \
   | TIME_IF(CHAO_WAITS_LAST, (index) + 1 >= MAX_PLAYERS)                                                             \
   | TIME_IF(CHAO_WAITS_ANOTHER, (index) + 1 < MAX_PLAYERS && gMultiplayerPlayerTasks[(index) + 1] != NULL) | (here))

/** Task_802816C, 0x0802813C: a Chao sitting where it is. Given to a player by another console, it follows them;
 *  otherwise the first player who touches it, and isn't out of reach, gets it. */
void Task_802816C(void) {
  struct Chao *chao = TASK_DATA(gCurTask);
  struct Sprite *s = &chao->s;

  s->graphics.anim = ANIM_CHAO_SITTING;
  s->variant = 0;
  TIME_WALK_FROM(at, 0x0802813C);
  TIME_WALK(chaoWaitsRuns, at, 0);
  UpdateSpriteAnimation(s);
#ifndef MATCHING
  u32 taken = CHAO_TIME(0, 0);
#endif

  if (chao->player != NOBODY) {
    chao->playerBefore = chao->player;
    if (chao->id == 0) {
      gCurTask->main = CODE(Task_FirstChaoFollows);
    } else if (chao->id == 1) {
      gCurTask->main = CODE(Task_SecondChaoFollows);
    } else {
      gCurTask->main = CODE(Task_ThirdChaoFollows);
    }
  } else {
    u32 i;

    for (i = 0; i < MAX_PLAYERS; i++) {
      struct Task **tasks = gMultiplayerPlayerTasks;
      struct MpPlayer *mpp;

      if (tasks[i] == NULL) {
        break;
      }

      mpp = TASK_DATA(gMultiplayerPlayerTasks[i]);
      TIME_WALK(chaoWaitsRuns, at,
                CHAO_TIME(i, TIME_IF(CHAO_WAITS_IN_REACH, !(mpp->unk54 & 4))
                                 | TIME_ALONG(CHAO_WAITS_ACROSS, chao->qWorldX >> 8, s->hitboxes[0].left,
                                              s->hitboxes[0].right, mpp->x, mpp->s.hitboxes[0].left,
                                              mpp->s.hitboxes[0].right)
                                 | TIME_ALONG(CHAO_WAITS_DOWN, chao->qWorldY >> 8, s->hitboxes[0].top,
                                              s->hitboxes[0].bottom, mpp->y, mpp->s.hitboxes[0].top,
                                              mpp->s.hitboxes[0].bottom)));
      if (!(mpp->unk54 & 4)) {
#ifndef MATCHING
        // with the bugs fixed a player with no box out touches nothing, where the cartridge tests the box it had last
        // (chao.js)
        extern int sa_fixes_on(void);
        if (sa_fixes_on() && mpp->s.hitboxes[0].index == -1) continue;
#endif
        if (BOXES_TOUCH(chao->qWorldX >> 8, chao->qWorldY >> 8, s->hitboxes[0], mpp->x, mpp->y, mpp->s.hitboxes[0])) {
          mpp->unk5C |= 0x10000 << chao->id;
          chao->player = i;
          chao->playerBefore = i;

          if (chao->id == 0) {
            gCurTask->main = CODE(Task_FirstChaoFollows);
          } else if (chao->id == 1) {
            gCurTask->main = CODE(Task_SecondChaoFollows);
          } else {
            gCurTask->main = CODE(Task_ThirdChaoFollows);
          }

          m4aSongNumStart(SE_CHAO_CAUGHT);
          break;
        }
      }
    }
  }

  s->x = (chao->qWorldX >> 8) - gStageCamera.x;
  s->y = (chao->qWorldY >> 8) - gStageCamera.y;
  TIME_WALK_TO(0x08028324, chaoWaitsRuns, at, taken);
  TIME_WALK(chaoWaitsRuns, at, 0);
  DisplaySprite(s);
  TIME_WALK(chaoWaitsRuns, at, 0);
}

/** Task_FirstChaoFollows, 0x08028358: the first Chao following its player: 20 pixels behind them and 28 over their middle,
 *  bobbing, flying while it catches up. Given to another player it jumps off first. */
void Task_FirstChaoFollows(void) {
  s32 theta;
  struct MpPlayer *mpp;
  u16 worldX;
  u16 worldY;
  u32 angle;
  s32 sinVal;

  struct Chao *chao = TASK_DATA(gCurTask);
  struct Sprite *s;
  TIME_WALK_FROM(at, 0x08028354);

  if (chao->player != chao->playerBefore) {
    chao->playerBefore = chao->player;
    TIME_WALK(firstChaoRuns, at, 0);
    ChaoLetGo();
    TIME_WALK(firstChaoRuns, at, 0);
    return;
  }
  chao->playerBefore = chao->player;
  mpp = TASK_DATA(gMultiplayerPlayerTasks[chao->player]);
  s = &chao->s;
  angle = gUnknown_03005120 * 0x10;
  chao->angle = angle;
  if (mpp->s.frameFlags & SPRITE_FLIP_Y) {
#ifdef MATCHING
    register u32 r0 asm("r0");
    register u32 mask asm("r3");
#else
    u32 r0;
    u32 mask;
#endif
    s->frameFlags |= SPRITE_FLIP_Y;
    worldY = mpp->y + 28;
    theta = (angle + 0x200);
    mask = 0x3FF;

#ifdef MATCHING
    asm("mov %0, %1" : "=r"(r0) : "r"(mask));
#else
    r0 = mask;
#endif
    theta &= r0;
  } else {
    s->frameFlags &= ~SPRITE_FLIP_Y;
    worldY = mpp->y - 28;
    theta = angle & 0x3FF;
  }

  if (mpp->s.frameFlags & SPRITE_FLIP_X) {
    worldX = mpp->x - 20;
  } else {
    worldX = mpp->x + 20;
  }

  if ((s16)worldX == ((s32)chao->qWorldX >> 8)) {
    s32 charAnim = (mpp->s.graphics.anim - (s16)gPlayerCharacterIdleAnims[(s8)gMultiplayerCharacters[mpp->unk56]]);
    if (charAnim == 1) {
      s->graphics.anim = ANIM_CHAO_TURN;
      s->variant = 0;
    } else {
      s->graphics.anim = ANIM_CHAO_FACE_DIAGONAL_R;
      s->variant = 0;
    }
  } else {
    s->graphics.anim = ANIM_CHAO_FLY;
    s->variant = 0;
  }
  TIME_WALK(firstChaoRuns, at,
            TIME_IF(FIRST_CHAO_SAME, TRUE) | TIME_IF(FIRST_CHAO_FLIP_Y, mpp->s.frameFlags & SPRITE_FLIP_Y)
                | TIME_IF(FIRST_CHAO_FLIP_X, mpp->s.frameFlags & SPRITE_FLIP_X)
                | TIME_IF(FIRST_CHAO_THERE, (s16)worldX == ((s32)chao->qWorldX >> 8))
                | TIME_IF(FIRST_CHAO_TURNING, s->graphics.anim == ANIM_CHAO_TURN));
  ChaoFlyTo(worldX, worldY);
  s->x = (chao->qWorldX >> 8) - gStageCamera.x;
  s->y = ((chao->qWorldY >> 8) - ((sinVal = SIN(theta)) >> 11)) - gStageCamera.y;
  TIME_WALK(firstChaoRuns, at, 0);
  UpdateSpriteAnimation(s);
  TIME_WALK(firstChaoRuns, at, 0);
  DisplaySprite(s);
  TIME_WALK(firstChaoRuns, at, 0);
}

/** Task_SecondChaoFollows, 0x080284E8: the second Chao following its player, right over their head: it sits there once it
 *  has reached them. */
void Task_SecondChaoFollows(void) {
  s32 theta;
  struct MpPlayer *mpp;
  s16 worldX, worldY;
  u32 angle;
  s32 sinVal;

  struct Chao *chao = TASK_DATA(gCurTask);
  struct Sprite *s;
  TIME_WALK_FROM(at, 0x080284E8);

  if (chao->player != chao->playerBefore) {
    chao->playerBefore = chao->player;
    TIME_WALK(secondChaoRuns, at, 0);
    ChaoLetGo();
    TIME_WALK(secondChaoRuns, at, 0);
    return;
  }
  chao->playerBefore = chao->player;
  mpp = TASK_DATA(gMultiplayerPlayerTasks[chao->player]);
  s = &chao->s;
  if (mpp->s.frameFlags & SPRITE_FLIP_Y) {
    s->frameFlags |= SPRITE_FLIP_Y;
    worldY = mpp->y + mpp->s.hitboxes[0].bottom + 16;
    theta = chao->angle & 0x3FF;
  } else {
    s->frameFlags &= ~SPRITE_FLIP_Y;
    worldY = mpp->y + mpp->s.hitboxes[0].top - 16;
    theta = chao->angle & 0x3FF;
  }

  worldX = mpp->x;

  if (mpp->x == ((s32)chao->qWorldX >> 8)) {
    s32 charAnim = (mpp->s.graphics.anim - (s16)gPlayerCharacterIdleAnims[(s8)gMultiplayerCharacters[mpp->unk56]]);
    if (charAnim == 1) {
      s->graphics.anim = ANIM_CHAO_TURN;
      s->variant = 0;
    } else {
      s->graphics.anim = ANIM_CHAO_FACE_DIAGONAL_R;
      s->variant = 0;
    }
  } else {
    s->graphics.anim = ANIM_CHAO_FLY;
    s->variant = 0;
  }

  TIME_WALK(secondChaoRuns, at,
            TIME_IF(SECOND_CHAO_SAME, TRUE) | TIME_IF(SECOND_CHAO_FLIP_Y, mpp->s.frameFlags & SPRITE_FLIP_Y)
                | TIME_IF(SECOND_CHAO_THERE, mpp->x == ((s32)chao->qWorldX >> 8))
                | TIME_IF(SECOND_CHAO_TURNING, s->graphics.anim == ANIM_CHAO_TURN));
  if (ChaoFlyTo(worldX, worldY)) {
    s->graphics.anim = ANIM_CHAO_SITTING;
    s->variant = 0;
    s->x = (chao->qWorldX >> 8) - gStageCamera.x;
    s->y = (chao->qWorldY >> 8) - gStageCamera.y;
  } else {
    s->x = (chao->qWorldX >> 8) - gStageCamera.x;
    s->y = ((chao->qWorldY >> 8) - ((sinVal = SIN(theta)) >> 11)) - gStageCamera.y;
  }
  TIME_WALK(secondChaoRuns, at, TIME_IF(SECOND_CHAO_ARRIVED, s->graphics.anim == ANIM_CHAO_SITTING));
  UpdateSpriteAnimation(s);
  TIME_WALK(secondChaoRuns, at, 0);
  DisplaySprite(s);
  TIME_WALK(secondChaoRuns, at, 0);
}

/** Task_ThirdChaoFollows, 0x08028680: the third Chao following its player, behind them at the height of their middle: it
 *  sits there if the first Chao is theirs too. */
void Task_ThirdChaoFollows(void) {
  s32 theta;
  struct Chao *firstChao;
  struct MpPlayer *mpp;
  u16 worldX;
  u16 worldY;
  u32 angle;
  s32 sinVal;

  struct Chao *chao = TASK_DATA(gCurTask);
  struct Sprite *s;
  TIME_WALK_FROM(at, 0x08028680);

  if (chao->player != chao->playerBefore) {
    chao->playerBefore = chao->player;
    TIME_WALK(thirdChaoRuns, at, 0);
    ChaoLetGo();
    TIME_WALK(thirdChaoRuns, at, 0);
    return;
  }
  chao->playerBefore = chao->player;
  mpp = TASK_DATA(gMultiplayerPlayerTasks[chao->player]);
  s = &chao->s;
  angle = gUnknown_03005120 * 0x10;
  chao->angle = angle;
  if (mpp->s.frameFlags & SPRITE_FLIP_Y) {
#ifdef MATCHING
    register u32 r0 asm("r0");
    register u32 mask asm("r3");
#else
    u32 r0;
    u32 mask;
#endif
    s->frameFlags |= SPRITE_FLIP_Y;
    worldY = mpp->y + 16;
    theta = (angle + 0x200);
    mask = 0x3FF;

#ifdef MATCHING
    asm("mov %0, %1" : "=r"(r0) : "r"(mask));
#else
    r0 = mask;
#endif
    theta &= r0;
  } else {
    s->frameFlags &= ~SPRITE_FLIP_Y;
    worldY = mpp->y - 16;
    theta = angle & 0x3FF;
  }

  if (mpp->s.frameFlags & SPRITE_FLIP_X) {
    worldX = mpp->x - 20;
  } else {
    worldX = mpp->x + 20;
  }

  if ((s16)worldX == ((s32)chao->qWorldX >> 8)) {
    s32 charAnim = (mpp->s.graphics.anim - (s16)gPlayerCharacterIdleAnims[(s8)gMultiplayerCharacters[mpp->unk56]]);
    if (charAnim == 1) {
      s->graphics.anim = ANIM_CHAO_TURN;
      s->variant = 0;
    } else {
      s->graphics.anim = ANIM_CHAO_FACE_DIAGONAL_R;
      s->variant = 0;
    }
  } else {
    s->graphics.anim = ANIM_CHAO_FLY;
    s->variant = 0;
  }

  firstChao = TASK_DATA((struct Task *)gUnknown_03004FF0[0]);

  TIME_WALK(thirdChaoRuns, at,
            TIME_IF(THIRD_CHAO_SAME, TRUE) | TIME_IF(THIRD_CHAO_FLIP_Y, mpp->s.frameFlags & SPRITE_FLIP_Y)
                | TIME_IF(THIRD_CHAO_FLIP_X, mpp->s.frameFlags & SPRITE_FLIP_X)
                | TIME_IF(THIRD_CHAO_THERE, (s16)worldX == ((s32)chao->qWorldX >> 8))
                | TIME_IF(THIRD_CHAO_TURNING, s->graphics.anim == ANIM_CHAO_TURN));
#ifdef MATCHING
#define THIRD_ARRIVED (ChaoFlyTo(worldX, worldY) && (firstChao->player == chao->player))
#else
  u32 arrived = TIME_IF(THIRD_CHAO_ARRIVED, ChaoFlyTo(worldX, worldY));
  arrived |= TIME_IF(THIRD_CHAO_BOTH, firstChao->player == chao->player);
#define THIRD_ARRIVED (arrived == (TIME_IF(THIRD_CHAO_ARRIVED, TRUE) | TIME_IF(THIRD_CHAO_BOTH, TRUE)))
#endif
  if (THIRD_ARRIVED) {
    s->graphics.anim = ANIM_CHAO_SITTING;
    s->variant = 0;
    s->x = (chao->qWorldX >> 8) - gStageCamera.x;
    s->y = ((chao->qWorldY >> 8) - ((sinVal = SIN(theta)) >> 11)) - gStageCamera.y;
  } else {
    s->x = (chao->qWorldX >> 8) - gStageCamera.x;
    s->y = ((chao->qWorldY >> 8) - ((sinVal = SIN(theta)) >> 11)) - gStageCamera.y;
  }
  TIME_WALK(thirdChaoRuns, at, arrived);
  UpdateSpriteAnimation(s);
  TIME_WALK(thirdChaoRuns, at, 0);
  DisplaySprite(s);
  TIME_WALK(thirdChaoRuns, at, 0);
}

/** ChaoLetGo, 0x0802885C: a Chao whose player has just changed thrown up and away from where it was. */
void ChaoLetGo(void) {
  struct Chao *chao = TASK_DATA(gCurTask);
  struct Sprite *s = &chao->s;
  struct MpPlayer *mpp = TASK_DATA(gMultiplayerPlayerTasks[chao->player]);

  if (chao->s.frameFlags & SPRITE_FLIP_X) {
    chao->qSpeedX = -384;
  } else {
    chao->qSpeedX = +384;
  }

  if (mpp->s.frameFlags & SPRITE_FLIP_Y) {
    chao->qSpeedY = +768;
  } else {
    chao->qSpeedY = -768;
  }

  s->graphics.anim = ANIM_CHAO_SHOCKED;
  s->variant = 0;
  gCurTask->main = CODE(Task_ChaoFalls);
}

/** Task_ChaoFalls, 0x080288E0: a Chao falling until it reaches the ground, or the ceiling while its player is upside
 *  down. */
void Task_ChaoFalls(void) {
  s32 res;

  struct Chao *chao = TASK_DATA(gCurTask);
  struct Sprite *s = &chao->s;
  struct MpPlayer *mpp = TASK_DATA(gMultiplayerPlayerTasks[chao->player]);

  TIME(0x080288E0, 0x0802890E, !(mpp->s.frameFlags & SPRITE_FLIP_Y) ? 0x08028925u : 0x08028911u, IW, IW, IW, IW, IW,
       IW);
  if (mpp->s.frameFlags & SPRITE_FLIP_Y) {
    TIME(0x08028910, 0x08028914, 0x08028929u, IW);
    chao->qSpeedY -= 0x28;
  } else {
    TIME(0x08028924, 0x08028926, 0x08028929u, IW);
    chao->qSpeedY += 0x28;
  }
  chao->qWorldX += chao->qSpeedX;
  chao->qWorldY += chao->qSpeedY;

  TIME(0x08028928, 0x08028948, !(mpp->s.frameFlags & SPRITE_FLIP_Y) ? 0x08028975u : 0x0802894Bu, IW, IW, IW, IW, IW, IW,
       IW, IW);
  if (mpp->s.frameFlags & SPRITE_FLIP_Y) {
    TIME(0x0802894A, 0x08028960, 0x080401E9u, IW);
    res = sa2__sub_801F100((chao->qWorldY >> 8), (chao->qWorldX >> 8), (mpp->unk54 >> 7) % 2u, -8, sa2__sub_801EC3C);
    TIME(0x08028962, 0x08028964, res >= 0 ? 0x080289ADu : 0x08028967u);
    if (res < 0) {
      TIME(0x08028966, 0x0802896C, 0x08028997u, IW);
      TIME(0x08028996, 0x080289AA, 0x080289ADu, IW, IW, IW, IW, IW);
      chao->qWorldY -= res << 8;
      s->graphics.anim = ANIM_CHAO_SHOCKED;
      s->variant = 2;
      gCurTask->main = CODE(Task_ChaoLands);
    }
  } else {
    TIME(0x08028974, 0x0802898A, 0x080401E9u, IW);
    res = sa2__sub_801F100((chao->qWorldY >> 8), (chao->qWorldX >> 8), (mpp->unk54 >> 7) % 2u, +8, sa2__sub_801EC3C);
    TIME(0x0802898C, 0x0802898E, res >= 0 ? 0x080289ADu : 0x08028991u);
    if (res < 0) {
      TIME(0x08028990, 0x08028994, 0x08028997u, IW);
      TIME(0x08028996, 0x080289AA, 0x080289ADu, IW, IW, IW, IW, IW);
      chao->qWorldY += res << 8;
      s->graphics.anim = ANIM_CHAO_SHOCKED;
      s->variant = 2;
      gCurTask->main = CODE(Task_ChaoLands);
    }
  }
  s->x = (chao->qWorldX >> 8) - gStageCamera.x;
  s->y = (chao->qWorldY >> 8) - gStageCamera.y;
  TIME(0x080289AC, 0x080289C6, 0x080034CDu, IW, IW, IW, IW, IW, IW);
  UpdateSpriteAnimation(s);
  TIME(0x080289C8, 0x080289CC, 0x08004159u);
  DisplaySprite(s);
  TIME(0x080289CE, 0x080289D4, BACK);
}

/** Task_ChaoLands, 0x080289EC: a Chao dazed where it fell, which follows its player again once that ends. */
void Task_ChaoLands(void) {
  struct Chao *chao = TASK_DATA(gCurTask);
  struct Sprite *s = &chao->s;

  chao->s.x = (chao->qWorldX >> 8) - gStageCamera.x;
  chao->s.y = (chao->qWorldY >> 8) - gStageCamera.y;

  if (UpdateSpriteAnimation(s) == 0) {
    if (chao->player != NOBODY) {
      if (chao->id == 0) {
        gCurTask->main = CODE(Task_FirstChaoFollows);
      } else if (chao->id == 1) {
        gCurTask->main = CODE(Task_SecondChaoFollows);
      } else {
        gCurTask->main = CODE(Task_ThirdChaoFollows);
      }
    } else {
      gCurTask->main = CODE(Task_802816C);
    }
  }

#ifndef MATCHING
  // with the bugs fixed its landing plays at its own speed, where the cartridge steps it twice a frame (chao.js)
  extern int sa_fixes_on(void);
  if (!sa_fixes_on())
#endif
  UpdateSpriteAnimation(s);
  DisplaySprite(s);
}

// (for the console's time: how far it is, halved as far as it is by now)
#define FLY_TIME                                                                                                     \
  (TIME_IF(CHAO_FLY_RIGHTWARD, dirX >= 0) | TIME_IF(CHAO_FLY_DOWNWARD, dirY >= 0)                                    \
   | TIME_IF(CHAO_FLY_ACROSS_SMALL, ABS(dirX) <= 1) | TIME_IF(CHAO_FLY_DOWN_SMALL, ABS(dirY) <= 1)                   \
   | TIME_IF(CHAO_FLY_FAR_ACROSS, ABS(dirX) > 0x7F) | TIME_IF(CHAO_FLY_FAR_DOWN, ABS(dirY) > 0x7F)                   \
   | TIME_IF(CHAO_FLY_RIGHT_OF, dirX > 0) | TIME_IF(CHAO_FLY_BELOW, dirY > 0))

/** ChaoFlyTo, 0x08028A7C: a Chao flown up to two pixels towards a place, facing the way it goes. TRUE once it is
 *  there. */
bool32 ChaoFlyTo(s16 playerX, s16 playerY) {
  s16 dy;
  s16 dx;
  s16 dirX;
  s16 dirY;
  s16 angle;
  s32 qDistance;

  struct Chao *chao = TASK_DATA(gCurTask);
  struct MpPlayer *mpp = TASK_DATA(gMultiplayerPlayerTasks[chao->player]);
  struct Sprite *s = &chao->s;

  dx = playerX - (chao->qWorldX >> 8);
  dy = playerY - (chao->qWorldY >> 8);
  if ((dx > 0) || ((dx == 0) && (mpp->s.frameFlags & SPRITE_FLIP_X))) {
    s->frameFlags |= SPRITE_FLIP_X;
  } else {
    s->frameFlags &= ~SPRITE_FLIP_X;
  }
  TIME_WALK_FROM(at, 0x08028A7C);
  TIME_WALK(chaoFlyRuns, at,
            TIME_IF(CHAO_FLY_TO_RIGHT, dx > 0) | TIME_IF(CHAO_FLY_OFF_ACROSS, dx != 0) | TIME_IF(CHAO_FLY_OFF_DOWN, dy != 0)
                | TIME_IF(CHAO_FLY_FLIP_X, mpp->s.frameFlags & SPRITE_FLIP_X));
  if ((dx == 0) && (dy == 0)) {
    return 1;
  }

  dirX = dx;
  dirY = dy;
  if ((dx != 0) && (dy != 0)) {
    TIME_WALK(chaoFlyRuns, at, FLY_TIME);
    while ((ABS(dirX) > 0x7F) || (ABS(dirY) > 0x7F)) {
      dirX /= 2;
      dirY /= 2;
      TIME_WALK(chaoFlyRuns, at, FLY_TIME);
      if ((ABS(dirX) <= 1) || ABS(dirY) <= 1) {
        break;
      }
      TIME_WALK(chaoFlyRuns, at, FLY_TIME);
    }
  }

  TIME_WALK(chaoFlyRuns, at, FLY_TIME, (u32)dx, (u32)dy);
  if ((ABS(dirX) <= 1) && (ABS(dirY) > 1)) {
    if (dirY > 0) {
      angle = 0x100;
    } else {
      angle = 0x300;
    }
  } else {
    if ((ABS(dirY) <= 1) && (ABS(dirX) > 1)) {
      if (dirX > 0) {
        angle = 0;
      } else {
        angle = 0x200;
      }
    } else {
      angle = (u16)sa2__sub_8004418(dirY, dirX);
      TIME_WALK(chaoFlyRuns, at, 0, (u32)dx, (u32)dy);
    }
  }

  TIME_SQRT((dx * dx) + (dy * dy));
  qDistance = (Sqrt((dx * dx) + (dy * dy))) << 8;
#ifndef MATCHING
  {
    u32 flown = qDistance > 512 ? 512 : qDistance == 0 ? 1 : (u32)qDistance;

    TIME_WALK(chaoFlyRuns, at,
              TIME_IF(CHAO_FLY_FAST, qDistance > 512) | TIME_IF(CHAO_FLY_MOVED, qDistance != 0)
                  | TIME_IF(CHAO_FLY_MOVES, TRUE),
              flown, flown);
  }
#endif

  if (qDistance > 512) {
    qDistance = 512;
  } else if (qDistance == 0) {
    qDistance = 1;
  }
  chao->qDistanceToPlayer = qDistance;

  if (chao->qDistanceToPlayer != 0) {
    chao->qWorldX += (chao->qDistanceToPlayer * COS(angle)) >> 14;
    chao->qWorldY += (chao->qDistanceToPlayer * SIN(angle)) >> 14;
  }
  return 0;
}

/** TaskDestructor_Chao, 0x08028C40: the Chao's tiles given back. */
void TaskDestructor_Chao(struct Task *t) {
  struct Chao *chao = TASK_DATA(t);

  VramFree(chao->s.graphics.dest);
}
