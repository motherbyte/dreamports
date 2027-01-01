// What the Tiny Chao Garden's hand carries: a fruit, an egg or a thing, and where it is put down.
#include "garden.h"

/** Node_FruitHeld, 0x02006A3C: a fruit in the hand. */
void Node_FruitHeld(struct Node *node) {
  node->parts = gUnknown_02018B9C;
  node->tile = node->unk1A * 4 + 0xBC;
  node->palette = gUnknown_02018D34[node->unk1A] << 4 | 4;
  node->run = CODE(Node_FruitHeldRun);
  Node_FruitHeldRun(node);
}

/** Node_FruitHeldRun, 0x02006A74: given to the Chao, which eats it if it has room, or left on the grass. */
void Node_FruitHeldRun(struct Node *node) {
  if (gUnknown_03000999 != 0) return;
  if (!(0x80 & gGarden.flags)) {
    gGardenSave.unk21[node->unk19][0] = node->onScreenX = gUnknown_0300099C->onScreenX;
    gGardenSave.unk21[node->unk19][1] = node->onScreenY = gUnknown_0300099C->onScreenY + 19;
    if ((A_BUTTON & gGardenInput.pressed) && gUnknown_0300099C->onScreenX > gUnknown_030009B8 &&
        !(DPAD_ANY & gGardenInput.held)) {
      if (gGardenSave.unk58 == 0 && gUnknown_030009BF == 0 && (1 & gUnknown_030009A0->unk1E) &&
          gUnknown_030009A0->onScreenX - 11 < node->onScreenX && node->onScreenX < gUnknown_030009A0->onScreenX - 11 + 22 &&
          gUnknown_030009A0->onScreenY - 18 < node->onScreenY && node->onScreenY < gUnknown_030009A0->onScreenY - 18 + 28) {
        s32 belly, full;

        GardenSongStart(22);
        gUnknown_0300099C->unk7 = 0;
        gUnknown_0300099C->tile = 0xB4;
        belly = gGardenSave.unk73[1];
        full = 200;
        if (gUnknown_0200E8D4[node->unk1A][1] * 10 > full - belly) {
          s16 x;

          gUnknown_030009A0->unk7 = 8;
          gUnknown_030009A0->size = 11;
          gUnknown_030009A0->tile = 16;
          if (gUnknown_030009A0->onScreenY <= 103) {
            if (gUnknown_030009A0->onScreenX <= 87) x = gUnknown_030009A0->onScreenX + 16;
            else x = gUnknown_030009A0->onScreenX - 16;
          } else {
            if (gUnknown_030009A0->onScreenX <= 139) x = gUnknown_030009A0->onScreenX + 16;
            else x = gUnknown_030009A0->onScreenX - 16;
          }
          gGardenSave.unk21[node->unk19][0] = x;
          gGardenSave.unk21[node->unk19][1] = gUnknown_030009A0->onScreenY - 2;
          Node_Fruit(node);
          return;
        }
        gUnknown_030009A0->size = CHAO_GIVEN;
        gUnknown_030009A0->unk7 = 16;
        gUnknown_030009A0->unk1B = node->unk1A;
        if (gUnknown_030009A0->onScreenX < node->onScreenX) gUnknown_030009A0->unk7 |= 0x80;
        gGardenSave.unk75[1] = 0;
        gGardenSave.unk5A[node->unk19] = 0xFF;
        gUnknown_03000A2A--;
        NodeDestroy(node);
        return;
      } else {
        u8 blocked;

        if (node->onScreenY > 159) gGardenSave.unk21[node->unk19][1] = node->onScreenY = 159;
        blocked = gUnknown_02019D50[(node->onScreenY >> 3) * 22 + (node->onScreenX >> 3)];
        if (blocked == 0) {
          GardenSongStart(22);
          gUnknown_0300099C->unk7 = 0;
          gUnknown_0300099C->tile = 0xB4;
          Node_Fruit(node);
          return;
        }
        GardenSongStart(28);
      }
    }
  }
  OrderAdd(node->index, 1);
}

/** Node_EggHeld, 0x02006CE4: an egg in the hand. */
void Node_EggHeld(struct Node *node) {
  node->parts = gUnknown_02018B9C;
  node->tile = node->unk1A != 0 ? 0xDC : 0xD8;
  node->palette = 0xE4;
  node->run = CODE(Node_EggHeldRun);
  Node_EggHeldRun(node);
}

