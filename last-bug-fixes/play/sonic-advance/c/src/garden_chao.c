// The Tiny Chao Garden's Chao: what it needs as time goes by, and each thing it does, frame by frame.
#include "garden.h"


#define CHAO_MAP ((u16 (*)[32])BG_MAP(29))
#define CHAO_LIFE 216000
#define GROUND(node) gUnknown_02019D50[((node)->onScreenY >> 3) * 22 + ((node)->onScreenX >> 3)]

/** Node_ChaoRun, 0x02003F20 to 0x02005162. */
void Node_ChaoRun(struct Node *node) {
  u8 width, height;
  s32 i, value;
  struct Node *other;

  if (0x92 & gGarden.flags) return;
  if (!(0x20 & gGarden.flags)) {
    if (--gUnknown_030009A8[0] == 0) {
      gUnknown_030009A8[0] = 180;
      if (gGardenSave.unk75[1] < 200) gGardenSave.unk75[1]++;
    }
    if (--gUnknown_030009A8[1] == 0) {
      gUnknown_030009A8[1] = 60;
      if (gGardenSave.unk75[0] < 200) gGardenSave.unk75[0]++;
    }
    if (--gUnknown_030009A8[2] == 0) {
      gUnknown_030009A8[2] = 180;
      if (gGardenSave.unk73[1] != 0) gGardenSave.unk73[1]--;
    }
    if (gGardenSave.unk73[1] >= 190) {
      if (--gUnknown_030009A8[3] == 0) {
        gUnknown_030009A8[3] = 360;
        if (gGardenSave.unk73[0] < 200) gGardenSave.unk73[0]++;
      }
    }
    if (gGardenSave.unk73[1] >= 110 && gUnknown_03000A2B < 4) {
      gUnknown_030009A8[4] = (Div(gGardenSave.unk73[1], 20) + 4) * 60;
      gUnknown_030009A8[5] = (12 - (gUnknown_03000A2B >> 1)) * 60;
    } else {
      if (gGardenSave.unk73[1] < 110) {
        if (--gUnknown_030009A8[4] == 0) {
          gUnknown_030009A8[4] = (Div(gGardenSave.unk73[1], 20) + 4) * 60;
          if (gGardenSave.unk73[0] != 0) gGardenSave.unk73[0]--;
        }
      }
      if (gUnknown_03000A2B >= 4) {
        if (--gUnknown_030009A8[5] == 0) {
          gUnknown_030009A8[5] = (12 - (gUnknown_03000A2B >> 1)) * 60;
          if (gGardenSave.unk73[0] != 0) gGardenSave.unk73[0]--;
        }
      }
    }
    if (gUnknown_030009B6 != 0) gUnknown_030009B6--;
    if (gGardenSave.unk73[0] != 0) gGardenSave.unkD0 = CHAO_LIFE;
    else if (gGardenSave.unkD0 != 0) gGardenSave.unkD0--;
  }

  node->unk1E = 3;
  switch (node->size) {
    case CHAO_STANDS:
    default:
      node->unk7 = 0;
      node->tile = 90;
      node->size = CHAO_WAITS;
      // fallthrough
    case 1:
    case CHAO_WAITS:
      if (!(0x20 & gGarden.flags)) {
        if (--node->tile == 0) ChaoThink(node);
      } else if (gGardenSave.unk58 == 0xFF) {
        node->moreHigh = Div((node->onScreenX - 0x58) << 8, 0x40);
        if (node->onScreenY < 0x68) {
          node->atY.part.fraction = node->onScreenY;
          node->moreLow = 0x68 - node->onScreenY;
          node->unk1A = 0;
          node->size = CHAO_LEAVES_UP;
        } else {
          node->moreLow = node->onScreenY - 0x2E;
          node->unk1A = 0x40;
          node->size = CHAO_LEAVES_DOWN;
        }
        GardenSongStart(32);
        gUnknown_030009BC = 1;
      }
      break;

    case CHAO_LEAVES_UP:
      node->unk1A += 2;
      if (node->unk1A > 0x80) {
        gUnknown_030009BF = 0xFF;
        node->run = CODE(Node_Chao);
        return;
      }
      node->atX.fixed -= node->moreHigh << 8;
      if (node->unk1A > 0x40) {
        node->unk1F = 0x3A - Div(0x3A * GardenCos(node->unk1A), 0x100);
      } else {
        node->onScreenY = node->atY.part.fraction + Div(GardenCos(node->unk1A) * node->moreLow, 0x100);
      }
      gUnknown_030009BC = 1;
      break;

    case CHAO_LEAVES_DOWN:
      node->unk1A++;
      if (node->unk1A > 0x80) {
        gUnknown_030009BF = 0xFF;
        node->run = CODE(Node_Chao);
        return;
      }
      node->atX.fixed -= node->moreHigh << 8;
      node->unk1F = node->moreLow - Div(GardenCos(node->unk1A) * node->moreLow, 0x100);
      gUnknown_030009BC = 1;
      break;

    case CHAO_COMES:
      GardenSongStart(33);
      node->unk7 = 1;
      node->onScreenX = 0x58;
      node->onScreenY = node->unk1D = 0x68;
      node->unk1A = 70;
      node->unk1F = 0x3A;
      node->size++;
      // fallthrough
    case 6:
      gUnknown_030009BC = 1;
      if (--node->unk1A != 0) break;
      node->unk7 = 0;
      node->size++;
      // fallthrough
    case 7:
      node->unk1F = (0x3A * GardenSin(node->unk1A)) >> 8;
      node->unk1A += 2;
      if (node->unk1A < 0x40) break;
      node->unk7 = 0x40;
      node->unk1A = 1;
      node->size++;
      // fallthrough
    case 8:
      node->unk1F = GardenCos(node->unk1A) >> 6;
      node->unk1A += 8;
      if ((s8)node->unk1A >= 0) break;
      gUnknown_030009BF = node->unk1F = 0;
      node->size = CHAO_STANDS;
      break;

    case CHAO_HATCHED:
      node->unk7 = 0;
      node->tile = 90;
      node->size++;
      // fallthrough
    case CHAO_GREETS:
      gUnknown_030009BC = 1;
      node->unk1E = 0;
      if (--node->tile == 0) node->size = CHAO_STANDS;
      break;

    case 11:
      if (0x20 & gGarden.flags) {
        node->size = CHAO_STANDS;
        break;
      }
      node->unk1E = 2;
      if (--node->tile == 0) {
        node->tile = 84;
        node->size++;
      }
      break;

    case 12:
      if (0x20 & gGarden.flags) {
        node->size = CHAO_STANDS;
        break;
      }
      node->unk1E = 2;
      if (--node->tile == 0) ChaoThink(node);
      break;

    case CHAO_GIVEN:
      for (i = 0; i < 2; i++) {
        value = gUnknown_0200E8D4[node->unk1B][i] * 20 + *(i + gGardenSave.unk73);
        if (value < 0) value = 0;
        else if (value > 200) value = 200;
        *(i + gGardenSave.unk73) = value;
      }
      for (i = 0; i < 5; i++) {
        value = *(i + gGardenSave.progress) + gUnknown_0200E8D4[node->unk1B][i + 2] * 10;
        if (value < 0) {
          value = 0;
        } else if (value > 99) {
          value -= 100;
          if (*(i + gGardenSave.levels) >= 99) {
            value = 99;
          } else {
            s32 ability, gain;

            (*(i + gGardenSave.levels))++;
            ability = *(i + gGardenSave.unk90);
            ability = (0xFF & *(i + gGardenSave.unk90)) << 8 | (u16)ability >> 8;
            gain = *(i + gGardenSave.unk80) * 3 + 10 + RandomBelow(5) + 1;
            if (gGardenSave.unk73[0] > 180) {
              s32 more = ability + 1;
              ability = more + gain;
            } else {
              ability += gain;
            }
            if (ability > 9999) ability = 9999;
            *(i + gGardenSave.unk90) = (0xFF & ability) << 8 | (0xFF00 & ability) >> 8;
          }
        }
        *(i + gGardenSave.progress) = value;
      }
      other = NodeCreate(CODE(Node_FruitEaten), node, 0);
      other->unk1A = node->unk1B;
      other->unk1B = node->index;
      node->tile = 16;
      node->size++;
      // fallthrough
    case CHAO_BITES:
      gUnknown_030009BC = 1;
      node->unk1E = 0;
      if (--node->tile == 0) {
        node->tile = 240;
        node->size++;
      }
      break;

    case CHAO_EATS:
      gUnknown_030009BC = 1;
      node->unk1E = 0;
      if (--node->tile == 0) ChaoThink(node);
      break;

    case CHAO_PETTED:
      node->tile = 63;
      node->size++;
      // fallthrough
    case CHAO_ENJOYS:
      if (0x20 & gGarden.flags) {
        node->size = CHAO_STANDS;
        break;
      }
      node->unk1E = 0;
      if (--node->tile == 0) {
        gGardenSave.unk75[1] = 0;
        if (gUnknown_030009B6 != 0) {
          ChaoThink(node);
        } else {
          gGardenSave.unk73[0] += 20;
          if (gGardenSave.unk73[0] > 200) gGardenSave.unk73[0] = 200;
          node->size = CHAO_PLEASED;
        }
        gUnknown_030009B6 = 1800;
      }
      break;

    case CHAO_PLEASED:
      node->unk19 = 0;
      node->unk1A = 20;
      node->size++;
      // fallthrough
    case CHAO_CHEERS:
      if (0x20 & gGarden.flags) {
        node->size = CHAO_STANDS;
        break;
      }
      if (--node->unk1A == 0) {
        node->unk1A = 20;
        if (++node->unk19 > 5) ChaoThink(node);
      }
      break;

    case CHAO_PLAYS:
      if (gGardenSave.unk62 > 3) gGardenSave.unk62 = 0;
      if (gGardenSave.unk62 == 3) {
        node->tile = 144;
      } else {
        node->tile = 80;
        gGardenSave.unk62++;
      }
      node->unk19 = 0;
      node->unk1A = 16;
      node->size++;
      // fallthrough
    case CHAO_PLAYING:
      gUnknown_030009BC = 1;
      node->unk1E = 0;
      if (--node->unk1A == 0) {
        node->unk1A = 20;
        node->unk19++;
        if (node->unk19 == 2) {
          if (node->tile > 80) GardenSongStart(26);
          else GardenSongStart(36);
        }
      }
      other = &gNodes[node->unk1B];
      if (node->unk19 == 0) {
        other->onScreenY = node->onScreenY - 1;
        node->more.bytes[3] = 15;
      } else if ((node->unk19 - 1) & 1) {
        other->onScreenY = node->onScreenY - 3;
        node->more.bytes[3] = 15;
      } else {
        other->onScreenY = node->onScreenY - 3;
        node->more.bytes[3] = 14;
      }
      if (0x80 & node->unk7) {
        other->onScreenX = node->onScreenX + node->more.bytes[3];
        other->size = 16;
      } else {
        other->onScreenX = node->onScreenX - node->more.bytes[3];
        other->size = 0;
      }
      if (--node->tile == 0) {
        other->run = CODE(Node_ThingRun);
        ChaoThink(node);
      }
      break;

    case CHAO_WALKS:
      if (0x20 & gGarden.flags) {
        node->size = CHAO_STANDS;
        break;
      }
      ChaoStep(node);
      if (GROUND(node) != 0) {
        node->atX.fixed -= node->moreHigh;
        node->atY.fixed -= node->moreLow;
        node->moreHigh = -node->moreHigh;
        node->moreLow = -node->moreLow;
        node->shape += 6;
        if (node->shape > 11) node->shape -= 12;
      }
      if (--node->tile == 0) ChaoThink(node);
      break;

    case CHAO_SLEEPS:
      node->unk1E = 2;
      if (0x20 & gGarden.flags) {
        node->tile = 1;
        node->size = 1;
        break;
      }
      if (node->unk19 != 0) {
        if (--node->unk19 == 0) {
          if (gGardenSave.unk75[0] < 40) {
            ChaoThink(node);
          } else {
            gGardenSave.unk73[0] -= Div(gGardenSave.unk73[0], 5);
            node->tile = 90;
            node->size = CHAO_WAKES;
            node->unk7 = 0xC;
          }
        }
      } else if (!(gGarden.frames & 3)) {
        if (--gGardenSave.unk75[0] == 0) ChaoThink(node);
      }
      break;

    case CHAO_WAKES:
      if (0x20 & gGarden.flags) {
        node->size = CHAO_STANDS;
        break;
      }
      if (--node->tile == 0) ChaoThink(node);
      break;

    case CHAO_SITS:
    case CHAO_SITS_DOWN:
    case CHAO_LIES:
      if (0x20 & gGarden.flags) {
        node->size = CHAO_STANDS;
        break;
      }
      if (--node->tile == 0) ChaoThink(node);
      break;

    case CHAO_LOOKS:
      node->unk19 = 0;
      node->unk1A = 60;
      node->size++;
      // fallthrough
    case CHAO_LOOKS_ABOUT:
      if (0x20 & gGarden.flags) {
        node->size = CHAO_STANDS;
        break;
      }
      if (node->unk1A != 0) {
        if (--node->unk1A == 0) {
          node->unk19 = 1;
          node->unk7 |= 0x20;
        }
      }
      if (--node->tile == 0) ChaoThink(node);
      break;

    case CHAO_REMARKS:
      if (0x20 & gGarden.flags) {
        node->size = CHAO_STANDS;
        break;
      }
      if (gGardenSave.unkCC > 93) {
        for (i = 0; i < 13; i++) gGardenSave.unkC0[i] = 0;
      }
      gGardenSave.unkC0[3] |= 0x20;
      // one it hasn't made since it made them all: `width` and `height` are its byte and its bit
      width = RandomBelow(94);
      if (width > 28) width++;
      i = 0;
      if (gGardenSave.unkC0[width >> 3] >> (width & 7) & 1) {
        height = width & 7;
        width >>= 3;
        while (TRUE) {
          if (!(gGardenSave.unkC0[width] >> height & 1)) {
            width = height | width << 3;
            i = 0;
            break;
          }
          if (++height > 7) {
            height = 0;
            if (++width > 11) width = 0;
          }
          if (width == 11 && height == 7) {
            height = 0;
            width = 0;
            if (++i > 2) break;
          }
        }
      }
      if (i != 0) {
        gGardenSave.unkCC = 94;
        ChaoThink(node);
        break;
      }
      gGardenSave.unkC0[width >> 3] |= 1 << (width & 7);
      gGardenSave.unkCC++;
      if (!TextBubble(width + 0x39, &width, &height)) {
        ChaoThink(node);
        break;
      }
      if (node->onScreenY >= 96) {
        i = (node->onScreenY >> 3) - (u16)(height + 3);
      } else {
        i = (node->onScreenY >> 3) + 1;
      }
      MapQueueAdd((u16 *)GARDEN_WORK, &CHAO_MAP[i][(22 - (0xFE & width)) >> 1], width, height, 0xC000);
      GardenSongStart(31);
      node->tile = 30;
      node->size++;
      // fallthrough
    case CHAO_REMARKING:
    case CHAO_SAYING:
    case CHAO_SAYING_HUNGRY:
      gUnknown_030009BC = 1;
      node->unk1E = 0;
      gUnknown_03000999 = 1;
      if (node->tile != 0) node->tile--;
      if ((A_BUTTON & gGardenInput.pressed) && node->tile == 0) {
        MapQueueAdd(NULL, CHAO_MAP[0], 0xFF, 0, 0);
        gUnknown_03000999 = 0;
        ChaoThink(node);
      }
      break;

    case CHAO_DYING:
      gUnknown_030009BC = 1;
      node->unk1E = 2;
      if (node->onScreenY != 0x57) {
        if (node->onScreenY > 0x57) {
          node->shape = 9;
          node->atY.fixed -= 0x3000;
        } else {
          node->shape = 3;
          node->atY.fixed += 0x3000;
        }
      } else if (node->onScreenX != 0x58) {
        if (node->onScreenX > 0x58) {
          node->shape = 6;
          node->atX.fixed -= 0x3000;
        } else {
          node->shape = 0;
          node->atX.fixed += 0x3000;
        }
      } else {
        node->shape = 3;
        TextBubble(0xBC, &width, &height);
        MapQueueAdd((u16 *)GARDEN_WORK, &CHAO_MAP[(s16)((node->onScreenY >> 3) + 1)][(22 - (0xFE & width)) >> 1], width, height, 0xC000);
        node->tile = 60;
        GardenSongStart(2);
        GardenSongStart(31);
        gGarden.flags |= 4;
        node->size++;
      }
      break;

    case CHAO_SAYS_GOODBYE:
      gUnknown_030009BC = 1;
      node->unk1E = 0;
      if (--node->tile == 0) {
        node->shape = 6;
        node->unk19 = 0;
        node->size = CHAO_GOES_AWAY;
      }
      break;

    case CHAO_GOES_AWAY:
      gUnknown_030009BC = 1;
      node->unk1E = 2;
      if (node->unk19 != 0) {
        node->shape = 3;
        TextBubble(0xC0, &width, &height);
        MapQueueAdd((u16 *)GARDEN_WORK, &CHAO_MAP[(s16)((node->onScreenY >> 3) + 1)][(22 - (0xFE & width)) >> 1], width, height, 0xC000);
        MapQueueAdd(NULL, CHAO_MAP[0], 0xFF, 0, 0);
        node->tile = 30;
        node->size = CHAO_STAYS;
        GardenSongStart(1);
      } else {
        node->atX.fixed -= 0x1400;
        if (node->onScreenX < -12) {
          struct GardenSaveData *save = &gGardenSave;

          gUnknown_030009BF = 0xFF;
          save->unk58 |= 0xFF;
          node->run = CODE(Node_Chao);
          gGarden.flags &= ~4;
          GardenSongStart(1);
          MapQueueAdd(NULL, CHAO_MAP[0], 0xFF, 0, 0);
          gUnknown_03000A38[0][1] = 0;
          gUnknown_03000A38[0][0] = 1;
        }
      }
      break;

    case CHAO_STAYS:
      gUnknown_030009BC = 1;
      node->unk1E = 0;
      if (node->tile != 0) node->tile--;
      if ((A_BUTTON & gGardenInput.pressed) && node->tile == 0) {
        MapQueueAdd(NULL, CHAO_MAP[0], 0xFF, 0, 0);
        gGarden.flags &= ~4;
        gGardenSave.unkD0 = CHAO_LIFE;
        node->shape = 0;
        ChaoThink(node);
      }
      break;

    case CHAO_GOES_FOR_FRUIT:
      if (0x20 & gGarden.flags) {
        node->size = CHAO_STANDS;
        break;
      }
      if (gUnknown_03000DD0[node->unk1B] == 0) {
        node->unk7 = (0xBF & node->unk7) | 0x20;
        node->size = CHAO_SITS_DOWN;
        node->tile = 60;
        break;
      }
      node->atX.fixed += node->moreHigh;
      node->atY.fixed += node->moreLow;
      if (GROUND(node) != 0) {
        node->atX.fixed -= node->moreHigh;
        node->atY.fixed -= node->moreLow;
        ChaoThink(node);
        break;
      }
      if (node->unk19 != 0) {
        if (--node->unk19 == 0) node->unk7 &= 0xBF;
      }
      if (--node->tile == 0) {
        node->size = CHAO_GIVEN;
        node->unk7 = 0x10;
        if ((s8)(node->unk1A - 0x40) < 0) node->unk7 = 0x90;
        width = gUnknown_03000998;
        node->unk1B = gNodes[width].unk1A;
        gGardenSave.unk5A[gNodes[width].unk19] = 0xFF;
        gUnknown_03000A2A--;
        gNodes[width].run = CODE(NodeDestroy);
      }
      break;

    case CHAO_GOES_FOR_THING:
      if (0x20 & gGarden.flags) {
        node->size = CHAO_STANDS;
        break;
      }
      if (gUnknown_030009A4 == NULL) {
        node->unk7 = (0xBF & node->unk7) | 0x20;
        node->size = CHAO_SITS_DOWN;
        node->tile = 60;
        break;
      }
      node->atX.fixed += node->moreHigh;
      node->atY.fixed += node->moreLow;
      if (GROUND(node) != 0) {
        node->atX.fixed -= node->moreHigh;
        node->atY.fixed -= node->moreLow;
        ChaoThink(node);
        break;
      }
      if (node->unk19 != 0) {
        if (--node->unk19 == 0) node->unk7 &= 0xBF;
      }
      if (--node->tile == 0) {
        node->size = CHAO_LOOKS_AT_THING;
        node->tile = (RandomBelow(3) + 3) * 60;
        node->unk7 = 0;
        if (node->onScreenX < gUnknown_030009A4->onScreenX) node->unk7 = 0x80;
      }
      break;

    case CHAO_LOOKS_AT_THING:
      if (0x20 & gGarden.flags) {
        node->size = CHAO_STANDS;
        break;
      }
      if (gUnknown_030009A4 == NULL) {
        node->size = CHAO_GRUMBLES;
        node->unk1A = 15;
        node->unk19 = 0;
        break;
      }
      if (--node->tile == 0) {
        i = GardenRandom();
        if ((i -= 0xCCC) < 0) {
          node->unk19 = 0;
          node->size = CHAO_SLEEPS;
          if (gGardenSave.unk75[0] < 90) gGardenSave.unk75[0] = 90;
          break;
        }
        if ((i -= 0xCCC) < 0) {
          node->unk19 = 0x79;
          node->size = CHAO_SAYS;
          break;
        }
        if ((i -= 0xCCC) < 0) {
          node->unk19 = 0x7B;
          node->size = CHAO_SAYS;
          break;
        }
        if ((i -= 0xCCC) < 0) {
          node->unk19 = 0x7D;
          node->size = CHAO_SAYS;
          break;
        }
        if ((i -= 0xCCC) < 0) {
          node->unk19 = 0x7F;
          node->size = CHAO_SAYS;
          break;
        }
        ChaoThink(node);
      }
      break;

    case CHAO_SAYS:
    case CHAO_SAYS_HUNGRY:
      if (0x20 & gGarden.flags) {
        node->size = CHAO_STANDS;
        break;
      }
      TextBubble(node->unk19 + 0x39, &width, &height);
      if (node->onScreenY >= 96) {
        i = (node->onScreenY >> 3) - (u16)(height + 3);
      } else {
        i = (node->onScreenY >> 3) + 1;
      }
      MapQueueAdd((u16 *)GARDEN_WORK, &CHAO_MAP[i][(22 - (0xFE & width)) >> 1], width, height, 0xC000);
      GardenSongStart(31);
      node->tile = 30;
      if (node->size == CHAO_SAYS) node->size = CHAO_SAYING;
      else node->size = CHAO_SAYING_HUNGRY;
      break;

    case CHAO_STARVES:
    case CHAO_SULKS:
    case CHAO_BORED:
      if (0x20 & gGarden.flags) {
        node->size = CHAO_STANDS;
        break;
      }
      if (--node->tile == 0) ChaoThink(node);
      break;

    case CHAO_CRIES:
      if (0x20 & gGarden.flags) {
        node->size = CHAO_STANDS;
        break;
      }
      if (--node->unk1A == 0) {
        node->unk1A = 20;
        if (++node->unk19 > 5) ChaoThink(node);
      }
      break;

    case CHAO_YAWNS:
    case CHAO_GRUMBLES:
      if (0x20 & gGarden.flags) {
        node->size = CHAO_STANDS;
        break;
      }
      if (--node->unk1A == 0) {
        node->unk1A = 15;
        if (++node->unk19 > 7) ChaoThink(node);
      }
      break;

    case CHAO_GLAD:
    case CHAO_SAD:
      if (0x20 & gGarden.flags) {
        node->size = CHAO_STANDS;
        break;
      }
      if (--node->unk1A == 0) {
        node->unk1A = 30;
        if (++node->unk19 > 3) ChaoThink(node);
      }
      break;
  }

  node->palette = node->onScreenY - node->unk1F;
  node->unk1D = node->onScreenY;
  gGardenSave.unk1D = node->onScreenX;
  gGardenSave.unk1E = node->onScreenY;
  for (i = 0; i < 8; i++) gUnknown_03000DD0[i] = 0;
  gUnknown_030009A4 = NULL;
}
