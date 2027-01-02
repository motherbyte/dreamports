// The Tiny Chao Garden's egg: it waits on the grass, breaks, and leaves a Chao.
#include "garden.h"

extern const struct NodePart gUnknown_02018BA4[];

/** Node_Egg, 0x02003980: the egg, where the save has it, out of the water. */
void Node_Egg(struct Node *node) {
  s16 y;
  u16 at;

  node->onScreenX = gGardenSave.unk1F;
  if (gGardenSave.unk20 > 159) gGardenSave.unk20 = 159;
  y = node->unk1D = gGardenSave.unk20;
  node->onScreenY = y;
  node->parts = gUnknown_02018B9C;
  node->tile = node->unk1A != 0 ? 0xDC : 0xD8;
  node->palette = 0xEC;
  node->kind = 1;
  at = (y >> 3) * 22 + (node->onScreenX >> 3);
  while (gUnknown_02019D50[at] != 0) {
    at -= 22;
    node->onScreenY -= 8;
  }
  gGardenSave.unk20 = node->unk1D = node->onScreenY;
  node->unk19 = 0;
  node->atX.part.fraction = 1800;
  gUnknown_03000A38[2][1] = node->unk1A;
  gUnknown_03000A38[2][0] = 1;
  node->run = CODE(Node_EggWait);
  Node_EggWait(node);
}

/** Node_EggWait, 0x02003A30: breaks after half a minute, or a second after the hand has stroked it three times. */
void Node_EggWait(struct Node *node) {
  if (0x10 & gGarden.flags) return;
  if (gGardenSave.unk59 == 0xFF) {
    Node_EggLift(node);
    return;
  }
  if (node->unk19 > 2 && node->atX.part.fraction > 60) node->atX.part.fraction = 60;
  if (!(0xE3 & gGarden.flags)) {
    if (gUnknown_030009BF != 0 && gGardenSave.unk58 != 0) {
      if (--node->atX.part.fraction == 0) {
        node->parts = gUnknown_02018BA4;
        node->size = SlotTake();
        node->unk1E = node->unk1F = 0;
        node->unk19 = 0;
        node->kind = 0xFF;
        node->run = CODE(Node_EggHatch);
        Node_EggHatch(node);
        GardenSongStart(33);
        return;
      }
    } else {
      node->unk19 = 0;
      node->atX.part.fraction = 1800;
    }
  }
  DepthAdd(node->index, node->unk1D);
}

/** Node_EggHatch, 0x02003AE4: grows wide, then tall, twice, and breaks in two. */
void Node_EggHatch(struct Node *node) {
  if (0x60 & gGarden.flags) {
    if (node->unk7 == 0) {
      node->unk7 = 1;
      GardenSongStop(33);
    }
    if (node->unk1E != 0) node->unk1E--;
    if (node->unk1F != 0) node->unk1F--;
    if ((node->unk1E | node->unk1F) == 0) {
      SlotFree(node->size);
      node->onScreenY = node->unk1D;
      node->parts = gUnknown_02018B9C;
      node->unk19 = 0;
      node->size = 0;
      node->unk7 = 0;
      node->atX.part.fraction = 1800;
      node->kind = 1;
      node->run = CODE(Node_EggWait);
      Node_EggWait(node);
      return;
    }
  } else if (!(0x83 & gGarden.flags)) {
    if (!(node->unk19 & 1)) {
      if (gGarden.frames & 1) {
        node->unk1E++;
        if (node->unk1E == 8 || node->unk1E == 16) node->unk19++;
      }
    } else if (gGarden.frames & 1) {
      node->unk1F++;
      if (node->unk1F == 8) {
        node->unk19++;
      } else if (node->unk1F == 17) {
        struct Node *top = NodeCreate(CODE(Node_EggShell), node, 0);
        struct Node *bottom = NodeCreate(CODE(Node_EggShell), node, 0);
        u16 tile;

        top->unk7 = 1;
        top->onScreenX = node->onScreenX;
        bottom->onScreenX = node->onScreenX;
        bottom->onScreenY = node->unk1D - 6;
        top->onScreenY = node->unk1D - 8;
        top->unk1D = node->unk1D;
        bottom->unk1D = node->unk1D;
        bottom->parts = top->parts = node->parts;
        top->size = node->size;
        bottom->size = node->size;
        top->palette = node->palette;
        bottom->palette = node->palette;
        bottom->unk1E = top->unk1E = 20;
        bottom->unk1F = top->unk1F = 6;
        top->moreHigh = 0x1C0;
        top->moreLow = 16;
        tile = 0x194;
        if (gGardenSave.unk59 != 0) tile += 8;
        bottom->tile = tile + 4;
        top->tile = tile;
        gGardenSave.unk1D = node->onScreenX;
        gGardenSave.unk1E = node->unk1D - 1;
        GardenNewChao();
        NodeDestroy(node);
        return;
      }
    }
  }
  gUnknown_03000A30.x = Div(0x1000, node->unk1E + 16);
  gUnknown_03000A30.y = Div(0x1000, node->unk1F + 16);
  gUnknown_03000A30.angle = 0;
  ObjAffineSet(&gUnknown_03000A30, &gUnknown_030042B6[node->size * 8], 1, 8);
  node->onScreenY = node->unk1D - (node->unk1F >> 1);
  DepthAdd(node->index, node->unk1D);
}

