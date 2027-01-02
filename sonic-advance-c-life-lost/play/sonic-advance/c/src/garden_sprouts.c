// What grows on the Tiny Chao Garden's grass, one more every minute or so, until the hand pulls it out.
#include "garden.h"

extern const u16 gUnknown_020199E0[];
extern const struct NodePart gUnknown_02018BB4[];

#define SPROUTS 16
#define KIND_SPROUT 3

/** Node_Sprouts, 0x02002F88: waits for the next one, and puts it on a tile of plain grass. */
void Node_Sprouts(struct Node *node) {
  u16 x, y;
  s32 i;
  struct Node *sprout;

  if (0xF3 & gGarden.flags) return;
  if (gUnknown_03000A2B > SPROUTS - 1) return;
  if (--gGardenSave.unk10 != 0) return;
  gGardenSave.unk10 = GardenRandomWait();

  while (TRUE) {
    u16 tile;

    x = RandomBelow(160) + 8;
    y = RandomBelow(136) + 24;
    tile = gUnknown_020199E0[(y >> 3) * 22 + (x >> 3)];
    if (tile == 9 || tile == 13) break;
    GardenRandom();
  }
  for (i = 0; i < SPROUTS; i++) {
    if (gGardenSave.sprouts[i][0] == 0) break;
  }
  sprout = NodeCreate(CODE(Node_SproutGrow), node, 0);
  sprout->onScreenX = gGardenSave.sprouts[i][0] = x;
  sprout->unk1D = gGardenSave.sprouts[i][1] = y;
  sprout->parts = gUnknown_02018B9C;
  sprout->tile = 0x109;
  sprout->shape = 1;
  sprout->size = SlotTake();
  sprout->palette = 0x1C;
  sprout->unk1A = i;
  sprout->unk1F = 0;
  gUnknown_03000A2B += 1;
}

/** Node_SproutGrow, 0x02003088: grows to its size. */
void Node_SproutGrow(struct Node *node) {
  if (0x10 & gGarden.flags) return;
  if (!(0x80 & gGarden.flags)) {
    if (++node->unk1F > 63) {
      SlotFree(node->size);
      node->onScreenY = node->unk1D;
      node->size = 0;
      node->shape = 0;
      node->kind = KIND_SPROUT;
      node->run = CODE(Node_Sprout);
    } else {
      node->onScreenY = ((64 - node->unk1F) >> 3) + node->unk1D;
      gUnknown_03000A30.x = gUnknown_03000A30.y = Div(0x4000, node->unk1F);
      gUnknown_03000A30.angle = 0;
      ObjAffineSet(&gUnknown_03000A30, &gUnknown_030042B6[node->size * 8], 1, 8);
    }
  }
  DepthAdd(node->index, node->unk1D);
}

/** Node_SproutStart, 0x02003120: one that was there when the garden was left. */
void Node_SproutStart(struct Node *node) {
  node->onScreenX = gGardenSave.sprouts[node->unk1A][0];
  node->onScreenY = node->unk1D = gGardenSave.sprouts[node->unk1A][1];
  node->parts = gUnknown_02018B9C;
  node->tile = 0x109;
  node->palette = 0x1C;
  node->kind = KIND_SPROUT;
  node->run = CODE(Node_Sprout);
}

/** Node_Sprout, 0x02003168: waits for the hand, then leaves a hole as it comes out. */
void Node_Sprout(struct Node *node) {
  struct Node *hole;

  if (0x10 & gGarden.flags) return;
  if (!(0x80 & gGarden.flags)) {
    switch (node->unk19) {
      case 1:
        hole = NodeCreate(CODE(Node_SproutHole), node, 0);
        hole->onScreenX = node->onScreenX;
        hole->onScreenY = hole->unk1D = node->onScreenY;
        hole->parts = gUnknown_02018BB4;
        hole->tile = 0x18E;
        hole->palette = 0x8C;
        node->unk1B = hole->index;
        node->unk19++;
        break;
      case 3:
        gNodes[node->unk1B].unk7 = 1;
        node->unk19++;
      case 4:
        if (node->unk7 != 0) {
          gGardenSave.sprouts[node->unk1A][0] = 0;
          gUnknown_03000A2B -= 1;
          NodeDestroy(node);
          return;
        }
        break;
      case 0:
      case 2:
        break;
    }
  }
  DepthAdd(node->index, node->unk1D);
}

/** Node_SproutHole, 0x02003240: the hole, which closes. */
void Node_SproutHole(struct Node *node) {
  if (0x10 & gGarden.flags) return;
  if (!(0x80 & gGarden.flags)) {
    if (node->unk7 != 0) {
      if (++node->unk19 > 9) {
        node->unk19 = 0;
        node->tile += 2;
        if (node->tile > 0x193) {
          NodeDestroy(node);
          return;
        }
      }
    }
  }
  DepthAdd(node->index, node->unk1D);
}
