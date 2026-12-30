/*
 * Runs a game in a process of its own, so a game that crashes doesn't close the launcher (#2930).
 *
 * The launcher starts itself again with nothing but the game in it, and gives the caller the same table of functions
 * the game's library has (module.h), each of which now asks that second process. What is big, the picture, the sound,
 * a 3D list, a save and the game's whole state, goes through memory both share, and one byte each way says a question
 * is asked and answered, so nothing else in the launcher knows where the game runs.
 *
 * SPDX-License-Identifier: MIT
 */

#ifndef DREAMPORTS_LAUNCHER_APART_H
#define DREAMPORTS_LAUNCHER_APART_H

#include "loader.h"

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Starts a process for the game in `module_path`, which the caller has open in `mod`, and turns `mod`'s functions into
 * ones that ask it. `info` and the viewer's assets stay the launcher's own copy of the library, which never plays.
 * Returns 1, or 0 with `mod` untouched and the reason in `error_buf` where a game can't run apart: on Android and
 * handhelds, or when the system says no. Returns -1, with `mod` untouched too, when the game crashed as it was opened,
 * so it shouldn't be played here either. `mod` must stay where it is until dp_loader_close(), which ends the process.
 *
 * When the process dies, its functions answer as a game that stopped: `step` and the rest give 0, `stopped` 1 and
 * `last_error` a sentence that starts with DP_APART_CRASHED, and `mod` loses its state functions, as there is nothing
 * left to go back to. One game runs apart at a time.
 */
int dp_apart_start(dp_loaded_module *mod, const char *module_path, char *error_buf, size_t error_size);

/** How `last_error` starts once the game's process died without being asked to. */
#define DP_APART_CRASHED "The game crashed"

/**
 * The game's side. main() calls it before anything else: when this process was started by dp_apart_start() it plays
 * the game until the launcher is done or gone, and returns the exit code. Returns -1 in every other process.
 */
int dp_apart_main(int argc, char **argv);

#ifdef __cplusplus
}
#endif

#endif
