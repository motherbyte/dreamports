// The twins of the Fireball's burst and its sparks, declared for the table that calls them by their addresses
// (main.c).
#ifndef FIREBALL_SPARKS_H
#define FIREBALL_SPARKS_H
#include "console.h"

void Task_FireballExtinguish(void);
void CreateFireballSparks(s16 screenX, s16 screenY);
void Task_FireballSpark(void);

#endif
