// The start of the stage where players gather rings from one cartridge, the title's own: its background animations and
// its music.
#include "core.h"
#include "sprite.h"
#include "stage_init.h"
#include "task.h"

#define SONG_COLLECT_RINGS 53

/** StageInitCollectRings, 0x0803E060: the stage's four background animations, and its music. */
void StageInitCollectRings(void) {
  sub_800CF04(0x2000, 0x32E, 0, NULL);
  sub_800CF04(0x2000, 0x32F, 0, NULL);
  sub_800CF04(0x2000, 0x334, 1, NULL);
  sub_800CF04(0x2000, 0x334, 0, NULL);
  m4aSongNumStart(SONG_COLLECT_RINGS);
}
