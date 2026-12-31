// Secret Base act 2's own start.
#include "secret_base_act_2.h"
#include "stage_init.h"
#include "time.h"

/** StageInit_Zone2Act2, 0x0803DD88: Secret Base act 2's own start: its three background animations, and its song. */
void StageInit_Zone2Act2(void) {
  TIME(0x0803DD88, 0x0803DD98, 0x0800CF05);
  sub_800CF04(0x2000, 0x333, 0, NULL);
  TIME(0x0803DD9A, 0x0803DDA4, 0x0800CF05);
  sub_800CF04(0x2000, 0x34D, 0, NULL);
  TIME(0x0803DDA6, 0x0803DDB0, 0x0800CF05);
  sub_800CF04(0x2000, 0x351, 0, NULL);
  TIME(0x0803DDB2, 0x0803DDB6, 0x080977E5);
  m4aSongNumStart(15);
  TIME(0x0803DDB8, 0x0803DDBC, BACK);
}
