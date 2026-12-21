// What the widescreen view (extras.c) needs of the sprites' list, kept beside it outside MATCHING builds: how far past
// each edge of the original screen a sprite is still drawn (all 0 with the view off, the original's own test), and,
// for each entry of the list that goes to the console, its order, which of the UI's pictures it is of when it was drawn as text, and
// where it is before the list's 9 and 8 bits wrap it when DisplaySprite drew it.
#ifndef SONIC_ADVANCE_WIDE_H
#define SONIC_ADVANCE_WIDE_H

#ifndef MATCHING
#include <stdint.h>

struct WideSprites {
  int16_t left, top, right, bottom;
  uint8_t order[128];
  /** One more than the UI picture each entry drawn as text is of (UiDrawTextFade's box), 0 for any other, and the
   *  one being drawn now. */
  uint8_t ui[128];
  uint8_t ui_now;
  uint8_t known[128];
  int16_t x[128], y[128];
};
extern struct WideSprites gWideSprites;
/** Where the entry of the list just asked for (OamMalloc) is before the list's 9 and 8 bits wrap it. */
void WideSpriteAt(int x, int y);
#define WIDE_LEFT gWideSprites.left
#define WIDE_TOP gWideSprites.top
#define WIDE_RIGHT gWideSprites.right
#define WIDE_BOTTOM gWideSprites.bottom
#else
#define WIDE_LEFT 0
#define WIDE_TOP 0
#define WIDE_RIGHT 0
#define WIDE_BOTTOM 0
#endif

#endif
