// A compiler's own header, which match's -nostdinc leaves out, for the kit's headers (ps2.h).
#ifndef DREAMPORTS_MATCHING_STDDEF_H
#define DREAMPORTS_MATCHING_STDDEF_H

typedef __SIZE_TYPE__ size_t;
typedef __PTRDIFF_TYPE__ ptrdiff_t;
#define NULL ((void *)0)

#endif
