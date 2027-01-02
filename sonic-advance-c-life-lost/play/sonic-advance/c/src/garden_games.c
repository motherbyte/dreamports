// What the Tiny Chao Garden's two games share: garden_games.h says what.
#include "garden_games.h"
#include "division_time.h"

#define GAME_MAP(column, row) ((u16 *)BG_MAP(24) + (row) * 32 + (column))
#define CHAO_WHERE(part) (*(u32 *)(0x07000000 + gUnknown_03000DE4 * 8 + (part) * 8))
#define CHAO_SHOWN(part) (*(u16 *)(0x07000000 + gUnknown_03000DE4 * 8 + (part) * 8))
#define CHAO_TILE(part) (*(u16 *)(0x07000004 + gUnknown_03000DE4 * 8 + (part) * 8))
// (for the console's time: which sprite is the Chao's first, and one of its parts read and written)
#define PART IW, 0x07000000, 0x07000000

extern const s16 gUnknown_02011C5E[];           // a quarter of a cosine
extern const u32 gUnknown_02011CE0[][12];       // the digits, one above the other, in rows of a tile
extern const u8 gUnknown_0200FDCC[];
extern u8 gUnknown_03007000[];
extern u8 gUnknown_03005800[];
extern s8 gUnknown_03000DE0;    // the rings won
extern s8 gUnknown_03000DE1;    // as many as the count shows
extern s8 gUnknown_03000DE2;
extern s8 gUnknown_03000DE3;    // how far the last digit has rolled to the next
extern s32 gUnknown_03000DE4;   // the Chao's first sprite
extern s32 gUnknown_03000DE8;   // whether it faces the other way
extern s32 gUnknown_03000DEC;
extern s32 gUnknown_03000DF0;
extern s8 gUnknown_03000DF4;    // the box's frames
extern s8 gUnknown_03000DF5;    // and the line it's on
extern s8 gUnknown_03000DF6;    // what shows
extern s8 gUnknown_03000DF7;    // how far it is
extern s16 gUnknown_03000DF8;

enum { SHOW_NOTHING, SHOW_FADE_IN, SHOW_GAME_OVER, SHOW_CLEAR, SHOW_WAIT, SHOW_FADE_OUT };

/** Shows one of the screen's layers, with the map at 24 and scrolled there. */
#define LAYER_SHOW(layer, x, y)                         \
  {                                                     \
    s32 at = (layer);                                   \
    REG_WRITE16(0x008 + at * 2, 0x1800);                \
    REG_WRITE16(0x010 + at * 4, (x));                   \
    REG_WRITE16(0x012 + at * 4, (y));                   \
    REG_WRITE16(0x000, REG_READ16(0x000) | 0x100);      \
  }

/** GameCos, 0x02007FB4: the cosine of `angle`, of `turn` to a whole turn. */
s16 GameCos(s32 angle, s32 turn) {
  s32 value;
  s32 at = ((angle << 7) + turn) / (turn * 2) & 0xFF;

  if (at < 64) value = gUnknown_02011C5E[at];
  else if (at < 128) value = (s16)-gUnknown_02011C5E[at ^ 127];
  else if (at < 192) value = (s16)-gUnknown_02011C5E[at ^ 128];
  else value = gUnknown_02011C5E[at ^ 255];
  return value;
}

/** DigitRoll, 0x02008014: a tile's picture is a digit, `step` rows on the way to the next. */
void DigitRoll(s32 tile, s32 digit, s32 step) {
  TIME(0x02008014, 0x02008032, 0x0200DB09);
  CpuSet(&gUnknown_02011CE0[digit][step], (void *)(0x06000010 + tile * 32), 24);
  TIME(0x02008034, 0x02008036, BACK);
}

/** RingsDraw, 0x02008040: the count's two digits, the first rolling with a 9 behind it. */
void RingsDraw(void) {
  s32 ones = (s8)(gUnknown_03000DE1 % 10);
  s32 tens = (s8)(gUnknown_03000DE1 / 10);

#ifndef MATCHING
  TIME(0x02008040, 0x0200804E, 0x0200E7A5, IW);
  ModsiTime(0x0200E7A4, gUnknown_03000DE1, 10);
  TIME(0x02008050, 0x0200805A, 0x0200E70D);
  gba_clock_divsi3(0x0200E70C, gUnknown_03000DE1, 10, BACK);
  TIME(0x0200805C, 0x02008062, ones == 9 ? 0x02008065 : 0x02008075);
  if (ones == 9) TIME(0x02008064, 0x0200806A, 0x02008077, IW);
  else TIME(0x02008074, 0x02008074, 0x02008077);
#endif
  TIME(0x02008076, 0x0200807A, 0x02008015);
  DigitRoll(3, tens, ones == 9 ? gUnknown_03000DE3 : 0);
  TIME(0x0200807C, 0x02008088, 0x02008015, IW);
  DigitRoll(1, ones, gUnknown_03000DE3);
  TIME(0x0200808A, 0x0200808E, BACK);
}

