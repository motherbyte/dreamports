// Achievements for Sonic Advance Dreamport in C, matching games/sonic-advance/src/achievements/list.js (all 32 IDs).
// Wrapped entirely in #ifndef MATCHING so twin matching proofs and console-address layouts are untouched.
#ifndef MATCHING

#include "achievements.h"
#include "core.h"
#include "multiplayer.h"
#include "stage.h"
#include "stage_init.h"

#define STAGE_FLAG_TIMER_REVERSED 0x4u
#define STAGE_FLAG_DEMO_RUNNING 0x40u
#define LEVEL_X_ZONE 12
#define LEVEL_MOON_ZONE 13
#define CHAR_TAILS 1
#define CHAR_KNUCKLES 2
#define ALL_EMERALDS 0x7Fu
#define FAST_ACT_FRAMES 3600u
#define MANY_LIVES 10u
#define GAME_MODE_CHAO_HUNT 4u
#define GAME_MODE_TEAM_CHAO_HUNT 5u

// All tracking state lives in static C variables, never in GBA EWRAM/IWRAM.
static int allowed;
static int hits;
static int in_arena;
static int arena_hits = -1;
static int moon_hits;
static int many_lives;

static int eq_str(const char *a, const char *b) {
  if (!a || !b) return 0;
  while (*a && *a == *b) { a++; b++; }
  return *a == *b;
}

static int counts(void) {
  return allowed && !(gStageFlags & STAGE_FLAG_DEMO_RUNNING);
}

static void unlock_flawless(const char *boss) {
  kit_unlock("flawless-boss");
  if (!boss) return;
  if (eq_str(boss, "egg-hammer-tank")) kit_unlock("flawless-egg-hammer-tank");
  else if (eq_str(boss, "egg-press")) kit_unlock("flawless-egg-press");
  else if (eq_str(boss, "egg-ball")) kit_unlock("flawless-egg-ball");
  else if (eq_str(boss, "egg-spider")) kit_unlock("flawless-egg-spider");
  else if (eq_str(boss, "mecha-knuckles")) kit_unlock("flawless-mecha-knuckles");
  else if (eq_str(boss, "egg-snake")) kit_unlock("flawless-egg-snake");
  else if (eq_str(boss, "egg-wrecker")) kit_unlock("flawless-egg-wrecker");
  else if (eq_str(boss, "egg-drillster")) kit_unlock("flawless-egg-drillster");
  else if (eq_str(boss, "egg-x")) kit_unlock("flawless-egg-x");
  else if (eq_str(boss, "egg-robo")) kit_unlock("flawless-egg-robo");
}

void sa_ach_init(int allow) {
  allowed = allow ? 1 : 0;
  hits = 0;
  in_arena = 0;
  arena_hits = -1;
  moon_hits = 0;
  many_lives = 0;
}

void sa_ach_from_debug_menu(void) {
  allowed = 0;
}

void sa_ach_act_start(void) {
  hits = 0;
  in_arena = 0;
  arena_hits = -1;
  moon_hits = 0;
  many_lives = 0;
}

void sa_ach_after_step(void) {
  if (!counts() || !gGameStageTask || gGameMode != 0) return;
  if (gUnknown_03004FEC >= 100u) kit_unlock("hundred-rings");
  if (gUnknown_03004FEC >= 200u) kit_unlock("two-hundred-rings");
  if (!many_lives && gUnknown_03005024 >= MANY_LIVES) {
    many_lives = 1;
    kit_unlock("extra-lives");
  }
}

void sa_ach_arena_enter(void) {
  if (!in_arena) arena_hits = hits;
  in_arena = 1;
}

void sa_ach_arena_clear(void) {
  in_arena = 0;
}

void sa_ach_player_hit(void) {
  if (!counts() || gGameMode != 0) return;
  hits++;
}

void sa_ach_life_lost(int restarted) {
  if (!counts() || gGameMode != 0) return;
  hits++;
  if (restarted && gCurrentLevel == LEVEL_MOON_ZONE) moon_hits = 0;
}

void sa_ach_moon_hit(void) {
  if (!counts()) return;
  moon_hits++;
}

void sa_ach_boss_beaten(const char *boss) {
  if (!counts() || gGameMode != 0) return;
  if (eq_str(boss, "egg-wrecker")) kit_unlock("egg-wrecker");
  else if (eq_str(boss, "egg-drillster")) kit_unlock("egg-drillster");
  if (arena_hits != hits) return;
  unlock_flawless(boss);
}

void sa_ach_capsule_boss_beaten(void) {
  if (!counts() || gGameMode != 0) return;
  const char *boss = NULL;
  switch (gCurrentLevel) {
    case 1: boss = "egg-hammer-tank"; break;
    case 3: boss = "egg-press"; break;
    case 5: boss = "egg-ball"; break;
    case 7: boss = "egg-spider"; break;
    case 9: boss = "mecha-knuckles"; break;
    default: break;
  }
  sa_ach_boss_beaten(boss);
}

void sa_ach_act_cleared(u32 raw_course_time) {
  if (!counts() || gGameMode != 0) return;
  if (gCurrentLevel < 0 || gCurrentLevel > LEVEL_X_ZONE) return;
  switch (gCurrentLevel) {
    case 1: kit_unlock("neo-green-hill"); break;
    case 3: kit_unlock("secret-base"); break;
    case 5: kit_unlock("casino-paradise"); break;
    case 7: kit_unlock("ice-mountain"); break;
    case 9: kit_unlock("angel-island"); break;
    case 10: kit_unlock("egg-rocket"); break;
    case 11: kit_unlock("cosmic-angel"); break;
    case LEVEL_X_ZONE:
      kit_unlock("x-zone");
      if (gSelectedCharacter == CHAR_TAILS) kit_unlock("tails-clear");
      else if (gSelectedCharacter == CHAR_KNUCKLES) kit_unlock("knuckles-clear");
      break;
    default:
      break;
  }
  if (hits == 0) kit_unlock("perfect-act");
  if (!(gStageFlags & STAGE_FLAG_TIMER_REVERSED) && raw_course_time < FAST_ACT_FRAMES) {
    kit_unlock("fast-act");
  }
}

void sa_ach_moon_cleared(void) {
  if (!counts()) return;
  kit_unlock("true-ending");
  if (moon_hits == 0) unlock_flawless("egg-robo");
}

void sa_ach_emerald_won(u8 emeralds) {
  if (!counts()) return;
  kit_unlock("first-emerald");
  if ((emeralds & ALL_EMERALDS) == ALL_EMERALDS) kit_unlock("all-emeralds");
}

void sa_ach_chao_hunt_results(void) {
  if (!counts()) return;
  if (gGameMode != GAME_MODE_CHAO_HUNT && gGameMode != GAME_MODE_TEAM_CHAO_HUNT) return;
  u32 sio_id = ((u32)REG_READ16(REG_SIOCNT) >> 4) & 3u;
  if (gMultiplayerRanks[sio_id] == 0u) kit_unlock("chao-hunt");
}

#endif
