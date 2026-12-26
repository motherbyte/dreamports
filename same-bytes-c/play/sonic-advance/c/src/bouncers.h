// The twins of the trampolines, the bounce blocks, the half pipes, the incline ramps, the waterfalls, the boosters, the wall poles and the forced slides, declared for the table that calls them by their addresses (main.c).
#ifndef BOUNCERS_H
#define BOUNCERS_H
#include "console.h"
#include "task.h"

struct MapEntity;
struct Sprite;
struct RedFlagPole;
struct StagePlayer;

// trampoline.c
void CreateEntity_Trampoline(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_Trampoline(void);
void Task_Trampoline1(void);
bool32 sub_8074FB0(struct Sprite *s, s16 worldX, s16 worldY);
void TaskDestructor_Trampoline(struct Task *t);

// bounce_block.c
void CreateEntity_BounceBlock(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_BounceBlock(void);
void Task_80752A4(void);
bool32 sub_80753D0(struct Sprite *s, s32 worldX, s32 worldY);
void TaskDestructor_BounceBlock(struct Task *t);

// half_pipe.c
void Task_HalfPipeStart(void);
void Task_HalfPipeEnd(void);
void sub_804D4A0(s32 x, s32 groundY, struct StagePlayer *p);
void CreateEntity_HalfPipeStart(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void CreateEntity_HalfPipeEnd(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);

// incline_ramp.c
void Task_InclineRamp(void);
void CreateEntity_InclineRamp(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);

// waterfall.c
void CreateEntity_Waterfall(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_Waterfall(void);
void Task_WaterfallZone5(void);
void TaskDestructor_Waterfall(struct Task *t);

// booster.c
void CreateEntity_Booster(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void CreateEntity_Booster_SlightLeft(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void CreateEntity_Booster_SlightRight(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void CreateEntity_Booster_Wall(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void CreateEntity_Booster_Steep(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void CreateEntity_Booster_Steep2(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_Booster(void);
void TaskDestructor_Booster(struct Task *t);

// red_flag_and_pole.c
void CreateEntity_WallPole_Left(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void CreateEntity_WallPole_Right(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_8077C5C(void);
void Task_8077D1C(void);
void Task_8077E9C(void);
bool32 sub_80781E4(struct RedFlagPole *pole, struct Sprite *s, s32 worldX, s32 worldY);
void TaskDestructor_RedFlag(struct Task *t);

// forced_slide.c
void CreateEntity_ForcedSlide(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_ForcedSlide(void);
void TaskDestructor_ForcedSlide(struct Task *t);

#endif
