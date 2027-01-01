// The player's sprites each frame: the animation its state picks, where it's drawn, its turn and flips, what's sent to
// the other players, and Tails's tails, in C.
#include "stage_init.h"
#include "time.h"
#include "time_calls.h"
#include "time_stage_player_sprite.h"

void m4aSongNumStop(u16 n);

#define ABS(value) ((value) < 0 ? -(value) : (value))
// an angle wrapped to one turn of 1024, kept in 16 bits as the original keeps it
#define WRAP_ANGLE(value) ({ s16 wrapped = (value) & 0x3FF; wrapped; })

/** What a player's sprite sends to the others each frame in multiplayer, and what comes back from each of them. */
struct PlayerSpriteSio {
  /* 0x00 */ u16 unk0;
  /* 0x02 */ s16 x;
  /* 0x04 */ s16 y;
  /* 0x06 */ u16 unk6;
  /* 0x08 */ u16 unk8;
  /* 0x0A */ u8 unkA;
  /* 0x0B */ u8 unkB;
  /* 0x0C */ u8 unkC;
  /* 0x0D */ u8 unkD;
};

/** Another player in multiplayer, as its task keeps it. */
struct PlayerSpriteOther {
  /* 0x00 */ struct Sprite s;
  /* 0x30 */ u8 filler30[0x2C];
  /* 0x5C */ u32 unk5C;
  /* 0x60 */ u8 filler60[4];
  /* 0x64 */ u8 unk64;
};

#ifdef MATCHING
struct PlayerSpriteSioBits {
  u16 baudRate : 2;
  u16 si : 1;
  u16 sd : 1;
  u16 id : 2;
  u16 error : 1;
  u16 enable : 1;
  u16 unused_11_8 : 4;
  u16 mode : 2;
  u16 ifEnable : 1;
  u16 unused_15 : 1;
  u16 data;
};
#define SPRITE_SIO_ID (((volatile struct PlayerSpriteSioBits *)0x04000128)->id)
#else
#define SPRITE_SIO_ID ((u32)((REG_READ16(REG_SIOCNT) >> 4) & 3))
#endif

extern const u16 sCharStateAnimInfo[][2];
extern const u16 gPlayerCharacterIdleAnims[];
extern u8 gOamMatrixIndex;
struct Task *CreateBrakingDustEffect(s32 x, s32 y);
void TransformSprite(struct Sprite *s, struct PlayerSpriteInfo *transform);
u16 ArcTan2(s32 x, s32 y);
void CreateAmyAttackHeartEffect(void);
void PlayerLand(struct StagePlayer *p);
void sa2__sub_802486C(struct StagePlayer *p, struct PlayerSpriteInfo *psi);

/** sa2__sub_802486C, 0x08045FD4: the animation and variant the player's state and character pick, how fast it plays,
 *  and its flips. */
