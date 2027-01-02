// The Tiny Chao Garden's card game: seven pairs on a board of 6 places by 5, which the Chao mixes up as it walks.
#include "garden_games.h"

#define BOARD_COLUMNS 6
#define BOARD_ROWS 5
#define CARDS 14
#define CARD_OBJ 11             // the first of the cards' sprites
#define CHAO_OBJ 6
#define CARDS_COLOUR(at) (((u16 *)0x05000000)[at])
#define CARDS_MAP ((void *)0x03007000)  // where a map is unpacked

// what the game does
enum {
  CARDS_SET_UP, CARDS_FADE_IN, CARDS_PRIZES, CARDS_DEAL, CARDS_TURN_DOWN, CARDS_MIX, CARDS_PICK, CARDS_CLEARED, CARDS_LOST,
  CARDS_FADE_OUT
};
// and what the cards picked do
enum { PICK_FIRST, PICK_SECOND, PICK_TURNS, PICK_MISTAKE, PICK_TURNS_BACK, PICK_PAIR, PICK_PRIZES, PICK_PAYS, PICK_NEXT };

/** A card picked. */
struct CardPicked {
  s8 card;
  s8 turned;                    // in thirtieths
  s8 column;
  s8 row;
  s8 prize;
  s8 unused[3];                 // the console's compiler makes each a whole number of words
};

struct CardPlace {
  s8 column;
  s8 row;
  s8 unused[2];
};

enum { WAY_UP, WAY_DOWN, WAY_LEFT, WAY_RIGHT };

extern const s16 gUnknown_02011BDC[];                           // how wide a card is as it turns
extern s8 gUnknown_03000E00[BOARD_ROWS][BOARD_COLUMNS];         // the card on each place, or -1
extern s8 gUnknown_03000E1E;    // the hand's place
extern s8 gUnknown_03000E1F;
extern s8 gUnknown_03000E20;    // whether it presses
extern s16 gUnknown_03000E22;   // where it is on the screen
extern s16 gUnknown_03000E24;
extern s8 gUnknown_03000E26;    // the mistakes
extern s8 gUnknown_03000E27;    // the Chao's place
extern s8 gUnknown_03000E28;
extern s8 gUnknown_03000E29;    // the places it has left to walk
extern s8 gUnknown_03000E2A;    // and before it turns
extern s16 gUnknown_03000E2C;   // the frames to the next place
extern s8 gUnknown_03000E2E;
extern s8 gUnknown_03000E2F;
extern u32 gUnknown_03000E30;   // the way it walks
extern s8 gUnknown_03000E38;   // the card it pushes, or -1
extern s8 gUnknown_03000E39;   // the frames it still pushes it
extern s16 gUnknown_03000E3A;   // where that card is
extern s16 gUnknown_03000E3C;
extern u32 gUnknown_03000E40;   // the way it goes
extern s16 gUnknown_03000E34;   // where the Chao is on the screen
extern s16 gUnknown_03000E36;
extern s8 gUnknown_03000E44;    // whether the box that asks to leave is open
extern s8 gUnknown_03000E45;    // whether it may open
extern u32 gUnknown_03000E48;   // what the game does
extern u32 gUnknown_03000E4C;   // what the cards picked do
extern s32 gUnknown_03000E50;   // the part of it
extern s32 gUnknown_03000E54;   // and the frame
extern struct CardPicked gUnknown_03000E58[2];
extern s8 gUnknown_03000E68;    // the pairs found
extern const struct CardPlace gUnknown_02011F00[18];            // the board's places: the outer ring's
extern const struct CardPlace gUnknown_02011F48[10];            // the inner ring's
extern const struct CardPlace gUnknown_02011F70[2];             // and the middle's
extern const u8 gUnknown_02011EF0[4][4];                        // a place's tiles
extern const u8 gUnknown_0200FE38[], gUnknown_0200E988[], gUnknown_0200FF30[], gUnknown_0200F5A8[], gUnknown_020102F0[],
  gUnknown_0200F428[], gUnknown_02010130[], gUnknown_020104E8[], gUnknown_02010558[], gUnknown_020105B8[],
  gUnknown_0200F700[], gUnknown_02010654[], gUnknown_02010E4C[]; // the pictures, packed

void CardTurn(s32 card, s32 turned);
void CardMove(s32 card, s32 x, s32 y);
void CardsDeal(void);
s32 HandX(void);
s32 HandY(void);
s32 HandSlide(s32 from, s32 to);
void HandHide(void);
void HandShow(void);
void HandDraw(void);
void HandStart(void);
void HandPress(s32 pressing);
void MistakesClear(void);
void MistakeDraw(s32 mistake, s32 lit);
void WalkerCount(void);
void WalkerStart(void);
void WalkerTurn(void);
void CardsStart(void);
void CardsLeave(void);

/** CardTurn, 0x02008B28: a card turned some thirtieths of the way from its back to its face. */
void CardTurn(s32 card, s32 turned) {
  s32 at = card + CARD_OBJ;

  if (turned <= 14) {
    OBJ_TILE(at) = (0xC00 & OBJ_TILE(at)) | 0x506F;
    if (turned == 0) {
      OBJ_WHERE(at) &= OBJ_SHOWN;
      return;
    }
    OBJ_SIZE(card, 0) = gUnknown_02011BDC[((turned << 7) + 15) / 30];
    OBJ_WHERE(at) = (OBJ_WHERE(at) & OBJ_SHOWN) | 0x100;
    OBJ_WHERE(at) |= card << 25;
  } else {
    OBJ_TILE(at) = (0xC00 & OBJ_TILE(at)) | (((card >> 2) + 2) << 12 | ((card >> 1) * 16 + 0x7F));
    if (turned == 29) {
      OBJ_WHERE(at) &= OBJ_SHOWN;
      return;
    }
    OBJ_SIZE(card, 0) = gUnknown_02011BDC[(((29 - turned) << 7) + 15) / 30];
    OBJ_WHERE(at) = (OBJ_WHERE(at) & OBJ_SHOWN) | 0x100;
    OBJ_WHERE(at) |= card << 25;
  }
}

