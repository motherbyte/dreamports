// What the page does for a game in C, on a computer, where there is no page (host.c): it gives the game the player's
// copy and the words of a start point, keeps the save memory in a file, and runs a frame, calling it again while the
// game is paused partway through it. A program for a computer stands on these: the kits' own, which play a list of
// button presses for the tests (native.c), and a launcher with a window (docs/NATIVE-LAUNCHER.md). A game doesn't
// include this, and nothing of it is in a game's WebAssembly.
//
// Nothing here ends the program or writes to the screen. What goes wrong is said by what a function gives back, and
// kit_host_problem() has it in words.

#ifndef DREAMPORTS_HOST_H
#define DREAMPORTS_HOST_H

#include <stddef.h>
#include <stdint.h>

/** What last went wrong, in words, with the file's path where there is one, or NULL when nothing has. It stays until
 *  kit_host_forget() or the next thing that goes wrong. */
const char *kit_host_problem(void);
void kit_host_forget(void);
/** Says what went wrong, for the host's own other files, such as the one that reads a disc (host-disc.h): `what`, the
 *  file's `path` or "", and the system's number for why, or 0. */
void kit_host_said(const char *what, const char *path, int reason);

/**
 * Reads the player's copy from the file at `path` and gives it to the game, whole, as the page does before it starts
 * the game (dp_rom). Returns 1, or 0 when the file can't be read to its end or is more than a copy can be, 4 GB: the
 * game is never given part of a copy. A disc is not read this way (disc.h).
 */
int kit_host_copy(const char *path);

/** Attaches an optional copy file for streaming reads (kit_optional_size / kit_optional_read) on slot `slot` (1..7). */
int kit_host_optional_at(uint32_t slot, const char *path);
/** Closes and clears optional copy slot `slot` (1..7). */
void kit_host_optional_clear(uint32_t slot);

/** Gives the game the words the page's address would give it, such as "proof&later=37", which kit_start_point reads,
 *  or "" for none (dp_start_point). Call it before the game starts. */
void kit_host_start_point(const char *words);

/**
 * Says where the save memory is kept: the file at `path`, which holds the cartridge's bytes and nothing else, so it's
 * the same file an emulator keeps. Call it before the game starts. The game reads it once, when it first asks for its
 * save memory, and a file that isn't there is a cartridge never written. Each time the game writes its save memory,
 * the bytes go to a second file beside it, `path` with .tmp after it, which then takes the first one's place in one
 * step: whatever stops the program, the file at `path` is a whole save, the new one or the one before. Returns 1, or
 * 0 for a path too long to keep.
 */
int kit_host_save_at(const char *path);
/** Flushes any pending save captured during a frame to disk (called automatically at the end of kit_host_frame). */
void kit_host_save_flush(void);
/** Called whenever the game writes its save memory (host_save_write), before the next frame runs. */
typedef void (*kit_host_save_hook)(const uint8_t *bytes, uint32_t size, void *with);
void kit_host_on_save(kit_host_save_hook hook, void *with);
/** Called whenever the game unlocks an achievement id (`kit_unlock` -> `host_unlock`). */
typedef void (*kit_unlock_fn)(const char *id, void *userdata);
void kit_host_on_unlock(kit_unlock_fn fn, void *userdata);
/** How many times the save memory has been kept in its file since the program started, and how many times it couldn't
 *  be, which kit_host_problem() says more of. */
uint32_t kit_host_saves(void);
uint32_t kit_host_saves_lost(void);

/**
 * What a program does when the game pauses partway through its frame (kit_pause): gets what the game waits for, such
 * as the sectors of its disc, and returns 1, after which the frame is called again and goes on from where it paused;
 * or returns 0 when it can't, which ends the frame there. `with` is the program's own, as it gave it to kit_host_frame.
 */
typedef int (*kit_host_answer)(void *with);

/**
 * Runs one frame with `buttons` held (dp_step), and while the game is paused partway through it, asks `answer` and
 * calls the frame again with the same buttons, as the page does once it has what the game waits for. With no `answer`
 * the frame is just called again, for a game whose wait needs nothing from the program. Returns how many times it was
 * called again, 0 for a frame that never paused, or -1 when `answer` couldn't: the game is then still paused, and
 * the next call goes on with the same frame.
 */
int kit_host_frame(uint32_t buttons, kit_host_answer answer, void *with);

#endif
