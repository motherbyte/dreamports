// Egg Snake, Cosmic Angel Zone's boss, its turret, projectile, and nine-segment bridge.
#ifndef EGG_SNAKE_H
#define EGG_SNAKE_H
#include "console.h"
#include "sprite.h"
#include "task.h"

struct MapEntity;
struct EggSnakeBridge;

void EggSnakeCheckHit(s16 x, s16 y);
void EggSnakeDrawAndFlash(void);
void EggSnakeSyncCockpitVariant(void);
void CreateEntity_EggSnake(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_EggSnakeIntro(void);
void Task_EggSnakeFight(void);
void EggSnakeStartDefeat(void);
void Task_EggSnakeDefeatFall(void);
void Task_EggSnakeDefeatWait(void);
void CreateEggSnakeTurret(void);
void EggSnakeTurretDraw(void);
void Task_EggSnakeTurret(void);
void CreateEggSnakeProjectile(void);
void Task_EggSnakeProjectile(void);
void CreateEggSnakeBridge(void);
void Task_EggSnakeBridgeInit(void);
void EggSnakeBridgeCreateSegments(struct EggSnakeBridge *bridge);
void Task_EggSnakeBridge(void);
void Task_EggSnakeBridgeSegment(void);
void TaskDestructor_EggSnakePart(struct Task *t);

#endif