/** CardMove, 0x02008C20: puts a card somewhere on the screen. */
void CardMove(s32 card, s32 x, s32 y) {
  OBJ_WHERE(card + CARD_OBJ) = (OBJ_WHERE(card + CARD_OBJ) & OBJ_PLACE) | (x << 16 | y);
}

/** CardsDeal, 0x02008C44: every card on a place by chance, showing its face. */
void CardsDeal(void) {
  s32 i, row, column;

  {
    s32 y, x;

    for (y = 0; y < BOARD_ROWS; y++) {
      for (x = 0; x < BOARD_COLUMNS; x++) gUnknown_03000E00[y][x] = -1;
    }
  }
  for (i = 0; i < CARDS; i++) {
    OBJ_SIZE(i, 0) = 0x100;
    OBJ_SIZE(i, 1) = 0;
    OBJ_SIZE(i, 2) = 0;
    OBJ_SIZE(i, 3) = 0x100;
    do {
      row = (GardenRandom() >> 7) % BOARD_ROWS;
      column = (GardenRandom() >> 7) % BOARD_COLUMNS;
    } while (gUnknown_03000E00[row][column] >= 0);
    gUnknown_03000E00[row][column] = i;
    CardMove(i, column * 32, row * 32);
    CardTurn(i, 29);
  }
}

/** HandX, 0x02008D08: where the hand's place is on the screen. */
s32 HandX(void) {
  s32 x = gUnknown_03000E1E * 32 + 20;

  if (gUnknown_03000E20 != 0) x--;
  return x;
}

/** HandY, 0x02008D30: the same, down it. */
s32 HandY(void) {
  s32 y = 0;

  if (gUnknown_03000E1F > 0) y = gUnknown_03000E1F * 32 - 8;
  if (gUnknown_03000E20 != 0) y += 4;
  return y;
}

/** HandSlide, 0x02008D5C: a frame nearer: 16 pixels from far, and half the way from near. */
s32 HandSlide(s32 from, s32 to) {
  s32 apart = from - to;

  if (apart != 0) {
    if (apart >= -4 && apart <= 4) from = to;
    else if (apart > 32) from -= 16;
    else if (apart < -32) from += 16;
    else from = (to + from) / 2;
  }
  return from;
}

/** HandHide, 0x02008D90: the hand goes. */
void HandHide(void) { *(u16 *)0x07000000 |= 0x200; }

/** HandShow, 0x02008DA4: and comes back. */
void HandShow(void) { *(u32 *)0x07000000 &= OBJ_SHOWN; }

/** HandDraw, 0x02008DB8: it slides to its place. */
void HandDraw(void) {
  gUnknown_03000E22 = HandSlide(gUnknown_03000E22, HandX());
  gUnknown_03000E24 = HandSlide(gUnknown_03000E24, HandY());
  *(u32 *)0x07000000 = (*(u32 *)0x07000000 & OBJ_PLACE) | (gUnknown_03000E22 << 16 | (0xFF & gUnknown_03000E24));
}

/** HandStart, 0x02008E10: in the middle of the board. */
void HandStart(void) {
  gUnknown_03000E20 = 0;
  gUnknown_03000E1E = 2;
  gUnknown_03000E1F = 2;
  gUnknown_03000E22 = HandX();
  gUnknown_03000E24 = HandY();
  HandDraw();
  *(u32 *)0x07000000 &= OBJ_SHOWN;
}

/** HandPress, 0x02008E60: whether it presses. */
void HandPress(s32 pressing) { gUnknown_03000E20 = pressing; }

/** MistakesClear, 0x02008E6C: none yet. */
void MistakesClear(void) { gUnknown_03000E26 = 0; }

/** MistakeDraw, 0x02008E78: the sign of a mistake, with its cross or without. */
void MistakeDraw(s32 mistake, s32 lit) {
  s32 i, j;
  u16 (*at)[32] = (u16 (*)[32])(0x0600CC76 - mistake * 192);
  s32 tile = lit ? 0xC4 : 0xBB;

  for (i = 0; i < 3; i++) {
    for (j = 0; j < 3; j++) at[i][j] = tile++ | 0x2000;
  }
}

/** WalkerCount, 0x02008EBC: how many places the Chao walks before it turns: at most to the board's edge. */
void WalkerCount(void) {
  s32 number = GardenRandom() >> 7;

  switch (gUnknown_03000E30) {
    case WAY_UP:
      gUnknown_03000E2A = (number * gUnknown_03000E28 >> 8) + 1;
      break;
    case WAY_DOWN:
      gUnknown_03000E2A = (number * (BOARD_ROWS - 1 - gUnknown_03000E28) >> 8) + 1;
      break;
    case WAY_LEFT:
      ChaoPartsTurn(0);
      gUnknown_03000E2A = (number * gUnknown_03000E27 >> 8) + 1;
      break;
    case WAY_RIGHT:
      ChaoPartsTurn(1);
      gUnknown_03000E2A = (number * (BOARD_COLUMNS - 1 - gUnknown_03000E27) >> 8) + 1;
      break;
  }
}

