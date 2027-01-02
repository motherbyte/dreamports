// The Tiny Chao Garden's rock, paper, scissors: ten hands go round on a belt, and the player throws theirs at them.
#include "garden_games.h"
#include "division_time.h"

#define MY_HANDS 3
#define MY_OBJ 5                // the first of the player's hands' sprites
#define CURSOR_OBJ 8
#define BELT_HANDS 10
#define BELT_OBJ 9
#define CHAO_Y 47
#define HAND_BACK 0x30AF        // a hand's back
#define HANDS_MAP(x, y) (((u16 (*)[32])0x0600D000)[y][x])
// (for the console's time: the sprites' list, and eleven halfwords of a map)
#define OBJ 0x07000000
#define VIDEO11 0x06000000, 0x06000000, 0x06000000, 0x06000000, 0x06000000, 0x06000000, 0x06000000, 0x06000000, 0x06000000, \
    0x06000000, 0x06000000

// what the Chao does in the middle
enum { CHAO_LEFT, CHAO_RIGHT, CHAO_FRONT, CHAO_BACK, CHAO_LOOKS_LEFT, CHAO_LOOKS_RIGHT };
// what a hand on the belt does
enum { BELT_ROUND, BELT_BEATEN = 2, BELT_WON, BELT_GONE };
// what one of the player's does
enum {
  HAND_READY, HAND_THROWN, HAND_BEAT, HAND_TURNS_AWAY, HAND_SHRINKS, HAND_BOUNCES, HAND_LOST, HAND_COMES, HAND_TURNS,
  HAND_NONE
};
// and the game
enum { HANDS_SET_UP, HANDS_FADE_IN, HANDS_PLAY, HANDS_OVER, HANDS_FADE_OUT = 5 };

/** A hand on the belt. */
struct BeltHand {
  s8 state;
  s8 frame;
  s8 kind;                      // rock, paper or scissors
  s16 along;                    // how far along the belt, of 392 pixels
  s16 x;
  s16 y;
  s8 speedX;                    // once it's beaten
  s8 speedY;
};

/** One of the player's. */
struct MyHand {
  s8 state;
  s8 frame;
  s8 kind;
  s16 x;
  s16 y;
  s8 speedX;
  s8 speedY;
  s16 unused;                   // the console's compiler makes each a whole number of words
};

/** A sign that flashes. */
struct HandsSign {
  s8 row;
  s8 from;                      // the frames it's dark
  s8 period;                    // and in all
  s8 lit;
  s8 frame;
  s8 unused[3];
};

/** A hand's picture. */
struct HandPicture {
  u8 palette;
  u8 tile;
  u8 unused[2];
};

extern const u16 gUnknown_02011BDC[];                           // how wide a hand is as it turns
extern const struct HandPicture gUnknown_02011F78[];            // the belt's hands
extern const s8 gUnknown_02011F84[];                            // how near a hand hits, by how far down it is
extern const struct HandPicture gUnknown_02011FB4[];            // the player's
extern const u8 gUnknown_02010E94[], gUnknown_0200E988[], gUnknown_02010FA4[], gUnknown_0200F5A8[], gUnknown_020112F8[],
  gUnknown_0200F428[], gUnknown_020111EC[], gUnknown_02011424[], gUnknown_02011578[], gUnknown_0200F700[],
  gUnknown_020115E0[], gUnknown_02011BAC[];                     // the pictures, packed
extern s16 gUnknown_03000E70;   // the Chao's place
extern s16 gUnknown_03000E72;   // the frames until it does something else
extern s8 gUnknown_03000E74;
extern s8 gUnknown_03000E75;    // the seconds left
extern s8 gUnknown_03000E76;    // and the frames of the next
extern s8 gUnknown_03000E77;    // the last second heard
extern struct BeltHand gUnknown_03000E78[BELT_HANDS];
extern s8 gUnknown_03000EF0;    // the round
extern s8 gUnknown_03000EF1;    // how fast the belt goes
extern s8 gUnknown_03000EF2;    // the hands on it
extern s8 gUnknown_03000EF3;    // and those not beaten
extern struct MyHand gUnknown_03000EF8[MY_HANDS];
extern s8 gUnknown_03000F1C;    // the hands left to throw
extern s8 gUnknown_03000F1D;    // the number on the screen
extern s8 gUnknown_03000F1E;    // how far it has rolled
extern s8 gUnknown_03000F1F;
extern s8 gUnknown_03000F20;    // the hand the cursor is on
extern u8 gUnknown_03000F21;    // and where it is
extern s8 gUnknown_03000F22;    // whether the box that asks to leave is open
extern s8 gUnknown_03000F23;    // whether it may open
extern u32 gUnknown_03000F24;   // what the game does
extern s32 gUnknown_03000F28;
extern s32 gUnknown_03000F2C;
extern struct HandsSign gUnknown_03000F30;      // the time's sign
extern struct HandsSign gUnknown_03000F38;      // and the hands'

void MiddleStart(void);
void MiddleRun(void);
void SignLight(s32 row, s32 palette);
void SignRun(struct HandsSign *sign);
void ClockDraw(void);
void ClockStart(void);
void ClockSet(s32 seconds);
void ClockAdd(s32 seconds);
s32 ClockRun(void);
s32 BeltRound(void);
void BeltStart(void);
void BeltRun(void);
void StockDraw(void);
void StockRun(void);
void MyHandsStart(void);
void MyHandsRun(void);
void CursorStart(void);
void CursorRun(void);
void HandsStart(void);
void HandsLeave(void);

