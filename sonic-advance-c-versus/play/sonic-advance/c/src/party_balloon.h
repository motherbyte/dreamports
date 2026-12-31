// The twins of the party balloon, declared for the table that calls them by their addresses (main.c).
#ifndef PARTY_BALLOON_H
#define PARTY_BALLOON_H
#include "console.h"

struct MapEntity;

void CreateEntity_PartyBalloon(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_PartyBalloon(void);

#endif
