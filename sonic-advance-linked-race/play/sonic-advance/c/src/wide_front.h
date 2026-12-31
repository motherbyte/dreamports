// Widescreen before an act (extras.c), the JavaScript game's front/ as its gba/engine.js draws it: what the screens
// before an act tell the view from inside the game's own functions, and what it needs to know of the sprites' list
// besides wide.h. Kept apart from extra_hooks.h, whose words every twin that includes it is proven with, so only the
// twins of the screens this changes are proven again. A MATCHING build has none of it, and with Widescreen off each
// place only keeps a note, so the game then plays exactly what it did.
#ifndef SONIC_ADVANCE_WIDE_FRONT_H
#define SONIC_ADVANCE_WIDE_FRONT_H
#ifndef MATCHING
#include <stdint.h>

/** How a screen has the view carry its layers on past the original screen's edges, as each sets it when it starts, or
 *  the original screen alone with black around it, as the title screen and the menus after it are (engine.js
 *  wideLayers and wideBars). */
enum { SA_WIDE_LOGO, SA_WIDE_INTRO, SA_WIDE_INTRO_CHARACTERS, SA_WIDE_BARS };
void sa_wide_screen(int screen);
/** The same for the intro and its characters, which intro.c declares where it calls them, as a header it included would
 *  be part of what every one of its twins is proven built with. */
void sa_wide_intro(void);
void sa_wide_intro_characters(void);
/** A sprite that slides in from past the screen's right edge, and its x on the first frame it shows (the intro's
 *  letters): the view has it slide in from past its own edge (engine.js wideView). */
struct Sprite;
void sa_wide_from(struct Sprite *s, int x);
/** A spotlight's beam, whole, from where it shines (`x`, `y`) and its edges' angles, for the window in the view's
 *  margins, where the lines its task draws stop at the screen's edges (spotlight.js). */
void sa_wide_beam(int bg, int x, int y, int angle_left, int angle_right);
/** A line's scroll in the H-blank's buffer at `at`, when it is more than the register keeps (lines.js put16). */
void sa_wide_line_true(const void *at, int value);
/** What the H-blank's copy of the halfword at `src` (a console address) writes to a layer's scroll is where it really
 *  is, if a line's effect said so above and it still holds there: 1 and `*true_value` then, else 0. */
int sa_wide_line_true_at(unsigned src, unsigned value, int *true_value);
/** A soft reset: the screens before an act start over, with the view as it is before any asks (createFrontEnd). */
void sa_wide_front_reset(void);

/** For each entry of the list that goes to the console, as gWideSprites has the rest: whether the original puts it in
 *  the list (0 for one only the view's wider test adds), and, for an entry DisplaySprite drew, the sprite it is of and
 *  the sprite's x then (the JavaScript game's wideOam). */
struct WideFrontSprites {
  uint8_t shown[128];
  uint32_t sprite[128];
  int16_t sx[128];
};
extern struct WideFrontSprites gWideFrontSprites;

#endif
#endif
