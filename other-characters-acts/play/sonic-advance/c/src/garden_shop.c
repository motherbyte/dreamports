// The Tiny Chao Garden's shop, which slides in from the left: seven fruits, an egg and one of three things, and prices.
#include "garden.h"

#define THINGS_AGAIN 216000             // the frames until the shop has the third thing again: an hour

extern const struct NodePart gUnknown_02018BEC[];
extern const struct NodePart gUnknown_02018BF4[];
extern const struct NodePart gUnknown_02018C54[5];      // a price's five digits
extern struct NodePart gUnknown_03000A60[22][5];        // every price as a sprite
extern const u8 gUnknown_0200E905[7];                   // the fruits, from the top down
extern const u32 gUnknown_0200E90C[7];                  // what each fruit costs
extern const u32 gUnknown_0200E928[12];                 // each egg
extern const u32 gUnknown_0200E958[3];                  // and each thing

/** Node_Icon, 0x02005FEC: one of the two pictures at the top of the garden. */
void Node_Icon(struct Node *node) {
  node->onScreenY = node->unk1D = 19;
  node->parts = gUnknown_02018BEC;
  node->tile = 0x10D;
  if (node->unk1A != 0) {
    node->onScreenX = 124;
    node->palette = 0xCC;
  } else {
    node->onScreenX = 156;
    node->palette = 0xBC;
  }
  node->kind = 4;
  node->run = CODE(Node_IconRun);
}

/** Node_IconRun, 0x0200602C: draws it by its height, as all that stands on the grass. */
void Node_IconRun(struct Node *node) {
  if (0x10 & gGarden.flags) return;
  DepthAdd(node->index, node->unk1D);
}

/** Node_Shop, 0x0200604C: puts the prices together, and waits out of the screen. */
void Node_Shop(struct Node *node) {
  u8 digits[5];
  s32 i, j;

  for (i = 0; i < 22; i++) {
    for (j = 0; j < 5; j++) gUnknown_03000A60[i][j] = gUnknown_02018C54[j];
  }
  for (i = 0; i < 7; i++) {
    NumberTiles(gUnknown_0200E90C[i], digits, 5, 1);
    for (j = 4; j >= 0; j--) {
      if (digits[j] != 0) gUnknown_03000A60[i][4 - j].tile = digits[j] - 1;
      else gUnknown_03000A60[i][3 - j].more = 0;
    }
  }
  for (; i < 19; i++) {
    NumberTiles(gUnknown_0200E928[i - 7], digits, 5, 1);
    for (j = 4; j >= 0; j--) {
      if (digits[j] != 0) gUnknown_03000A60[i][4 - j].tile = digits[j] - 1;
      else gUnknown_03000A60[i][3 - j].more = 0;
    }
  }
  for (; i < 22; i++) {
    NumberTiles(gUnknown_0200E958[i - 19], digits, 5, 1);
    for (j = 4; j >= 0; j--) {
      if (digits[j] != 0) gUnknown_03000A60[i][4 - j].tile = digits[j] - 1;
      else gUnknown_03000A60[i][3 - j].more = 0;
    }
  }
  node->onScreenX = -48;
  node->onScreenY = 80;
  node->parts = gUnknown_02018BF4;
  node->tile = 0x115;
  node->palette = 0xFC;
  node->unk1E = 0;
  node->run = CODE(Node_ShopRun);
}

