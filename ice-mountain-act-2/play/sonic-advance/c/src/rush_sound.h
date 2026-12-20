// Sonic Rush's own sound effects (Nintendo DS), for the optional boost: a sequence from the player's Sonic Rush
// copy played the way the DS plays it (rush_sound.c). Nothing of Sonic Rush is in this repository.
#ifndef RUSH_SOUND_H
#define RUSH_SOUND_H
#include <stddef.h>
#include <stdint.h>

/** The SDK's sound tables as rush.js's soundTables finds them in the Sonic Rush copy's ARM7 and ARM9 programs.
 *  Returns 1 when all four were found. */
typedef struct { const int16_t *dBsq; const uint8_t *sine; const uint8_t *attack; const int16_t *decibel; } RushSoundTables;
int rush_sound_find_tables(const uint8_t *arm7, uint32_t arm7Size, const uint8_t *arm9, uint32_t arm9Size, RushSoundTables *out);
/** Opens the sound archive (.sdat) in memory for output at `rate` samples a second. Returns 1 when it reads as one. */
int rush_sound_open(const uint8_t *sdat, uint32_t size, const RushSoundTables *tables, int rate);
/** nitro.js startSeqArc(arc, index). */
void rush_sound_start(int arc, int index);
/** nitro.js render: ADDS the next `count` samples to left and right, in [-1, 1] times gain. */
void rush_sound_render(float *left, float *right, int count, double gain);

#endif
