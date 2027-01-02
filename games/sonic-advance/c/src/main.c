// Sonic Advance Dreamport in C, made the stricter way (docs/STANDARD.md, Twins and their proof): a function at a
// time, as #1455 tried it and #1790 made it the game's version in C. Every function here but the few lines below is the
// twin of one of the original's, with every value where the console keeps it, and has its proof in
// proof/proofs/. src/main.js runs it on the page, built to WebAssembly as src/game.wasm (kit/gba/c/README.md).
//
// It plays as far as its twins go: from power-on through its logos, the story's opening, the title screen, the main
// menu, and the character select screen, until confirming a character launches Neo Green Hill Act 1 (proof/progress.json).
// The twins are made in the order the game runs them.
//
// The table that finds a twin from its address in the original, with every declaration it takes, is the build's to write
// (tools/README.md, From an address to its twin), so a file with new twins asks nothing of this one.
//
// Its twins follow SAT-R's decompilation of Sonic Advance (https://github.com/SAT-R/sa1 at fdd8956).

#ifndef MATCHING
#include "console.h"
#include "achievements.h"
#include "extras.h"
#include "save.h"
#include "stage_init.h"

// the console's start and what the page gives it each frame (hardware.c)
void console_power_on(void);
void console_set_keys(u16 keys);
void console_start(void);

// A start point's progress, for the proof's recordings that play the menus in both (tools/README.md, Start points):
// `?unlocked=N&given=F` gives the character `character` (Sonic unless said) the level after the last one cleared, N, as
// the recording's frame F starts, where its `sets` give the original the same value. The game's own code reads it
// from there, so the character select, the course select and the save go as the original's do from that frame on.
// `?put=F&put-x=X&put-y=Y&put-camera-x=CX&put-camera-y=CY` puts the player and camera there as frame F starts, matching
// the recording's `sets` (for example placing Amy above Neo Green Hill act 1's special spring).
// `&sonic=N`, `&tails=N`, `&knuckles=N` and `&amy=N` give the others their progress on that same frame, and
// `&emeralds=N` the save's Chaos Emeralds, a bit each, for the recordings that open the Moon Zone. `&current=N` and
// `&started=N` give the level last played and the one the game was started on, which the course select's rule for the
// Moon Zone reads.
static int start_unlocked = -1, start_given = -1, start_character = 0;
static int start_others[NUM_CHARACTERS] = { -1, -1, -1, -1 }, start_emeralds = -1;
extern s8 gMultiplayerCurrentLevel;
static int start_current = -1, start_started = -1;
// the save's Chaos Emeralds, the byte at 0x0300517C, which the header still names for the buttons' setting (egg_x.c)
#define START_SAVE_CHAOS_EMERALDS (gLoadedSaveGame.btnConfig)
static int start_put = -1, start_put_x = 0, start_put_y = 0, start_put_cam_x = 0, start_put_cam_y = 0;
static int steps;

// once: the console's work memory at the console's addresses, and the player's copy where the console has the cartridge
void game_start(void) {
  gba_console_memory(1);
  start_unlocked = (int)gba_start_number("unlocked", -1);
  start_given = (int)gba_start_number("given", -1);
  start_character = (int)gba_start_number("character", 0) & 3;
  start_others[0] = (int)gba_start_number("sonic", -1);
  start_others[1] = (int)gba_start_number("tails", -1);
  start_others[2] = (int)gba_start_number("knuckles", -1);
  start_others[3] = (int)gba_start_number("amy", -1);
  start_emeralds = (int)gba_start_number("emeralds", -1);
  start_current = (int)gba_start_number("current", -1);
  start_started = (int)gba_start_number("started", -1);
  start_put = (int)gba_start_number("put", -1);
  start_put_x = (int)gba_start_number("put-x", 0);
  start_put_y = (int)gba_start_number("put-y", 0);
  start_put_cam_x = (int)gba_start_number("put-camera-x", 0);
  start_put_cam_y = (int)gba_start_number("put-camera-y", 0);
  console_power_on();
  sa_extras_init();
  sa_ach_init(start_unlocked < 0 && start_put < 0 && start_emeralds < 0 && start_current < 0 && start_started < 0);
}

// every frame: the buttons held, then the game from where it last waited for the V-blank to its next wait
void game_step(uint16_t keys) {
  uint16_t raw_keys = keys;
  if (kit_frame_paused()) {
    // the frame stopped partway through, for the link cable, and goes on from there
    if (kit_run(console_start)) {
      sa_extras_after_step(raw_keys);
      sa_ach_after_step();
    }
    return;
  }
  sa_extras_before_step(&keys);
  if (start_unlocked >= 0 && steps == start_given) {
    for (int c = 0; c < NUM_CHARACTERS; c++)
      if (start_others[c] >= 0) gLoadedSaveGame.unlockedLevels[c] = (u16)start_others[c];
    gLoadedSaveGame.unlockedLevels[start_character] = (u16)start_unlocked;
    if (start_emeralds >= 0) START_SAVE_CHAOS_EMERALDS = (u8)start_emeralds;
    if (start_current >= 0) gCurrentLevel = (s8)start_current;
    if (start_started >= 0) gMultiplayerCurrentLevel = (s8)start_started;
  }
  if (start_put >= 0 && steps == start_put) {
    gStagePlayer.x = start_put_x << 8;
    gStagePlayer.y = start_put_y << 8;
    gStageCamera.x = (s16)start_put_cam_x;
    gStageCamera.y = (s16)start_put_cam_y;
  }
  steps++;
  console_set_keys((u16)(keys & 0x3FFu));
  if (kit_run(console_start)) {
    sa_extras_after_step(raw_keys);
    sa_ach_after_step();
  }
}
#endif