/** Node_EggShell, 0x02003CAC: a half of the shell, which blinks and goes. */
void Node_EggShell(struct Node *node) {
  if (0x10 & gGarden.flags) return;
  if (0x80 & gGarden.flags) {
    DepthAdd(node->index, node->unk1D);
    return;
  }
  if (node->unk7 != 0) {
    node->atY.fixed -= node->moreHigh << 8;
    node->moreHigh -= node->moreLow;
  }
  node->unk1E--;
  if (node->unk19 == 0) {
    if (node->unk1E != 0) {
      DepthAdd(node->index, node->unk1D);
      return;
    }
    node->unk1E = node->unk1F;
    node->unk1F -= 2;
    if (node->unk1F == 0) node->unk1E = node->unk1F = node->unk19 = 1;
  } else if (node->unk1E == 0) {
    node->unk1E = node->unk1F;
    node->unk1F += 2;
    if (node->unk1F > 9) {
      if (node->unk7 != 0) {
        SlotFree(node->size);
        gGardenSave.unk59 = 0xFF;
      }
      NodeDestroy(node);
      return;
    }
    DepthAdd(node->index, node->unk1D);
  }
}

/** Node_EggLift, 0x02007370: the egg goes out of the garden, up to the shop's side of the screen. */
void Node_EggLift(struct Node *node) {
  node->kind = 0xFF;
  node->unk1D = 0x9F;
  node->moreHigh = Div((node->onScreenX - 88) << 8, 64);
  if (node->onScreenY <= 103) {
    node->atY.part.fraction = node->onScreenY;
    node->moreLow = 104 - node->onScreenY;
    node->unk1A = 0;
    node->run = CODE(Node_EggRise);
    Node_EggRise(node);
  } else {
    node->moreLow = node->onScreenY - 46;
    node->unk1A = 64;
    node->run = CODE(Node_EggFall);
    Node_EggFall(node);
  }
  GardenSongStart(32);
}

/** Node_EggRise, 0x020073D8: the first half of the way, on a curve. */
void Node_EggRise(struct Node *node) {
  node->unk1A += 2;
  if (node->unk1A > 128) {
    NodeDestroy(node);
    return;
  }
  node->atX.fixed -= node->moreHigh << 8;
  node->onScreenY = node->atY.part.fraction + Div(GardenCos(node->unk1A) * node->moreLow, 256);
  if (node->unk1A == 64) {
    node->atY.part.fraction = 46;
    node->moreLow = 58;
  }
  DepthAdd(node->index, node->unk1D);
  gUnknown_030009BC = 1;
}

/** Node_EggFall, 0x02007444: the same from the lower part of the garden. */
void Node_EggFall(struct Node *node) {
  node->unk1A++;
  if (node->unk1A > 128) {
    NodeDestroy(node);
    return;
  }
  node->atX.fixed -= node->moreHigh << 8;
  node->onScreenY = Div(GardenCos(node->unk1A) * node->moreLow, 256) + 46;
  DepthAdd(node->index, node->unk1D);
  gUnknown_030009BC = 1;
}
