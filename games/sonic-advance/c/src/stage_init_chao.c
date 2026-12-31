// The starts of the stages only multiplayer games play: the four courses of the Chao Hunt, and the game over one
// cartridge's.
#include "stage_init.h"
#include "core.h"

/** StageInit_ChaoHuntC, 0x0803DAF8: the Chao Hunt's course at Casino Paradise's pinball tables: its ten background
 *  animations, one of them started twice as the original does, and its song. */
void StageInit_ChaoHuntC(void) {
  sub_800CF04(0x2000, 816, 0, NULL);
  sub_800CF04(0x2000, 817, 0, NULL);
  sub_800CF04(0x2000, 818, 0, NULL);
  sub_800CF04(0x2000, 824, 0, NULL);
  sub_800CF04(0x2000, 825, 0, NULL);
  sub_800CF04(0x2000, 827, 0, NULL);
  sub_800CF04(0x2000, 827, 0, NULL);
  sub_800CF04(0x2000, 828, 0, NULL);
  sub_800CF04(0x2000, 843, 0, NULL);
  sub_800CF04(0x2000, 844, 0, NULL);
  m4aSongNumStart(16);
}

/** StageInit_ChaoHuntB, 0x0803DF8C: the Chao Hunt's course in the factory: its three background animations, and its
 *  song. */
void StageInit_ChaoHuntB(void) {
  sub_800CF04(0x2000, 819, 0, NULL);
  sub_800CF04(0x2000, 845, 0, NULL);
  sub_800CF04(0x2000, 849, 0, NULL);
  m4aSongNumStart(14);
}

/** StageInit_ChaoHuntD, 0x0803DFD0: the Chao Hunt's course in space: its eight background animations, and its song. */
void StageInit_ChaoHuntD(void) {
  sub_800CF04(0x2000, 829, 0, NULL);
  sub_800CF04(0x2000, 830, 0, NULL);
  sub_800CF04(0x2000, 831, 0, NULL);
  sub_800CF04(0x2000, 850, 0, NULL);
  sub_800CF04(0x2000, 851, 0, NULL);
  sub_800CF04(0x2000, 848, 0, NULL);
  sub_800CF04(0x2000, 846, 0, NULL);
  sub_800CF04(0x2000, 847, 0, NULL);
  m4aSongNumStart(23);
}
