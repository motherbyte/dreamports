// The things of the Tiny Chao Garden, each run once a frame, and the sprites and slots of video memory they take.
#include "garden.h"

#define NODES 70
#define SLOTS 0x20

extern u8 gUnknown_030005F0[NODES];     // the free nodes, in a ring
extern u8 gUnknown_03000636;            // how many are in use
extern u8 gUnknown_03000637;            // where the next one is taken and given back
extern u8 gUnknown_03000638;
extern u8 gUnknown_03000640[4];         // the last of each layer's list
extern u8 gUnknown_03000648[74][2];     // the lists: the next entry, and the node
extern u8 gUnknown_030006DC;
extern s8 gUnknown_030006E0[SLOTS];     // the free slots, in a ring
extern u8 gUnknown_03000700;
extern u8 gUnknown_03000701;
extern u8 gUnknown_03000702;
extern u8 gUnknown_03000708[72][2];     // the nodes of the garden's floor, each with how far down it is
extern u8 gUnknown_03000798[DISPLAY_HEIGHT + 2];
extern u8 gUnknown_0300083A;
extern u8 gUnknown_03004260[80];
extern u16 gUnknown_030042B0[128][4];   // the hardware's list of sprites, as it goes to it
extern s8 gUnknown_030046B0;

void NodesClearOrder(struct Node *node);
void NodeIdle(struct Node *node);

/** NodesInit, 0x02000BEC: only the first node, which clears the lists of what is drawn, and the last. */
void NodesInit(void) {
  s32 i;

  TIME(0x02000BEC, 0x02000BF0, 0x02000E15);
  GardenOamInit();
  gNodes[0].run = CODE(NodesClearOrder);
  gNodes[0].prev = 0;
  gNodes[0].index = 0;
  gNodes[0].next = 1;
  gNodes[1].run = CODE(NodeIdle);
  gNodes[1].index = 1;
  gNodes[1].next = 0;
  gNodes[1].prev = 0;
  TIME(0x02000BF2, 0x02000C1A, 0x02000C1D, IW, IW, IW, IW, IW, IW, IW, IW);
  for (i = 0; i < NODES; i++) {
    gUnknown_030005F0[i] = i + 2;
    TIME(0x02000C1C, 0x02000C24, i + 1 < NODES ? 0x02000C1D : 0x02000C27, IW);
  }
  gUnknown_03000636 = gUnknown_03000637 = gUnknown_03000638 = gUnknown_030046B0 = 0;
  TIME(0x02000C26, 0x02000C3C, BACK, IW, IW, IW, IW);
}

/** NodesRun, 0x02000C60: each node's work, in order. */
void NodesRun(void) {
  u8 i = 0;

  do {
    CALL(gNodes[i].run)(&gNodes[i]);
    i = gNodes[i].next;
  } while (i != 0);
}

/** NodeIdle, 0x02000C88: a node that does nothing. */
void NodeIdle(struct Node *node) {}

/** NodeCreate, 0x02000C8C: a new node before or after another, or none when all are in use. */
struct Node *NodeCreate(NodeFunc run, struct Node *beside, u8 before) {
  u8 index;
  struct Node *node;