/** RingsClear, 0x02008094: none won yet. */
void RingsClear(void) {
  gUnknown_03000DE0 = 0;
  gUnknown_03000DE1 = 0;
  gUnknown_03000DE2 = 0;
  gUnknown_03000DE3 = 0;
  TIME(0x02008094, 0x020080AA, 0x02008041, IW, IW, IW, IW);
  RingsDraw();
  TIME(0x020080AC, 0x020080AE, BACK);
}

/** RingsRoll, 0x020080C0: the count goes up to the rings won, a row every other frame, or every frame if it's 6 behind. */
void RingsRoll(void) {
  TIME(0x020080C0, 0x020080D2, gUnknown_03000DE1 == gUnknown_03000DE0 ? 0x02008111 : 0x020080D5, IW, IW, IW);
  if (gUnknown_03000DE1 == gUnknown_03000DE0) {
    TIME(0x02008110, 0x02008114, BACK);
    return;
  }
  if (++gUnknown_03000DE2 > 1 || gUnknown_03000DE0 >= gUnknown_03000DE1 + 6) {
    gUnknown_03000DE2 = 0;
    if (++gUnknown_03000DE3 == 12) {
      gUnknown_03000DE3 = 0;
      gUnknown_03000DE1++;
    }
    RingsDraw();
  }
}

/** RingsWin, 0x02008128: more rings won, 99 at most. */
void RingsWin(s32 rings) {
  gUnknown_03000DE0 += rings;
  if (gUnknown_03000DE0 > 99) gUnknown_03000DE0 = 99;
}

/** RingsShow, 0x02008144: the same, and the count shows them at once. */
void RingsShow(s32 rings) {
  RingsWin(rings);
  gUnknown_03000DE1 = gUnknown_03000DE0;
  gUnknown_03000DE3 = 0;
  RingsDraw();
}

/** RingsKeep, 0x0200816C: they go to the garden. */
void RingsKeep(void) {
  gGardenRings += gUnknown_03000DE0;
  TIME(0x0200816C, 0x0200817E, gGardenRings > RINGS_MOST ? 0x02008181 : 0x02008183, IW, IW, IW);
  if (gGardenRings > RINGS_MOST) {
    gGardenRings = RINGS_MOST;
    TIME(0x02008180, 0x02008180, 0x02008183, IW);
  }
  TIME(0x02008182, 0x02008182, BACK);
}

/** ChaoPartsAt, 0x02008190: which five sprites the Chao is. */
void ChaoPartsAt(s32 first) {
  gUnknown_03000DE4 = first;
  TIME(0x02008190, 0x02008194, BACK, IW);
}

/** ChaoPartsHide, 0x0200819C: hides them. */
void ChaoPartsHide(void) {
  CHAO_SHOWN(0) |= 0x200;
  CHAO_SHOWN(1) |= 0x200;
  CHAO_SHOWN(2) |= 0x200;
  CHAO_SHOWN(3) |= 0x200;
  CHAO_SHOWN(4) |= 0x200;
}

/** ChaoPartsTurn, 0x02008204: shows them, facing one way or the other. */
void ChaoPartsTurn(s32 turned) {
  gUnknown_03000DE8 = turned;
  CHAO_WHERE(0) = (CHAO_WHERE(0) & 0xC1FFFCFF) | turned << 28;
  CHAO_WHERE(1) = (CHAO_WHERE(1) & 0xC1FFFCFF) | turned << 28;
  CHAO_WHERE(2) = (CHAO_WHERE(2) & 0xC1FFFCFF) | turned << 28;
  CHAO_WHERE(3) = (CHAO_WHERE(3) & 0xC1FFFCFF) | turned << 28;
  CHAO_WHERE(4) = (CHAO_WHERE(4) & 0xC1FFFCFF) | turned << 28;
  TIME(0x02008204, 0x02008266, BACK, IW, PART, PART, PART, PART, PART);
}

