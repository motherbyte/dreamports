// The two functions that work out a screen's look line by line and that nothing in the game calls: a background
// squeezed or turned over about one of its lines, and a window whose two edges are the same straight line. They run
// only if something is changed to call them, so neither keeps the console's time.
#include "core.h"

// the windows' horizontal registers, which a line's window edges go to: only ever named by where the console has them,
// as the H-blank's copy reaches them there (gHBlankCopyTarget), in the Dreamport too
#define REG_WIN0H (*(vu16 *)0x04000040)
#define REG_WIN1H (*(vu16 *)0x04000042)
// the first background's scroll registers, which each line's two values go to, one background further on for each
#define REG_BG0HOFS_BYTES ((u8 *)0x04000010)
#define ABS(value) ((value) >= 0 ? (value) : -(value))
/** Where the next line's values go: a line's size on, less the one byte the pointer is already past. */
#define NEXT_LINE(at) ((u8 *)(gHBlankCopySize + (u32)(at) - 1))

/** SqueezeBackground, 0x08004B9C: the lines from `top` to `bottom` show a background squeezed or stretched by `scale`,
 *  256 for its own size, about its line `middle`, which is on the screen's line `centre`, and upside down when `scale`
 *  is under zero. The lines the squeezed picture leaves show what is above `first` and below `last` as it is. */
void SqueezeBackground(u8 bg, u16 first, u16 last, u8 top, u8 bottom, s16 scale, u16 middle, u8 centre, u16 x) {
  s8 way = 1;
  s16 above, below, left, rest;
  u16 *cursor;
  u16 y;
  s16 step;
  u8 line, end;

  if (scale == 0 || scale == 256) {
    gFlags &= ~FLAGS_EXECUTE_HBLANK_COPY;
    return;
  }

  above = middle - first;
  below = last - middle;
  if (scale < 0) {
    way = -1;
    scale = -scale;
    last = middle + above;
    first = middle - below;
    above ^= below;
    below ^= above;
    above ^= below;
  }

  if (((above * scale) >> 8) < centre - top) {
    line = top;
    top = centre - ((((scale << 8) * above) << 8) >> 24);
    cursor = &((u16 *)gBgOffsetsHBlankPrimary)[line * 2];
    y = (first - line) & 0x1FF;
    while (line < top) {
      *cursor++ = x;
      *cursor++ = y--;
      line++;
    }
  }

  if (((below * scale) >> 8) < bottom - centre) {
    end = bottom;
    bottom = centre + ((((scale << 8) * below) << 8) >> 24);
    line = bottom;
    cursor = &((u16 *)gBgOffsetsHBlankPrimary)[line * 2];
    y = (last - line) & 0x1FF;
    while (line < end) {
      *cursor++ = x;
      *cursor++ = y--;
      line++;
    }
  }

  gFlags |= FLAGS_EXECUTE_HBLANK_COPY;
  gHBlankCopyTarget = (void *)&REG_BG0HOFS_BYTES[bg * 4];
  gHBlankCopySize = 4;
  cursor = &((u16 *)gBgOffsetsHBlankPrimary)[top * 2];
  {
    s32 over = (centre - top) << 8;
    s32 squeezed = (((centre - top) << 16) / scale) >> 8;

    if (way != -1) y = (middle - squeezed - top) & 0x1FF;
    else y = (middle + squeezed - top) & 0x1FF;
    left = over - squeezed * scale;
  }
  if (left != 0) {
    y -= way;
    left = scale - left;
  }

  if (scale > 256) {
    for (line = top; line < bottom; line++) {
      *cursor++ = x;
      *cursor++ = y;
      y--;
      left += 256;
      while (left > scale) {
        y += way;
        left -= scale;
      }
      y &= 0x1FF;
    }
  } else {
    u32 whole = ((0x10000u / scale) >> 8) & 0xFF;

    rest = 256 - whole * scale;
    step = whole;
    step--;
    if (way == -1) {
      step++;
      step++;
      step = -step;
    }
    for (line = top; line < bottom; line++) {
      *cursor++ = x;
      *cursor++ = y;
      y += step;
      left += rest;
      while (left > scale) {
        y += way;
        left -= scale;
      }
      y &= 0x1FF;
    }
  }
}

/** WindowAlongLine, 0x08004EFC: both edges of a window, line by line, along the straight line from (fromX, fromY) to
 *  (toX, toY), so only the line itself is in the window, a point wide where it's steep. */
void WindowAlongLine(u8 bg, u8 fromX, u8 fromY, u8 toX, u8 toY) {
  u8 *cursor;
  s16 width, i, off, height, acrossTwice, downTwice;

  gFlags |= FLAGS_EXECUTE_HBLANK_COPY;

  if (bg >= 2) {
    gHBlankCopySize = sizeof(REG_WIN0H) * 2;
    if (bg & 1) {
      cursor = (u8 *)gBgOffsetsHBlankPrimary + sizeof(REG_WIN0H);
      gHBlankCopyTarget = (void *)&REG_WIN0H;
    } else {
      cursor = (u8 *)gBgOffsetsHBlankPrimary;
      gHBlankCopyTarget = (void *)&REG_WIN0H;
    }
  } else {
    gHBlankCopySize = sizeof(REG_WIN0H);
    cursor = (u8 *)gBgOffsetsHBlankPrimary;
    if (bg & 1) {
      gHBlankCopyTarget = (void *)&REG_WIN1H;
    } else {
      gHBlankCopyTarget = (void *)&REG_WIN0H;
    }
  }

  width = toX - fromX;
  off = toY - fromY;
  height = toY - fromY;
  i = width;
  acrossTwice = ABS(i) * 2;
  downTwice = ABS(off) * 2;
  cursor += fromY * gHBlankCopySize;

  if (ABS(i) > ABS(off)) {
    off = -i;
    if (i > 0) {
      cursor[1] = fromX;
      for (i = 0; i < ABS(width); i++) {
        fromX++;
        off += downTwice;
        if (off >= 0) {
          off -= acrossTwice;
          cursor[0] = fromX;
          cursor += gHBlankCopySize;
          cursor[1] = fromX;
        }
      }
      cursor[0] = fromX;
    } else {
      cursor[0] = fromX;
      cursor++;
      for (i = 0; i < ABS(width); i++) {
        fromX--;
        off += downTwice;
        if (off >= 0) {
          off -= acrossTwice;
          *cursor = fromX;
          cursor = NEXT_LINE(cursor);
          *cursor = fromX;
#ifdef MATCHING
          asm("" : "=r"(cursor));
#endif
          cursor++;
        }
      }
      *cursor = fromX;
    }
  } else {
    off = -off;
    if (i > 0) {
      for (i = 0; i < ABS(height); i++) {
        *cursor = fromX + 1;
        cursor++;
        *cursor = fromX;
        cursor = NEXT_LINE(cursor);
        off += acrossTwice;
        if (off >= 0) {
          fromX++;
          off -= downTwice;
        }
      }
    } else {
      for (i = 0; i < ABS(height); i++) {
        *cursor = fromX + 1;
        cursor++;
        *cursor = fromX;
        cursor = NEXT_LINE(cursor);
        off += acrossTwice;
        if (off >= 0) {
          fromX--;
          off -= downTwice;
        }
      }
    }
  }
}