/** MiddleStart, 0x0200A4E4: the Chao stands inside the belt. */
void MiddleStart(void) {
  gUnknown_03000E70 = 80;
  gUnknown_03000E72 = 60;
  gUnknown_03000E74 = CHAO_FRONT;
  TIME(0x0200A4E4, 0x0200A4FC, 0x02008191, IW, IW, IW);
  ChaoPartsAt(0);
  TIME(0x0200A4FE, 0x0200A502, 0x020082FD);
  ChaoPartsBall(0x6C);
  TIME(0x0200A504, 0x0200A508, 0x02008285);
  ChaoPartsPicture(0);
  TIME(0x0200A50A, 0x0200A50E, 0x02008205);
  ChaoPartsTurn(0);
  TIME(0x0200A510, 0x0200A516, 0x02008325);
  ChaoPartsMove(80, CHAO_Y);
  TIME(0x0200A518, 0x0200A51A, BACK);
}

/** MiddleRun, 0x0200A528: a frame of it: it walks about, or stands for a while. */
void MiddleRun(void) {
  s32 x, to, picture;

  switch (gUnknown_03000E74) {
    case CHAO_LEFT:
      x = --gUnknown_03000E70;
      goto walks;
    case CHAO_RIGHT:
      x = ++gUnknown_03000E70;
    walks:
      ChaoPartsMove(x, CHAO_Y);
      switch ((gUnknown_03000E72 >> 3) & 3) {
        case 1:
          picture = 0x3F;
          break;
        case 3:
          picture = 0x48;
          break;
        default:
          picture = 0x36;
          break;
      }
      ChaoPartsPicture(picture);
      break;
  }
  if (--gUnknown_03000E72 != 0) return;
  gUnknown_03000E74 = GardenRandom() / 5462;
  switch (gUnknown_03000E74) {
    case CHAO_LEFT:
    case CHAO_RIGHT:
      do {
        to = GardenRandom() / 456 + 44;
      } while (to == gUnknown_03000E70);
      if (to < gUnknown_03000E70) {
        gUnknown_03000E74 = CHAO_LEFT;
        gUnknown_03000E72 = gUnknown_03000E70 - to;
        ChaoPartsTurn(0);
      } else {
        gUnknown_03000E74 = CHAO_RIGHT;
        gUnknown_03000E72 = to - gUnknown_03000E70;
        ChaoPartsTurn(1);
      }
      break;
    case CHAO_FRONT:
      ChaoPartsPicture(0);
      goto waits;
    case CHAO_BACK:
      ChaoPartsPicture(0x1B);
      goto waits;
    case CHAO_LOOKS_RIGHT:
      ChaoPartsTurn(1);
    case CHAO_LOOKS_LEFT:
      ChaoPartsPicture(0x36);
    waits:
      gUnknown_03000E72 = GardenRandom() / 182 + 60;
      break;
  }
  ChaoPartsMove(gUnknown_03000E70, CHAO_Y);
}

/** SignLight, 0x0200A6A0: a sign's 6 by 5 tiles in other colours. */
void SignLight(s32 row, s32 palette) {
  s32 i, j;

  palette <<= 12;
  TIME(0x0200A6A0, 0x0200A6AC, 0x0200A6AF);
  for (i = 0; i < 5; i++) {
    TIME(0x0200A6AE, 0x0200A6B8, 0x0200A6BB);
    for (j = 0; j < 6; j++) {
      ((u16 (*)[32])0x0600D82E)[row + i][j] = (0xFFF & ((u16 (*)[32])0x0600D82E)[row + i][j]) | palette;
      TIME(0x0200A6BA, 0x0200A6CA, j < 5 ? 0x0200A6BB : 0x0200A6CD, 0x06000000, 0x06000000);
    }
    TIME(0x0200A6CC, 0x0200A6D0, i < 4 ? 0x0200A6AF : 0x0200A6D3);
  }
  TIME(0x0200A6D2, 0x0200A6D6, BACK);
}

/** SignRun, 0x0200A6E0: a frame of it. */
void SignRun(struct HandsSign *sign) {
  s32 lit = 0;

  TIME(0x0200A6E0, 0x0200A6F6, sign->frame + 1 >= sign->period ? 0x0200A6F9 : 0x0200A6FB, IW, IW, IW);
  if (sign->frame + 1 >= sign->period) TIME(0x0200A6F8, 0x0200A6F8, 0x0200A6FB, IW);
  if (++sign->frame >= sign->period) sign->frame = 0;
  TIME(0x0200A6FA, 0x0200A704, sign->frame >= sign->from ? 0x0200A707 : 0x0200A709, IW, IW);
  if (sign->frame >= sign->from) {
    lit = 1;
    TIME(0x0200A706, 0x0200A706, 0x0200A709);
  }
  TIME(0x0200A708, 0x0200A70E, sign->lit != lit ? 0x0200A711 : 0x0200A723, IW);
  if (sign->lit != lit) {
    sign->lit = lit;
    TIME(0x0200A710, 0x0200A71A, lit ? 0x0200A71D : 0x0200A71F, IW, IW);
    if (lit) TIME(0x0200A71C, 0x0200A71C, 0x0200A71F);
    TIME(0x0200A71E, 0x0200A720, 0x0200A6A1);
    SignLight(sign->row, lit ? 8 : 1);
  }
  TIME(0x0200A722, 0x0200A724, BACK);
}