  TIME(0x02000C8C, 0x02000C9E, gUnknown_03000636 > NODES - 1 ? 0x02000CA1 : 0x02000CA9, IW);
  if (gUnknown_03000636 > NODES - 1) {
    TIME(0x02000CA0, 0x02000CA2, 0x02000D33);
    TIME(0x02000D32, 0x02000D36, BACK);
    return NULL;
  }
  index = gUnknown_030005F0[gUnknown_03000637++];
  TIME(0x02000CA8, 0x02000CC0, gUnknown_03000637 > NODES - 1 ? 0x02000CC3 : 0x02000CC7, IW, IW, IW);
  if (gUnknown_03000637 > NODES - 1) {
    gUnknown_03000637 = 0;
    TIME(0x02000CC2, 0x02000CC4, 0x02000CC7, IW);
  }
  node = &gNodes[index];
  node->run = run;
  node->index = index;
  TIME(0x02000CC6, 0x02000CD6, before != 0 ? 0x02000CD9 : 0x02000CFD, IW, IW);
  if (before != 0) {
    node->prev = beside->prev;
    node->next = beside->index;
    gNodes[beside->prev].next = index;
    beside->prev = index;
    TIME(0x02000CD8, 0x02000CEE, 0x02000D13, IW, IW, IW, IW, IW, IW, IW);
  } else {
    node->prev = beside->index;
    node->next = beside->next;
    gNodes[beside->next].prev = index;
    beside->next = index;
    TIME(0x02000CFC, 0x02000D10, 0x02000D13, IW, IW, IW, IW, IW, IW, IW);
  }
  node->unk19 = 0;
  node->palette = 0;
  node->size = 0;
  node->shape = 0;
  node->atY.part.fraction = 0;
  node->atX.part.fraction = 0;
  node->unk7 = 0;
  node->kind = 0xFF;
  gUnknown_03000636++;
  TIME(0x02000D12, 0x02000D30, 0x02000D33, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  TIME(0x02000D32, 0x02000D36, BACK);
  return node;
}

/** NodeDestroy, 0x02000D38: takes a node away. */
void NodeDestroy(struct Node *node) {
  gNodes[node->prev].next = node->next;
  gNodes[node->next].prev = node->prev;
  gUnknown_030005F0[gUnknown_03000638++] = node->index;
  if (gUnknown_03000638 > NODES - 1) gUnknown_03000638 = 0;
  gUnknown_03000636--;
}

/** NodesClearOrder, 0x02000D94: nothing to draw yet this frame, in any of the four layers. */
void NodesClearOrder(struct Node *node) {
  s32 i;

  for (i = 0; i < 4; i++) {
    gUnknown_03000640[i] = i;
    gUnknown_03000648[i][0] = 0;
  }
  gUnknown_030006DC = i;
  for (; i <= 0x49; i++) gUnknown_03000648[i][0] = 0;
}

/** OrderAdd, 0x02000DD8: draws a node in a layer, after what is already there. */
void OrderAdd(u8 node, u8 layer) {
  gUnknown_03000648[gUnknown_03000640[layer]][0] = gUnknown_030006DC;
  gUnknown_03000648[gUnknown_030006DC][1] = node;
  gUnknown_03000640[layer] = gUnknown_030006DC++;
}

/** GardenOamInit, 0x02000E14: no sprites, and every slot free. */
void GardenOamInit(void) {
  s32 i;
#ifdef MATCHING
  register u8 *free asm("r5") = &gUnknown_03000700;
  register u8 *next asm("r4") = &gUnknown_03000701;
#else
  u8 *free = &gUnknown_03000700;
  u8 *next = &gUnknown_03000701;
#endif

  TIME(0x02000E14, 0x02000E26, 0x02000E29);
  for (i = 0; i < 128; i++) {
    gUnknown_030042B0[i][0] = 0x200;
    TIME(0x02000E28, 0x02000E2E, i + 1 < 128 ? 0x02000E29 : 0x02000E31, IW);
  }
  TIME(0x02000E30, 0x02000E36, 0x02000E39);
  for (i = 0; i < SLOTS; i++) {
    gUnknown_030006E0[i] = i * 2;
    TIME(0x02000E38, 0x02000E40, i + 1 < SLOTS ? 0x02000E39 : 0x02000E43, IW);
  }
  gUnknown_03000702 = 0;
  *next = 0;
  *free = 0;
  TIME(0x02000E42, 0x02000E4E, BACK, IW, IW, IW);
}

/** GardenOamBuild, 0x02000E64: the hardware's list from the nodes of each layer, part by part. */
void GardenOamBuild(void) {
  u16 *to;
  s32 layer;
  u8 at, left;
  struct Node *node;
  const struct NodePart *part;

  to = gUnknown_030042B0[0];
  left = 0x80;
  layer = 0;
  while (layer < 4) {
    at = gUnknown_03000648[layer][0];
    while (at != 0) {
      node = &gNodes[gUnknown_03000648[at][1]];
      part = node->parts;
      while (TRUE) {
        *to = ((part->shape | node->shape) << 8) | ((part->y + node->onScreenY) & 0xFF);
        to++;
        *to = ((part->size | node->size) << 8) | ((part->x + node->onScreenX) & 0x1FF);
        to++;
        *to = ((part->palette | node->palette) << 8) | (part->tile + node->tile);
        left -= 1;
        if (left == 0) return;
        to += 2;
        if (part->more == 0) break;
        part++;
      }
      at = gUnknown_03000648[at][0];
    }
    layer += 1;
  }
  while (--left != (u8)-1) {
    *to = 0x200;
    to += 4;
  }
}

/** GardenOamCopy, 0x02000F58: gives the hardware its list of sprites. */
void GardenOamCopy(void) { GARDEN_FAST_COPY(gUnknown_030042B0, (void *)OAM, sizeof(gUnknown_030042B0)); }

/** SlotTake, 0x02000F70: a slot of video memory for a node's own tiles, or -1. */
s8 SlotTake(void) {
  s8 slot;

  if (gUnknown_03000700 > SLOTS - 1) return -1;
  slot = gUnknown_030006E0[gUnknown_03000701++];
  gUnknown_03000701 = gUnknown_03000701 & (SLOTS - 1);
  gUnknown_03000700 += 1;
  return slot;
}

/** SlotFree, 0x02000FB4: gives a slot back. */
void SlotFree(u8 slot) {
  gUnknown_030006E0[gUnknown_03000702++] = slot;
  gUnknown_03000702 &= SLOTS - 1;
  gUnknown_03000700 -= 1;
}

/** DepthClear, 0x02000FEC: nothing on the garden's floor yet this frame. */
void DepthClear(void) {
  s32 i;

  for (i = 0; i <= DISPLAY_HEIGHT + 1; i++) gUnknown_03000798[i] = 0;
  gUnknown_0300083A = 0;
}

/** DepthAdd, 0x0200100C: a node on the floor, drawn over what is behind it. */
void DepthAdd(u8 node, u8 depth) {
  if (depth > DISPLAY_HEIGHT + 48) depth = 0;
  else if (depth > DISPLAY_HEIGHT + 1) depth = DISPLAY_HEIGHT + 1;
  gUnknown_03000708[gUnknown_0300083A][0] = depth;
  gUnknown_03000708[gUnknown_0300083A++][1] = node;
}

/** DepthSort, 0x02001050: the floor's nodes in the order of how far down they are, in the last layer. */
void DepthSort(void) {
  s32 i;

  if ((gUnknown_030046B0 = gUnknown_0300083A) != 0) {
    for (i = 0; i < gUnknown_0300083A; i++) gUnknown_03000798[gUnknown_03000708[i][0]]++;
    for (i = 0; i <= DISPLAY_HEIGHT; i++) {
      u8 *p = &gUnknown_03000798[i];
      p[1] += p[0];
    }
    for (i = gUnknown_0300083A - 1; i >= 0; i--)
      gUnknown_03004260[--gUnknown_03000798[gUnknown_03000708[i][0]]] = gUnknown_03000708[i][1];
    for (i = gUnknown_0300083A - 1; i >= 0; i--) OrderAdd(gUnknown_03004260[i], 3);
  }
}
