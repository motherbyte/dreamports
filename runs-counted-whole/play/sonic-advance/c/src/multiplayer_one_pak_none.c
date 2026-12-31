// The way back to the one Game Pak menu's result screen with nothing played: every console's character, wins and rank as
// they start.
#include "multiplayer_one_pak.h"

extern u8 gUnknown_0300500C[MAX_PLAYERS];

/** ShowSinglePakResults, 0x0800FE80: every console's character, rounds won, rank and silence cleared, the link started,
 *  and the result screen shown for no round. */
void ShowSinglePakResults(void) {
  u32 i;

  for (i = 0; i < MAX_PLAYERS; i++) {
    gMultiplayerCharacters[i] = 0;
    gUnknown_0300500C[i] = 0;
    gMultiplayerRanks[i] = i;
    gMultiplayerMissingHeartbeats[i] = 0;
  }

  MultiSioStart();
  CreateMultiplayerSinglePakResultsScreen(0);
}