/** ClockDraw, 0x0200A728: the seconds, whose digits roll as each ends. */
void ClockDraw(void) {
  s32 step = gUnknown_03000E76;
  s32 seconds = gUnknown_03000E75;
  s32 ones;

  if (step >= 12) {
    step = 0;
    seconds++;
  }
  ones = seconds % 10;
#ifndef MATCHING
  TIME(0x0200A728, 0x0200A738, gUnknown_03000E76 >= 12 ? 0x0200A73B : 0x0200A73F, IW, IW);
  if (gUnknown_03000E76 >= 12) TIME(0x0200A73A, 0x0200A73C, 0x0200A73F);
  TIME(0x0200A73E, 0x0200A744, 0x0200E7A5);
  ModsiTime(0x0200E7A4, seconds, 10);
  TIME(0x0200A746, 0x0200A74E, 0x0200E70D);
  gba_clock_divsi3(0x0200E70C, seconds, 10, BACK);
  TIME(0x0200A750, 0x0200A756, ones == 9 ? 0x0200A759 : 0x0200A75B);
  if (ones == 9) TIME(0x0200A758, 0x0200A758, 0x0200A75B);
#endif
  TIME(0x0200A75A, 0x0200A75E, 0x02008015);
  DigitRoll(0x9E, seconds / 10, ones == 9 ? step : 0);
  TIME(0x0200A760, 0x0200A768, 0x02008015);
  DigitRoll(0x9C, ones, step);
  TIME(0x0200A76A, 0x0200A76E, BACK);
}

/** ClockStart, 0x0200A778: nothing. */
void ClockStart(void) { TIME(0x0200A778, 0x0200A778, BACK); }

/** ClockSet, 0x0200A77C: so many seconds. */
void ClockSet(s32 seconds) {
  gUnknown_03000E75 = seconds;
  gUnknown_03000E76 = 0;
  TIME(0x0200A77C, 0x0200A78A, 0x0200A729, IW, IW);
  ClockDraw();
  TIME(0x0200A78C, 0x0200A78E, BACK);
}

/** ClockAdd, 0x0200A798: so many more, to 99. */
void ClockAdd(s32 seconds) {
  s32 sum = gUnknown_03000E75 + seconds;

  if (sum >= 99) {
    sum = 99;
    gUnknown_03000E76 = 0;
  }
  gUnknown_03000E75 = sum;
  ClockDraw();
}

/** ClockRun, 0x0200A7C0: a frame less; whether the time is over. */
s32 ClockRun(void) {
  s32 over = 0;

  if (--gUnknown_03000E76 < 0) {
    gUnknown_03000E76 = 59;
    if (--gUnknown_03000E75 < 0) {
      gUnknown_03000E76 = 0;
      gUnknown_03000E75 = 0;
      over = 1;
    }
  }
  ClockDraw();
  return over;
}

/** BeltRound, 0x0200A800: the next round: ten hands by chance, 32 pixels apart, and the time they give. */
s32 BeltRound(void) {
  s32 i;

  gUnknown_03000EF0++;
  gUnknown_03000EF2 = BELT_HANDS;
  gUnknown_03000EF3 = BELT_HANDS;
  TIME(0x0200A800, 0x0200A818, 0x0200A81B, IW, IW, IW, IW);
  for (i = 0; i < BELT_HANDS; i++) {
    struct BeltHand *hand = &gUnknown_03000E78[i];
    s32 speed, kind;

    hand->state = BELT_ROUND;
    speed = gUnknown_03000EF1;
    hand->along = -(i * 32) - speed;
    TIME(0x0200A81A, 0x0200A832, 0x02001115, IW, IW, IW);
#ifdef MATCHING
    kind = GardenRandom() / 10923;
#else
    kind = GardenRandom();
    TIME(0x0200A834, 0x0200A83C, 0x0200E70D);
    gba_clock_divsi3(0x0200E70C, kind, 10923, BACK);
    kind /= 10923;
#endif
    hand->kind = kind;
    OBJ_TILE(i + BELT_OBJ) = (OBJ_TILE(i + BELT_OBJ) & 0xC00) | (gUnknown_02011F78[kind].palette << 12 | gUnknown_02011F78[kind].tile);
    OBJ_TILE(i + BELT_OBJ) = (OBJ_TILE(i + BELT_OBJ) & 0xF3FF) | 0x800;
    *(u16 *)&OBJ_WHERE(i + BELT_OBJ) |= 0x200;
    TIME(0x0200A83E, 0x0200A882, i < BELT_HANDS - 1 ? 0x0200A81B : 0x0200A885, IW, OBJ, EW, EW, OBJ, OBJ, OBJ);
  }
  TIME(0x0200A884, 0x0200A88E, gUnknown_03000EF0 == 0 ? 0x0200A891 : 0x0200A8BD, IW);
  if (gUnknown_03000EF0 == 0) {
    TIME(0x0200A890, 0x0200A894, 0x0200A77D);
    ClockSet(30);
    TIME(0x0200A896, 0x0200A896, 0x0200A8C3);
  } else {
    TIME(0x0200A8BC, 0x0200A8C0, 0x0200A799);
    ClockAdd(10);
  }
  TIME(0x0200A8C2, 0x0200A8C6, BACK);
#ifndef MATCHING
  return 0;                     // the original says nothing
#endif
}

/** BeltStart, 0x0200A8C8: the first round. */
void BeltStart(void) {
  gUnknown_03000EF0 = -1;
  gUnknown_03000EF1 = 2;
  TIME(0x0200A8C8, 0x0200A8DC, 0x0200A801, IW, IW);
  BeltRound();
  TIME(0x0200A8DE, 0x0200A8E0, BACK);
}