/** Node_ShopRun, 0x020061D4: slides in and out with L, and as it opens chooses what it sells. */
void Node_ShopRun(struct Node *node) {
  s32 i;

  if (0x10 & gGarden.flags) return;
  if (gGardenSave.unk14 != 0) gGardenSave.unk14--;
  if (!(0x80 & gGarden.flags)) {
    if (node->unk1E != 0) {
      if (node->onScreenX < 0) {
        node->onScreenX += 4;
      } else if ((L_BUTTON & gGardenInput.pressed) || (0x24 & gGarden.flags) || gUnknown_0300099C->unk7 != 0) {
        node->unk1E = 0;
      }
    } else if (node->onScreenX > -48) {
      node->onScreenX -= 4;
    } else if ((L_BUTTON & gGardenInput.pressed) && !(0x24 & gGarden.flags) && gUnknown_0300099C->unk7 == 0) {
      struct Node *other;

      node->unk1E = 1;
      node->onScreenX += 4;
      if (gGardenSave.unk1C == 0xFF) gGardenSave.unk1C = Mod(gGarden.frames, 5);
      for (i = 0; i < 7; i++) {
        other = NodeCreate(CODE(Node_FruitForSale), node, 0);
        other->onScreenY = i * 16 + 26;
        other->unk1A = gUnknown_0200E905[i];
        other->unk1B = node->index;
      }
      if (gGardenSave.unk59 == 0xFF) {
        if (gGardenSave.unk58 == 0xFF) {
          i = 0;
        } else if (gUnknown_030009C0 != 0xFF) {
          i = gUnknown_030009C0;
        } else {
          if (gGardenSave.unk68 == 0 && GardenRandom() < 0x2000) {
            u8 kinds[5];
            s32 which;

            for (i = 0; i < 5; i++) {
              s32 from = i + gGardenSave.unk1C;

              if (from > 4) from -= 5;
              kinds[i] = from;
            }
            i = GardenRandom();
            if (i <= 0x40A3) which = 1;
            else if (i <= 0x4147) which = 0;
            else if (i <= 0x4B84) which = 3;
            else if (i <= 0x65C1) which = 4;
            else which = 2;
            i = kinds[which] + 7;
          } else {
            i = GardenRandom();
            if (i <= 0x1999) i = 0;
            else if (i <= 0x3332) i = 2;
            else if (i <= 0x4665) i = 1;
            else if (i <= 0x5998) i = 3;
            else if (i <= 0x6665) i = 4;
            else if (i <= 0x7332) i = 6;
            else i = 5;
          }
          gUnknown_030009C0 = i;
        }
        other = NodeCreate(CODE(Node_EggForSale), node, 0);
        other->unk1A = i;
        other->unk1B = node->index;
      }
      if (gGardenSave.unk31[0][0] == 0) {
        other = NodeCreate(CODE(Node_ThingForSale), node, 0);
        other->unk1A = 0;
        other->unk1B = node->index;
      } else if (gGardenSave.unk31[1][0] == 0) {
        other = NodeCreate(CODE(Node_ThingForSale), node, 0);
        other->unk1A = 1;
        other->unk1B = node->index;
      } else if (gGardenSave.unk31[2][0] == 0 && gGardenSave.unk14 == 0) {
        other = NodeCreate(CODE(Node_ThingForSale), node, 0);
        other->unk1A = 2;
        other->unk1B = node->index;
      }
      gGardenSave.unkCD[1] = 1;
    }
  }
  gUnknown_030009B8 = node->onScreenX + 59;
  if (node->onScreenX > -48) DepthAdd(node->index, 160);
}

/** Node_FruitForSale, 0x020064B4: a fruit in the shop. */
void Node_FruitForSale(struct Node *node) {
  node->parts = gUnknown_02018B9C;
  node->tile = node->unk1A * 4 + 0xBC;
  node->palette = gUnknown_02018D34[node->unk1A] << 4 | 0xC;
  PriceCreate(node, node->unk1A);
  node->run = CODE(Node_FruitForSaleRun);
}

/** Node_FruitForSaleRun, 0x020064F4: bought with the hand on it, if the rings are enough and the garden has no more than
 * seven. */
void Node_FruitForSaleRun(struct Node *node) {
  s16 x, y;
  s32 i;

  if (0x10 & gGarden.flags) return;
  x = gNodes[node->unk1B].onScreenX;
  if (x <= -48) {
    NodeDestroy(node);
    return;
  }
  if (x >= 0 && gUnknown_0300099C->onScreenX <= 51 && gUnknown_0300099C->unk7 == 0 && gUnknown_03000999 == 0 &&
      !(0x80 & gGarden.flags)) {
    y = gUnknown_0300099C->onScreenY + 8;
    if (y <= node->onScreenY && node->onScreenY - 16 < y) {
      if (gGardenRings < gUnknown_0200E90C[node->unk1A] || gUnknown_03000A2A > 7) {
        if ((A_BUTTON & gGardenInput.pressed) && !(DPAD_ANY & gGardenInput.held)) GardenSongStart(28);
      } else {
        if ((A_BUTTON & gGardenInput.pressed) && !(DPAD_ANY & gGardenInput.held)) {
          GardenSongStart(25);
          for (i = 0; i < 8; i++) {
            if (gGardenSave.unk5A[i] == 0xFF) break;
          }
          gGardenSave.unk5A[i] = node->unk1A;
          node->unk19 = i;
          gUnknown_03000A2A++;
          gGardenRings -= gUnknown_0200E90C[node->unk1A];
          gUnknown_0300099C->unk7 = 1;
          gUnknown_030009BC = 1;
          Node_FruitHeld(node);
          return;
        }
        if (!(0x18 & gGarden.frames)) return;
      }
    }
  }
  node->onScreenX = x + 8;
  DepthAdd(node->index, 161);
}

