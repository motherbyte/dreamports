/* A file of the project's own for match's test on the PlayStation 2 (../ps2-match.mjs), which includes the kit's header
   as a game's twins do. The test writes each function's address where @ and its name stand. */
#include "ps2.h"

/* Cut, @Cut: float sums as a twin writes them, which the console cuts and so does the kit */
float Cut(float a, float b) { return ee_div(ee_sub(ee_mul(a, b), b), ee_add(a, 2.0f)); }

/* Below, @Below: a comparison and two conversions of the kit's */
int Below(float a, int b) { return ee_c_lt(a, ee_from_int(b)) ? ee_to_int(a) : b; }

/* Rounded, @Rounded: a sum written plainly, the same instruction as the kit's and another answer in a Dreamport */
float Rounded(float a, float b) { return a + b; }

/* Moved, @Moved: floats only moved, and one's sign changed, which any computer does the same */
void Moved(float *to, const float *from) { to[0] = from[1]; to[1] = -from[0]; }

/* Whole, @Whole: whole numbers of the sizes the kit's header names */
uint64_t Whole(uint32_t a, int16_t b, uint8_t c) { return (uint64_t)a + b * c; }