/** BeltRun, 0x0200A8EC: a frame of the belt: each hand goes round it, or away once it's beaten. */
void BeltRun(void) {
  s32 i;

  for (i = 0; i < BELT_HANDS; i++) {
    struct BeltHand *hand = &gUnknown_03000E78[i];
    s32 frame = hand->frame++;

    switch (hand->state) {
      default:
      case BELT_ROUND:
        if (hand->along < 0 && hand->along + gUnknown_03000EF1 >= 0) {
          GardenSongStart(29);
          OBJ_WHERE(i + BELT_OBJ) &= OBJ_SHOWN;
        }
        hand->along += gUnknown_03000EF1;
        if (hand->along >= 0) {
          s32 along, x, y;

          if (hand->along > 392) hand->along -= 392;
          along = hand->along;
          if (along < 64) {
            x = 10;
            y = along + 8;
          } else if (along < 196) {
            x = along - 54;
            y = 72;
          } else if (along < 260) {
            x = 142;
            y = 268 - along;
          } else {
            x = 402 - along;
            y = 8;
          }
          hand->x = x;
          hand->y = y;
          OBJ_WHERE(i + BELT_OBJ) = (OBJ_WHERE(i + BELT_OBJ) & OBJ_PLACE) | (x << 16 | y);
        } else {
          *(u16 *)&OBJ_WHERE(i + BELT_OBJ) |= 0x200;
        }
        break;
      case BELT_BEATEN:
        if (frame == 0) OBJ_TILE(i + BELT_OBJ) = (OBJ_TILE(i + BELT_OBJ) & 0xF3FF) | 0x400;
        if (frame >= 30) {
          OBJ_TILE(i + BELT_OBJ) = (OBJ_TILE(i + BELT_OBJ) & 0xF3FF) | 0x800;
          *(u16 *)&OBJ_WHERE(i + BELT_OBJ) |= 0x200;
          hand->state = BELT_GONE;
          gUnknown_03000EF2--;
          RingsWin(gUnknown_03000EF0 / 2 + 1);
          GardenSongStart(24);
        }
        {
          s32 x = hand->x;
          s32 y = hand->y;

          if (x >= -32 && x < 240 && y >= -32 && y < 160) {
            x += hand->speedX;
            hand->x = x;
            y += hand->speedY;
            hand->y = y;
            OBJ_WHERE(i + BELT_OBJ) = (OBJ_WHERE(i + BELT_OBJ) & OBJ_PLACE) | ((x & 0x1FF) << 16 | (y & 0xFF));
          }
        }
        break;
      case BELT_WON:
        if (frame == 0) OBJ_TILE(i + BELT_OBJ) = (OBJ_TILE(i + BELT_OBJ) & 0xF3FF) | 0x400;
        if (frame >= 30) {
          OBJ_TILE(i + BELT_OBJ) = (OBJ_TILE(i + BELT_OBJ) & 0xF3FF) | 0x800;
          *(u16 *)&OBJ_WHERE(i + BELT_OBJ) |= 0x200;
          hand->state = BELT_GONE;
          gUnknown_03000EF2--;
        }
        switch (7 & frame) {
          case 0:
            *(u16 *)&OBJ_WHERE(i + BELT_OBJ) |= 0x200;
            break;
          case 3:
            OBJ_WHERE(i + BELT_OBJ) &= OBJ_SHOWN;
            break;
        }
        break;
      case BELT_GONE:
        break;
    }
  }
  if (gUnknown_03000EF2 == 0) BeltRound();
  if (gUnknown_03000EF3 <= 1) gUnknown_03000EF1 = 4;
  else gUnknown_03000EF1 = 2;
}

/** StockDraw, 0x0200AB54: how many hands are left. */
void StockDraw(void) {
#ifndef MATCHING
  TIME(0x0200AB54, 0x0200AB62, 0x0200E7A5, IW);
  ModsiTime(0x0200E7A4, gUnknown_03000F1D, 10);
#endif
  TIME(0x0200AB64, 0x0200AB74, 0x02008015, IW);
  DigitRoll(0x98, gUnknown_03000F1D % 10, gUnknown_03000F1E);
  TIME(0x0200AB76, 0x0200AB78, BACK);
}

/** StockRun, 0x0200AB84: the number rolls down to it. */
void StockRun(void) {
  TIME(0x0200AB84, 0x0200AB98, gUnknown_03000F1D != gUnknown_03000F1C ? 0x0200ABA7 : 0x0200AB9B, IW, IW, IW);
  if (gUnknown_03000F1D == gUnknown_03000F1C) TIME(0x0200AB9A, 0x0200ABA4, gUnknown_03000F1E != 0 ? 0x0200ABA7 : 0x0200ABD5, IW);
  if (gUnknown_03000F1D != gUnknown_03000F1C || gUnknown_03000F1E != 0) {
    if (++gUnknown_03000F1F == 2) {
      gUnknown_03000F1F = 0;
      if (--gUnknown_03000F1E < 0) {
        gUnknown_03000F1E = 11;
        gUnknown_03000F1D--;
      }
      StockDraw();
    }
  }
  TIME(0x0200ABD4, 0x0200ABD6, BACK);
}

/** MyHandsStart, 0x0200ABE8: three hands by chance at the bottom, and five to throw in all. */
void MyHandsStart(void) {
  s32 i;

  TIME(0x0200ABE8, 0x0200AC02, 0x0200AC05);
  for (i = 0; i < MY_HANDS; i++) {
    struct MyHand *hand = &gUnknown_03000EF8[i];
    s32 kind;

    hand->state = HAND_READY;
    hand->y = 116;
    TIME(0x0200AC04, 0x0200AC12, 0x02001115, IW, IW);
#ifdef MATCHING
    kind = GardenRandom() / 10923;
#else
    kind = GardenRandom();
    TIME(0x0200AC14, 0x0200AC1C, 0x0200E70D);
    gba_clock_divsi3(0x0200E70C, kind, 10923, BACK);
    kind /= 10923;
#endif
    hand->kind = kind;
    OBJ_WHERE(i + MY_OBJ) = (OBJ_WHERE(i + MY_OBJ) & OBJ_PLACE) | ((i * 64 + 12) << 16 | hand->y);
    OBJ_TILE(i + MY_OBJ) = (OBJ_TILE(i + MY_OBJ) & 0xC00) | (gUnknown_02011FB4[kind].palette << 12 | gUnknown_02011FB4[kind].tile);
    OBJ_WHERE(i + MY_OBJ) &= OBJ_SHOWN;
    OBJ_SIZE(i, 0) = 0x100;
    OBJ_SIZE(i, 1) = 0;
    OBJ_SIZE(i, 2) = 0;
    OBJ_SIZE(i, 3) = 0x100;
    TIME(0x0200AC1E, 0x0200AC78, i < MY_HANDS - 1 ? 0x0200AC05 : 0x0200AC7B, IW, OBJ, IW, OBJ, OBJ, EW, EW, OBJ, OBJ, OBJ, OBJ,
         OBJ, OBJ);
  }
  gUnknown_03000F1C = 5;
  gUnknown_03000F1D = 5;
  gUnknown_03000F1E = 0;
  gUnknown_03000F1F = 0;
  TIME(0x0200AC7A, 0x0200AC90, 0x0200AB55, IW, IW, IW, IW);
  StockDraw();
  TIME(0x0200AC92, 0x0200AC9E, BACK);
}