void sa2__sub_802486C(struct StagePlayer *p, struct PlayerSpriteInfo *psi) {
  s32 speed;
  struct PlayerSprite2 *s = &psi->s;

  TIME(0x08045FD4, 0x08045FEC, (p->moveState & 0x20) ? 0x08045FEFu : 0x08046001u, IW);
  if (p->moveState & 0x20) {
    p->unk3E = 0;
    p->unk3F = 0;
    p->unk40 = 14;
    TIME(0x08045FEE, 0x08045FFE, 0x08046001u, IW, IW, IW);
  }

  p->anim = sCharStateAnimInfo[(s8)p->unk40][0];
  TIME(0x08046000, 0x08046020, (s8)p->unk40 <= 42 ? 0x08046023u : 0x08046039u, IW, ROM, IW, IW);
  if ((s8)p->unk40 < 43) {
    p->anim += gPlayerCharacterIdleAnims[p->character];
    TIME(0x08046022, 0x08046036, 0x08046039u, IW, ROM, IW);
  }
  p->variant = sCharStateAnimInfo[(s8)p->unk40][1];
  psi->s.animSpeed = 16;

#ifndef MATCHING
  TIME(0x08046038, 0x0804605C, p->speedGroundX != 0 ? 0x08046069u : 0x0804605Fu, IW, ROM, IW, IW, IW);
  if (p->speedGroundX == 0)
    TIME(0x0804605E, 0x08046066, (p->unk38 & 0xF3) != 0 ? 0x08046069u : 0x08046073u, IW);
#endif
  if (p->speedGroundX != 0 || (p->unk38 & 0xF3)) {
    p->unk46 = 360;
    TIME(0x08046068, 0x08046070, 0x08046073u, IW);
  }

#ifndef MATCHING
  TIME(0x08046072, 0x0804607A, (s8)p->unk40 == 16 ? 0x0804607Du : 0x0804607Fu, IW);
  if ((s8)p->unk40 == 16) {
    TIME(0x0804607C, 0x0804607C, 0x080461D1u);
  } else if ((s8)p->unk40 > 16) {
    TIME(0x0804607E, 0x08046080, 0x0804609Fu);
    if ((s8)p->unk40 > 26) {
      TIME(0x0804609E, 0x080460A0, 0x080460ADu);
      TIME(0x080460AC, 0x080460AE, (s8)p->unk40 == 85 ? 0x0804614Du : 0x080460B1u);
      if ((s8)p->unk40 != 85) TIME(0x080460B0, 0x080460B0, 0x08046203u);
    } else {
      TIME(0x0804609E, 0x080460A4, (s8)p->unk40 >= 24 ? 0x08046129u : 0x080460A7u);
      if ((s8)p->unk40 < 24) {
        TIME(0x080460A6, 0x080460A8, (s8)p->unk40 == 21 ? 0x0804614Du : 0x080460ABu);
        if ((s8)p->unk40 != 21) TIME(0x080460AA, 0x080460AA, 0x08046203u);
      }
    }
  } else {
    TIME(0x0804607E, 0x08046084, (s8)p->unk40 == 4 ? 0x080460E9u : 0x08046087u);
    if ((s8)p->unk40 != 4) {
      if ((s8)p->unk40 > 4) {
        TIME(0x08046086, 0x08046088, 0x08046099u);
        TIME(0x08046098, 0x0804609A, (s8)p->unk40 == 9 ? 0x08046165u : 0x0804609Du);
        if ((s8)p->unk40 != 9) TIME(0x0804609C, 0x0804609C, 0x08046203u);
      } else {
        TIME(0x08046086, 0x0804608C, (s8)p->unk40 == 0 ? 0x080460B3u : 0x0804608Fu);
        if ((s8)p->unk40 != 0) TIME(0x0804608E, 0x0804608E, 0x08046203u);
      }
    }
  }
#endif
  switch ((s8)p->unk40) {
    case 0:
      TIME(0x080460B2, 0x080460BE, (s16)p->unk46 != 0 ? 0x080460C1u : 0x080460C7u, IW, IW);
      if ((s16)p->unk46 != 0) {
        p->unk46--;
        TIME(0x080460C0, 0x080460C4, 0x08046203u, IW);
      } else {
        p->anim = gPlayerCharacterIdleAnims[p->character] + 1;
        p->variant = 0;
        TIME(0x080460C6, 0x080460E0, 0x08046203u, IW, ROM, IW, IW);
      }
      break;

    case 4:
      speed = p->speedGroundX;
      TIME(0x080460E8, 0x080460F0, speed >= 0 ? 0x080460F5u : 0x080460F3u, IW);
      if (speed < 0) TIME(0x080460F2, 0x080460F2, 0x080460F5u);
      TIME(0x080460F4, 0x080460F8, ABS(speed) >= 0x480 ? 0x080460FBu : 0x08046129u);
      if (ABS(speed) >= 0x480) {
        p->anim = gPlayerCharacterIdleAnims[p->character] + 5;
        p->variant = 0;
        s->animSpeed = 16;
        TIME(0x080460FA, 0x0804611E, 0x08046203u, IW, ROM, IW, IW, IW);
        break;
      }
      // falls through
    case 24:
    case 25:
    case 26:
      speed = p->speedGroundX;
      TIME(0x08046128, 0x08046130, speed >= 0 ? 0x08046135u : 0x08046133u, IW);
      if (speed < 0) TIME(0x08046132, 0x08046132, 0x08046135u);
      speed = ABS(speed) >> 4;
      if (speed >= 8) {
        if (speed > 16) {
          TIME(0x08046134, 0x0804613C, 0x0804613Fu);
          TIME(0x0804613E, 0x08046140, 0x08046145u);
          speed = 16;
        } else {
          TIME(0x08046134, 0x0804613C, 0x08046145u);
        }
      } else {
        TIME(0x08046134, 0x08046138, 0x08046143u);
        TIME(0x08046142, 0x08046142, 0x08046145u);
        speed = 8;
      }
      s->animSpeed = speed;
      TIME(0x08046144, 0x0804614A, 0x08046203u, IW);
      break;

    case 21:
    case 85:
      TIME(0x0804614C, 0x08046154, p->speedAirY >= -0x180 ? 0x08046157u : 0x08046203u, IW);
      if (p->speedAirY >= -0x180) {
        p->unk40 = 18;
        TIME(0x08046156, 0x0804615C, 0x08046203u, IW);
      }
      break;

    case 9:
      speed = p->speedGroundX;
      TIME(0x08046164, 0x0804616A, speed >= 0 ? 0x0804616Fu : 0x0804616Du, IW);
      if (speed < 0) TIME(0x0804616C, 0x0804616C, 0x0804616Fu);
      TIME(0x0804616E, 0x08046172, ABS(speed) < 0x180 ? 0x08046175u : 0x08046191u);
      if (ABS(speed) < 0x180) {
        p->anim = gPlayerCharacterIdleAnims[p->character] + 7;
        p->variant = 0;
        TIME(0x08046174, 0x0804618E, 0x08046191u, IW, ROM, IW, IW);
      }

      TIME(0x08046190, 0x0804619A, (gUnknown_03005120 & 3) == 0 ? 0x0804619Du : 0x08046203u, IW);
      if ((gUnknown_03005120 & 3) == 0) {
        s32 offsetY = p->unkF;
        TIME(0x0804619C, 0x080461AA, (gStageFlags & 0x80) ? 0x080461ADu : 0x080461AFu, IW, IW);
        if (gStageFlags & 0x80) {
          offsetY = -offsetY;
          TIME(0x080461AC, 0x080461AC, 0x080461AFu);
        }
        TIME(0x080461AE, 0x080461B6, 0x080461BDu, IW, IW);
        CreateBrakingDustEffect(p->x >> 8, (p->y >> 8) + offsetY);
        TIME(0x080461BC, 0x080461BC, 0x08046203u);
      }
      break;

    case 16:
      TIME(0x080461D0, 0x080461DA, ((p->unk14 + 32) & 0xC0) != 0 ? 0x080461DDu : 0x08046203u, IW);
      if (((p->unk14 + 32) & 0xC0) != 0) {
        p->anim = gPlayerCharacterIdleAnims[p->character] + 44;
        p->variant = 1;
        p->moveState &= ~1;
        TIME(0x080461DC, 0x08046200, 0x08046203u, IW, ROM, IW, IW, IW, IW);
      }
      break;
  }

  TIME(0x08046202, 0x0804620A, (p->moveState & 0x40) ? 0x0804620Du : 0x08046219u, IW);
  if (p->moveState & 0x40) {
    s->animSpeed -= s->animSpeed >> 1;
    TIME(0x0804620C, 0x08046216, 0x08046219u, IW, IW);
  }

  TIME(0x08046218, 0x0804621E, !(p->moveState & 1) ? 0x08046221u : 0x08046231u);
  if (!(p->moveState & 1)) {
    s->frameFlags |= 0x400;
    TIME(0x08046220, 0x08046228, 0x08046237u, IW);
  } else {
    s->frameFlags &= ~0x400;
    TIME(0x08046230, 0x08046234, 0x08046237u, IW);
  }
  TIME(0x08046236, 0x08046242, (gStageFlags & 0x80) ? 0x08046245u : 0x08046259u, IW, IW);

  if (gStageFlags & 0x80) {
    s->frameFlags |= 0x800;
    TIME(0x08046244, 0x0804624C, 0x0804625Fu, IW);
  } else {
    s->frameFlags &= ~0x800;
    TIME(0x08046258, 0x0804625C, 0x0804625Fu, IW);
  }

  TIME(0x0804625E, 0x08046266, gGameMode > 1 ? 0x08046269u : 0x08046271u, IW, IW);
  if (gGameMode > 1) {
    p->unk6C = 0;
    TIME(0x08046268, 0x0804626E, 0x08046271u, IW);
  }

  TIME(0x08046270, 0x0804627C, s->graphics.anim != p->anim ? 0x08046287u : 0x0804627Fu, IW, IW);
  if (s->graphics.anim == p->anim)
    TIME(0x0804627E, 0x08046284, s->variant != (u16)p->variant ? 0x08046287u : 0x080462ABu, IW, IW);
  if (s->graphics.anim != p->anim || s->variant != (u16)p->variant) {
    s->graphics.anim = p->anim;
    s->variant = p->variant;
    s->prevVariant = 0xFF;
    s->hitboxes[0].index = -1;
    s->hitboxes[1].index = -1;
    TIME(0x08046286, 0x080462A0, gGameMode > 1 ? 0x080462A3u : 0x080462ABu, IW, IW, IW, IW, IW, IW, IW);

    if (gGameMode > 1) {
      p->unk6C = 1;
      TIME(0x080462A2, 0x080462A8, 0x080462ABu, IW);
    }
  }

  p->unk41 = p->unk40;
  TIME(0x080462AA, 0x080462BE, BACK, IW, IW);
}

