// The rings the magnetic shield pulls in, declared for the rings manager that makes them and for the table that calls
// their task by its address (main.c).
#ifndef MAGNETIC_RING_H
#define MAGNETIC_RING_H
#include "console.h"

void CreateMagneticRing(s16 x, s16 y);
void Task_MagneticRing(void);

#endif