/** MyHandsRun, 0x0200ACCC: a frame of the player's hands. One thrown goes up until it meets one on the belt. If it wins, the
 *  other flies off; if they draw, it does itself; and if it loses, both blink away. Then the next one comes. */
void MyHandsRun(void) {
  s32 i;

  for (i = 0; i < MY_HANDS; i++) {
    struct MyHand *hand = &gUnknown_03000EF8[i];
    s32 obj = i + MY_OBJ;
    s32 frame = hand->frame++;

    switch (hand->state) {
      case HAND_READY:
      case HAND_NONE:
        break;
      case HAND_THROWN:
        hand->y -= 4;
        *(u16 *)&OBJ_WHERE(obj) = (0xFF00 & *(u16 *)&OBJ_WHERE(obj)) | (hand->y & 0xFF);
        if (hand->y < -32) {
          hand->state = HAND_COMES;
          if (--gUnknown_03000F1C >= MY_HANDS) {
            hand->state = HAND_COMES;
          } else {
            hand->state = HAND_NONE;
            *(u16 *)&OBJ_WHERE(obj) |= 0x200;
          }
          hand->frame = 0;
        } else {
          s32 x = i * 64 + 12;
          s32 y = hand->y;
          s32 kind = hand->kind + 2;
          s32 j;

          for (j = 0; j < BELT_HANDS; j++) {
            struct BeltHand *other = &gUnknown_03000E78[j];

            if (other->state == BELT_ROUND && other->along >= 0) {
              s32 down = other->y - y;

              if (down >= -25 && down <= 21) {
                s32 near = gUnknown_02011F84[down + 25];
                s32 across = other->x - x;

                if (across >= -near && across < near) {
                  s32 angle;

                  switch (kind - other->kind) {
                    default:
                    case 0:
                    case 3:
                      hand->state = HAND_BOUNCES;
                      angle = ArcTan2(across, down) ^ 0x8000;
                      hand->speedX = GameCos(angle, 0x4000) / 2048;
                      hand->speedY = GameCos(angle + 0xC000, 0x4000) / 2048;
                      hand->x = x;
                      GardenSongStart(13);
                      break;
                    case 1:
                    case 4:
                      hand->state = HAND_BEAT;
                      other->state = BELT_BEATEN;
                      gUnknown_03000EF3--;
                      angle = ArcTan2(across, down);
                      other->speedX = GameCos(angle, 0x4000) / 2048;
                      other->speedY = GameCos(angle + 0xC000, 0x4000) / 2048;
                      GardenSongStart(12);
                      break;
                    case 2:
                      hand->state = HAND_BEAT;
                      other->state = BELT_WON;
                      gUnknown_03000EF3--;
                      GardenSongStart(20);
                      break;
                  }
                  hand->frame = 0;
                  other->frame = 0;
                  break;
                }
              }
            }
          }
        }
        break;
      case HAND_BEAT:
        if (frame == 30) {
          hand->state = HAND_TURNS_AWAY;
          hand->frame = 0;
        }
        break;
      case HAND_TURNS_AWAY:
        if (frame < 10) {
          if (frame == 0) {
            OBJ_WHERE(obj) = (OBJ_WHERE(obj) & OBJ_SHOWN) | 0x100;
            OBJ_WHERE(obj) |= i << 25;
          }
          OBJ_SIZE(i, 0) = gUnknown_02011BDC[((frame << 7) + 10) / 20];
        } else if (frame < 20) {
          if (frame == 10) OBJ_TILE(obj) = (0xC00 & OBJ_TILE(obj)) | HAND_BACK;
          OBJ_SIZE(i, 0) = gUnknown_02011BDC[(((19 - frame) << 7) + 10) / 20];
        } else {
          hand->state = HAND_SHRINKS;
          hand->frame = 0;
        }
        break;
      case HAND_SHRINKS: {
        s32 x = i * 64 + 12;
        s32 y = hand->y;
        s32 size = 0x10000 / (0x100 - (frame << 7) / 20);

        OBJ_SIZE(i, 0) = size;
        OBJ_SIZE(i, 3) = size;
        OBJ_WHERE(obj) = (OBJ_WHERE(obj) & OBJ_PLACE)
          | (((x - 183) * (20 - frame) / 20 + 183) << 16 | (((y - 121) * (20 - frame) / 20 + 121) & 0xFF));
        if (frame == 20) {
          hand->state = HAND_COMES;
          hand->frame = 0;
        }
        break;
      }
      case HAND_BOUNCES: {
        s32 x = hand->x;
        s32 y = hand->y;

        if (x >= -32 && x < 240 && y >= -32 && y < 160) {
          x += hand->speedX;
          hand->x = x;
          y += hand->speedY;
          hand->y = y;
          OBJ_WHERE(obj) = (OBJ_WHERE(obj) & OBJ_PLACE) | ((x & 0x1FF) << 16 | (y & 0xFF));
        }
        goto away;
      }
      case HAND_LOST:
        switch (7 & frame) {
          case 0:
            *(u16 *)&OBJ_WHERE(obj) |= 0x200;
            break;
          case 3:
            OBJ_WHERE(obj) &= OBJ_SHOWN;
            break;
        }
      away:
        if (frame == 30) {
          if (--gUnknown_03000F1C >= MY_HANDS) {
            hand->state = HAND_COMES;
          } else {
            hand->state = HAND_NONE;
            *(u16 *)&OBJ_WHERE(obj) |= 0x200;
          }
          hand->frame = 0;
        }
        break;
      case HAND_COMES: {
        s32 x, size;

        if (frame == 0) {
          OBJ_TILE(obj) = (0xC00 & OBJ_TILE(obj)) | HAND_BACK;
          {
            OBJ_WHERE(obj) = (OBJ_WHERE(obj) & OBJ_SHOWN) | 0x100;
            OBJ_WHERE(obj) |= i << 25;
          }
        }
        x = i * 64 + 12;
        size = 0x10000 / ((frame << 7) / 20 + 0x80);
        OBJ_SIZE(i, 0) = size;
        OBJ_SIZE(i, 3) = size;
        OBJ_WHERE(obj) = (OBJ_WHERE(obj) & OBJ_PLACE)
          | (((x - 183) * frame / 20 + 183) << 16 | (-(frame * 5) / 20 + 121));
        if (frame == 20) {
          hand->state = HAND_TURNS;
          hand->frame = 0;
        }
        break;
      }
      case HAND_TURNS:
        if (frame < 10) {
          OBJ_SIZE(i, 0) = gUnknown_02011BDC[((frame << 7) + 10) / 20];
        } else if (frame < 20) {
          if (frame == 10) {
            s32 kind = GardenRandom() / 10923;

            // one time in four, one that beats a hand on the belt
            if (GardenRandom() < 0x2000) {
              s8 round[BELT_HANDS];
              s32 number = 0;
              s32 j;

              for (j = 0; j < BELT_HANDS; j++) {
                if (gUnknown_03000E78[j].state == BELT_ROUND) round[number++] = j;
              }
              if (number > 0) {
                j = round[GardenRandom() / ((number + 0x7FFE) / number)];
                kind = gUnknown_03000E78[j].kind + 2;
                if (kind > 2) kind -= 3;
              }
            }
            hand->kind = kind;
            OBJ_TILE(obj) = (0xC00 & OBJ_TILE(obj)) | (gUnknown_02011FB4[kind].palette << 12 | gUnknown_02011FB4[kind].tile);
          }
          OBJ_SIZE(i, 0) = gUnknown_02011BDC[(((19 - frame) << 7) + 10) / 20];
        } else {
          hand->state = HAND_READY;
          hand->y = 116;
          OBJ_WHERE(obj) &= OBJ_SHOWN;
        }
        break;
    }
  }
}