/** WalkerStart, 0x02008F50: the Chao comes in at one of the 22 places of the board's edge. */
void WalkerStart(void) {
  s32 from = (GardenRandom() >> 7) % 22;

  if (from < 6) {
    gUnknown_03000E30 = WAY_DOWN;
    gUnknown_03000E28 = 0;
    gUnknown_03000E27 = from;
  } else if (from < 12) {
    gUnknown_03000E30 = WAY_UP;
    gUnknown_03000E28 = BOARD_ROWS - 1;
    gUnknown_03000E27 = from - 6;
  } else if (from < 17) {
    gUnknown_03000E30 = WAY_RIGHT;
    gUnknown_03000E28 = from - 12;
    gUnknown_03000E27 = 0;
  } else {
    gUnknown_03000E30 = WAY_LEFT;
    gUnknown_03000E28 = from - 17;
    gUnknown_03000E27 = BOARD_COLUMNS - 1;
  }
  gUnknown_03000E29 = 15;
  gUnknown_03000E2C = 32;
  gUnknown_03000E2E = 0;
  ChaoPartsAt(CHAO_OBJ);
  ChaoPartsBall(0x6C);
  ChaoPartsMove(0, 160);
  ChaoPartsTurn(0);
  WalkerCount();
  gUnknown_03000E38 = -1;
  gUnknown_03000E2F = 0;
}

/** WalkerTurn, 0x02009048: it turns across, more likely towards the middle. */
void WalkerTurn(void) {
  s32 number = GardenRandom();

  switch (gUnknown_03000E30) {
    case WAY_UP:
    case WAY_DOWN:
      if (number * 5 < gUnknown_03000E27 << 15) gUnknown_03000E30 = WAY_LEFT;
      else gUnknown_03000E30 = WAY_RIGHT;
      break;
    case WAY_LEFT:
    case WAY_RIGHT:
      if (number * 4 < gUnknown_03000E28 << 15) gUnknown_03000E30 = WAY_UP;
      else gUnknown_03000E30 = WAY_DOWN;
      break;
  }
  WalkerCount();
}

/** CardsStart, 0x020090A8: the game starts over. */
void CardsStart(void) {
  gUnknown_03000E44 = 0;
  gUnknown_03000E48 = 0;
  TIME(0x020090A8, 0x020090B4, BACK, IW, IW);
}

/** CardsLeave, 0x020090C0: the rings go to the garden, and the garden comes back. */
void CardsLeave(void) {
  TIME(0x020090C0, 0x020090C4, 0x0200816D);
  RingsKeep();
  TIME(0x020090C6, 0x020090C8, 0x020090A9);
  CardsStart();
  gGarden.frame = CODE(GardenReturn);
  TIME(0x020090CA, 0x020090D2, BACK, IW);
}

/** CardsInit, 0x020090DC: as the garden starts. */
void CardsInit(void) {
  TIME(0x020090DC, 0x020090E0, 0x020090A9);
  CardsStart();
  TIME(0x020090E2, 0x020090E4, BACK);
}

#ifndef MATCHING
/** Which tiles a place of the board has, in the console's time: the tests of whether it's in a ring. */
static void CardsPlaceTime(s32 x, s32 y) {
  TIME(0x02009258, 0x0200925E, y >= 1 && y <= 3 ? 0x02009261 : 0x0200927B);
  if (y < 1 || y > 3) return;
  TIME(0x02009260, 0x02009262, x > 0 ? 0x02009265 : 0x0200927B);
  if (x <= 0) return;
  TIME(0x02009264, 0x02009266, x > 4 ? 0x0200927B : 0x02009269);
  if (x > 4) return;
  TIME(0x02009268, 0x0200926E, y != 2 ? 0x0200927B : 0x02009271);
  if (y != 2) return;
  TIME(0x02009270, 0x02009272, x <= 1 ? 0x0200927B : 0x02009275);
  if (x <= 1) return;
  TIME(0x02009274, 0x02009276, x > 3 ? 0x0200927B : 0x02009279);
  if (x > 3) return;
  TIME(0x02009278, 0x02009278, 0x0200927B);
}
#else
#define CardsPlaceTime(x, y)
#endif