/** Node_EggForSale, 0x0200667C: the egg in the shop. */
void Node_EggForSale(struct Node *node) {
  node->onScreenY = 138;
  node->parts = gUnknown_02018B9C;
  node->tile = node->unk1A != 0 ? 0xDC : 0xD8;
  node->palette = 0xEC;
  PriceCreate(node, node->unk1A + 7);
  gUnknown_03000A38[2][1] = node->unk1A;
  gUnknown_03000A38[2][0] = 1;
  node->run = CODE(Node_EggForSaleRun);
}

/** Node_EggForSaleRun, 0x020066C4: bought as the fruit are. */
void Node_EggForSaleRun(struct Node *node) {
  s16 x, y;

  if (0x10 & gGarden.flags) return;
  x = gNodes[node->unk1B].onScreenX;
  if (x <= -48) {
    NodeDestroy(node);
    return;
  }
  if (x >= 0 && gUnknown_0300099C->onScreenX <= 51 && gUnknown_0300099C->unk7 == 0 && gUnknown_03000999 == 0 &&
      !(0x80 & gGarden.flags)) {
    y = gUnknown_0300099C->onScreenY + 8;
    if (y <= node->onScreenY && node->onScreenY - 16 < y) {
      if (gGardenRings < gUnknown_0200E928[node->unk1A]) {
        if ((A_BUTTON & gGardenInput.pressed) && !(DPAD_ANY & gGardenInput.held)) GardenSongStart(28);
      } else {
        if ((A_BUTTON & gGardenInput.pressed) && !(DPAD_ANY & gGardenInput.held)) {
          GardenSongStart(25);
          gGardenSave.unk59 = node->unk1A;
          gGardenRings -= gUnknown_0200E928[node->unk1A];
          gUnknown_0300099C->unk7 = 1;
          gUnknown_030009BC = 1;
          Node_EggHeld(node);
          return;
        }
        if (!(0x18 & gGarden.frames)) return;
      }
    }
  }
  node->onScreenX = x + 8;
  DepthAdd(node->index, 161);
}

/** Node_ThingForSale, 0x02006810: a thing in the shop. */
void Node_ThingForSale(struct Node *node) {
  node->onScreenY = 154;
  node->parts = gUnknown_02018B9C;
  node->tile = node->unk1A * 4 + 0xE0;
  node->palette = gUnknown_02018D3B[node->unk1A] << 4 | 0xC;
  PriceCreate(node, node->unk1A + 19);
  node->run = CODE(Node_ThingForSaleRun);
}

/** Node_ThingForSaleRun, 0x02006858: bought as the fruit are. */
void Node_ThingForSaleRun(struct Node *node) {
  s16 x, y;

  if (0x10 & gGarden.flags) return;
  x = gNodes[node->unk1B].onScreenX;
  if (x <= -48) {
    NodeDestroy(node);
    return;
  }
  if (x >= 0 && gUnknown_0300099C->onScreenX <= 51 && gUnknown_0300099C->unk7 == 0 && gUnknown_03000999 == 0 &&
      !(0x80 & gGarden.flags)) {
    y = gUnknown_0300099C->onScreenY + 8;
    if (y <= node->onScreenY && node->onScreenY - 16 < y) {
      if (gGardenRings < gUnknown_0200E958[node->unk1A]) {
        if ((A_BUTTON & gGardenInput.pressed) && !(DPAD_ANY & gGardenInput.held)) GardenSongStart(28);
      } else {
        if ((A_BUTTON & gGardenInput.pressed) && !(DPAD_ANY & gGardenInput.held)) {
          GardenSongStart(25);
          if (node->unk1A == 1) gGardenSave.unk14 = THINGS_AGAIN;
          gGardenRings -= gUnknown_0200E958[node->unk1A];
          gUnknown_0300099C->unk7 = 1;
          gUnknown_030009BC = 1;
          Node_ThingHeld(node);
          return;
        }
        if (!(0x18 & gGarden.frames)) return;
      }
    }
  }
  node->onScreenX = x + 8;
  DepthAdd(node->index, 161);
}

/** PriceCreate, 0x020069AC: the price above one of them. */
void PriceCreate(struct Node *of, u8 price) {
  struct Node *node = NodeCreate(CODE(Node_Price), of, 0);

  node->onScreenY = of->onScreenY - 10;
  node->parts = gUnknown_03000A60[price];
  node->tile = 0x141;
  node->palette = 0x1C;
  node->unk1B = of->unk1B;
}

/** Node_Price, 0x020069F0: moves with the shop, and goes with it. */
void Node_Price(struct Node *node) {
  if (0x10 & gGarden.flags) return;
  if (gNodes[node->unk1B].onScreenX <= -48) {
    NodeDestroy(node);
    return;
  }
  node->onScreenX = gNodes[node->unk1B].onScreenX;
  DepthAdd(node->index, 161);
}
