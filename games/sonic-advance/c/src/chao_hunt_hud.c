// The top of the screen in a Chao Hunt and in the game of collecting rings: the time left, and how many Chao or rings
// each player or team holds.
#include "core.h"
#include "malloc.h"
#include "sprite.h"
#include "stage.h"
#include "stage_init.h"
#include "multiplayer.h"
#include "task.h"
#include "time_calls.h"
#include "time_chao_hunt_hud.h"

s32 Div(s32 num, s32 denom);
s32 Mod(s32 num, s32 denom);
// a number's decimal digits, each in four bits of its own
#ifdef MATCHING
u16 Base10DigitsToHexNibbles(u32 num);
#else
u16 Base10DigitsToHexNibbles(u16 num);
#endif

void CreateChaoHuntHUD(void);
void Task_ChaoHuntHUD(void);
void TaskDestructor_ChaoHuntHUD(struct Task *t);

#define SE_TIMER 139
#define GAME_MODE_CHAO_HUNT 4
#define GAME_MODE_TEAM_PLAY 5
#define GAME_MODE_COLLECT_RINGS 6
#define ANIM_RINGS_BACKDROP 714
#define ANIM_CHAO_BACKDROP 606
#define ANIM_TIMER_DIGITS 905
#define NUM_DIGITS 11
#define DIGIT_COLON 10
#define DIGIT_TILES 2
#define TILE_SIZE 32
#define ONE_MINUTE 3600
#define TWENTY_SECONDS 1200

#define gCourseTime gUnknown_03005034
// the rings or Chao each player holds
#define gMultiplayerCharRings gUnknown_03004FE8
// (for the console's time: how a round is counted, and whose turn it is)
#define HUD_TIME                                                                                                     \
  (TIME_IF(HUNT_HUD_RINGS, gGameMode == GAME_MODE_COLLECT_RINGS) | TIME_IF(HUNT_HUD_ALONE, gGameMode == GAME_MODE_CHAO_HUNT) \
   | TIME_IF(HUNT_HUD_TEAMS, gGameMode == GAME_MODE_TEAM_PLAY))
#define TEAM_OF(id) ((gMultiplayerConnections & (0x10 << (id))) >> ((id) + 4))

/** The counters' task: what's behind each count, and the digits, plain and red. */
struct ChaoHuntHud {
  /* 0x000 */ struct Sprite backdrop;
  /* 0x030 */ struct Sprite digits[NUM_DIGITS];
  /* 0x240 */ struct Sprite redDigits[NUM_DIGITS];
};

/** A second's hundredths for each of its frames, two digits. */
extern const u8 gUnknown_080B849C[60];

/** CreateChaoHuntHUD, 0x0801B544: the counters' task, with the picture behind each count, of a ring or a Chao, and
 *  both sets of digits. */
void CreateChaoHuntHUD(void) {
  struct Sprite *s;
  u32 i;
  struct ChaoHuntHud *hud
      = TASK_DATA(TaskCreate(CODE(Task_ChaoHuntHUD), sizeof(struct ChaoHuntHud), 0x2000, 0, CODE(TaskDestructor_ChaoHuntHUD)));

  s = &hud->backdrop;
  s->x = 0;
  s->y = 8;
  s->oamFlags = SPRITE_OAM_ORDER(5);
  s->graphics.size = 0;
  if (gGameMode == GAME_MODE_COLLECT_RINGS) {
    s->graphics.dest = VramMalloc(12);
    s->graphics.anim = ANIM_RINGS_BACKDROP;
    s->variant = 0;
  } else {
    s->graphics.dest = VramMalloc(16);
    s->graphics.anim = ANIM_CHAO_BACKDROP;
    s->variant = 0;
  }
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = -1;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->frameFlags = 0x40000;
  UpdateSpriteAnimation(s);

  for (i = 0; i < NUM_DIGITS; i++) {
    s = &hud->digits[i];
    s->x = 0;
    s->y = 0;
    if (i == 0) {
      s->graphics.dest = VramMalloc(NUM_DIGITS * DIGIT_TILES);
    } else {
      s->graphics.dest = (u8 *)hud->digits[0].graphics.dest + i * (DIGIT_TILES * TILE_SIZE);
    }
    s->oamFlags = SPRITE_OAM_ORDER(4);
    s->graphics.size = 0;
    s->graphics.anim = ANIM_TIMER_DIGITS;
    s->variant = i;
    s->animCursor = 0;
    s->qAnimDelay = 0;
    s->prevVariant = -1;
    s->animSpeed = SPRITE_ANIM_SPEED_1;
    s->palId = 0;
    s->frameFlags = 0;
    UpdateSpriteAnimation(s);

    s = &hud->redDigits[i];
    s->x = 0;
    s->y = 0;
    if (i == 0) {
      s->graphics.dest = VramMalloc(NUM_DIGITS * DIGIT_TILES);
    } else {
      s->graphics.dest = (u8 *)hud->redDigits[0].graphics.dest + i * (DIGIT_TILES * TILE_SIZE);
    }
    s->oamFlags = SPRITE_OAM_ORDER(4);
    s->graphics.size = 0;
    s->graphics.anim = ANIM_TIMER_DIGITS;
    s->variant = i + NUM_DIGITS;
    s->animCursor = 0;
    s->qAnimDelay = 0;
    s->prevVariant = -1;
    s->animSpeed = SPRITE_ANIM_SPEED_1;
    s->palId = 0;
    s->frameFlags = 0;
    UpdateSpriteAnimation(s);
  }
}

