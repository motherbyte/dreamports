// The Tiny Chao Garden's hand: the player's, which picks things up, pulls sprouts out and strokes the Chao.
#include "garden_games.h"

extern const struct NodePart gUnknown_02018BAC[];
extern const s8 gUnknown_02018CB4[][4];   // where each kind of thing can be taken: from the left and the top, how far
extern u8 gUnknown_03004260[];
extern u8 gUnknown_030046B0;
extern u8 gUnknown_03005800[];
void Node_FruitHeld(struct Node *node);
void Node_EggHeld(struct Node *node);
void Node_ThingHeld(struct Node *node);

#define SPEED(node) (((struct HandNode *)(node))->straight)
#define SPEED_DIAGONAL(node) (((struct HandNode *)(node))->diagonal)

/** Node_Hand, 0x0200329C: the hand, open. */
void Node_Hand(struct Node *node) {
  node->onScreenX = 95;
  node->onScreenY = 58;
  node->parts = gUnknown_02018BAC;
  node->tile = 0xAC;
  SPEED(node) = 0x180;
  SPEED_DIAGONAL(node) = 0x10F;
  node->run = CODE(Node_HandMove);
}

/** Node_HandMove, 0x020032C4: moves it, faster the longer it goes, and takes what is under it with A. */
void Node_HandMove(struct Node *node) {
  if (0x50 & gGarden.flags) return;
  if ((0x20 & gGarden.flags) && node->unk7 == 0) return;
  if (gUnknown_03000999 != 0) return;
  node->palette = 0x14;
  OrderAdd(node->index, 1);
  if (0x83 & gGarden.flags) return;

  if (0xF0 & gGardenInput.held) {
    s32 x, y;
    u8 kind = node->unk7;
    s8 holds = kind;

    if (kind) {
      node->tile = 0xB0;
      gUnknown_030009BC = 1;
    } else {
      node->tile = 0xAC;
    }
    SPEED(node) = (SPEED(node) * 0x105) >> 8;
    if (SPEED(node) > 0x380) SPEED(node) = 0x380;
    SPEED_DIAGONAL(node) = (SPEED_DIAGONAL(node) * 0x105) >> 8;
    if (SPEED_DIAGONAL(node) > 0x279) SPEED_DIAGONAL(node) = 0x279;
    y = 0;
    x = 0;
    switch (0xF0 & gGardenInput.held) {
      case DPAD_UP:
        y = -SPEED(node);
        break;
      case DPAD_DOWN:
        y = SPEED(node);
        break;
      case DPAD_LEFT:
        x = -SPEED(node);
        break;
      case DPAD_RIGHT:
        x = SPEED(node);
        break;
      case DPAD_UP | DPAD_LEFT:
        x = y = -SPEED_DIAGONAL(node);
        break;
      case DPAD_UP | DPAD_RIGHT:
        x = SPEED_DIAGONAL(node);
        y = -x;
        break;
      case DPAD_DOWN | DPAD_LEFT:
        x = -SPEED_DIAGONAL(node);
        y = SPEED_DIAGONAL(node);
        break;
      case DPAD_DOWN | DPAD_RIGHT:
        x = y = SPEED_DIAGONAL(node);
        break;
    }
    node->atX.fixed += x << 8;
    node->atY.fixed += y << 8;
    if (node->onScreenX < 16) node->onScreenX = 16;
    else if (node->onScreenX > 223) node->onScreenX = 223;
    if (holds && node->onScreenX > 160) node->onScreenX = 160;
#ifdef MATCHING
    asm("" : "=r"(holds) : "0"(holds));
#endif
    if (node->onScreenY < 4) node->onScreenY = 4;
    else if (node->onScreenY > 143) node->onScreenY = 143;
    if (holds && node->onScreenY > 140) node->onScreenY = 140;
  } else {
    s16 atX, atY;
    s32 i;

    SPEED(node) = 0x180;
    SPEED_DIAGONAL(node) = 0x10F;
    if (node->unk7 != 0) {
      node->tile = 0xB0;
      gUnknown_030009BC = 1;
      return;
    }
    if (!(A_BUTTON & gGardenInput.pressed)) return;
    if (node->onScreenX <= (s8)gUnknown_030009B8) return;
    if (gUnknown_030046B0 == 0) return;
    atX = node->onScreenX - 8;
    atY = node->onScreenY + 8;
    for (i = gUnknown_030046B0 - 1; i >= 0; i--) {
      struct Node *thing = &gNodes[gUnknown_03004260[i]];

      if (thing->kind != 0xFF) {
        const s8 *box = gUnknown_02018CB4[thing->kind];
        s16 left = thing->onScreenX + *box++;
        s16 right, top, bottom;

        if (atX < left) continue;
        right = left + *box++;
        if (right < atX) continue;
        top = *box++ + thing->onScreenY;
        if (atY < top) continue;
        bottom = top + *box;
        if (bottom < atY) continue;

        if (thing->kind == 4 && !(4 & gGarden.flags)) {
          GardenSongFadeOut(gUnknown_03005800, 1);
          GardenSongStart(12);
          if (thing->unk1A != 0) gGarden.next = CODE(HandsRun);
          else gGarden.next = CODE(CardsRun);
          gGarden.frame = CODE(GardenFadeOutStart);
          gGarden.flags |= 3;
          return;
        } else if (thing->kind == 3) {
          GardenSongStart(21);
          node->onScreenX = thing->onScreenX;
          node->onScreenY = thing->onScreenY - 16;
          node->unk1D = thing->unk1D + 1;
          node->tile = 0xB0;
          node->unk1A = 0;
          node->unk19 = 0;
          node->unk1B = thing->index;
          node->run = CODE(Node_HandPull);
          gUnknown_030009BC = 1;
          return;
        } else if (thing->kind >= 5 && thing->kind <= 7) {
          GardenSongStart(21);
          node->unk7 = 1;
          node->onScreenX = thing->onScreenX;
          node->onScreenY = thing->onScreenY - 19;
          thing->run = CODE(Node_ThingHeld);
          gUnknown_030009BC = 1;
          gGardenInput.pressed &= 0xFFFE;
          return;
        } else if (thing->kind == 2) {
          GardenSongStart(21);
          node->unk7 = 1;
          node->onScreenX = thing->onScreenX;
          node->onScreenY = thing->onScreenY - 19;
          thing->run = CODE(Node_FruitHeld);
          gUnknown_030009BC = 1;
          gGardenInput.pressed &= 0xFFFE;
          return;
        } else if (thing->kind == 1) {
          if (gUnknown_030009BF != 0 && gGardenSave.unk58 != 0) {
            node->onScreenX = thing->onScreenX;
            node->unk1F = 17;
            node->onScreenY = thing->onScreenY - 17;
            node->unk1D = thing->unk1D + 1;
            node->tile = 0xB8;
            node->unk1E = 0;
            node->unk1A = 0;
            node->unk19 = 0;
            node->unk1B = thing->index;
            node->run = CODE(Node_HandStroke);
            thing->unk19++;
            gUnknown_030009BC = 1;
            return;
          }
          GardenSongStart(21);
          node->unk7 = 1;
          node->onScreenX = thing->onScreenX;
          node->onScreenY = thing->onScreenY - 19;
          thing->run = CODE(Node_EggHeld);
          gUnknown_030009BC = 1;
          gGardenInput.pressed &= 0xFFFE;
          return;
        } else if (thing->kind == 0) {
          if (2 & gUnknown_030009A0->unk1E) {
            node->unk1E = 0;
            node->unk1F = 23;
            node->unk1D = thing->unk1D + 1;
            node->tile = 0xB8;
            node->unk1A = 0;
            node->unk19 = 0;
            node->unk1B = thing->index;
            node->run = CODE(Node_HandStroke);
            if (gUnknown_030009A0->size == 0x22) {
              gUnknown_030009A0->unk19 = 60;
            } else if (gUnknown_030009A0->size != 0x17) {
              gUnknown_030009A0->unk7 = 0;
              gUnknown_030009A0->size = 0x10;
            } else {
              node->unk1F = 19;
              if (0x80 & gUnknown_030009A0->unk7) node->unk1E = 2;
              else node->unk1E = -2;
              if (gUnknown_030009A0->unk19 == 0) gUnknown_030009A0->unk19 = 60;
            }
            node->onScreenX = node->unk1E + thing->onScreenX;
            node->onScreenY = thing->onScreenY - node->unk1F;
            gUnknown_030009BC = 1;
            return;
          }
        }
      }
    }
  }
}