/** sa2__sub_8024B10, 0x080462C8: the player's body sprite on the screen: where it is, its turn and size or its flips, the
 *  state its animation's end leads to, and in multiplayer what's sent to the others. */
void sa2__sub_8024B10(struct StagePlayer *p, struct PlayerSpriteInfo *inPsi) {
  struct PlayerSpriteSio *send;
  struct PlayerSpriteOther *mpp;
  struct PlayerSprite2 *s = &inPsi->s;
  struct PlayerSpriteInfo *psi = inPsi;
  struct StageCamera *cam = &gStageCamera;
  s16 camX = cam->x;
  s16 camY = cam->y;
  // the frame's animation lost: the original compares the halfword prevAnim with 0xFF, not 0xFFFF
  bool32 lost = ({
    bool32 either = s->prevVariant == 0xFF || s->prevAnim == 0xFF;
    either;
  });

  TIME(0x080462C8, 0x080462F0, s->prevVariant == 0xFF ? 0x080462FBu : 0x080462F3u, IW, IW, IW);
  if (s->prevVariant != 0xFF)
    TIME(0x080462F2, 0x080462F8, s->prevAnim == 0xFF ? 0x080462FBu : 0x080462FDu, IW);
  if (lost) TIME(0x080462FA, 0x080462FA, 0x080462FDu);
  TIME(0x080462FC, 0x08046308, 0x0804630Bu);

top:
  s->x = (p->x >> 8) - camX;
  s->y = (p->y >> 8) - camY;
  psi->x = (p->x >> 8) - camX;
  psi->y = (p->y >> 8) - camY;

  TIME(0x0804630A, 0x08046332, (s8)p->unk40 == 4 ? 0x08046343u : 0x08046335u, IW, IW, IW, IW, IW, IW, IW);
  if ((s8)p->unk40 != 4) {
    TIME(0x08046334, 0x08046336, (s8)p->unk40 == 23 ? 0x08046343u : 0x08046339u);
    if ((s8)p->unk40 != 23) {
      TIME(0x08046338, 0x0804633A, (s8)p->unk40 == 32 ? 0x08046353u : 0x0804633Du);
      if ((s8)p->unk40 != 32) {
        TIME(0x0804633C, 0x0804633E, (s8)p->unk40 == 40 ? 0x08046343u : 0x08046341u);
        if ((s8)p->unk40 != 40) TIME(0x08046340, 0x08046340, 0x08046441u);
      }
    }
  }
  if ((s8)p->unk40 == 4 || (s8)p->unk40 == 23 || (s8)p->unk40 == 32 || (s8)p->unk40 == 40) {
    s32 x, y;

    TIME(0x08046342, 0x08046348, (s8)p->unk40 == 32 ? 0x08046353u : 0x0804634Bu, IW);
    if ((s8)p->unk40 != 32) {
      psi->rotation = p->unk14 << 2;
      TIME(0x0804634A, 0x08046350, 0x08046353u, IW, IW);
    }
    s->frameFlags &= ~0xC00;
    s->frameFlags &= ~0x1F;
    s->frameFlags |= p->playerId | 0x20;
    TIME(0x08046352, 0x0804637C, !(p->moveState & 1) ? 0x0804637Fu : 0x08046391u, IW, IW, IW, IW);

    if (!(p->moveState & 1)) {
      psi->scaleX = -0x100;
      TIME(0x0804637E, 0x08046386, 0x08046399u, IW);
    } else {
      psi->scaleX = 0x100;
      TIME(0x08046390, 0x08046396, 0x08046399u, IW);
    }
    TIME(0x08046398, 0x080463A4, (gStageFlags & 0x80) ? 0x080463A7u : 0x080463AFu, IW);
    if (gStageFlags & 0x80) {
      psi->scaleX = -psi->scaleX;
      TIME(0x080463A6, 0x080463AC, 0x080463AFu, IW, IW);
    }

    TIME(0x080463AE, 0x080463B6, psi->scaleX < 0 ? 0x080463B9u : 0x080463BFu, IW);
    if (psi->scaleX < 0) {
      psi->x--;
      TIME(0x080463B8, 0x080463BC, 0x080463BFu, IW, IW);
    }

    TIME(0x080463BE, 0x080463C6, (gStageFlags & 0x80) ? 0x080463C9u : 0x080463F1u, IW);
    if (gStageFlags & 0x80) {
      psi->scaleY = 0x100;
      psi->rotation = WRAP_ANGLE(WRAP_ANGLE(-0x100 - ((u16)psi->rotation + psi->scaleY)));
      TIME(0x080463C8, 0x080463E0, 0x080463F9u, IW, IW, IW);
    } else {
      psi->scaleY = 0x100;
      TIME(0x080463F0, 0x080463F6, 0x080463F9u, IW);
    }

    x = (psi->scaleX * (s16)p->unk54) >> 8;
    y = (psi->scaleY * (s16)p->unk56) >> 8;
    psi->scaleX = x;
    psi->scaleY = y;
    TIME(0x080463F8, 0x08046424, 0x080034CDu, IW, IW, (s16)p->unk54, IW, IW, (s16)p->unk56, IW, IW);
    UpdateSpriteAnimation((struct Sprite *)s);

    TIME(0x08046426, 0x0804642C, gGameMode <= 1 ? 0x08046431u : 0x0804642Fu, IW);
#ifndef MATCHING
    if (gGameMode > 1) TIME(0x0804642E, 0x0804642E, 0x0804685Bu);
#endif
    if (gGameMode <= 1) {
      TIME(0x08046430, 0x08046436, 0x080037D1u);
      TransformSprite((struct Sprite *)s, psi);
      TIME(0x08046438, 0x08046438, 0x0804681Bu);
    }
  } else {
    psi->rotation = 0;
    s->frameFlags &= ~0x3F;

    TIME(0x08046440, 0x08046458, !(p->moveState & 1) ? 0x0804645Bu : 0x08046465u, IW, IW, IW, IW);
    if (!(p->moveState & 1)) {
      s->frameFlags |= 0x400;
      TIME(0x0804645A, 0x08046462, 0x08046475u, IW);
    } else {
      s->frameFlags &= ~0x400;
      s->x++;
      TIME(0x08046464, 0x08046472, 0x08046475u, IW, IW, IW);
    }

    TIME(0x08046474, 0x0804647E, (gStageFlags & 0x80) ? 0x08046481u : 0x08046499u, IW);
    if (gStageFlags & 0x80) {
      s->frameFlags |= 0x800;
      TIME(0x08046480, 0x0804648C, 0x080464A3u, IW, IW);
    } else {
      s->frameFlags &= ~0x800;
      TIME(0x08046498, 0x080464A0, 0x080464A3u, IW, IW);
    }

    TIME(0x080464A2, 0x080464A6, 0x080034CDu);
    if (UpdateSpriteAnimation((struct Sprite *)s) == 0) {
      s8 old = p->unk40;
      TIME(0x080464A8, 0x080464AC, 0x080464B1u);
      TIME(0x080464B0, 0x080464BA, (s8)p->unk40 == 7 ? 0x080464BDu : 0x080464C9u, IW, IW);

      if ((s8)p->unk40 == 7) {
        p->unk40 = 6;
        TIME(0x080464BC, 0x080464C0, 0x08046803u, IW);
      } else if ((s8)p->unk40 == 3) {
        TIME(0x080464C8, 0x080464D2, p->speedGroundX == 0 ? 0x080464D7u : 0x080464D5u, IW);
        if (p->speedGroundX != 0) {
          p->unk40 = 4;
          TIME(0x080464D4, 0x080464D4, 0x080467E9u);
          TIME(0x080467E8, 0x080467EA, 0x080464BFu);
          TIME(0x080464BE, 0x080464C0, 0x08046803u, IW);
        } else {
          p->unk40 = 0;
          TIME(0x080464D6, 0x080464D6, 0x080464DDu);
          TIME(0x080464DC, 0x080464DE, 0x08046803u, IW);
        }
      } else if ((s8)p->unk40 == 11) {
        TIME(0x080464C8, 0x080464CA, 0x080464D9u);
        TIME(0x080464D8, 0x080464DE, 0x08046803u, IW);
        p->unk40 = 0;
      } else if ((s8)p->unk40 == 22) {
        TIME(0x080464C8, 0x080464CA, 0x080464D9u);
        TIME(0x080464D8, 0x080464DA, 0x080464E1u);
        TIME(0x080464E0, 0x080464E4, 0x080467E9u);
        TIME(0x080467E8, 0x080467EA, 0x080464BFu);
        TIME(0x080464BE, 0x080464C0, 0x08046803u, IW);
        p->unk40 = 4;
      } else if ((s8)p->unk40 == 17) {
        p->unk40 = 19;
      } else if ((s8)p->unk40 == 18) {
        p->unk40 = 19;
      } else if ((s8)p->unk40 == 27) {
        p->unk40 = 4;
      } else if ((s8)p->unk40 == 74) {
        if (p->moveState & 1) {
          p->x -= (p->unkE + 3) << 8;
        } else {
          p->x += (p->unkE + 3) << 8;
        }
        p->unkE = 6;
        p->unkF = 14;

        if (gStageFlags & 0x80) {
          p->y += p->unkF << 8;
        } else {
          p->y -= 14 << 8;
        }

        p->unk40 = 75;
        p->unk3E++;
      } else if ((s8)p->unk40 == 75) {
        p->unk14 = 0;
        PlayerLand(p);
      } else if ((s8)p->unk40 == 45 || (s8)p->unk40 == 48) {
        p->moveState &= ~0x20;
        p->moveState &= ~0x100;
        p->moveState &= ~0x400;
        p->unk3D = 0;
        p->unk3E = 0;
        p->unk3F = 0;
        p->moveState &= ~0x8000;

        if (p->character == 1) {
          m4aSongNumStop(120);
        }
        if (p->character == 3) {
          p->moveState &= ~0x6000000;
        }

        if (p->speedGroundX != 0) {
          p->unk40 = 4;
        } else {
          p->unk40 = 0;
        }
      } else if ((s8)p->unk40 == 46) {
        if ((s8)p->unk3F == 1) {
          if (p->moveState & 1) {
            p->speedGroundX = -0x400;
          } else {
            p->speedGroundX = 0x400;
          }
          p->unk3E++;
          p->unk3F = 0;
          p->unk40 = 47;
          m4aSongNumStart(111);
        } else if ((s8)p->unk3F == 2) {
          p->moveState &= ~0x20;
          p->moveState &= ~0x100;
          p->moveState &= ~0x400;
          p->unk3D = 0;
          p->unk3E = 0;
          p->unk3F = 0;
          p->moveState &= ~0x8000;

          if (p->character == 1) {
            m4aSongNumStop(120);
          }
          if (p->character == 3) {
            p->moveState &= ~0x6000000;
          }

          p->speedAirX = -p->speedAirX;
          p->speedAirY = -0x4E0;
          if (p->moveState & 0x40) {
            p->speedAirY = -0x2A0;
          }

          p->moveState |= 2;
          p->moveState |= 4;
          PlayerSetHeight(p, 9);
          p->unkE = 6;
          p->unkF = 9;
          p->unk40 = 49;
          m4aSongNumStart(116);
        } else {
          p->unk3E = 0;
          p->unk3F = 0;
          p->unk40 = 0;
          p->unk58 = 0;
          p->speedGroundX = 0;
        }
      } else if ((s8)p->unk40 == 54) {
        p->unk40 = 53;
      } else if ((s8)p->unk40 == 58) {
        p->unk40 = 57;
      } else if ((s8)p->unk40 == 60) {
        p->unk3E = 0;
        p->unk3F = 0;

        if (p->speedGroundX == 0) {
          p->unk40 = 0;
        } else {
          p->unk40 = 4;
        }
        p->unk58 = 0;
      } else if ((s8)p->unk40 == 64) {
        PlayerLand(p);
      } else if ((s8)p->unk40 == 70) {
        p->unk40 = 71;
      } else if ((s8)p->unk40 == 76 || (s8)p->unk40 == 77) {
        if ((s8)p->unk3F != 0) {
          s32 speedUp;

          p->unk3E++;
          p->unk3F = 0;

          if ((s8)p->unk40 == 77) {
            m4aSongNumStart(127);
          } else {
            m4aSongNumStart(126);
          }

          p->unk40++;

          speedUp = 0x300;
          if (p->moveState & 1) {
            speedUp = -speedUp;
          }
          p->speedGroundX += speedUp;
        } else {
          p->unk3E = 0;
          p->unk3F = 0;
          p->unk40 = 0;
          p->unk58 = 0;
          p->speedGroundX = 0;
        }
      } else if ((s8)p->unk40 == 87) {
        s32 speedUp;

        if ((s8)p->unk3F == 0) {
          p->unk3E = 0;

          if (p->speedGroundX != 0) {
            p->unk40 = 4;
          } else {
            p->unk40 = 0;
          }
        } else {
          p->unk3F = 0;
          p->unk3E++;
          p->unk40 = 88;

          speedUp = 0x300;
          if (p->moveState & 1) {
            speedUp = -speedUp;
          }
          p->speedGroundX += speedUp;

          CreateAmyAttackHeartEffect();
        }
      } else if ((s8)p->unk40 == 88) {
        p->unk3E = 0;

        if (p->speedGroundX != 0) {
          p->unk40 = 4;
        } else {
          p->unk40 = 0;
        }
      } else if ((s8)p->unk40 == 93) {
        p->unk3E = 0;
        p->unk3F = 0;
        p->unk40 = 0;
        p->unk58 = 0;
      }

      TIME(0x08046802, 0x0804680E, (s8)p->unk40 == old ? 0x0804681Bu : 0x08046811u, IW);
      if ((s8)p->unk40 != old) {
        TIME(0x08046810, 0x08046816, 0x08045FD5u);
        sa2__sub_802486C(p, inPsi);
        TIME(0x08046818, 0x08046818, 0x0804630Bu);
        goto top;
      }
    } else {
      TIME(0x080464A8, 0x080464AC, 0x080464AFu);
      TIME(0x080464AE, 0x080464AE, 0x0804681Bu);
    }
  }

  TIME(0x0804681A, 0x08046820, gGameMode > 1 ? 0x0804685Bu : 0x08046823u, IW);
  if (gGameMode <= 1) {
    TIME(0x08046822, 0x0804682A, (p->moveState & 0x80) ? 0x0804684Bu : 0x0804682Du, IW);
    if (!(p->moveState & 0x80)) {
      TIME(0x0804682C, 0x08046834, (p->moveState & 0x100000) ? 0x08046851u : 0x08046837u);
      if (!(p->moveState & 0x100000)) {
        TIME(0x08046836, 0x0804683C, (s16)p->unk1C == 0 ? 0x0804684Bu : 0x0804683Fu, IW);
        if ((s16)p->unk1C != 0)
          TIME(0x0804683E, 0x08046848, (gUnknown_03005120 & 2) != 0 ? 0x08046851u : 0x0804684Bu, IW);
      }
    }
    if ((p->moveState & 0x80) || (!(p->moveState & 0x100000) && ((s16)p->unk1C == 0 || (gUnknown_03005120 & 2) == 0))) {
      TIME(0x0804684A, 0x0804684E, 0x08004159u);
      DisplaySprite((struct Sprite *)s);
    }

    if (gGameMode <= 1) {
      TIME(0x08046850, 0x08046856, 0x08046859u, IW);
      TIME(0x08046858, 0x08046858, 0x08046AA3u);
      TIME(0x08046AA2, 0x08046AB0, BACK);
      return;
    }
  }

  send = (struct PlayerSpriteSio *)gMultiSioSend;
  mpp = TASK_DATA(gMultiplayerPlayerTasks[SPRITE_SIO_ID]);
  TIME_WALK_FROM(at, 0x0804685A);
  TIME_WALK(sendLookRuns, at,
            TIME_IF(SEND_LOOK_SINGLE_PAK, gGameMode == 6) | TIME_IF(SEND_LOOK_HUNT, gGameMode == 4 || gGameMode == 5)
                | TIME_IF(SEND_LOOK_TURNED, s->frameFlags & 0x20) | TIME_IF(SEND_LOOK_FACES_LEFT, p->moveState & 1)
                | TIME_IF(SEND_LOOK_INVERTED, gStageFlags & 0x80) | TIME_IF(SEND_LOOK_DEAD, p->moveState & 0x80)
                | TIME_IF(SEND_LOOK_FINISHED, mpp->unk5C & 1) | TIME_IF(SEND_LOOK_HURT, (s16)p->unk1C != 0)
                | TIME_IF(SEND_LOOK_HIDDEN, p->moveState & 0x100000) | TIME_IF(SEND_LOOK_LAYER, p->unk27 != 0)
                | TIME_IF(SEND_LOOK_LOST, lost) | TIME_IF(SEND_LOOK_STANDING, gStagePlayer.moveState & 8));
  send->unk0 = 0x1000;
  send->x = (p->x >> 8) + p->unk50;
  send->y = p->y >> 8;
  send->unk6 = s->graphics.anim;
  send->unkA = p->itemEffect;

  if (gGameMode == 6) {
    send->unk6 |= gUnknown_03004FEC << 8;
  } else if (gGameMode == 4 || gGameMode == 5) {
    send->unk6 |= (mpp->unk5C & 0x70000) >> 4;
  }

  send->unkB = s->variant | (p->unkF << 3);
  send->unkC = s->animSpeed;
  send->unkD = psi->rotation >> 2;

  if (s->frameFlags & 0x20) {
    send->unk8 |= 1;
  } else {
    send->unk8 &= ~1;
  }

  if (!(p->moveState & 1)) {
    send->unk8 |= 2;
  } else {
    send->unk8 &= ~2;
  }

  if (gStageFlags & 0x80) {
    send->unk8 |= 8;
  } else {
    send->unk8 &= ~8;
  }

  if ((p->moveState & 0x80) || (mpp->unk5C & 1) || (s16)p->unk1C != 0) {
    send->unk8 |= 4;
  } else {
    send->unk8 &= ~4;
  }

  if (mpp->unk5C & 1) {
    send->unk8 |= 0x100;
  } else {
    send->unk8 &= ~0x100;
  }

  if (p->moveState & 0x100000) {
    send->unk8 |= 0x40;
  } else {
    send->unk8 &= ~0x40;
  }

  send->unk8 &= ~0x30;
  send->unk8 |= (gStagePlayer.bodySprite->s.frameFlags & 0x3000) >> 8;
  if (p->unk27 != 0) {
    send->unk8 |= 0x80;
  } else {
    send->unk8 &= ~0x80;
  }

  if (lost) {
    send->unk8 |= 0x800;
  } else {
    send->unk8 &= ~0x800;
  }

  mpp->unk64 = SPRITE_SIO_ID;
  if (gStagePlayer.moveState & 8) {
    u8 i;
    for (i = 0; i < 4; i++) {
      s32 id = SPRITE_SIO_ID;
#ifndef MATCHING
      struct Task *task = gMultiplayerPlayerTasks[i];

      TIME_WALK_TO(0x08046A72, sendLookRuns, at,
                   TIME_IF(SEND_LOOK_FIRST_OWN, id == 0) | TIME_IF(SEND_LOOK_ANYONE, gMultiplayerPlayerTasks[0] != NULL)
                       | TIME_IF(SEND_LOOK_ON_THIS,
                                 task != NULL && gStagePlayer.unk28 == (u32)&((struct PlayerSpriteOther *)TASK_DATA(task))->s));
#endif
      if (id != i) {
        struct PlayerSpriteOther *other;
        if (gMultiplayerPlayerTasks[i] == NULL) {
          break;
        }

        other = TASK_DATA(gMultiplayerPlayerTasks[i]);
        if (gStagePlayer.unk28 == (u32)&other->s) {
          mpp->unk64 = i;
        }
      }
      TIME_WALK(sendLookRuns, at,
                TIME_IF(SEND_LOOK_LAST, i + 1 >= 4) | TIME_IF(SEND_LOOK_NEXT_OWN, id == i + 1)
                    | TIME_IF(SEND_LOOK_NEXT_THERE, i + 1 < 4 && gMultiplayerPlayerTasks[i + 1] != NULL));
    }
  }

  send->unk8 &= ~0x600;
  send->unk8 |= mpp->unk64 << 9;
}

