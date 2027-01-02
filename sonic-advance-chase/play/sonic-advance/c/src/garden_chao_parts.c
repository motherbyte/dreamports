// What the Tiny Chao Garden's Chao is made of: the Chao itself, with no sprite of its own, and the body, the ball, the
// eyes and the shadow that follow it.
#include "garden.h"

extern const struct NodePart gUnknown_020189F4[];
extern const struct NodePart gUnknown_02018A34[];
extern const s8 gUnknown_02018A4C[][5];    // for each picture of the body: where the ball is, where the eyes are, and which
extern u8 gUnknown_02018D3E[];       // the angle of each of the twelve headings
extern const u8 gUnknown_02018D4A[4];      // the four pictures of a step
extern u8 gUnknown_030009BE;               // there is a Chao

/** Node_Chao, 0x02003D5C: the Chao, where the save has it, with its colours and its parts. */
void Node_Chao(struct Node *node) {
  struct Node *part, *ball, *eyes;
  s32 colours;

  if (gGardenSave.unk58 == 0xFF) {
    gUnknown_030009BE = FALSE;
    return;
  }
  gUnknown_030009BE = TRUE;
  part = NodeCreate(CODE(Node_ChaoShadow), node, 0);
  part->parts = gUnknown_020189F4;
  part->tile = 0x16C;
  part->shape = 4;
  part->palette = 0x1C;
  part->unk1B = node->index;
  ball = NodeCreate(CODE(Node_ChaoBall), node, 0);
  ball->tile = 0x16C;
  ball->palette = 0xC;
  ball->unk19 = 1;
  eyes = NodeCreate(CODE(Node_ChaoEyes), node, 0);
  eyes->tile = 0x16C;
  eyes->palette = 0xC;
  part = NodeCreate(CODE(Node_ChaoBody), node, 0);
  part->palette = 0xC;
  part->unk1B = node->index;
  part->kind = 0;
  ball->unk1B = part->index;
  eyes->unk1B = part->index;

  colours = gGardenSave.unk72;
  if (colours != 0) {
    if (colours > 11) {
      const u8 *from = gGardenSave.unkA0[0];
      u16 *to = gUnknown_03000A40;

      for (colours = 0; colours < 16; colours++) {
        *to = from[0] << 8 | from[1];
        from += 2;
        to++;
      }
      colours = 14;
    }
  } else {
    colours = gGardenSave.unk71;
    if (colours > 18) colours = 1;
    if (colours != 0) colours += 2;
    colours = Mod(colours, 3);
    if (colours != 0) colours += 11;
  }
  gUnknown_03000A38[0][1] = colours;
  gUnknown_03000A38[0][0] = 1;

  if (gGardenSave.unk1D == 0) {
    gGardenSave.unk1D = 0x58;
    gGardenSave.unk1E = 0x68;
  }
  node->onScreenX = gGardenSave.unk1D;
  node->onScreenY = node->unk1D = gGardenSave.unk1E;
  node->shape = RandomBelow(12);
  node->size = gUnknown_030009BD;
  node->unk1F = 0;
  ball->onScreenX = node->onScreenX + 1;
  ball->moreHigh = node->onScreenY - 23;
  gUnknown_030009A8[0] = 180;
  gUnknown_030009A8[1] = 60;
  gUnknown_030009A8[2] = 180;
  gUnknown_030009A8[3] = 360;
  gUnknown_030009A8[4] = (Div(gGardenSave.unk73[1], 20) + 4) * 60;
  gUnknown_030009A8[5] = (12 - (gUnknown_03000A2B >> 1)) * 60;
  gUnknown_030009B6 = 0;
  node->run = CODE(Node_ChaoRun);
  Node_ChaoRun(node);
}

/** ChaoTurn, 0x0200583C: a new way to walk, up to two twelfths of a turn from the last. */
void ChaoTurn(struct Node *node) {
  s8 heading = node->shape + RandomBelow(5) - 2;

  if (heading > 11) heading -= 12;
  else if (heading < 0) heading += 12;
  node->shape = heading;
  node->moreHigh = GardenSin(gUnknown_02018D3E[heading]) * 48;
  node->moreLow = GardenCos(gUnknown_02018D3E[heading]) * 48;
  node->atX.part.fraction = node->atY.part.fraction = 0;
}

/** ChaoFacing, 0x020058A4: which of its four ways the body faces with a heading. */
s32 ChaoFacing(u8 heading) {
  if (heading <= 1) heading = 0;
  else if (heading <= 4) heading = 1;
  else if (heading <= 7) heading = 2;
  else if (heading <= 10) heading = 3;
  else heading = 0;
  return heading;
}

/** Node_ChaoShadow, 0x02005F94. */
void Node_ChaoShadow(struct Node *node) {
  struct Node *chao;

  if (0x10 & gGarden.flags) return;
  if (gUnknown_030009BE == 0) {
    NodeDestroy(node);
    return;
  }
  chao = &gNodes[node->unk1B];
  node->onScreenX = chao->onScreenX;
  node->onScreenY = chao->unk1D;
  if (!(1 & chao->unk7)) DepthAdd(node->index, 0);
}

