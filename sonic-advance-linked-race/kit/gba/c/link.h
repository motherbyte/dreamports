// The link cable's part for a game that keeps the console's time (clock.h) and looks at what came in at its own time in
// each frame (link.c, link.js). The rest of the cable's calls are in gba.h.
#ifndef DREAMPORTS_GBA_LINK_H
#define DREAMPORTS_GBA_LINK_H

#include <stdint.h>

/** Stops the game partway through its frame, under kit_run, until the cable has carried the transfers up to now: where it
 *  looks at what came in, and where it starts its next packet. It's there `cycles` after the clock's time, or, with
 *  gba_link_wait_on, after the last wait here in the same frame, whatever of the work since the clock was told. With no
 *  cable, they do nothing. */
void gba_link_wait(uint32_t cycles);
void gba_link_wait_on(uint32_t cycles);
/** The processor starts its frame's work, after its last wait: the cable's interrupts from now on put the work back. */
void gba_link_busy(void);
/** The game switched timer 3 on, which paces the transfers. */
void gba_link_timer(void);
/** When the processor could take an interrupt that comes at `when`, by the clock's time (clock.c): then, or once the copy
 *  or the handler is over that held it. */
uint64_t gba_link_let_in(uint64_t when);

#endif