/** CursorStart, 0x0200B3B4: under the hand in the middle. */
void CursorStart(void) {
  gUnknown_03000F20 = 1;
  gUnknown_03000F21 = 76;
  OBJ_WHERE(CURSOR_OBJ) = (OBJ_WHERE(CURSOR_OBJ) & OBJ_PLACE) | (76 << 16 | 116);
  OBJ_WHERE(CURSOR_OBJ) &= OBJ_SHOWN;
  TIME(0x0200B3B4, 0x0200B3D2, BACK, IW, IW, OBJ, OBJ);
}

/** CursorRun, 0x0200B3EC: Left and Right move it, and A throws the hand it's under. */
void CursorRun(void) {
  u16 keys = gGardenInput.pressed;
  s32 at = gUnknown_03000F20;
  s32 x, to, apart;

  if ((DPAD_LEFT & keys) && at > 0) at--;
  if ((keys & DPAD_RIGHT) && at < MY_HANDS - 1) at++;
  gUnknown_03000F20 = at;
  x = gUnknown_03000F21;
  to = at * 64 + 12;
  apart = x - to;
  if (apart != 0) {
    if (apart >= -2 && apart <= 2) x = to;
    else if (apart > 32) x -= 16;
    else if (apart < -32) x += 16;
    else x = (x + to) / 2;
  }
  gUnknown_03000F21 = x;
  *(u16 *)0x07000042 = (0xFE00 & *(u16 *)0x07000042) | x;
  if (A_BUTTON & gGardenInput.pressed) {
    if (gUnknown_03000EF8[at].state == HAND_READY) {
      gUnknown_03000EF8[at].state = HAND_THROWN;
      GardenSongStart(29);
    }
  }
}

/** HandsStart, 0x0200B4A0: the game starts over. */
void HandsStart(void) {
  gUnknown_03000F22 = 0;
  gUnknown_03000F24 = HANDS_SET_UP;
  TIME(0x0200B4A0, 0x0200B4AC, BACK, IW, IW);
}

/** HandsLeave, 0x0200B4B8: the rings go to the garden, and the garden comes back. */
void HandsLeave(void) {
  TIME(0x0200B4B8, 0x0200B4BC, 0x0200816D);
  RingsKeep();
  TIME(0x0200B4BE, 0x0200B4C0, 0x0200B4A1);
  HandsStart();
  gGarden.frame = CODE(GardenReturn);
  TIME(0x0200B4C2, 0x0200B4CA, BACK, IW);
}