/** CardsRun, 0x020090E8 to 0x0200A4A0: a frame of the game. */
void CardsRun(void) {
  TIME(0x020090E8, 0x020090FC, gUnknown_03000E44 != 0 ? 0x020090FF : 0x02009141, IW);
  if (gUnknown_03000E44 != 0) {
    switch (LeaveBoxRun()) {
      case 1:
        gUnknown_03000E44 = 0;
        gUnknown_03000E45 = 0;
        gUnknown_03000E48 = CARDS_FADE_OUT;
        ShowFadeOut();
        break;
      case 2:
        gUnknown_03000E44 = 0;
        GardenSongsContinue();
        break;
    }
    return;
  }
  switch (gUnknown_03000E48) {
    case CARDS_SET_UP: {
      s32 i, x, y;

      TIME(0x02009140, 0x02009148, 0x0200914F, IW);
      TIME(0x0200914E, 0x02009156, 0x02009189, EW);
      REG_WRITE16(0x000, 0x1E40);
      TIME(0x02009188, 0x020091A2, 0x0200DB09, 0x04000000, IW);
      GARDEN_FILL16(0, (void *)0x0600C000, 0x2000);
      REG_WRITE16(0x054, 16);
      REG_WRITE16(0x050, 0xBF);
      TIME(0x020091A4, 0x020091B8, 0x0200DB19, 0x04000054, 0x04000050);
      LZ77UnCompVram(gUnknown_0200FE38, (void *)0x05000000);
      TIME(0x020091BA, 0x020091C2, 0x0200DB19);
      LZ77UnCompVram(gUnknown_0200E988, (void *)0x06000000);
      TIME(0x020091C4, 0x020091CA, 0x0200DB19);
      LZ77UnCompVram(gUnknown_0200FF30, (void *)0x06001300);
      TIME(0x020091CC, 0x020091D2, gGarden.language != 0 ? 0x020091D5 : 0x02009219, IW);
      if (gGarden.language != 0) {
        TIME(0x020091D4, 0x020091DA, 0x0200DB19);
        LZ77UnCompVram(gUnknown_0200F5A8, (void *)0x06000F00);
        TIME(0x020091DC, 0x020091E2, 0x0200DB19);
        LZ77UnCompVram(gUnknown_020102F0, (void *)0x060019A0);
        TIME(0x020091E4, 0x020091E4, 0x02009229);
      } else {
        TIME(0x02009218, 0x0200921E, 0x0200DB19);
        LZ77UnCompVram(gUnknown_0200F428, (void *)0x06000F00);
        TIME(0x02009220, 0x02009226, 0x0200DB19);
        LZ77UnCompVram(gUnknown_02010130, (void *)0x060019A0);
      }
      REG_WRITE16(0x00E, 0x1B03);
      REG_WRITE16(0x01C, 0);
      REG_WRITE16(0x01E, 0);
      TIME(0x02009228, 0x02009242, 0x02009245, 0x0400000E, 0x0400001C, 0x0400001E);
      for (y = 0; y < BOARD_ROWS; y++) {
        TIME(0x02009244, 0x02009256, 0x02009259);
        for (x = 0; x < BOARD_COLUMNS; x++) {
          s32 i, j;
          s32 tile = 0x98;

          CardsPlaceTime(x, y);
          if (y >= 1 && y <= 3 && x >= 1 && x <= 4) {
            tile = 0xA1;
            if (y == 2 && x >= 2 && x <= 3) tile = 0xAA;
          }
          TIME(0x0200927A, 0x02009288, 0x0200928B);
          for (i = 0; i < 4; i++) {
            TIME(0x0200928A, 0x0200929E, 0x020092A1);
            for (j = 0; j < 4; j++) {
              ((u16 *)0x0600D800)[(y * 4 + i) * 32 + x * 4 + j] = gUnknown_02011EF0[i][j] + tile;
              TIME(0x020092A0, 0x020092AE, j < 3 ? 0x020092A1 : 0x020092B1, EW, 0x06000000);
            }
            TIME(0x020092B0, 0x020092B4, i < 3 ? 0x0200928B : 0x020092B7);
          }
          TIME(0x020092B6, 0x020092BA, x < BOARD_COLUMNS - 1 ? 0x02009259 : 0x020092BD);
        }
        TIME(0x020092BC, 0x020092C2, y < BOARD_ROWS - 1 ? 0x02009245 : 0x020092C5);
      }
      REG_WRITE16(0x00C, 0x1A02);
      REG_WRITE16(0x018, 0);
      REG_WRITE16(0x01A, 0);
      TIME(0x020092C4, 0x020092DE, 0x0200DB1D, 0x0400000C, 0x04000018, 0x0400001A);
      LZ77UnCompWram(gUnknown_020104E8, CARDS_MAP);
      TIME(0x020092E0, 0x020092E2, 0x020092E5);
      for (i = 0; i < 20; i++) {
        TIME(0x020092E4, 0x020092EC, 0x0200DB09);
        GARDEN_COPY16((u16 *)CARDS_MAP + i * 6, (u16 *)0x0600D030 + i * 32, 12);
        TIME(0x020092EE, 0x020092F6, i < 19 ? 0x020092E5 : 0x020092F9);
      }
      REG_WRITE16(0x00A, 0x1901);
      REG_WRITE16(0x014, 0);
      REG_WRITE16(0x016, 0);
      TIME(0x020092F8, 0x02009312, 0x0200DB1D, 0x0400000A, 0x04000014, 0x04000016);
      LZ77UnCompWram(gUnknown_02010558, CARDS_MAP);
      TIME(0x02009314, 0x02009316, 0x02009319);
      for (i = 0; i < 20; i++) {
        TIME(0x02009318, 0x02009320, 0x0200DB09);
        GARDEN_COPY16((u16 *)CARDS_MAP + i * 6, (u16 *)0x0600C830 + i * 32, 12);
        TIME(0x02009322, 0x0200932A, i < 19 ? 0x02009319 : 0x0200932D);
      }
      TIME(0x0200932C, 0x02009332, 0x0200DB19);
      LZ77UnCompVram(gUnknown_020105B8, (void *)0x05000240);
      TIME(0x02009334, 0x0200933A, 0x0200DB19);
      LZ77UnCompVram(gUnknown_0200F700, (void *)0x06010000);
      TIME(0x0200933C, 0x02009342, 0x0200DB19);
      LZ77UnCompVram(gUnknown_02010654, (void *)0x06010DE0);
      TIME(0x02009344, 0x0200935A, 0x0200DB09, IW);
      GARDEN_FILL16(0x2A0, (void *)0x07000000, 0x400);
      TIME(0x0200935C, 0x02009362, 0x0200DB19);
      LZ77UnCompVram(gUnknown_02010E4C, (void *)0x07000000);
      TIME(0x02009364, 0x02009366, 0x02008095);
      RingsClear();
      TIME(0x02009368, 0x0200936A, 0x0200878D);
      ShowFadeIn();
      gUnknown_03000E48 = CARDS_FADE_IN;
      gUnknown_03000E45 = 0;
      TIME(0x0200936C, 0x0200937C, 0x0200C691, IW, IW);
      GardenSongStart(4);
      TIME(0x0200937E, 0x02009380, 0x0200A4A1);
      break;
    }
    case CARDS_FADE_IN:
      if (ShowRun() != 0) {
        gUnknown_03000E45 = 1;
        gUnknown_03000E48 = CARDS_PRIZES;
        gUnknown_03000E50 = 0;
        gUnknown_03000E54 = 0;
      }
      break;
    case CARDS_PRIZES:
      // what the outer places pay, then the inner, then the middle: each comes up and flashes twice
      switch (gUnknown_03000E50) {
        case 0:
          OBJ_WHERE(3) = (OBJ_WHERE(3) & OBJ_PLACE) | (80 << 16 | 0);
          OBJ_WHERE(3) &= OBJ_SHOWN;
          gUnknown_03000E54 = 0;
          gUnknown_03000E50 = 1;
          break;
        case 2:
          OBJ_WHERE(4) = (OBJ_WHERE(4) & OBJ_PLACE) | (80 << 16 | 32);
          OBJ_WHERE(4) &= OBJ_SHOWN;
          gUnknown_03000E54 = 0;
          gUnknown_03000E50 = 3;
          break;
        case 4:
          OBJ_WHERE(5) = (OBJ_WHERE(5) & OBJ_PLACE) | (80 << 16 | 64);
          OBJ_WHERE(5) &= OBJ_SHOWN;
          gUnknown_03000E54 = 0;
          gUnknown_03000E50 = 5;
          break;
        case 1: {
          s32 frame = gUnknown_03000E54;

          gUnknown_03000E54 = frame + 1;
          switch (frame) {
            case 7:
            case 23:
              CARDS_COLOUR(2) = 0x7E07;
              CARDS_COLOUR(3) = 0x7EAF;
              CARDS_COLOUR(4) = 0x7F59;
              break;
            case 15:
            case 31:
              CARDS_COLOUR(2) = 0x7E8D;
              CARDS_COLOUR(3) = 0x7F35;
              CARDS_COLOUR(4) = 0x7FDD;
              break;
            case 47:
              gUnknown_03000E50 = 2;
              break;
          }
          break;
        }
        case 3: {
          s32 frame = gUnknown_03000E54;

          gUnknown_03000E54 = frame + 1;
          switch (frame) {
            case 7:
            case 23:
              CARDS_COLOUR(5) = 0x5439;
              CARDS_COLOUR(6) = 0x6CBF;
              CARDS_COLOUR(7) = 0x7E3F;
              break;
            case 15:
            case 31:
              CARDS_COLOUR(5) = 0x5CBD;
              CARDS_COLOUR(6) = 0x71BF;
              CARDS_COLOUR(7) = 0x7EDF;
              break;
            case 47:
              gUnknown_03000E50 = 4;
              break;
          }
          break;
        }
        case 5: {
          s32 frame = gUnknown_03000E54;

          gUnknown_03000E54 = frame + 1;
          switch (frame) {
            case 7:
            case 23:
              CARDS_COLOUR(8) = 0x1016;
              CARDS_COLOUR(9) = 0x001B;
              CARDS_COLOUR(10) = 0x21FD;
              break;
            case 15:
            case 31:
              CARDS_COLOUR(8) = 0x1018;
              CARDS_COLOUR(9) = 0x001E;
              CARDS_COLOUR(10) = 0x467E;
              break;
            case 47:
              *(u16 *)&OBJ_WHERE(3) |= 0x200;
              *(u16 *)&OBJ_WHERE(4) |= 0x200;
              *(u16 *)&OBJ_WHERE(5) |= 0x200;
              gUnknown_03000E48 = CARDS_DEAL;
              break;
          }
          break;
        }
      }
      break;
    case CARDS_DEAL:
      CardsDeal();
      gUnknown_03000E48 = CARDS_TURN_DOWN;
      gUnknown_03000E45 = 0;
      gUnknown_03000E50 = 0;
      break;
    case CARDS_TURN_DOWN:
      // the middle's cards turn, then the inner ring's, then the outer's
      switch (gUnknown_03000E50) {
        default:
          if (++gUnknown_03000E54 == 60) {
            gUnknown_03000E54 = 0;
            gUnknown_03000E50++;
          }
          break;
        case 1:
        case 3:
        case 5: {
          const struct CardPlace *place = gUnknown_02011F70;
          s32 places = 2;
          s32 turned = 29 - gUnknown_03000E54;
          s32 i;

          if (gUnknown_03000E50 == 5) {
            place = gUnknown_02011F00;
            places = 18;
          }
          if (gUnknown_03000E50 == 3) {
            place = gUnknown_02011F48;
            places = 10;
          }
          for (i = 0; i < places; place++, i++) {
            s32 card = gUnknown_03000E00[place->row][place->column];

            if (card >= 0) CardTurn(card, turned);
          }
          if (++gUnknown_03000E54 == 30) {
            gUnknown_03000E54 = 0;
            if (++gUnknown_03000E50 == 6) {
              gUnknown_03000E48 = CARDS_MIX;
              gUnknown_03000E50 = 0;
            }
          }
          break;
        }
      }
      break;
    case CARDS_MIX: {
      s32 x, y, picture;

      if (gUnknown_03000E50 == 0) {
        WalkerStart();
        gUnknown_03000E45 = 1;
        gUnknown_03000E50 = 1;
        gUnknown_03000E54 = 0;
      }
      if (gUnknown_03000E2F == 1) {
        // it looks at the card it pushes
        switch (gUnknown_03000E54) {
          case 0:
            GardenSongStart(17);
            ChaoPartsPicture(0x51);
            break;
          case 20:
            ChaoPartsPicture(0x5A);
            break;
          case 40:
            ChaoPartsPicture(0x63);
          case 60:
          case 80:
          case 100:
          case 120:
            ChaoPartsBall(0x6D);
            break;
          case 50:
          case 70:
          case 90:
          case 110:
          case 130:
            ChaoPartsBall(0x6E);
            break;
          case 150:
            ChaoPartsPicture(0x36);
            ChaoPartsBall(0x6C);
            break;
          case 190:
            gUnknown_03000E2F = 2;
            break;
        }
        if (gUnknown_03000E38 >= 0) {
          if (gUnknown_03000E54 >= 10 && gUnknown_03000E54 <= 39) CardTurn(gUnknown_03000E38, gUnknown_03000E54 - 10);
          if (gUnknown_03000E54 >= 150 && gUnknown_03000E54 <= 179) CardTurn(gUnknown_03000E38, 179 - gUnknown_03000E54);
        }
        gUnknown_03000E54++;
        break;
      }
      gUnknown_03000E2C--;
      switch (gUnknown_03000E50) {
        default:
        case 1:
          if (gUnknown_03000E2C == 0) {
            if (--gUnknown_03000E29 == 0) {
              gUnknown_03000E50 = 2;
            } else {
              if (--gUnknown_03000E2A == 0) WalkerTurn();
              switch (gUnknown_03000E30) {
                case WAY_UP:
                  gUnknown_03000E28--;
                  break;
                case WAY_DOWN:
                  gUnknown_03000E28++;
                  break;
                case WAY_LEFT:
                  gUnknown_03000E27--;
                  break;
                case WAY_RIGHT:
                  gUnknown_03000E27++;
                  break;
              }
              gUnknown_03000E2C = 32;
            }
          }
          if (gUnknown_03000E2C == 20) {
            s32 column = gUnknown_03000E27;
            s32 row = gUnknown_03000E28;
            s32 card = gUnknown_03000E00[row][column];
            s32 toColumn = column;
            s32 toRow = row;

            // one time in four or so, it pushes the card it stands on
            if (card >= 0 && GardenRandom() < 0x6000) {
              switch (gUnknown_03000E30) {
                case WAY_UP:
                  toRow = row - 1;
                  break;
                case WAY_DOWN:
                  toRow = row + 1;
                  break;
                case WAY_LEFT:
                  toColumn = column - 1;
                  break;
                case WAY_RIGHT:
                  toColumn = column + 1;
                  break;
              }
              if (toRow >= 0 && toRow < BOARD_ROWS && toColumn >= 0 && toColumn < BOARD_COLUMNS
                && gUnknown_03000E00[toRow][toColumn] < 0) {
                gUnknown_03000E38 = card;
                gUnknown_03000E3A = column * 32;
                gUnknown_03000E3C = row * 32;
                gUnknown_03000E39 = 32;
                gUnknown_03000E40 = gUnknown_03000E30;
                gUnknown_03000E00[toRow][toColumn] = card;
                gUnknown_03000E00[row][column] = -1;
              }
            }
          }
          break;
        case 2:
          if (gUnknown_03000E34 <= -32 || gUnknown_03000E34 >= 192 || gUnknown_03000E36 <= -32 || gUnknown_03000E36 >= 160) {
            ChaoPartsHide();
            gUnknown_03000E48 = CARDS_PICK;
            gUnknown_03000E4C = PICK_FIRST;
            HandStart();
            MistakesClear();
            gUnknown_03000E68 = 0;
            gUnknown_03000E45 = 1;
          }
          break;
      }
      if ((0xF & gUnknown_03000E2C) == 0) GardenSongStart(15);
      x = gUnknown_03000E27 * 32 + 4;
      y = gUnknown_03000E28 * 32 + 4;
      switch (gUnknown_03000E30) {
        default:
        case WAY_UP:
          y += gUnknown_03000E2C;
          picture = 0x1B;
          break;
        case WAY_DOWN:
          y -= gUnknown_03000E2C;
          picture = 0;
          break;
        case WAY_LEFT:
          x += gUnknown_03000E2C;
          picture = 0x36;
          break;
        case WAY_RIGHT:
          x -= gUnknown_03000E2C;
          picture = 0x36;
          break;
      }
      switch ((gUnknown_03000E2E >> 3) & 3) {
        case 1:
          picture += 9;
          break;
        case 3:
          picture += 18;
          break;
      }
      ChaoPartsPicture(picture);
      ChaoPartsMove(x, y);
      gUnknown_03000E2E++;
      gUnknown_03000E34 = x;
      gUnknown_03000E36 = y;
      if (gUnknown_03000E38 >= 0) {
        switch (gUnknown_03000E40) {
          case WAY_UP:
            gUnknown_03000E3C--;
            break;
          case WAY_DOWN:
            gUnknown_03000E3C++;
            break;
          case WAY_LEFT:
            gUnknown_03000E3A--;
            break;
          case WAY_RIGHT:
            gUnknown_03000E3A++;
            break;
        }
        CardMove(gUnknown_03000E38, gUnknown_03000E3A, gUnknown_03000E3C);
        if (--gUnknown_03000E39 == 0) {
          gUnknown_03000E38 = -1;
          gUnknown_03000E54 = 0;
        }
      }
      if (((A_BUTTON | B_BUTTON) & gGardenInput.pressed) && (gUnknown_03000E30 == WAY_LEFT || gUnknown_03000E30 == WAY_RIGHT)
        && gUnknown_03000E2F == 0) {
        gUnknown_03000E2F = 1;
        gUnknown_03000E54 = 0;
      }
      break;
    }
    case CARDS_PICK: {
      s32 i, card;

      switch (gUnknown_03000E4C) {
        case PICK_FIRST:
        case PICK_SECOND:
          if (DPAD_UP & gGardenInput.pressed) {
            if (--gUnknown_03000E1F < 0) gUnknown_03000E1F = BOARD_ROWS - 1;
            GardenSongStart(11);
          }
          if (DPAD_DOWN & gGardenInput.pressed) {
            if (++gUnknown_03000E1F >= BOARD_ROWS) gUnknown_03000E1F = 0;
            GardenSongStart(11);
          }
          if (DPAD_LEFT & gGardenInput.pressed) {
            if (--gUnknown_03000E1E < 0) gUnknown_03000E1E = BOARD_COLUMNS - 1;
            GardenSongStart(11);
          }
          if (DPAD_RIGHT & gGardenInput.pressed) {
            if (++gUnknown_03000E1E >= BOARD_COLUMNS) gUnknown_03000E1E = 0;
            GardenSongStart(11);
          }
          if (A_BUTTON & gGardenInput.pressed) {
            card = gUnknown_03000E00[gUnknown_03000E1F][gUnknown_03000E1E];
            if (card >= 0) {
              if (gUnknown_03000E4C == PICK_FIRST) {
                gUnknown_03000E58[0].card = card;
                gUnknown_03000E58[0].turned = 0;
                gUnknown_03000E58[0].column = gUnknown_03000E1E;
                gUnknown_03000E58[0].row = gUnknown_03000E1F;
                gUnknown_03000E4C = PICK_SECOND;
                GardenSongStart(29);
              } else if (card != gUnknown_03000E58[0].card) {
                struct CardPicked *picked = &gUnknown_03000E58[1];

                picked->card = card;
                picked->turned = 0;
                picked->column = gUnknown_03000E1E;
                picked->row = gUnknown_03000E1F;
                gUnknown_03000E4C = PICK_TURNS;
                GardenSongStart(29);
              }
            }
          }
          break;
        case PICK_TURNS:
          if (gUnknown_03000E58[1].turned == 30) {
            HandHide();
            gUnknown_03000E4C = PICK_MISTAKE;
            if (gUnknown_03000E58[0].card >> 1 == gUnknown_03000E58[1].card >> 1) {
              gUnknown_03000E4C = PICK_PAIR;
              GardenSongStart(27);
            } else {
              GardenSongStart(28);
            }
            gUnknown_03000E54 = 0;
          }
          break;
        case PICK_MISTAKE:
          switch (gUnknown_03000E54) {
            case 0:
              HandHide();
            case 40:
            case 80:
              MistakeDraw(gUnknown_03000E26, 1);
              break;
            case 20:
            case 60:
              MistakeDraw(gUnknown_03000E26, 0);
              break;
          }
          if (++gUnknown_03000E54 == 84) {
            gUnknown_03000E26++;
            gUnknown_03000E4C = PICK_TURNS_BACK;
          }
          break;
        case PICK_TURNS_BACK:
          if (gUnknown_03000E58[0].turned == 0) {
            if (gUnknown_03000E26 == 3) {
              gUnknown_03000E48 = CARDS_LOST;
              gUnknown_03000E50 = 0;
              gUnknown_03000E54 = 0;
            } else {
              HandShow();
              gUnknown_03000E4C = PICK_FIRST;
            }
          }
          break;
        case PICK_PAIR:
          // what each card pays grows from nothing over it
          if (gUnknown_03000E54 == 0) {
            s32 i;

            OBJ_SIZE(31, 0) = 0xFFFF;
            OBJ_SIZE(31, 3) = 0xFFFF;
            OBJ_SIZE(31, 1) = 0;
            OBJ_SIZE(31, 2) = 0;
            for (i = 0; i < 2; i++) {
              s32 at;
              struct CardPicked *picked;

              do {              // one time only, which keeps the original's registers
                s32 prize;

                at = i + 1;
                picked = &gUnknown_03000E58[i];
                prize = 1;
                if (picked->column >= 1 && picked->column <= 4 && picked->row >= 1 && picked->row <= 3) {
                  prize = 3;
                  if (picked->column >= 2 && picked->column <= 3 && picked->row >= 2 && picked->row <= 2) prize = 5;
                }
                picked->prize = prize;
                gUnknown_03000E00[picked->row][picked->column] = -1;
              } while (0);
              OBJ_TILE(at) = (0xFC00 & OBJ_TILE(at)) | (picked->prize * 4 + 0xEB);
              OBJ_WHERE(at) = (OBJ_WHERE(at) & OBJ_PLACE) | ((picked->column * 32 + 6) << 16 | picked->row * 32);
              OBJ_WHERE(at) &= OBJ_SHOWN;
              OBJ_WHERE(at) |= 0x3E000100;
            }
          } else {
            OBJ_SIZE(31, 0) = 0x1000 / gUnknown_03000E54;
            OBJ_SIZE(31, 3) = OBJ_SIZE(31, 0);
          }
          if (++gUnknown_03000E54 == 17) {
            OBJ_WHERE(1) &= OBJ_SHOWN;
            OBJ_WHERE(2) &= OBJ_SHOWN;
            gUnknown_03000E54 = 0;
            gUnknown_03000E4C = PICK_PRIZES;
          }
          break;
        case PICK_PRIZES: {
          // and flies to the rings
          s32 along = (gUnknown_03000E54 << 16) / 20;
          s32 i;

          for (i = 0; i < 2; i++) {
            s32 at = i + 1;
            s32 x = gUnknown_03000E58[i].column * 32 + 6;
            s32 y = gUnknown_03000E58[i].row * 32;
            s32 to = i == 0 ? 218 : 194;

            OBJ_WHERE(at) = (OBJ_WHERE(at) & OBJ_PLACE)
              | ((x + (along * (to - x) >> 16)) << 16 | (y + (along * (16 - y) >> 16)));
          }
          if (++gUnknown_03000E54 == 21) gUnknown_03000E4C = PICK_PAYS;
          break;
        }
        case PICK_PAYS:
          RingsWin(gUnknown_03000E58[0].prize + gUnknown_03000E58[1].prize);
          gUnknown_03000E4C = PICK_NEXT;
          GardenSongStart(24);
          break;
        case PICK_NEXT:
          if (++gUnknown_03000E68 == 7) {
            gUnknown_03000E48 = CARDS_CLEARED;
            gUnknown_03000E50 = 0;
          } else {
            HandShow();
            gUnknown_03000E4C = PICK_FIRST;
          }
          break;
      }
      switch (gUnknown_03000E4C) {
        case PICK_TURNS:
          if (gUnknown_03000E58[1].turned < 30) CardTurn(gUnknown_03000E58[1].card, gUnknown_03000E58[1].turned++);
        case PICK_SECOND:
          if (gUnknown_03000E58[0].turned < 30) CardTurn(gUnknown_03000E58[0].card, gUnknown_03000E58[0].turned++);
          break;
        case PICK_TURNS_BACK:
          for (i = 0; i < 2; i++) {
            struct CardPicked *picked = &gUnknown_03000E58[i];

            if (--picked->turned >= 0) CardTurn(picked->card, picked->turned);
          }
          break;
      }
      HandPress((u8)(A_BUTTON & gGardenInput.held));
      HandDraw();
      break;
    }
    case CARDS_CLEARED:
      // each mistake not made pays too
      if (gUnknown_03000E50 == 0) {
        gUnknown_03000E50 = 1;
        gUnknown_03000E45 = 0;
        ShowClear();
      }
      switch (gUnknown_03000E50) {
        case 1:
          if (ShowRun() != 0) {
            gUnknown_03000E50 = gUnknown_03000E26 + 2;
            gUnknown_03000E54 = 0;
          }
          break;
        case 2:
        case 3:
        case 4: {
          s32 frame = gUnknown_03000E54++;

          if (frame == 0) {
            GardenSongStart(24);
            MistakeDraw(gUnknown_03000E50 - 2, 1);
            RingsShow(gUnknown_03000E50 == 2 ? 30 : gUnknown_03000E50 == 3 ? 20 : 10);
          }
          if (frame == 40) {
            gUnknown_03000E54 = 0;
            gUnknown_03000E50++;
          }
          break;
        }
        case 5:
          ShowWait();
          gUnknown_03000E48 = CARDS_FADE_OUT;
          break;
      }
      break;
    case CARDS_LOST: {
      s32 turned, x, y;

      if (gUnknown_03000E50 == 0) {
        gUnknown_03000E50 = 1;
        ShowGameOver();
        gUnknown_03000E45 = 0;
      }
      if (++gUnknown_03000E54 == 58) gUnknown_03000E54 = 0;
      if (gUnknown_03000E54 < 29) turned = gUnknown_03000E54;
      else turned = 58 - gUnknown_03000E54;
      for (y = 0; y < BOARD_ROWS; y++) {
        for (x = 0; x < BOARD_COLUMNS; x++) {
          s32 card = gUnknown_03000E00[y][x];

          if (card >= 0) CardTurn(card, turned);
        }
      }
      if (ShowRun() != 0) CardsLeave();
      break;
    }
    case CARDS_FADE_OUT:
      if (ShowRun() != 0) CardsLeave();
      break;
  }
  TIME(0x0200A4A0, 0x0200A4AA, gUnknown_03000E45 != 0 ? 0x0200A4AD : 0x0200A4C3, IW);
  if (gUnknown_03000E45 != 0 && (START_BUTTON & gGardenInput.pressed)) {
    gUnknown_03000E44 = 1;
    LeaveBoxOpen();
  }
  TIME(0x0200A4C2, 0x0200A4C4, 0x020080C1);
  RingsRoll();
  TIME(0x0200A4C6, 0x0200A4D4, BACK);
}
