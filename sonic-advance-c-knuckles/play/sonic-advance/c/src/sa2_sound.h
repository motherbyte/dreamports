// Sonic Advance 2's own sound effects, for the optional extras that come from it: the player's Sonic Advance 2 copy's
// sound engine on a clock of its own (sa2_sound.c). Nothing of Sonic Advance 2 is in this repository.
#ifndef SONIC_ADVANCE_SA2_SOUND_H
#define SONIC_ADVANCE_SA2_SOUND_H
#ifndef MATCHING
#include <stdint.h>

/** Finds the engine's tables in the copy (all `size` bytes of it, kept from then on) and says whether every song up to
 *  `need` is there. */
int sa2_sound_load(const uint8_t *rom, uint32_t size, int need);
/** Whether the sound is where the output is made, so a song asked for now plays (sa2_sound_play). */
int sa2_sound_ready(void);
/** Asks for a song, which starts at the start of the engine's next frame where the sound runs. */
void sa2_sound_play(int song);
/** Where the sound runs (game_sound_mix): adds the next `count` samples at `rate` a second, times `gain`. */
void sa2_sound_mix(float *left, float *right, int count, int rate, double gain);

#endif
#endif
