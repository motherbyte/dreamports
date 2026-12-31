// What lies on the Tiny Chao Garden's grass: the fruit the Chao eats, and the things it plays with.
#include "garden.h"

extern const struct NodePart gUnknown_02018BC4[];
extern const struct NodePart gUnknown_02018BCC[];
extern const struct NodePart *const gUnknown_0200E964[3];

/** Node_ThingRun, 0x02007174: one of the three things, where the save has it, out of the water. */
void Node_ThingRun(struct Node *node) {
  const struct NodePart *parts[3];
  u16 at;

  memcpy(parts, gUnknown_0200E964, sizeof(parts));
  node->onScreenX = gGardenSave.unk31[node->unk1A][0];
  if (gGardenSave.unk31[node->unk1A][1] > 159) gGardenSave.unk31[node->unk1A][1] = 159;
  node->onScreenY = node->unk1D = gGardenSave.unk31[node->unk1A][1];
  node->parts = parts[node->unk1A];
  node->tile = 0xE0;
  node->palette = gUnknown_02018D3B[node->unk1A] << 4 | 0xC;
  node->kind = node->unk1A + 5;
  at = (node->onScreenY >> 3) * 22 + (node->onScreenX >> 3);
  if (node->unk1A == 1) {
    if (gUnknown_02019D50[at] == 0) {
      node->onScreenX = gGardenSave.unk31[1][0] = 64;
      node->onScreenY = node->unk1D = gGardenSave.unk31[1][1] = 159;
    }
    node->moreHigh = node->onScreenX;
  } else {
    while (gUnknown_02019D50[at] != 0) {
      at -= 22;
      node->onScreenY -= 8;
    }
    gGardenSave.unk31[node->unk1A][1] = node->unk1D = node->onScreenY;
  }
  node->run = CODE(Node_ThingWait);
  Node_ThingWait(node);
}

/** Node_ThingWait, 0x0200727C: the second one floats about its place on the water, and the third one's picture moves. */
void Node_ThingWait(struct Node *node) {
  if (0x10 & gGarden.flags) return;
  if (!(0x80 & gGarden.flags)) {
    switch (node->unk1A) {
      case 2:
        gUnknown_030009A4 = node;
        if (gGarden.frames & 8) node->parts = gUnknown_02018BC4;
        else node->parts = gUnknown_02018BCC;
        break;
      case 1:
        if (node->moreHigh != 64 && !((gGarden.frames + 57) & 0x7F)) {
          if (node->moreHigh > 64) node->moreHigh--;
          else node->moreHigh++;
          gGardenSave.unk31[1][0] = node->moreHigh;
        }
        if (node->unk1D != 159 && !((gGarden.frames + 155) & 0x3F)) {
          if (node->unk1D > 159) node->unk1D--;
          else node->unk1D++;
          gGardenSave.unk31[1][1] = node->unk1D;
        }
        node->onScreenX = node->moreHigh + Div(GardenSin(gGarden.frames), 129);
        node->onScreenY = node->unk1D + Div(GardenCos(gGarden.frames * 2), 129);
        gGardenSave.unkCD[2] = 1;
        break;
    }
  }
  DepthAdd(node->index, node->unk1D);
}

/** Node_FruitEaten, 0x020074A0: the fruit in the Chao's hands. */
void Node_FruitEaten(struct Node *node) {
  struct Node *chao = &gNodes[node->unk1B];

  if (0x80 & chao->unk7) node->onScreenX = chao->onScreenX + 12;
  else node->onScreenX = chao->onScreenX - 12;
  node->onScreenY = node->unk1D = chao->onScreenY - 1;
  node->parts = gUnknown_02018B9C;
  node->tile = node->unk1A * 4 + 0xBC;
  node->shape = 1;
  node->size = SlotTake();
  node->palette = gUnknown_02018D34[node->unk1A] << 4 | 0xC;
  node->unk1A = 32;
  gUnknown_03000A30.x = gUnknown_03000A30.y = 0x100;
  gUnknown_03000A30.angle = 0;
  ObjAffineSet(&gUnknown_03000A30, &gUnknown_030042B6[node->size * 8], 1, 8);
  node->run = CODE(Node_FruitShrink);
  Node_FruitShrink(node);
}

/** Node_FruitShrink, 0x02007544: smaller with each of three bites, and gone with the fourth. */
void Node_FruitShrink(struct Node *node) {
  if (0x10 & gGarden.flags) return;
  if (!(0x80 & gGarden.flags)) {
    if (--node->unk1A == 0) {
      node->unk1A = 64;
      if (++node->unk19 > 3) {
        SlotFree(node->size);
        NodeDestroy(node);
        return;
      }
      if (0x80 & gNodes[node->unk1B].unk7) node->onScreenX--;
      else node->onScreenX++;
      node->onScreenY++;
      gUnknown_03000A30.x = gUnknown_03000A30.y = Div(0x400, 4 - node->unk19);
      gUnknown_03000A30.angle = 0;
      ObjAffineSet(&gUnknown_03000A30, &gUnknown_030042B6[node->size * 8], 1, 8);
    }
  }
  DepthAdd(node->index, node->unk1D);
}

/** Node_Still, 0x020075FC: a thing that only stays there. */
void Node_Still(struct Node *node) {
  if (0x10 & gGarden.flags) return;
  DepthAdd(node->index, node->unk1D);
}

/** Node_Fruit, 0x02007060: a fruit on the grass, where the save has it, out of the water. */
void Node_Fruit(struct Node *node) {
  u16 at;

  node->onScreenX = gGardenSave.unk21[node->unk19][0];
  if (gGardenSave.unk21[node->unk19][1] > 159) gGardenSave.unk21[node->unk19][1] = 159;
  node->onScreenY = node->unk1D = gGardenSave.unk21[node->unk19][1];
  node->parts = gUnknown_02018B9C;
  node->tile = node->unk1A * 4 + 0xBC;
  node->palette = gUnknown_02018D34[node->unk1A] << 4 | 0xC;
  node->kind = 2;
  at = (node->onScreenY >> 3) * 22 + (node->onScreenX >> 3);
  while (gUnknown_02019D50[at] != 0) {
    at -= 22;
    node->onScreenY -= 8;
  }
  gGardenSave.unk21[node->unk19][1] = node->unk1D = node->onScreenY;
  node->run = CODE(Node_FruitWait);
  Node_FruitWait(node);
}

/** Node_FruitWait, 0x02007120: the Chao sees it, until the save has it no longer. */
void Node_FruitWait(struct Node *node) {
  if (0x10 & gGarden.flags) return;
  if (gGardenSave.unk5A[node->unk19] == 0xFF) {
    gUnknown_03000A2A--;
    Node_EggLift(node);
    return;
  }
  gUnknown_03000DD0[node->unk19] = node->index;
  DepthAdd(node->index, node->unk1D);
}
