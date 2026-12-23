// The twin of the red flag that faces left taking a character, declared for the table that calls it by its address
// (main.c).
#ifndef RED_FLAG_LEFT_H
#define RED_FLAG_LEFT_H
#include "console.h"

struct Sprite;
struct RedFlagPole;

bool32 sub_8077FA4(struct RedFlagPole *pole, struct Sprite *s, s32 worldX, s32 worldY);

#endif