/** HandsInit, 0x0200B4D4: as the garden starts. */
void HandsInit(void) {
  TIME(0x0200B4D4, 0x0200B4D8, 0x0200B4A1);
  HandsStart();
  TIME(0x0200B4DA, 0x0200B4DC, BACK);
}

#ifndef MATCHING
/** Which way the time's sign flashes, in the console's time: the tests of how long is left. */
static void SignsTime(void) {
  s32 none = gUnknown_03000E75 == 0;

  TIME(0x0200B8BA, 0x0200B8C6, none ? 0x0200B8C9 : 0x0200B8FD, IW);
  if (none) {
    none = gUnknown_03000E76 == 0;
    TIME(0x0200B8C8, 0x0200B8D2, none ? 0x0200B8D5 : 0x0200B8FD, IW);
  }
  if (none) {
    TIME(0x0200B8D4, 0x0200B8DA, 0x0200B911, IW);
    return;
  }
  TIME(0x0200B8FC, 0x0200B902, gUnknown_03000E75 <= 2 ? 0x0200B905 : 0x0200B90D, IW);
  if (gUnknown_03000E75 <= 2) TIME(0x0200B904, 0x0200B90A, 0x0200B911, IW);
  else TIME(0x0200B90C, 0x0200B90E, 0x0200B911, IW);
}
#else
#define SignsTime()
#endif