/** Task_ChaoHuntHUD, 0x0801B6C4: the time left, blinking red in its last minute and beeping each of its last twenty
 *  seconds, and each player's count over their colour, or each team's. */
void Task_ChaoHuntHUD(void) {
  struct ChaoHuntHud *hud = TASK_DATA(gCurTask);
  struct Sprite *s;
  struct Sprite *digits;
  s32 inSeconds;
  s32 inMinutes;
  u32 left;
  u16 count;
  u32 id;
  u16 number;
  u16 seconds;
#ifndef MATCHING
  u32 at = 0x0801B6C4, start = TIME_IF(HUNT_HUD_LONG, gCourseTime >= ONE_MINUTE) | TIME_IF(HUNT_HUD_ODD, gCourseTime & 2)
      | TIME_IF(HUNT_HUD_OVER, gStageFlags & 1) | TIME_IF(HUNT_HUD_TWENTY, gCourseTime < TWENTY_SECONDS);
#endif

  if (gCourseTime < ONE_MINUTE && (gCourseTime & 2)) {
    digits = hud->redDigits;
  } else {
    digits = hud->digits;
  }

  TIME_WALK(huntHudRuns, at, start);
#ifndef MATCHING
  if (!(gStageFlags & 1) && gCourseTime < TWENTY_SECONDS) {
    TIME_MOD(gCourseTime, 60);
    TIME_WALK(huntHudRuns, at, TIME_IF(HUNT_HUD_ON_SECOND, Mod(gCourseTime, 60) == 0));
  }
#endif
  if (!(gStageFlags & 1) && gCourseTime < TWENTY_SECONDS && Mod(gCourseTime, 60) == 0) {
    m4aSongNumStart(SE_TIMER);
  }

  s = &digits[DIGIT_COLON];
  s->y = 32;
  s->x = 24;
  TIME_WALK(huntHudRuns, at, 0);
  DisplaySprite(s);
  s->x = 48;
  TIME_WALK(huntHudRuns, at, 0);
  DisplaySprite(s);

  TIME_WALK(huntHudRuns, at, 0);
  TIME_DIV(gCourseTime, 60);
  inSeconds = Div(gCourseTime, 60);
  left = (u16)(gCourseTime - inSeconds * 60);
  seconds = inSeconds;
  number = gUnknown_080B849C[left];
  s = &digits[(number >> 4) & 0xF];
  s->x = 56;
  s->y = 32;
  TIME_WALK(huntHudRuns, at, 0);
  DisplaySprite(s);
  s = &digits[number & 0xF];
  s->x = 64;
  s->y = 32;
  TIME_WALK(huntHudRuns, at, 0);
  DisplaySprite(s);

  TIME_WALK(huntHudRuns, at, 0);
  TIME_DIV(seconds, 60);
  inMinutes = Div(seconds, 60);
  left = (u16)(seconds - inMinutes * 60);
  number = inMinutes;
  TIME_WALK(huntHudRuns, at, 0);
  seconds = Base10DigitsToHexNibbles(left);
  s = &digits[(seconds >> 4) & 0xF];
  s->x = 32;
  s->y = 32;
  TIME_WALK(huntHudRuns, at, 0);
  DisplaySprite(s);
  s = &digits[seconds & 0xF];
  s->x = 40;
  s->y = 32;
  TIME_WALK(huntHudRuns, at, 0);
  DisplaySprite(s);

  TIME_WALK(huntHudRuns, at, 0);
  TIME_DIV(number, 60);
  left = (u16)(number - Div(number, 60) * 60);
  TIME_WALK(huntHudRuns, at, 0);
  s = &digits[Base10DigitsToHexNibbles(left) & 0xF];
  s->x = 16;
  s->y = 32;
  TIME_WALK(huntHudRuns, at, 0);
  DisplaySprite(s);

  TIME_WALK(huntHudRuns, at, TIME_IF(HUNT_HUD_LINKED, gMultiplayerConnections & 1));
  for (id = 0; id < MAX_PLAYERS && ((gMultiplayerConnections >> id) & 1) && !(gGameMode == GAME_MODE_TEAM_PLAY && id == 2);
       id++) {
    digits = hud->digits;

    s = &hud->backdrop;
    s->x = id * 20 + 8;
    s->y = 8;
    if (gGameMode == GAME_MODE_COLLECT_RINGS) {
      s->palId = id;
    } else if (gGameMode == GAME_MODE_CHAO_HUNT) {
      s->palId = gMultiplayerCharacters[id];
    } else {
      u32 i;

      for (i = 0; i < MAX_PLAYERS; i++) {
        if (id == TEAM_OF(i)) {
          break;
        }
        TIME_WALK(huntHudRuns, at,
                  HUD_TIME | TIME_IF(HUNT_HUD_NO_MORE, i + 1 >= MAX_PLAYERS)
                      | TIME_IF(HUNT_HUD_MATE, i + 1 < MAX_PLAYERS && id == TEAM_OF(i + 1)));
      }
      s->palId = gMultiplayerCharacters[i];
    }
    TIME_WALK_TO(0x0801B8F0, huntHudRuns, at, HUD_TIME | TIME_IF(HUNT_HUD_FIRST_MATE, TRUE));
    TIME_WALK(huntHudRuns, at, 0);
    DisplaySprite(s);

    if (gGameMode == GAME_MODE_TEAM_PLAY) {
      u8 j;

      count = 0;
      for (j = 0; j < MAX_PLAYERS && gMultiplayerPlayerTasks[j] != NULL; j++) {
        if (id == TEAM_OF(j)) {
          count += gMultiplayerCharRings[j];
        }
        TIME_WALK(huntHudRuns, at,
                  HUD_TIME | TIME_IF(HUNT_HUD_ANYONE, TRUE) | TIME_IF(HUNT_HUD_ON_TEAM, id == TEAM_OF(j))
                      | TIME_IF(HUNT_HUD_LAST_MATE, j + 1 >= MAX_PLAYERS)
                      | TIME_IF(HUNT_HUD_ANOTHER, j + 1 < MAX_PLAYERS && gMultiplayerPlayerTasks[j + 1] != NULL));
      }
      TIME_WALK_TO(0x0801B95E, huntHudRuns, at, HUD_TIME);
      TIME_WALK(huntHudRuns, at, 0);
      count = Base10DigitsToHexNibbles(count);
    } else {
      TIME_WALK_TO(0x0801B95E, huntHudRuns, at, HUD_TIME);
      TIME_WALK(huntHudRuns, at, 0);
      count = Base10DigitsToHexNibbles(gMultiplayerCharRings[id]);
    }
    TIME_WALK(huntHudRuns, at, TIME_IF(HUNT_HUD_HUNDREDS, count > 0xFF) | TIME_IF(HUNT_HUD_TENS, count > 0xF));

    if (count > 0xFF) {
      s = &digits[(count >> 8) & 0xF];
      s->x = hud->backdrop.x + 3;
      s->y = 14;
      DisplaySprite(s);
      s = &digits[(count >> 4) & 0xF];
      s->x = hud->backdrop.x + 11;
      s->y = 14;
      TIME_WALK(huntHudRuns, at, 0);
      DisplaySprite(s);
      s = &digits[count & 0xF];
      s->x = hud->backdrop.x + 19;
      s->y = 14;
      TIME_WALK(huntHudRuns, at, 0);
      DisplaySprite(s);
    } else if (count > 0xF) {
      s = &digits[(count >> 4) & 0xF];
      s->x = hud->backdrop.x + 7;
      s->y = 14;
      DisplaySprite(s);
      s = &digits[count & 0xF];
      s->x = hud->backdrop.x + 15;
      s->y = 14;
      TIME_WALK(huntHudRuns, at, 0);
      DisplaySprite(s);
    } else {
      s = &digits[count & 0xF];
      s->x = hud->backdrop.x + 11;
      s->y = 14;
      DisplaySprite(s);
    }
    TIME_WALK(huntHudRuns, at,
              TIME_IF(HUNT_HUD_LAST, id + 1 >= MAX_PLAYERS)
                  | TIME_IF(HUNT_HUD_NEXT_LINKED, (gMultiplayerConnections >> (id + 1)) & 1)
                  | TIME_IF(HUNT_HUD_TEAMS, gGameMode == GAME_MODE_TEAM_PLAY) | TIME_IF(HUNT_HUD_BOTH, id + 1 == 2));
  }
}

/** TaskDestructor_ChaoHuntHUD, 0x0801BA70: the counters' tiles given back. */
void TaskDestructor_ChaoHuntHUD(struct Task *t) {
  struct ChaoHuntHud *hud = TASK_DATA(t);

  VramFree(hud->backdrop.graphics.dest);
  VramFree(hud->digits[0].graphics.dest);
  VramFree(hud->redDigits[0].graphics.dest);
}
