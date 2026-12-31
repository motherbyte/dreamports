// The twins of the moving spring, declared for the table that calls them by their addresses (main.c).
#ifndef MOVING_SPRING_H
#define MOVING_SPRING_H
#include "console.h"

struct MapEntity;
struct Sprite;
struct Task;
struct Box;
struct StagePlayer;
struct MovingSpring;

void CreateEntity_MovingSpring(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_MovingSpringMain(void);
void Task_MovingSpringSprung(void);
bool32 MovingSpringMeetPlayers(struct MovingSpring *spring, struct Sprite *s, s32 worldX, s32 worldY);
bool32 MovingSpringPushBeside(struct Sprite *s, s32 worldX, s32 worldY, struct Box *box, struct StagePlayer *p);
void TaskDestructor_MovingSpring(struct Task *t);

#endif