/** Node_ChaoBody, 0x020058C8: the Chao's picture, by what it does and the way it faces. */
void Node_ChaoBody(struct Node *node) {
  struct Node *chao;
  u8 picture, own;

  if (0x10 & gGarden.flags) return;
  if (gUnknown_030009BE == 0) {
    NodeDestroy(node);
    return;
  }
  if (!(0x80 & gGarden.flags)) {
    chao = &gNodes[node->unk1B];
    node->unk7 = chao->unk7;
    node->onScreenX = chao->onScreenX;
    node->onScreenY = chao->palette;
    node->unk1D = chao->unk1D;
    own = TRUE;
    switch (chao->size) {
      default:
        picture = 0x1B;
        break;
      case CHAO_GREETS:
        picture = 0x28;
        break;
      case 11:
        picture = 0;
        node->more.bytes[2] = node->more.bytes[3] = 0;
        break;
      case 12:
        if (++node->more.bytes[2] > 11) {
          node->more.bytes[2] = 0;
          node->more.bytes[3]++;
        }
        picture = gUnknown_02018D4A[3 & node->more.bytes[3]] + 0x2D;
        break;
      case CHAO_BITES:
        if (0x80 & chao->unk7) own = FALSE;
        picture = 0x24;
        node->more.bytes[2] = 0x30;
        break;
      case CHAO_EATS:
        if (0x80 & chao->unk7) own = FALSE;
        node->more.bytes[2]++;
        picture = !(node->more.bytes[2] & 0x30) ? 0x26 : 0x25;
        break;
      case CHAO_ENJOYS:
        picture = gUnknown_02018D4A[((gUnknown_0300099C->unk1A + 0x10) >> 5) & 3] + 0x31;
        break;
      case CHAO_CHEERS:
        picture = (1 & chao->unk19) + 0x27;
        break;
      case CHAO_PLAYING:
        if (0x80 & node->unk7) own = FALSE;
        if (chao->unk19 == 0) picture = 0x25;
        else picture = ((chao->unk19 - 1) & 1) + 0x3A;
        break;
      case CHAO_WALKS:
      case CHAO_DYING:
      case CHAO_GOES_AWAY:
        if (++node->more.bytes[2] > 17) {
          node->more.bytes[2] = 0;
          node->more.bytes[3]++;
          if (!(node->more.bytes[3] & 3) && !(3 & gGarden.flags)) GardenSongStart(15);
        }
        picture = ChaoFacing(chao->shape);
        if (picture == 0) {
          own = FALSE;
          picture = 2;
        }
        picture = (picture - 1) * 3 + gUnknown_02018D4A[3 & node->more.bytes[3]];
        break;
      case 1:
      case CHAO_SLEEPS:
        if ((u8)ChaoFacing(chao->shape) == 0) {
          own = FALSE;
          chao->unk7 |= 0x80;
        } else {
          chao->unk7 &= 0x7F;
        }
        picture = 0x60 & gGarden.frames ? 0x36 : 0x35;
        if ((gGarden.frames & 0x7F) == 0x20 && !(3 & gGarden.flags)) GardenSongStart(20);
        break;
      case CHAO_SITS:
        picture = ChaoFacing(chao->shape);
        if (picture == 0) {
          own = FALSE;
          picture = 2;
        } else if (picture == 3) {
          picture = 1;
        }
        picture += 0x1A;
        break;
      case CHAO_SITS_DOWN:
      case CHAO_SAYS_GOODBYE:
      case CHAO_STAYS:
        picture = ChaoFacing(chao->shape);
        if (picture == 0) {
          own = FALSE;
          picture = 2;
        }
        picture = (picture - 1) * 3;
        break;
      case CHAO_LIES:
        picture = 0x30;
        break;
      case CHAO_LOOKS_ABOUT:
        if (chao->unk19 != 0) picture = 0x42;
        else picture = 0x30;
        break;
      case CHAO_REMARKING:
      case CHAO_SAYS:
      case CHAO_SAYING:
        picture = 0;
        break;
      case CHAO_SAYS_HUNGRY:
      case CHAO_SAYING_HUNGRY:
        picture = 0x2C;
        break;
      case CHAO_GOES_FOR_FRUIT:
      case CHAO_GOES_FOR_THING:
        if (++node->more.bytes[2] > 17) {
          node->more.bytes[2] = 0;
          node->more.bytes[3]++;
          if (!(node->more.bytes[3] & 3) && !(3 & gGarden.flags)) GardenSongStart(15);
        }
        picture = ((chao->unk1A + 0x20) & 0xFF) >> 6;
        if (picture == 0) {
          own = FALSE;
          picture = 2;
        }
        picture = (picture - 1) * 3 + gUnknown_02018D4A[3 & node->more.bytes[3]];
        break;
      case CHAO_LOOKS_AT_THING:
        if (0x80 & chao->unk7) own = FALSE;
        picture = 0x1C;
        break;
      case CHAO_STARVES:
        picture = gGarden.frames & 0x18 ? 0x3F : 0x3E;
        break;
      case CHAO_SULKS:
        picture = gGarden.frames & 0x18 ? 0x41 : 0x40;
        break;
      case CHAO_CRIES:
        if (chao->unk19 != 0) picture = (1 & chao->unk19) + 0x2B;
        else picture = 0;
        break;
      case CHAO_YAWNS:
        switch (chao->unk19) {
          case 0:
          default:
            picture = 0;
            break;
          case 1:
          case 6:
          case 7:
            picture = 0x3C;
            break;
          case 2:
          case 3:
          case 4:
          case 5:
            picture = 0x3D;
            break;
        }
        break;
      case CHAO_GRUMBLES:
        switch (chao->unk19) {
          case 0:
          case 1:
          case 2:
          default:
            picture = 0x1D;
            break;
          case 3:
          case 5:
          case 7:
            picture = 0x1E;
            break;
          case 4:
          case 6:
            picture = 0x1F;
            break;
        }
        break;
      case CHAO_GLAD:
        switch (chao->unk19) {
          case 0:
          default:
            picture = 0;
            break;
          case 1:
            picture = 0x29;
            break;
          case 2:
          case 3:
            picture = 0x2A;
            break;
        }
        break;
      case CHAO_SAD:
        switch (chao->unk19) {
          case 0:
          default:
            picture = 0;
            break;
          case 1:
            picture = 0x20;
            break;
          case 2:
          case 3:
            picture = 0x21;
            break;
        }
        break;
      case CHAO_BORED:
        picture = 0x34;
        break;
    }
    node->parts = own ? gUnknown_020189B4 : gUnknown_020189D4;
    node->tile = picture * 9 + 0x1A4;
    node->unk19 = picture;
    node->unk1E = own;
  }
  if (!(1 & node->unk7)) DepthAdd(node->index, node->unk1D);
}

