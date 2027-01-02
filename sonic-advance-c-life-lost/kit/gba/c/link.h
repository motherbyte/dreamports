// The link cable's part for a game that keeps the console's time (clock.h) and looks at what came in at its own time in
// each frame (link.c, link.js). The rest of the cable's calls are in gba.h.
#ifndef DREAMPORTS_GBA_LINK_H
#define DREAMPORTS_GBA_LINK_H

#include <stdint.h>

/** Stops the game partway through its frame, under kit_run, until the cable has carried the transfers up to now: where it
 *  looks at what came in, and where it starts its next packet. It's there `cycles` after the clock's time, for work the
 *  clock isn't told of. With no cable, it does nothing. */
void gba_link_wait(uint32_t cycles);
/** The processor starts its frame's work, after its last wait: the cable's interrupts from now on put the work back. */
void gba_link_busy(void);
/** The work in the blank lines is over, and the processor looks until they are: `cycles` from here to the frame's work
 *  when none is left. Without it, the interrupts in those lines never put the frame's work back. */
void gba_link_blank_over(uint32_t cycles);
/** And when they're over, for a console that did wait for them: it looks every `every` cycles, and its last look was
 *  `after` ago. An interrupt of the cable's in those lines moves the looks along, and so the one that finds them over. */
void gba_link_blank_waited(uint32_t every, uint32_t after);
/** When the line the screen is on started. */
uint64_t gba_link_line_start(void);
/** The game switched timer 3 on, which paces the transfers. */
void gba_link_timer(void);
/** The cable's interrupt function, as it runs, takes `cycles` more than on its usual way, or fewer, below 0: the usual
 *  one sends a halfword and keeps the four that came, with none of them a packet's start or end. */
void gba_link_longer(int32_t cycles);
/** When the processor could take an interrupt that comes at `when`, by the clock's time (clock.c): then, or once the
 *  instruction, the copy or the handler is over that held it. The clock keeps what says so, half a megabyte, from
 *  gba_link_keep_starts on, for a console joined to a cable. */
uint64_t gba_link_let_in(uint64_t when);
void gba_link_keep_starts(void);
/** The waits of going back, after an interrupt taken when gba_link_let_in last said, to the code it stopped: none in the
 *  fast work memory or halted, the cartridge's in the cartridge. */
uint32_t gba_link_way_back(void);
/** An interrupt of the cable's, asked for at `asked` and taken at `taken`, which a line of the screen may come with. */
void gba_link_beside_line(uint64_t asked, uint64_t taken);
/** When work of the processor's from `from` to `to` is over, with the copies in between that the console starts by itself,
 *  at a line's end or for the sound. */
uint64_t gba_link_held(uint64_t from, uint64_t to);
/** When the processor really is at work the clock has at `when`, by the cable's interrupts taken so far before it. */
uint64_t gba_link_really(uint64_t when);
/** An interrupt of the cable's, taken at `taken`, put the processor's work on to `until` back by `cycles`, or sooner
 *  below 0, and with it what that work wrote to the sound chip (sound.c). */
void gba_link_sound_later(uint64_t taken, uint64_t until, int32_t cycles);

/** A line's H-blank interrupt starts its function, which reads the line count, `line`, and sets the registers of the line
 *  after it; and it's over. An interrupt of the cable's that comes first puts it back, and one that ends past the line's
 *  end leaves it the next line's number, whose registers that line then has itself (video.c). */
void gba_link_line(int line);
void gba_link_line_over(void);
/** When the next line starts, in a line's H-blank, or 0 out of it. */
uint64_t gba_link_next_line(void);
/** The lines drawn kept as they'd be with what their own interrupts set, which run between the two calls of
 *  gba_line_interrupt; and line `y` of this frame is one that is. */
void gba_late_lines(void);
void gba_line_interrupt(int running);
void gba_line_late(int y);

#endif
