// The Kiki's throw, its bomb and the bomb's blast, declared for the table that calls their tasks by their addresses
// (main.c).
#ifndef KIKI_H
#define KIKI_H
#include "console.h"

struct Task;

void sa2__Task_8053A38(void);
void CreateKikiProjectile(s16 x, s16 y);
void Task_KikiProjMain(void);
void Task_KikiProjSplit(void);
void CreateKikiProjectilePiece(s16 x, s16 y);
void Task_ProjPieceMain(void);
void TaskDestructor_KikiProj(struct Task *t);

#endif
