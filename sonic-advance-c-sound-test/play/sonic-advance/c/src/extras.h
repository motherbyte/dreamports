// Optional Dreamport extras for Sonic Advance in C (Widescreen, Rush boost, Boost Mode, Mid-air tricks, Bug fixes).
// Never included by twin source files; hooked strictly from main.c outside MATCHING builds.
#ifndef SONIC_ADVANCE_EXTRAS_H
#define SONIC_ADVANCE_EXTRAS_H

#ifndef MATCHING
#include <stdint.h>

void sa_extras_init(void);
void sa_extras_before_step(uint16_t *keys);
void sa_extras_after_step(uint16_t raw_keys);

#endif
#endif
