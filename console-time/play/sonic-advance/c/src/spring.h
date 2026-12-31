// The twins of the springs and the layer toggles, declared for the table that calls them by their addresses (main.c).
#ifndef SPRING_H
#define SPRING_H
#include "console.h"
#include "task.h"

struct MapEntity;
struct Sprite;
struct StagePlayer;
struct Spring;
struct SpringDiagonal;

void CreateEntity_Spring_Normal_Up(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_Spring_Normal_Up(void);
void Task_8021BC0(void);
void CreateEntity_Spring_Normal_Down(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_Spring_Normal_Down(void);
void Task_8021E70(void);
void CreateEntity_Spring_Horizontal(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_Spring_Horizontal(void);
void Task_80220FC(void);
void CreateEntity_Spring_Big_Up(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_Spring_Big_Up(void);
void Task_8022354(void);
void CreateEntity_Spring_Small_Up(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_Spring_Small_Up(void);
void Task_8022594(void);
bool32 sub_8022640(struct Sprite *s, struct MapEntity *me, struct Spring *spring, struct StagePlayer *p);
bool32 sub_8022804(struct Sprite *s, struct MapEntity *me, struct Spring *spring, struct StagePlayer *p);
bool32 sub_80228D0(struct Sprite *s, struct MapEntity *me, struct Spring *spring, struct StagePlayer *p);
bool32 sub_8022AB4(struct Sprite *s, struct MapEntity *me, struct SpringDiagonal *spring, struct StagePlayer *p);
bool32 sub_8022E14(struct Sprite *s, struct MapEntity *me, struct SpringDiagonal *spring, struct StagePlayer *p);
void TaskDestructor_Spring(struct Task *t);

void Task_Toggle_PlayerLayer(void);
void CreateEntity_Toggle_PlayerLayer(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);

#endif
