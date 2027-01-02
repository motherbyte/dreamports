// What the Tiny Chao Garden's Chao does next, by chance and by what it needs, and how it walks there.
#include "garden.h"

#define FRUIT(i) gGardenSave.unk21[i]

/** ChaoStep, 0x02005180: a step the way it walks, turning back at the garden's edges. */
void ChaoStep(struct Node *node) {
  s8 heading;

  node->atX.fixed += node->moreHigh;
  node->atY.fixed += node->moreLow;
  if (node->onScreenX < 20 || node->onScreenX > 156) {
    if (node->onScreenX < 20) node->onScreenX++;
    else node->onScreenX--;
    node->moreHigh = -node->moreHigh;
    heading = 6 - node->shape;
    if (heading < 0) heading += 12;
    else if (heading > 11) heading -= 12;
    node->shape = heading;
  }
  if (node->onScreenY < 32 || node->onScreenY > 152) {
    if (node->onScreenY < 32) node->onScreenY++;
    else node->onScreenY--;
    node->moreLow = -node->moreLow;
    heading = 12 - node->shape;
    if (heading < 0) heading += 12;
    else if (heading > 11) heading -= 12;
    node->shape = heading;
  }
}

/** ChaoThink, 0x02005220. */
void ChaoThink(struct Node *node) {
  s32 i;
  s16 left, right, x, y, leftX, leftY, rightX, rightY, toX, toY, beside, roll;
  u16 far;

  node->unk7 = 0;
  if (gGardenSave.unkD0 == 0) {
    node->size = CHAO_DYING;
    return;
  }
  node->tile = (RandomBelow(3) + 3) * 60;
  if (node->size == CHAO_SLEEPS) {
    node->size = CHAO_SITS;
    return;
  }
  if (node->size != CHAO_WALKS) goto walk;
  roll = GardenRandom();
  if ((roll -= 0x2666) < 0) {
    ChaoTurn(node);
    node->size = CHAO_WALKS;
    return;
  }
  if (gGardenSave.unk75[0] > 199) {
    node->unk19 = 0;
    node->size = CHAO_SLEEPS;
    return;
  }

  // hungry, it looks for a fruit ahead of it
  if (gGardenSave.unk73[1] <= 66) {
    left = node->shape - 2;
    if (left < 0) left += 12;
    right = node->shape + 2;
    if (right > 11) right -= 12;
    left *= 21;
    right *= 21;
    x = node->onScreenX;
    y = node->onScreenY;
    leftX = x + GardenSin(left);
    leftY = y + GardenCos(left);
    rightX = x + GardenSin(right);
    rightY = y + GardenCos(right);
    for (i = 0; i < 8; i++) {
      if (gUnknown_03000DD0[i] != 0) {
        if ((x - leftX) * (FRUIT(i)[1] - y) + (y - leftY) * (x - FRUIT(i)[0]) <= 0
            && (x - rightX) * (FRUIT(i)[1] - y) + (y - rightY) * (x - FRUIT(i)[0]) >= 0) {
          toX = FRUIT(i)[0] - x;
          toY = FRUIT(i)[1] - y;
          far = Sqrt(toX * toX + toY * toY);
          if (far <= 39) {
            node->size = CHAO_GOES_FOR_FRUIT;
            node->unk7 = 0x40;
            node->tile = Div(far << 16, 0x3000);
            node->unk1A = ArcTan2(toX, toY) >> 8;
            node->unk19 = 60;
            node->moreHigh = GardenSin(node->unk1A) * 48;
            node->moreLow = GardenCos(node->unk1A) * 48;
            node->unk1B = i;
            gUnknown_03000998 = gUnknown_03000DD0[i];
            return;
          }
        }
      }
    }
  }

  // or for the thing to play with
  if (gGardenSave.unk31[2][0] != 0 && gGardenSave.unk31[2][1] < 144) {
    left = node->shape - 2;
    if (left < 0) left += 12;
    right = node->shape + 2;
    if (right > 11) right -= 12;
    left *= 21;
    right *= 21;
    x = node->onScreenX;
    y = node->onScreenY;
    leftX = x + GardenSin(left);
    leftY = y + GardenCos(left);
    rightX = x + GardenSin(right);
    rightY = y + GardenCos(right);
    toY = gGardenSave.unk31[2][1] + 4;
    beside = node->onScreenX < gGardenSave.unk31[2][0] ? -8 : 8;
    toX = gGardenSave.unk31[2][0] + beside;
    if ((x - leftX) * (toY - y) + (y - leftY) * (x - toX) <= 0
        && (x - rightX) * (toY - y) + (y - rightY) * (x - toX) >= 0) {
      toX -= x;
      toY -= y;
      far = Sqrt(toX * toX + toY * toY);
      if (far <= 39) {
        node->size = CHAO_GOES_FOR_THING;
        node->unk7 = 0x40;
        node->tile = Div(far << 16, 0x3000);
        node->unk1A = ArcTan2(toX, toY) >> 8;
        node->unk19 = 60;
        node->moreHigh = GardenSin(node->unk1A) * 48;
        node->moreLow = GardenCos(node->unk1A) * 48;
        return;
      }
    }
  }

  roll = GardenRandom();
  if ((roll -= 0xCCC) < 0) {
    node->size = CHAO_REMARKS;
    return;
  }
  if ((roll -= 0x666) < 0) {
    node->size = CHAO_LIES;
    return;
  }
  if ((roll -= 0x666) < 0) {
    node->size = CHAO_SITS_DOWN;
    return;
  }
  if ((roll -= 0x666) < 0) {
    node->size = CHAO_SITS;
    return;
  }
  if ((roll -= 0x666) < 0) {
    node->size = CHAO_LOOKS;
    return;
  }

  roll = GardenRandom();
  if ((roll -= 0x1FFF) < 0) {
    if (gGardenSave.unk73[1] == 0) {
      node->size = CHAO_STARVES;
      node->tile = 120;
      return;
    }
    if (gGardenSave.unk73[1] > 66) goto walk;
    node->size = CHAO_CRIES;
    node->unk1A = 20;
    node->unk19 = 0;
    return;
  }
  if ((roll -= 0x1FFF) < 0) {
    if (gGardenSave.unk75[0] < 150) goto walk;
    node->size = CHAO_YAWNS;
    node->unk1A = 15;
    node->unk19 = 0;
    return;
  }
  if ((roll -= 0x1FFF) < 0) {
    if (gGardenSave.unk73[0] > 189) {
      node->size = CHAO_GLAD;
      node->unk1A = 30;
      node->unk19 = 0;
      return;
    }
    if (gGardenSave.unk73[0] > 165) {
      node->size = CHAO_PLEASED;
      return;
    }
    if (gGardenSave.unk73[0] == 0) {
      node->size = CHAO_SAD;
      node->unk1A = 30;
      node->unk19 = 0;
      return;
    }
    if (gGardenSave.unk73[0] > 50) goto walk;
    if (gUnknown_03000A2B < 10) goto walk;
    node->size = CHAO_GRUMBLES;
    node->unk1A = 15;
    node->unk19 = 0;
    return;
  }
  if ((roll -= 0x1999) < 0) {
    if (gGardenSave.unk75[1] > 132) {
      node->size = CHAO_SULKS;
      node->tile = 120;
      return;
    }
    if (gGardenSave.unk75[1] < 100) goto walk;
    node->size = CHAO_BORED;
    node->tile = 120;
    return;
  }

  // or it says something
  roll = GardenRandom();
  if ((roll -= 0x1333) < 0) {
    if (gGardenSave.unkCD[0] != 0) node->unk19 = 0x65;
    else if (GardenRandom() < 0x4000) node->unk19 = 0x63;
    else node->unk19 = 0x61;
    node->size = CHAO_SAYS;
    return;
  }
  if ((roll -= 0xCCC) < 0) {
    if (gGardenSave.unkCD[1] != 0) node->unk19 = 0x77;
    else node->unk19 = 0x67;
    node->size = CHAO_SAYS;
    return;
  }
  if ((roll -= 0x1333) < 0) {
    if (GardenRandom() < 0x4000) node->unk19 = 0x69;
    else node->unk19 = 0x6B;
    node->size = CHAO_SAYS;
    return;
  }
  if ((roll -= 0x3FFF) < 0) {
    if (gGardenSave.unk73[1] == 0) {
      node->unk19 = 0x75;
    } else if (gGardenSave.unk73[1] <= 16) {
      node->unk19 = 0x73;
    } else if (gGardenSave.unk73[1] <= 33) {
      node->unk19 = 0x71;
    } else if (gGardenSave.unk73[1] > 50) {
      if (gGardenSave.unk73[1] > 66) goto walk;
      node->unk19 = 0x6D;
      node->size = CHAO_SAYS;
      return;
    } else {
      node->unk19 = 0x6F;
    }
    node->size = CHAO_SAYS_HUNGRY;
    return;
  } else if (gGardenSave.unkCD[2] != 0) {
    node->unk19 = 0x81;
    node->size = CHAO_SAYS;
    return;
  }

walk:
  ChaoTurn(node);
  node->size = CHAO_WALKS;
}
