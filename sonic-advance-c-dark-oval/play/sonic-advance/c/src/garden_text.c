// The Tiny Chao Garden's words: a window is put together in the work memory, its frame first and its letters over it,
// and goes to the screen from there. A text starts with its width and its height; "_" is before a letter's palette or
// the end of a line, and 0xFF before and after the letters of the second alphabet.
#include "garden.h"

#define WINDOW ((u16 *)GARDEN_WORK)

extern const u8 gUnknown_0201F5DC[];
extern const u8 *const gUnknown_0201F5B4[][2];
extern const u8 gUnknown_02021D8C[];
extern const u8 *const gUnknown_020219FC[][2];

/** TextTiles, 0x02001FA4: a text's letters over its window, from `row` on. */
void TextTiles(const u8 *text, u8 width, u8 height, u8 row) {
  s16 palette = 0;
  s32 alphabet = 0;
  s32 line;

  for (line = 0; line < height; line++) {
    u16 *to = WINDOW + (line + row) * width + 1;

    while (TRUE) {
      u8 letter = *text++;

      if (letter == 0x5F) {
        letter = *text++;
        if ((s8)letter < 0) break;
        palette = letter * 4096;
      } else if (letter == 0xFF) {
        s32 other = 0;
        if (alphabet == 0) other = 0x100;
        alphabet = other;
      } else {
        s32 tile = alphabet + letter;
        tile += GARDEN_FONT;
        *to++ = tile + palette;
      }
    }
  }
}

/** TextBox, 0x02002030: a plain box with a message of the garden's: how wide and how high it is with its frame. */
void TextBox(u8 id, u8 *width, u8 *height) {
  s32 j, i;
  u8 w, h;
  u16 *to;
  const u8 *text;

  for (i = 0; i < 5; i++) {
    if (gUnknown_0201F5DC[i] == id) break;
  }
  if (i > 4) {
    while (TRUE) {}
  }
  text = gUnknown_0201F5B4[i][gGarden.language];
  w = *text++;
  h = *text++;

  to = WINDOW;
  *to++ = 0x1ED;
  for (i = 0; i < w; i++) *to++ = 0x1EE;
  *to++ = 0x5ED;
  for (j = 0; j < h; j++) {
    *to++ = 0x1EF;
    for (i = 0; i < w; i++) *to++ = 0x1F0;
    *to++ = 0x5EF;
  }
  *to++ = 0x9ED;
  for (i = 0; i < w; i++) *to++ = 0x9EE;
  *to = 0xDED;

  w += 2;
  TextTiles(text, w, h, 1);
  *width = w;
  *height = h + 2;
}

/** TextWindow, 0x02002158: the same in a window with a title's bar and a shadow. */
void TextWindow(u8 id, u8 *width, u8 *height) {
  s32 j, i;
  u8 w, h;
  u16 *to;
  const u8 *text;

  for (i = 0; i < 5; i++) {
    if (gUnknown_0201F5DC[i] == id) break;
  }
  if (i > 4) {
    while (TRUE) {}
  }
  text = gUnknown_0201F5B4[i][gGarden.language];
  w = *text++;
  h = *text++;

  to = WINDOW;
  *to++ = 0x1F1;
  for (i = 0; i < w + 1; i++) *to++ = 0x1F2;
  *to++ = 0x1F3;
  *to++ = 0x1F4;
  for (i = 0; i < w + 1; i++) *to++ = 0x1F5;
  *to++ = 0x1F6;
  for (j = 0; j < h; j++) {
    *to++ = 0x1F7;
    for (i = 0; i < w + 1; i++) *to++ = 0x1F8;
    *to++ = 0x1F6;
  }
  *to++ = 0x1F9;
  for (i = 0; i < w + 1; i++) *to++ = 0x1FA;
  *to++ = 0x1F6;
  *to++ = 0x1FB;
  for (i = 0; i < w + 1; i++) *to++ = 0x1FC;
  *to = 0x1FD;

  w += 3;
  TextTiles(text, w, h, 2);
  *width = w;
  *height = h + 4;
}

/** TextBubble, 0x020022D8: what a thing is, in a bubble that points at the Chao, or nothing for one with no words. */
u8 TextBubble(u8 id, u8 *width, u8 *height) {
  s32 j, i;
  u8 w, h;
  u16 *to;
  const u8 *text;

  for (i = 0; i < 0x72; i++) {
    if (gUnknown_02021D8C[i] == id) break;
  }
  if (i > 0x71) return FALSE;
  text = gUnknown_020219FC[i][gGarden.language];
  w = *text++;
  h = *text++;

  to = WINDOW;
  *to++ = 0x160;
  for (i = 0; i < w; i++) *to++ = 0x161;
  *to++ = 0x163;
  for (j = 0; j < h; j++) {
    *to++ = 0x164;
    for (i = 0; i < w; i++) *to++ = 0x165;
    *to++ = 0x166;
  }
  *to++ = 0x167;
  for (i = 0; i < w; i++) *to++ = 0x168;
  *to = 0x16A;

  i = (w >> 1) + Div(gUnknown_030009A0->onScreenX - 88, 8);
  if (i < 0) i = 0;
  else if (i >= w) i = w - 1;
  i++;
  if (gUnknown_030009A0->onScreenY > 95) WINDOW[(h + 1) * (w + 2) + i] = 0x169;
  else WINDOW[i] = 0x162;

  w += 2;
  TextTiles(text, w, h, 1);
  *width = w;
  *height = h + 2;
  return TRUE;
}
