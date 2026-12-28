// The kit's header as `match` gives it to the compiler the original was built with (../match.mjs, #2829), so a twin that
// includes "ps2.h" builds there as it is: the kit's own (kit/ps2/c/ps2.h), on stand-ins beside this file for the
// headers a compiler of 1999 hasn't, and each float sum of the kit's as the plain one, which that compiler makes the
// console's own instruction of. No build of a Dreamport sees any of it.
//
// match also builds a file with DREAMPORTS_FLOATS_APART, which leaves the kit's sums as calls: any float instruction
// still in a twin then is one its C does plainly, as a + b, which a Dreamport would round another way than the console.

#ifndef DREAMPORTS_MATCHING_PS2_H
#define DREAMPORTS_MATCHING_PS2_H

#include "../../../kit/ps2/c/ps2.h"

#ifndef DREAMPORTS_FLOATS_APART
#define ee_add(a, b) ((float)(a) + (float)(b))
#define ee_sub(a, b) ((float)(a) - (float)(b))
#define ee_mul(a, b) ((float)(a) * (float)(b))
#define ee_div(a, b) ((float)(a) / (float)(b))
#define ee_c_eq(a, b) ((float)(a) == (float)(b))
#define ee_c_lt(a, b) ((float)(a) < (float)(b))
#define ee_c_le(a, b) ((float)(a) <= (float)(b))
#define ee_to_int(value) ((int32_t)(float)(value))
#define ee_from_int(value) ((float)(int32_t)(value))
#define ee_neg(value) (-(float)(value))
#define ee_abs(value) __builtin_fabsf(value)
#endif

#endif
