// A small part of the scene after the Egg X, which sets a count of the partner's.
#include "stage_init.h"

/** Player_UpdatePartnerPose, 0x08047278: the partner's own count that the scene after the Egg X uses, set to 360. */
void Player_UpdatePartnerPose(struct StagePlayer *p) {
  p->unk46 = 360;
}
