// The twins of the panel gates, declared for the table that calls them by their addresses (main.c).
#ifndef PANEL_GATE_H
#define PANEL_GATE_H
#include "console.h"

struct MapEntity;
struct Task;
struct Sprite;
struct PanelGate;

void CreateEntity_PanelGate_Vertical(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_PanelGate_Vertical(void);
void CreateEntity_PanelGate_Horizontal(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_PanelGate_Horizontal(void);
bool32 PanelGate_Vertical_MeetPlayers(struct PanelGate *gate, struct Sprite *s, s32 worldX, s32 worldY);
bool32 PanelGate_Horizontal_MeetPlayers(struct PanelGate *gate, struct Sprite *s, s32 worldX, s32 worldY);
void TaskDestructor_PanelGate(struct Task *t);

#endif