/** sa2__sub_8024F74, 0x08046AC0: Tails's tails: where they're drawn, how fast they turn, and while he spins, which way
 *  they point. */
void sa2__sub_8024F74(struct StagePlayer *p, struct PlayerSpriteInfo *inPsi) {
  struct PlayerSpriteSio *recv;
  struct PlayerSprite2 *s = &inPsi->s;
  struct PlayerSpriteInfo *psi = inPsi;
  struct StageCamera *cam = &gStageCamera;
  s16 camX = cam->x;
  s16 camY = cam->y;

  TIME(0x08046AC0, 0x08046AD6, gGameMode > 1 ? 0x08046AD9u : 0x08046B09u, IW, IW, IW);
  if (gGameMode > 1) {
    s32 id = SPRITE_SIO_ID;
    recv = (struct PlayerSpriteSio *)&gMultiSioRecv[id * 5];
    psi->x = recv->x - camX;
    psi->y = recv->y - camY;
    TIME(0x08046AD8, 0x08046AF6, 0x08046B19u, IW, IW, IW, IW);
  } else {
    psi->x = (p->x >> 8) - camX;
    psi->y = (p->y >> 8) - camY;
    TIME(0x08046B08, 0x08046B16, 0x08046B19u, IW, IW, IW);
  }

  s->animSpeed = 16;
  TIME(0x08046B18, 0x08046B30, (p->moveState & 0x40) ? 0x08046B33u : 0x08046B37u, IW, IW, IW);
  if (p->moveState & 0x40) {
    s->animSpeed = 8;
    TIME(0x08046B32, 0x08046B34, 0x08046B37u, IW);
  }

  TIME(0x08046B36, 0x08046B40, p->character == 1 ? 0x08046B45u : 0x08046B43u, IW);
  if (p->character != 1) TIME(0x08046B42, 0x08046B42, 0x08046C7Bu);
  switch (p->character) {
    case 3:
    case 2:
    case 0:
      break;

    case 1: {
      s32 asx = p->speedAirX;
      s32 asy = p->speedAirY;
      u8 shift;

      TIME(0x08046B44, 0x08046B4E, asx != 0 ? 0x08046B55u : 0x08046B51u, IW, IW);
      if (asx == 0) TIME(0x08046B50, 0x08046B52, asy != 0 ? 0x08046B55u : 0x08046B65u);
      if (asx != 0 || asy != 0) {
        // the BIOS's ArcTan2, from its stub's swi, and the stub's way back
        TIME(0x08046B54, 0x08046B56, 0x080997D9u);
#ifndef MATCHING
        gba_clock_swi(0x080997D8, 0x0A, (u32)asx, (u32)asy, 0, NULL);
#endif
        TIME(0x080997DA, 0x080997DA, BACK);
        shift = (ArcTan2(asx, asy) >> 8) + 64;
        TIME(0x08046B58, 0x08046B62, 0x08046B71u);
      } else {
        shift = (p->moveState & 1) ? 0xC0 : 0x40;
        TIME(0x08046B64, 0x08046B6A, (p->moveState & 1) ? 0x08046B6Du : 0x08046B6Fu);
        if (p->moveState & 1) TIME(0x08046B6C, 0x08046B6C, 0x08046B6Fu);
        TIME(0x08046B6E, 0x08046B6E, 0x08046B71u);
      }
      p->charState.tails.unk81 = shift;
      TIME(0x08046B70, 0x08046B80, (s8)p->unk40 == 5 ? 0x08046B83u : 0x08046C7Bu, IW, IW);

      if ((s8)p->unk40 == 5) {
        s32 x, y;

        psi->rotation = shift << 2;
        s->frameFlags &= ~0x1F;
        s->frameFlags |= gOamMatrixIndex++ | 0x20;
        TIME(0x08046B82, 0x08046BAE, !(p->moveState & 1) ? 0x08046BB1u : 0x08046BBDu, IW, IW, IW, IW, IW, IW, IW, IW);

        if (!(p->moveState & 1)) {
          psi->scaleX = -0x100;
          TIME(0x08046BB0, 0x08046BB4, 0x08046BC1u);
        } else {
          psi->scaleX = 0x100;
          TIME(0x08046BBC, 0x08046BBE, 0x08046BC1u);
        }
        TIME(0x08046BC0, 0x08046BCE, (gStageFlags & 0x80) ? 0x08046BD1u : 0x08046BD7u, IW, IW);
        if (gStageFlags & 0x80) {
          psi->scaleX = -psi->scaleX;
          TIME(0x08046BD0, 0x08046BD4, 0x08046BD7u, IW, IW);
        }

        TIME(0x08046BD6, 0x08046BDC, psi->scaleX < 0 ? 0x08046BDFu : 0x08046BE5u, IW);
        if (psi->scaleX < 0) {
          psi->x--;
          TIME(0x08046BDE, 0x08046BE2, 0x08046BE5u, IW, IW);
        }

        TIME(0x08046BE4, 0x08046BEC, (gStageFlags & 0x80) ? 0x08046BEFu : 0x08046C15u, IW);
        if (gStageFlags & 0x80) {
          psi->scaleY = 0x100;
          psi->rotation = WRAP_ANGLE(WRAP_ANGLE(-0x100 - ((u16)psi->rotation + psi->scaleY)));
          TIME(0x08046BEE, 0x08046C04, 0x08046C1Bu, IW, IW, IW);
        } else {
          psi->scaleY = 0x100;
          TIME(0x08046C14, 0x08046C18, 0x08046C1Bu, IW);
        }

        x = (psi->scaleX * (s16)p->unk54) >> 8;
        y = (psi->scaleY * (s16)p->unk56) >> 8;
        psi->scaleX = x;
        psi->scaleY = y;
        TIME(0x08046C1A, 0x08046C42, 0x080034CDu, IW, IW, (s16)p->unk54, IW, IW, (s16)p->unk56, IW, IW);
        UpdateSpriteAnimation((struct Sprite *)s);
        TIME(0x08046C44, 0x08046C4A, 0x080037D1u);
        TransformSprite((struct Sprite *)s, psi);

        TIME(0x08046C4C, 0x08046C54, (p->moveState & 0x80) ? 0x08046C75u : 0x08046C57u, IW);
        if (!(p->moveState & 0x80)) {
          TIME(0x08046C56, 0x08046C5E, (p->moveState & 0x100000) ? 0x08046C7Bu : 0x08046C61u);
          if (!(p->moveState & 0x100000)) {
            TIME(0x08046C60, 0x08046C66, (s16)p->unk1C == 0 ? 0x08046C75u : 0x08046C69u, IW);
            if ((s16)p->unk1C != 0)
              TIME(0x08046C68, 0x08046C72, (gUnknown_03005120 & 2) != 0 ? 0x08046C7Bu : 0x08046C75u, IW);
          }
        }
        if ((p->moveState & 0x80) || (!(p->moveState & 0x100000) && ((s16)p->unk1C == 0 || (gUnknown_03005120 & 2) == 0))) {
          TIME(0x08046C74, 0x08046C78, 0x08004159u);
          DisplaySprite((struct Sprite *)s);
        }
      }
      break;
    }
  }
  TIME(0x08046C7A, 0x08046C7E, BACK);
}