/** HandsRun, 0x0200B4E0: a frame of the game. */
void HandsRun(void) {
  struct HandsSign *sign, *stock;

  TIME(0x0200B4E0, 0x0200B4EC, gUnknown_03000F22 != 0 ? 0x0200B4EF : 0x0200B527, IW);
  if (gUnknown_03000F22 != 0) {
    switch (LeaveBoxRun()) {
      case 1:
        gUnknown_03000F22 = 0;
        gUnknown_03000F23 = 0;
        gUnknown_03000F24 = HANDS_FADE_OUT;
        ShowFadeOut();
        break;
      case 2:
        gUnknown_03000F22 = 0;
        GardenSongsContinue();
        break;
    }
    return;
  }
  switch (gUnknown_03000F24) {
    case HANDS_SET_UP:
      TIME(0x0200B526, 0x0200B52C, 0x0200B531, IW);
      TIME(0x0200B530, 0x0200B538, 0x0200B55D, EW);
      REG_WRITE16(0x000, 0x1C40);
      TIME(0x0200B55C, 0x0200B576, 0x0200DB09, 0x04000000, IW);
      GARDEN_FILL16(0, (void *)0x0600C000, 0x2000);
      REG_WRITE16(0x054, 16);
      REG_WRITE16(0x050, 0xBF);
      TIME(0x0200B578, 0x0200B58C, 0x0200DB19, 0x04000054, 0x04000050);
      LZ77UnCompVram(gUnknown_02010E94, (void *)0x05000000);
      TIME(0x0200B58E, 0x0200B596, 0x0200DB19);
      LZ77UnCompVram(gUnknown_0200E988, (void *)0x06000000);
      TIME(0x0200B598, 0x0200B59E, 0x0200DB19);
      LZ77UnCompVram(gUnknown_02010FA4, (void *)0x06001300);
      TIME(0x0200B5A0, 0x0200B5A6, gGarden.language != 0 ? 0x0200B5A9 : 0x0200B5ED, IW);
      if (gGarden.language != 0) {
        TIME(0x0200B5A8, 0x0200B5AE, 0x0200DB19);
        LZ77UnCompVram(gUnknown_0200F5A8, (void *)0x06000F00);
        TIME(0x0200B5B0, 0x0200B5B6, 0x0200DB19);
        LZ77UnCompVram(gUnknown_020112F8, (void *)0x060019A0);
        TIME(0x0200B5B8, 0x0200B5B8, 0x0200B5FD);
      } else {
        TIME(0x0200B5EC, 0x0200B5F2, 0x0200DB19);
        LZ77UnCompVram(gUnknown_0200F428, (void *)0x06000F00);
        TIME(0x0200B5F4, 0x0200B5FA, 0x0200DB19);
        LZ77UnCompVram(gUnknown_020111EC, (void *)0x060019A0);
      }
      REG_WRITE16(0x00E, 0x1B03);
      REG_WRITE16(0x01C, 0);
      REG_WRITE16(0x01E, 0);
      TIME(0x0200B5FC, 0x0200B614, 0x0200DB19, 0x0400000E, 0x0400001C, 0x0400001E);
      LZ77UnCompVram(gUnknown_02011424, (void *)0x0600D800);
      REG_WRITE16(0x00C, 0x1A02);
      REG_WRITE16(0x018, 0);
      REG_WRITE16(0x01A, 0);
      // the rings, the time and the hands left: a picture and its digits
      HANDS_MAP(24, 3) = 0x7005;
      HANDS_MAP(25, 3) = 0x7006;
      HANDS_MAP(24, 4) = 0x7007;
      HANDS_MAP(25, 4) = 0x7008;
      HANDS_MAP(27, 3) = 0x2001;
      HANDS_MAP(27, 4) = 0x2002;
      HANDS_MAP(26, 3) = 0x2003;
      HANDS_MAP(26, 4) = 0x2004;
      HANDS_MAP(24, 9) = 0x10C9;
      HANDS_MAP(25, 9) = 0x10CA;
      HANDS_MAP(24, 10) = 0x10CB;
      HANDS_MAP(25, 10) = 0x10CC;
      HANDS_MAP(27, 9) = 0x209C;
      HANDS_MAP(27, 10) = 0x209D;
      HANDS_MAP(26, 9) = 0x209E;
      HANDS_MAP(26, 10) = 0x209F;
      HANDS_MAP(24, 16) = 0x10C5;
      HANDS_MAP(25, 16) = 0x10C6;
      HANDS_MAP(24, 17) = 0x10C7;
      HANDS_MAP(25, 17) = 0x10C8;
      HANDS_MAP(27, 16) = 0x2098;
      HANDS_MAP(27, 17) = 0x2099;
      TIME(0x0200B616, 0x0200B6DC, 0x0200DB19, 0x0400000C, 0x04000018, 0x0400001A, VIDEO11, VIDEO11);
      LZ77UnCompVram(gUnknown_02011578, (void *)0x05000220);
      TIME(0x0200B6DE, 0x0200B6E4, 0x0200DB19);
      LZ77UnCompVram(gUnknown_0200F700, (void *)0x06010000);
      TIME(0x0200B6E6, 0x0200B6EC, 0x0200DB19);
      LZ77UnCompVram(gUnknown_020115E0, (void *)0x06010DE0);
      TIME(0x0200B6EE, 0x0200B704, 0x0200DB09, IW);
      GARDEN_FILL16(0x2A0, (void *)0x07000000, 0x400);
      TIME(0x0200B706, 0x0200B70C, 0x0200DB19);
      LZ77UnCompVram(gUnknown_02011BAC, (void *)0x07000000);
      gUnknown_03000F24 = HANDS_FADE_IN;
      gUnknown_03000F2C = 0;
      gUnknown_03000F23 = 0;
      gUnknown_03000F30.row = 7;
      gUnknown_03000F30.lit = 0;
      gUnknown_03000F38.row = 14;
      gUnknown_03000F38.lit = 0;
      TIME(0x0200B70E, 0x0200B730, 0x02008095, IW, IW, IW, IW, IW, IW, IW);
      RingsClear();
      TIME(0x0200B732, 0x0200B734, 0x0200878D);
      ShowFadeIn();
      TIME(0x0200B736, 0x0200B738, 0x0200A4E5);
      MiddleStart();
      TIME(0x0200B73A, 0x0200B73C, 0x0200A779);
      ClockStart();
      TIME(0x0200B73E, 0x0200B740, 0x0200A8C9);
      BeltStart();
      TIME(0x0200B742, 0x0200B744, 0x0200ABE9);
      MyHandsStart();
      TIME(0x0200B746, 0x0200B748, 0x0200B3B5);
      CursorStart();
      TIME(0x0200B74A, 0x0200B74E, 0x0200C691);
      GardenSongStart(4);
      TIME(0x0200B750, 0x0200B750, 0x0200B871);
      break;
    case HANDS_FADE_IN:
      if (ShowRun() != 0) {
        gUnknown_03000F23 = 1;
        gUnknown_03000F24 = HANDS_PLAY;
        gUnknown_03000F28 = 0;
        gUnknown_03000F2C = 0;
      }
      break;
    case HANDS_PLAY:
      MiddleRun();
      BeltRun();
      MyHandsRun();
      CursorRun();
      if (gUnknown_03000F1C == 0 || (ClockRun() != 0 && gUnknown_03000EF3 > 0)) gUnknown_03000F24 = HANDS_OVER;
      break;
    case HANDS_OVER:
      ShowGameOver();
      gUnknown_03000F24 = HANDS_FADE_OUT;
      gUnknown_03000F23 = 0;
    case HANDS_FADE_OUT:
      BeltRun();
      if (ShowRun() != 0) HandsLeave();
      break;
  }
  TIME(0x0200B870, 0x0200B87A, gUnknown_03000F23 != 0 ? 0x0200B87D : 0x0200B893, IW);
  if (gUnknown_03000F23 != 0 && (START_BUTTON & gGardenInput.pressed)) {
    gUnknown_03000F22 = 1;
    LeaveBoxOpen();
  }
  TIME(0x0200B892, 0x0200B894, 0x020080C1);
  RingsRoll();
  TIME(0x0200B896, 0x0200B898, 0x0200AB85);
  StockRun();
  TIME(0x0200B89A, 0x0200B8AC, gUnknown_03000E77 != gUnknown_03000E75 ? 0x0200B8AF : 0x0200B8BB, IW, IW, IW);
  if (gUnknown_03000E77 != gUnknown_03000E75) {
    gUnknown_03000E77 = gUnknown_03000E75;
    TIME(0x0200B8AE, 0x0200B8B2, gUnknown_03000E75 <= 2 ? 0x0200B8B5 : 0x0200B8BB, IW);
    if (gUnknown_03000E75 <= 2) GardenSongStart(31);
  }
  SignsTime();
  sign = &gUnknown_03000F30;
  if (gUnknown_03000E75 == 0 && gUnknown_03000E76 == 0) {
    sign->from = 6;
    sign->period = 12;
  } else if (gUnknown_03000E75 <= 2) {
    sign->from = 15;
    sign->period = 30;
  } else {
    sign->from = 1;
    sign->period = 1;
  }
  TIME(0x0200B910, 0x0200B916, 0x0200A6E1, IW);
  SignRun(sign);
  TIME(0x0200B918, 0x0200B924, gUnknown_03000F1C == 0 ? 0x0200B927 : 0x0200B939, IW);
#ifndef MATCHING
  if (gUnknown_03000F1C == 0) TIME(0x0200B926, 0x0200B92C, 0x0200B93D, IW);
  else TIME(0x0200B938, 0x0200B93A, 0x0200B93D, IW);
#endif
  stock = &gUnknown_03000F38;
  if (gUnknown_03000F1C == 0) {
    stock->from = 6;
    stock->period = 12;
  } else {
    stock->from = 1;
    stock->period = 1;
  }
  TIME(0x0200B93C, 0x0200B942, 0x0200A6E1, IW);
  SignRun(stock);
  TIME(0x0200B944, 0x0200B94A, BACK);
}
