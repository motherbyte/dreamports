// The twins of the goal, the spikes that hide and the checkpoints, declared for the table that calls them by their addresses (main.c).
#ifndef STAGE_GOAL_H
#define STAGE_GOAL_H
#include "console.h"
#include "task.h"

struct MapEntity;
struct Sprite;
struct StagePlayer;
struct Spikes;

// the goal (stage_goal.c)
void CreateEntity_StageGoal(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_StageGoal(void);
void Task_StageGoal2(void);
void Task_StageGoal3(void);
void Task_StageGoal4(void);
void Task_StageGoal5(void);
void Task_StageGoal6(void);
void Task_ShowResults(void);

// the act's results (stage_results.c)
struct ResultsVram;
u32 CreateStageResults(u32 ringCount, u32 courseTime);
void sub_8056FE4(struct ResultsVram *vram);
void Task_8057888(void);
void Task_8057B74(void);
void Task_8057C3C(void);
void Task_8057D30(void);
void Task_805803C(void);
void TaskDestructor_8058344(struct Task *t);

// the spikes (spikes.c), past those that point up
void CreateEntity_Spikes_Down(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_Spikes_Down(void);
void CreateEntity_Spikes_Horizontal(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_Spikes_Horizontal(void);
void CreateEntity_Spikes_HidingUp(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_Spikes_HidingUp(void);
void CreateEntity_Spikes_HidingDown(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_Spikes_HidingDown(void);
bool32 HidingSpikesHurtFromAbove(struct Sprite *s, struct MapEntity *me, struct Spikes *spikes, struct StagePlayer *p,
                                 bool32 *risen);
bool32 HidingSpikesHurtFromBelow(struct Sprite *s, struct MapEntity *me, struct Spikes *spikes, struct StagePlayer *p,
                                 bool32 *risen);
void TaskDestructor_Spikes(struct Task *t);

// the checkpoints (checkpoint.c)
void CreateEntity_Checkpoint(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_CheckpointMain(void);
void Task_Checkpoint1(void);
void Task_Checkpoint2(void);

#endif