/** ChaoPartsPicture, 0x02008284: the body's picture, in four sprites. */
void ChaoPartsPicture(s32 tile) {
  gUnknown_03000DEC = tile;
  CHAO_TILE(0) = (0xFC00 & CHAO_TILE(0)) | tile;
  CHAO_TILE(1) = (0xFC00 & CHAO_TILE(1)) | (tile + 4);
  CHAO_TILE(2) = (0xFC00 & CHAO_TILE(2)) | (tile + 6);
  CHAO_TILE(3) = (0xFC00 & CHAO_TILE(3)) | (tile + 8);
  TIME(0x02008284, 0x020082E0, BACK, IW, PART, PART, PART, PART);
}

/** ChaoPartsBall, 0x020082FC: the picture of the ball over its head. */
void ChaoPartsBall(s32 tile) {
  gUnknown_03000DF0 = tile;
  CHAO_TILE(4) = (0xFC00 & CHAO_TILE(4)) | tile;
  TIME(0x020082FC, 0x02008316, BACK, IW, PART);
}

/** ChaoPartsMove, 0x02008324: where it is. */
void ChaoPartsMove(s32 x, s32 y) {
  TIME(0x02008324, 0x02008338, gUnknown_03000DE8 != 0 ? 0x0200833B : 0x020083F5, IW);
  if (gUnknown_03000DE8 != 0) TIME(0x0200833A, 0x020083D0, 0x0200848F, PART, PART, PART, PART, IW, 0x07000000);
  else TIME(0x020083F4, 0x0200848C, 0x0200848F, PART, PART, PART, PART, IW, 0x07000000);
  TIME(0x0200848E, 0x020084A2, BACK, 0x07000000);
  if (gUnknown_03000DE8 != 0) {
    CHAO_WHERE(0) = (CHAO_WHERE(0) & 0xFE00FF00) | (((x + 8) & 0x1FF) << 16 | (y & 0xFF));
    CHAO_WHERE(1) = (CHAO_WHERE(1) & 0xFE00FF00) | ((x & 0x1FF) << 16 | (y & 0xFF));
    CHAO_WHERE(2) = (CHAO_WHERE(2) & 0xFE00FF00) | (((x + 8) & 0x1FF) << 16 | ((y + 16) & 0xFF));
    CHAO_WHERE(3) = (CHAO_WHERE(3) & 0xFE00FF00) | ((x & 0x1FF) << 16 | ((y + 16) & 0xFF));
    CHAO_WHERE(4) = (CHAO_WHERE(4) & 0xFE00FF00) | (((x + 4) & 0x1FF) << 16 | ((y + 0xF8) & 0xFF));
  } else {
    CHAO_WHERE(0) = (CHAO_WHERE(0) & 0xFE00FF00) | ((x & 0x1FF) << 16 | (y & 0xFF));
    CHAO_WHERE(1) = (CHAO_WHERE(1) & 0xFE00FF00) | (((x + 16) & 0x1FF) << 16 | (y & 0xFF));
    CHAO_WHERE(2) = (CHAO_WHERE(2) & 0xFE00FF00) | ((x & 0x1FF) << 16 | ((y + 16) & 0xFF));
    CHAO_WHERE(3) = (CHAO_WHERE(3) & 0xFE00FF00) | (((x + 16) & 0x1FF) << 16 | ((y + 16) & 0xFF));
    CHAO_WHERE(4) = (CHAO_WHERE(4) & 0xFE00FF00) | (((x + 12) & 0x1FF) << 16 | ((y + 0xF8) & 0xFF));
  }
}

