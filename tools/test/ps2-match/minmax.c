/* A file of the project's own for match's test on the PlayStation 2 (../ps2-match.mjs), which includes the kit's header
   as a game's twins do: its smaller and larger of two floats become the console's MIN.S and MAX.S. The test writes each
   function's address where @ and its name stand. */
#include "ps2.h"

/* Low, @Low: the smaller of two floats */
float Low(float a, float b) { return ee_min(a, b); }

/* High, @High: the larger of two floats */
float High(float a, float b) { return ee_max(a, b); }

/* Mixed, @Mixed: the smaller of two floats, added to one plainly, so its plain sum still tells it apart */
float Mixed(float a, float b) { return ee_min(a, b) + a; }
