// What the Tiny Chao Garden's two games share: the rings they give, the box that asks to leave, the words that drop in,
// and the Chao they draw, straight in the hardware's list of sprites.
#ifndef GARDEN_GAMES_H
#define GARDEN_GAMES_H
#include "garden.h"

#define RINGS_MOST 99999

// the hardware's list of sprites: where each is and how it shows, its picture, and the sizes some are drawn at
#define OBJ_WHERE(at) (*(u32 *)(0x07000000 + (at) * 8))
#define OBJ_TILE(at) (*(u16 *)(0x07000004 + (at) * 8))
#define OBJ_SIZE(of, number) (*(u16 *)(0x07000006 + (of) * 32 + (number) * 8))
#define OBJ_SHOWN 0xC1FFFCFF    // clears what hides it, turns it or gives it a size
#define OBJ_PLACE 0xFE00FF00    // clears where it is

s16 GameCos(s32 angle, s32 turn);
void DigitRoll(s32 tile, s32 digit, s32 step);
void RingsDraw(void);
void RingsClear(void);
void RingsRoll(void);
void RingsWin(s32 rings);
void RingsShow(s32 rings);
void RingsKeep(void);
void ChaoPartsAt(s32 first);
void ChaoPartsHide(void);
void ChaoPartsTurn(s32 turned);
void ChaoPartsPicture(s32 tile);
void ChaoPartsBall(s32 tile);
void ChaoPartsMove(s32 x, s32 y);
void LeaveBoxDraw(void);
void LeaveBoxOpen(void);
s32 LeaveBoxRun(void);
void ShowGameOver(void);
void ShowClear(void);
void ShowWait(void);
void ShowFadeIn(void);
void ShowFadeOut(void);
s32 ShowRun(void);
void CardsInit(void);
void CardsRun(void);
void HandsInit(void);
void HandsRun(void);

#endif