/** LeaveBoxDraw, 0x020084C0: the box's hand, and the line it's on lit. */
void LeaveBoxDraw(void) {
  s32 i, tile, row;
  u16 *at;
  u16 *line = GAME_MAP(1, 3) - gUnknown_03000DF5 * 64;

  line[0] = 0x306F;
  line[1] = 0x306F;
  line[32] = 0x306F;
  line[33] = 0x306F;
  row = gUnknown_03000DF5 * 64;
  line = GAME_MAP(1, 1) + row;
  tile = 0x3070;
  if (gUnknown_03000DF4 > 29) tile += 4;
  line[0] = tile++;
  line[1] = tile++;
  GAME_MAP(1, 2)[row] = tile++;
  GAME_MAP(2, 2)[row] = tile;
  at = GAME_MAP(3, 1);
  if (gUnknown_03000DF5 == 0) {
    for (i = 0; i < 8; i++) {
      line = at;
      *line = (0xFFF & *line) | 0x4000;
      line += 32;
      *line = (0xFFF & *line) | 0x4000;
      line += 32;
      *line = (0xFFF & *line) | 0x3000;
      line += 32;
      *line = (0xFFF & *line) | 0x3000;
      at++;
    }
  } else {
    for (i = 0; i < 8; i++) {
      line = at;
      *line = (0xFFF & *line) | 0x3000;
      line += 32;
      *line = (0xFFF & *line) | 0x3000;
      line += 32;
      *line = (0xFFF & *line) | 0x4000;
      line += 32;
      *line = (0xFFF & *line) | 0x4000;
      at++;
    }
  }
}

/** LeaveBoxOpen, 0x020085DC: asks whether to go on or to leave, over the game. */
void LeaveBoxOpen(void) {
  s32 i;
  u16 *at;
  u8 *from;

  GARDEN_FILL16(0, (void *)BG_MAP(24), 0x800);
  LZ77UnCompWram(gUnknown_0200FDCC, gUnknown_03007000);
  at = GAME_MAP(0, 0);
  from = gUnknown_03007000;
  for (i = 0; i < 6; i++) {
    CpuSet(from, at, 12);
    at += 32;
    from += 24;
  }
  LAYER_SHOW(0, 0xC0, 0xC8);
  gUnknown_03000DF4 = 0;
  gUnknown_03000DF5 = 0;
  LeaveBoxDraw();
  GardenSongsStop();
  GardenSongStart(14);
}

/** LeaveBoxRun, 0x02008678: a frame of the box: 1 to leave, 2 to go on, or 0 while it asks. */
s32 LeaveBoxRun(void) {
  s32 answer = 0;

  if (++gUnknown_03000DF4 == 60) {
    gUnknown_03000DF4 = 0;
    LeaveBoxDraw();
  } else if (gUnknown_03000DF4 == 30) {
    LeaveBoxDraw();
  }
  if (gUnknown_03000DF5 == 0) {
    if (DPAD_DOWN & gGardenInput.pressed) {
      gUnknown_03000DF5 = 1;
      LeaveBoxDraw();
      GardenSongStart(11);
    }
  } else if (DPAD_UP & gGardenInput.pressed) {
    gUnknown_03000DF5 = 0;
    LeaveBoxDraw();
    GardenSongStart(11);
  }
  if ((A_BUTTON | START_BUTTON) & gGardenInput.pressed) {
    GardenSongStart(12);
    answer = gUnknown_03000DF5 != 0 ? 1 : 2;
  } else if (B_BUTTON & gGardenInput.pressed) {
    GardenSongStart(13);
    answer = 2;
  }
  if (answer != 0) REG_WRITE16(0x000, REG_READ16(0x000) & ~0x100);
  return answer;
}

/** ShowGameOver, 0x02008744: GAME OVER from the next frame. */
void ShowGameOver(void) {
  gUnknown_03000DF6 = SHOW_GAME_OVER;
  gUnknown_03000DF7 = 0;
}

/** ShowClear, 0x0200875C: CLEAR!. */
void ShowClear(void) {
  gUnknown_03000DF6 = SHOW_CLEAR;
  gUnknown_03000DF7 = 0;
}

/** ShowWait, 0x02008774: three seconds, or until A or START. */
void ShowWait(void) {
  gUnknown_03000DF6 = SHOW_WAIT;
  gUnknown_03000DF8 = 0;
}

/** ShowFadeIn, 0x0200878C: the screen comes from white. */
void ShowFadeIn(void) {
  gUnknown_03000DF6 = SHOW_FADE_IN;
  gUnknown_03000DF8 = 0;
  TIME(0x0200878C, 0x02008798, BACK, IW, IW);
}

/** ShowFadeOut, 0x020087A4: goes to white, and the music with it. */
void ShowFadeOut(void) {
  gUnknown_03000DF6 = SHOW_FADE_OUT;
  gUnknown_03000DF8 = 0;
  GardenSongFadeOut(gUnknown_03005800, 1);
}