/** Node_ChaoBall, 0x02005D5C: the ball over the head, which goes after it and shows how the Chao feels. */
void Node_ChaoBall(struct Node *node) {
  struct Node *body;

  if (0x10 & gGarden.flags) return;
  if (gUnknown_030009BE == 0) {
    NodeDestroy(node);
    return;
  }
  body = &gNodes[node->unk1B];
  if (!(0x80 & gGarden.flags)) {
    s8 x, y;
    s32 picture = 0x78 & body->unk7;

    switch (picture) {
      default:
        picture = 0;
        break;
      case 0x40:
        picture = 1;
        break;
      case 0x20:
        picture = 2;
        break;
      case 0x10:
        picture = gGarden.frames & picture ? 3 : 4;
        break;
      case 8:
        picture = gGarden.frames & picture ? 5 : 6;
        break;
    }
    node->parts = &gUnknown_020189FC[(s8)picture];
    x = gUnknown_02018A4C[body->unk19][0];
    y = gUnknown_02018A4C[body->unk19][1];
    if (body->unk1E == 0) x = -x - 6;
    node->atX.fixed += ((s16)(x + body->onScreenX - node->onScreenX) << 16) >> 3;
    node->more.word += ((s16)(y + body->onScreenY - node->moreHigh) << 16) >> 2;
    node->onScreenY = node->moreHigh + Div(GardenCos(node->unk19), 128);
    node->unk19 += 4;
  }
  if (!(1 & body->unk7)) DepthAdd(node->index, body->unk1D);
}

/** Node_ChaoEyes, 0x02005E7C: the shut eyes, for a moment every three seconds, or while it sleeps. */
void Node_ChaoEyes(struct Node *node) {
  struct Node *body;
  s8 x;
  u32 of;
  u8 picture;

  if (0x10 & gGarden.flags) return;
  if (gUnknown_030009BE == 0) {
    NodeDestroy(node);
    return;
  }
  body = &gNodes[node->unk1B];
  if (!(0x80 & gGarden.flags)) {
    if (4 & body->unk7) {
      node->unk7 = 1;
    } else if (node->unk7 == 0) {
      if (1 & node->unk19) of = 11;
      else of = 180;
      if (++node->unk1A >= of) {
        node->unk1A = 0;
        node->unk7 = 1;
      }
      return;
    } else if (++node->unk1A > 4) {
      node->unk1A = 0;
      node->unk7 = 0;
      node->unk19++;
    }
  }
  of = body->unk19;
  x = gUnknown_02018A4C[of][2];
  if (x == 0) return;
  picture = gUnknown_02018A4C[of][4];
  if (body->unk1E == 0) {
    x = -x;
    if (picture != 0) picture = 1;
  }
  node->onScreenX = x + body->onScreenX;
  node->onScreenY = gUnknown_02018A4C[of][3] + body->onScreenY;
  node->parts = &gUnknown_02018A34[picture];
  if (node->unk7 != 0 && !(1 & body->unk7)) DepthAdd(node->index, body->unk1D);
}
