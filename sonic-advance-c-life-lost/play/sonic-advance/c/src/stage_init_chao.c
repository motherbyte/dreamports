// The starts of the stages only multiplayer games play: the four courses of the Chao Hunt, and the game over one
// cartridge's.
#include "stage_init.h"
#include "core.h"
#include "time.h"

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
  TIME(0x0803DF8C, 0x0803DF9C, 0x0800CF05u);
  sub_800CF04(0x2000, 819, 0, NULL);
  TIME(0x0803DF9E, 0x0803DFA8, 0x0800CF05u);
  sub_800CF04(0x2000, 845, 0, NULL);
  TIME(0x0803DFAA, 0x0803DFB4, 0x0800CF05u);
  sub_800CF04(0x2000, 849, 0, NULL);
  TIME(0x0803DFB6, 0x0803DFBA, 0x080977E5u);
  m4aSongNumStart(14);
  TIME(0x0803DFBC, 0x0803DFC0, BACK);
}

/** StageInit_ChaoHuntD, 0x0803DFD0: the Chao Hunt's course in space: its eight background animations, and its song. */
void StageInit_ChaoHuntD(void) {
  TIME(0x0803DFD0, 0x0803DFE0, 0x0800CF05u);
  sub_800CF04(0x2000, 829, 0, NULL);
  TIME(0x0803DFE2, 0x0803DFEC, 0x0800CF05u);
  sub_800CF04(0x2000, 830, 0, NULL);
  TIME(0x0803DFEE, 0x0803DFF8, 0x0800CF05u);
  sub_800CF04(0x2000, 831, 0, NULL);
  TIME(0x0803DFFA, 0x0803E004, 0x0800CF05u);
  sub_800CF04(0x2000, 850, 0, NULL);
  TIME(0x0803E006, 0x0803E010, 0x0800CF05u);
  sub_800CF04(0x2000, 851, 0, NULL);
  TIME(0x0803E012, 0x0803E01E, 0x0800CF05u);
  sub_800CF04(0x2000, 848, 0, NULL);
  TIME(0x0803E020, 0x0803E02A, 0x0800CF05u);
  sub_800CF04(0x2000, 846, 0, NULL);
  TIME(0x0803E02C, 0x0803E036, 0x0800CF05u);
  sub_800CF04(0x2000, 847, 0, NULL);
  TIME(0x0803E038, 0x0803E03C, 0x080977E5u);
  m4aSongNumStart(23);
  TIME(0x0803E03E, 0x0803E042, BACK);
}
