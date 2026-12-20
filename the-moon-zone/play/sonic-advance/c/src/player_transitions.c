// What a character stops doing when an object of the stage takes them.
#include "stage_init.h"
#include "time.h"

#define MOVESTATE_20 0x20
#define MOVESTATE_100 0x100
#define MOVESTATE_SPINDASH 0x400
#define MOVESTATE_8000 0x8000
// two bits only Amy's moves set
#define MOVESTATE_AMY_MOVES 0x06000000
#define CHARACTER_TAILS 1
#define CHARACTER_AMY 3
// the sound of Tails's tails as he flies
#define SE_TAILS_FLYING 120

void m4aSongNumStop(u16 song);

/** Player_TransitionCancelFlyingAndBoost, 0x08046CB8: a character no longer spinning up a dash or doing the three
 *  things their own numbers count, as an object takes them, with Tails's flying sound stopped and Amy's two moves
 *  ended. */
void Player_TransitionCancelFlyingAndBoost(struct StagePlayer *p) {
  p->moveState &= ~MOVESTATE_20;
  p->moveState &= ~MOVESTATE_100;
  p->moveState &= ~MOVESTATE_SPINDASH;

  p->unk3D = 0;
  p->unk3E = 0;
  p->unk3F = 0;

  p->moveState &= ~MOVESTATE_8000;

  TIME(0x08046CB8, 0x08046CF0, p->character == CHARACTER_TAILS ? 0x08046CF3u : 0x08046CF9u, IW, IW, IW, IW, IW, IW,
       IW, IW);
  if (p->character == CHARACTER_TAILS) {
    TIME(0x08046CF2, 0x08046CF6, 0x080978B1u);
    m4aSongNumStop(SE_TAILS_FLYING);
  }

  TIME(0x08046CF8, 0x08046CFE, p->character == CHARACTER_AMY ? 0x08046D01u : 0x08046D09u, IW);
  if (p->character == CHARACTER_AMY) {
    p->moveState &= ~MOVESTATE_AMY_MOVES;
    TIME(0x08046D00, 0x08046D06, 0x08046D09u, IW, IW);
  }
  TIME(0x08046D08, 0x08046D0C, BACK);
}