/** Node_EggHeldRun, 0x02006D14: left on the grass. */
void Node_EggHeldRun(struct Node *node) {
  if (gUnknown_03000999 != 0) return;
  if (!(0x80 & gGarden.flags)) {
    gGardenSave.unk1F = node->onScreenX = gUnknown_0300099C->onScreenX;
    gGardenSave.unk20 = node->onScreenY = gUnknown_0300099C->onScreenY + 19;
    if ((A_BUTTON & gGardenInput.pressed) && gUnknown_0300099C->onScreenX > gUnknown_030009B8 &&
        !(DPAD_ANY & gGardenInput.held)) {
      if (node->onScreenY > 159) gGardenSave.unk20 = node->onScreenY = 159;
      if (gUnknown_02019D50[(node->onScreenY >> 3) * 22 + (node->onScreenX >> 3)] == 0) {
        GardenSongStart(22);
        gUnknown_0300099C->unk7 = 0;
        gUnknown_0300099C->tile = 0xB4;
        Node_Egg(node);
        return;
      }
      GardenSongStart(28);
    }
  }
  OrderAdd(node->index, 1);
}

/** Node_ThingHeld, 0x02006DE4: one of the three things in the hand. */
void Node_ThingHeld(struct Node *node) {
  node->parts = gUnknown_02018B9C;
  node->tile = node->unk1A * 4 + 0xE0;
  node->palette = gUnknown_02018D3B[node->unk1A] << 4 | 4;
  node->run = CODE(Node_ThingHeldRun);
  Node_ThingHeldRun(node);
}

/** Node_ThingHeldRun, 0x02006E1C: the first given to the Chao, which plays if its mood is good, or left on the grass, and
 * the second on the water. */
void Node_ThingHeldRun(struct Node *node) {
  if (node->unk1A == 1) gGardenSave.unkCD[2] = 0;
  if (gUnknown_03000999 != 0) return;
  if (!(0x80 & gGarden.flags)) {
    gGardenSave.unk31[node->unk1A][0] = node->onScreenX = gUnknown_0300099C->onScreenX;
    gGardenSave.unk31[node->unk1A][1] = node->onScreenY = gUnknown_0300099C->onScreenY + 19;
    if ((A_BUTTON & gGardenInput.pressed) && gUnknown_0300099C->onScreenX > gUnknown_030009B8 &&
        !(DPAD_ANY & gGardenInput.held)) {
      if (node->unk1A == 0 && gGardenSave.unk58 == 0 && gUnknown_030009BF == 0 && (1 & gUnknown_030009A0->unk1E) &&
          gUnknown_030009A0->onScreenX - 11 < node->onScreenX && node->onScreenX < gUnknown_030009A0->onScreenX - 11 + 22 &&
          gUnknown_030009A0->onScreenY - 18 < node->onScreenY && node->onScreenY < gUnknown_030009A0->onScreenY - 18 + 28) {
        s16 x;
        u8 turned;

        GardenSongStart(22);
        gUnknown_0300099C->unk7 = 0;
        gUnknown_0300099C->tile = 0xB4;
        if (gUnknown_030009A0->onScreenY <= 103) {
          if (gUnknown_030009A0->onScreenX <= 87) {
            x = gUnknown_030009A0->onScreenX + 16;
            turned = 0x80;
          } else {
            x = gUnknown_030009A0->onScreenX - 16;
            turned = 0;
          }
        } else {
          if (gUnknown_030009A0->onScreenX <= 139) {
            x = gUnknown_030009A0->onScreenX + 16;
            turned = 0x80;
          } else {
            x = gUnknown_030009A0->onScreenX - 16;
            turned = 0;
          }
        }
        gGardenSave.unk31[node->unk1A][0] = x;
        gGardenSave.unk31[node->unk1A][1] = gUnknown_030009A0->onScreenY - 2;
        if (gGardenSave.unk73[0] >= 50) {
          gUnknown_030009A0->size = CHAO_PLAYS;
          gUnknown_030009A0->unk1B = node->index;
          gUnknown_030009A0->unk7 = turned;
          node->unk1D = gUnknown_030009A0->unk1D - 1;
          node->palette = gUnknown_02018D3B[node->unk1A] << 4 | 0xC;
          node->kind = 0xFF;
          node->run = CODE(Node_Still);
          Node_Still(node);
          return;
        }
        Node_ThingRun(node);
        return;
      } else {
        u8 blocked;

        if (node->onScreenY > 159) gGardenSave.unk31[node->unk1A][1] = node->onScreenY = 159;
        blocked = gUnknown_02019D50[(node->onScreenY >> 3) * 22 + (node->onScreenX >> 3)];
        if (node->unk1A == 1) blocked = blocked == 0;
        if (blocked == 0) {
          GardenSongStart(22);
          gUnknown_0300099C->unk7 = 0;
          gUnknown_0300099C->tile = 0xB4;
          Node_ThingRun(node);
          return;
        }
        GardenSongStart(28);
      }
    }
  }
  OrderAdd(node->index, 1);
}
