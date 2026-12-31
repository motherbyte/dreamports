// Single-precision soft-float comparison routines from the original's libgcc.
#ifndef SOFTFLOAT_CMP_H
#define SOFTFLOAT_CMP_H

struct kit_float_parts;

int __fpcmp_parts_f(const struct kit_float_parts *a, const struct kit_float_parts *b);
int __ltsf2(unsigned int a, unsigned int b);

#endif