/** ShowRun, 0x020087CC: a frame of any of them; 1 once a fade is over, or once CLEAR! has flashed. */
s32 ShowRun(void) {
  s32 over = 0;
  s32 i, j, y;
  s32 tile;

  switch (gUnknown_03000DF6) {
    case SHOW_NOTHING:
    default:
      over = 1;
      break;

    case SHOW_GAME_OVER:
      switch (gUnknown_03000DF7) {
        case 0:
          GARDEN_FILL16(0, (void *)BG_MAP(24), 0x800);
          tile = 0x5009;
          for (i = 0; i < 3; i++) {
            for (j = 0; j < 20; j++) ((u16 (*)[32])BG_MAP(24))[i][j] = tile++;
          }
          LAYER_SHOW(0, 0xF0, 0x18);
          gUnknown_03000DF7 = 1;
          gUnknown_03000DF8 = 0;
          GardenSongStart(23);
          break;
        case 1:
          y = 280 - gUnknown_03000DF8 * gUnknown_03000DF8 / 4;
          gUnknown_03000DF8++;
          if (y < 184) {
            y = 184;
            gUnknown_03000DF7 = 2;
            gUnknown_03000DF8 = 0;
          }
          REG_WRITE16(0x012, y);
          break;
        case 2: {
          s32 bounce = gUnknown_03000DF8 + 184;
          REG_WRITE16(0x012, bounce);
          if (++gUnknown_03000DF8 == 8) {
            REG_WRITE16(0x054, 0);
            REG_WRITE16(0x050, 0x81);
            gUnknown_03000DF7 = 3;
            gUnknown_03000DF8 = 0;
          }
          break;
        }
        case 3:
          REG_WRITE16(0x054, gUnknown_03000DF8);
          if (++gUnknown_03000DF8 == 16) gUnknown_03000DF7 = 4;
          break;
        case 4:
          REG_WRITE16(0x054, gUnknown_03000DF8);
          if (--gUnknown_03000DF8 < 0) {
            REG_WRITE16(0x050, 0);
            ShowWait();
          }
          break;
      }
      break;

    case SHOW_CLEAR:
      switch (gUnknown_03000DF7) {
        case 0:
          GARDEN_FILL16(0, (void *)BG_MAP(24), 0x800);
          tile = 0x6045;
          for (i = 0; i < 3; i++) {
            for (j = 0; j < 13; j++) ((u16 (*)[32])BG_MAP(24))[i][j] = tile++;
          }
          LAYER_SHOW(0, 0xD0, 0x60);
          gUnknown_03000DF7 = 1;
          gUnknown_03000DF8 = 0;
          GardenSongStart(35);
          break;
        case 1:
          y = gUnknown_03000DF8 * gUnknown_03000DF8 / 4 + 96;
          gUnknown_03000DF8++;
          if (y > 184) {
            y = 184;
            gUnknown_03000DF7 = 2;
            gUnknown_03000DF8 = 0;
          }
          REG_WRITE16(0x012, y);
          break;
        case 2: {
          s32 bounce = gUnknown_03000DF8 + 184;
          REG_WRITE16(0x012, bounce);
          if (++gUnknown_03000DF8 == 8) {
            REG_WRITE16(0x054, 0);
            REG_WRITE16(0x050, 0x81);
            gUnknown_03000DF7 = 3;
            gUnknown_03000DF8 = 0;
          }
          break;
        }
        case 3:
          REG_WRITE16(0x054, gUnknown_03000DF8);
          if (++gUnknown_03000DF8 == 16) gUnknown_03000DF7 = 4;
          break;
        case 4:
          REG_WRITE16(0x054, gUnknown_03000DF8);
          if (--gUnknown_03000DF8 < 0) {
            REG_WRITE16(0x050, 0);
            over = 1;
          }
          break;
      }
      break;

    case SHOW_WAIT:
      if (((A_BUTTON | START_BUTTON) & gGardenInput.pressed) || ++gUnknown_03000DF8 == 180) ShowFadeOut();
      break;

    case SHOW_FADE_OUT:
      REG_WRITE16(0x054, gUnknown_03000DF8);
      if (gUnknown_03000DF8 != 16) goto frame;
      goto faded;

    case SHOW_FADE_IN:
      REG_WRITE16(0x054, 16 - gUnknown_03000DF8);
      if (gUnknown_03000DF8 == 16) {
        REG_WRITE16(0x050, 0);
      faded:
        over = 1;
      }
    frame:
      if (gUnknown_03000DF8 == 0) REG_WRITE16(0x050, 0xBF);
      gUnknown_03000DF8++;
      break;
  }
  return over;
}
