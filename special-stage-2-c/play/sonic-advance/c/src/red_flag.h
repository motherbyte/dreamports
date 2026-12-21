// The twins of the red flag, a pole a character running past grabs, swings round and is flung on from, declared for
// the table that calls them by their addresses (main.c).
#ifndef RED_FLAG_H
#define RED_FLAG_H
#include "console.h"

struct MapEntity;
struct Sprite;
struct RedFlagPole;

void CreateEntity_RedFlag(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_RedFlag(void);
void Task_8077760(void);
void Task_8077918(void);
bool32 sub_80780B4(struct RedFlagPole *pole, struct Sprite *s, s32 worldX, s32 worldY);

#endif