/** Node_HandPull, 0x020037A0: pulls a sprout, twice, and out it comes. */
void Node_HandPull(struct Node *node) {
  struct Node *sprout;

  gUnknown_030009BC = 1;
  if (!(0x80 & gGarden.flags)) {
    sprout = &gNodes[node->unk1B];
    switch (node->unk19) {
      case 0:
      case 3:
        if (++node->unk1A > 7) {
          node->unk1A = 0;
          if (node->unk19 == 0) sprout->unk19++;
          node->unk19++;
        }
        break;
      case 1:
      case 4:
        node->onScreenY--;
        sprout->onScreenY--;
        if (++node->unk1A != 0) {
          node->unk1A = 0;
          node->unk19++;
        }
        break;
      case 2:
      case 5:
        if (++node->unk1A > 15) {
          node->unk1A = 0;
          if (node->unk19 == 2) {
            node->onScreenY++;
            sprout->onScreenY++;
          } else {
            GardenSongStart(13);
            sprout->unk19++;
          }
          node->unk19++;
        }
        break;
      case 6:
        sprout->onScreenY = sprout->unk1D - ((GardenCos(node->unk1A) << 16) >> 20);
        node->onScreenY = sprout->onScreenY - 16;
        node->unk1A += 5;
        if (node->unk1A > 63) {
          node->unk1A = 0;
          node->tile = 0xB4;
          node->unk19++;
        }
        break;
      case 7:
        if (++node->unk1A > 11) {
          node->run = CODE(Node_HandMove);
          sprout->unk7 = 1;
        }
        break;
    }
  }
  node->palette = 0x1C;
  DepthAdd(node->index, node->unk1D);
}

/** Node_HandStroke, 0x020038D4: strokes the Chao, or its egg. */
void Node_HandStroke(struct Node *node) {
  struct Node *chao;

  gUnknown_030009BC = 1;
  if (!(0x80 & gGarden.flags)) {
    if (node->unk1A == 0 || node->unk1A == 0x42 || node->unk1A == 0x81) GardenSongStart(19);
    chao = &gNodes[node->unk1B];
    node->onScreenX = chao->onScreenX - Div(GardenCos(node->unk1A * 2), 0x41) + node->unk1E;
    node->onScreenY = chao->onScreenY - Div(GardenSin(node->unk1A * 4), 0xC0) - node->unk1F;
    node->unk1A += 3;
    if (node->unk1A > 0xBF) node->run = CODE(Node_HandMove);
  }
  node->palette = 0x1C;
  DepthAdd(node->index, node->unk1D);
}
