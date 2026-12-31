// The other console's link on the Tiny Chao Garden's screen: the sign that comes down while its cable is in, and the
// words over the garden while a Chao goes or comes.
#include "garden.h"

extern const u16 gUnknown_0201888E[];
extern const struct NodePart gUnknown_02018C7C[];
extern const struct NodePart gUnknown_02018CAC[];
extern vu8 gUnknown_03003818;
extern vu8 gUnknown_0300381C;
extern s32 gUnknown_03003820;
extern vu8 gUnknown_03003824;
extern vu8 gUnknown_03003828;
extern vu8 gUnknown_0300382C;

#define LINK_MAP ((u16 (*)[32])BG_MAP(29))
#define LINK_HIDDEN -48

/** Node_Link, 0x020029EC: the sign, over the top of the screen. */
void Node_Link(struct Node *node) {
  node->onScreenX = 88;
  node->onScreenY = LINK_HIDDEN;
  node->parts = gUnknown_02018C7C;
  node->tile = 0x14B;
  node->palette = 0xC;
  node->unk1F = 0;
  node->unk1E = 0;
  node->run = CODE(Node_LinkRun);
}

/** Node_LinkRun, 0x02002A1C: brings the sign down when the link starts and up when it ends, says what it does, and
 *  takes the Chao that came. */
void Node_LinkRun(struct Node *node) {
  u8 width, height;
  u8 on, asked, received, sent;
  s32 i;

  if (0x93 & gGarden.flags) {
    if (node->onScreenY > LINK_HIDDEN) DepthAdd(node->index, 160);
    gUnknown_030009BC = 0;
    return;
  }

  REG_WRITE16(REG_IME, 0);
  gUnknown_0300381C;
  on = gUnknown_0300382C;
  asked = gUnknown_03003828;
  received = gUnknown_03003818;
  sent = gUnknown_03003824;
  REG_WRITE16(REG_IME, 1);

  if (on) {
    if (node->unk19 != 0) {
      if (A_BUTTON & gGardenInput.pressed) {
        node->unk19 = 0;
        node->onScreenY = 15;
        MapQueueAdd(NULL, LINK_MAP[0], 0xFF, 0, 0);
        REG_WRITE16(REG_IME, 0);
        gUnknown_03003818 = gUnknown_03003824 = 0;
        REG_WRITE16(REG_IME, 1);
      }
    } else {
      if (gGarden.flags & 0x40) {
        if (asked) {
          if (node->unk1F == 0) {
            node->unk1E = 0;
            node->unk1F = 1;
            TextWindow(0x38, &width, &height);
            MapQueueAdd((u16 *)GARDEN_WORK, &LINK_MAP[(20 - ((height + 6) & 0xFE)) >> 1][(30 - ((width - 1) & 0xFE)) >> 1], width, height, 0xD000);
            MapQueueAdd(gUnknown_0201888E, &LINK_MAP[((20 - ((height + 6) & 0xFE)) >> 1) + height][15], 4, 5, 0xD1F1);
            MapQueueAdd(NULL, LINK_MAP[0], 0xFF, 0, 0);
            RegQueueAdd(0, 0xE2FF & gUnknown_030009BA);
          }
        } else {
          if (node->unk1E == 0) {
            node->unk1E = 1;
            node->unk1F = 0;
            TextBox(0x35, &width, &height);
            MapQueueAdd((u16 *)GARDEN_WORK, &LINK_MAP[(20 - (0xFE & height)) >> 1][(30 - (0xFE & width)) >> 1], width, height, 0x5000);
            MapQueueAdd(NULL, LINK_MAP[0], 0xFF, 0, 0);
            RegQueueAdd(0, gUnknown_030009BA);
          }
        }
        REG_WRITE16(REG_IME, 0);
        if (gUnknown_03003824 == 2) gUnknown_03003824 = 0;
        if (gUnknown_03003818 == 2) {
          width = gGardenSave.unk58;
          CpuSet(gGarden.received, &gGardenSave.unk58, (u32)gUnknown_03003820 / 2 & 0x1FFFFF);
          gUnknown_03003818 = 0;
          REG_WRITE16(REG_IME, 1);
          gGardenSave.unk68 = 0;
          gGardenRings = (gGardenSave.ringsForLink & 0xFF) << 24 | (gGardenSave.ringsForLink & 0xFF00) << 8
            | (gGardenSave.ringsForLink & 0xFF0000) >> 8 | gGardenSave.ringsForLink >> 24;
          if (width != 0 && gGardenSave.unk58 == 0) {
            gUnknown_030009BD = 5;
            gGardenSave.unk1D = 0x58;
            gGardenSave.unk1E = 0x68;
            gGardenSave.unkD0 = 216000;
          }
          GardenSave();
        }
        REG_WRITE16(REG_IME, 1);
      }
      if (node->onScreenY <= 15) {
        if (node->onScreenY <= LINK_HIDDEN) {
          for (i = 0; i < 6; i++) {
            struct Node *spark = NodeCreate(CODE(Node_LinkSpark), node, 0);

            spark->parts = gUnknown_02018CAC;
            spark->tile = 0x14B;
            spark->unk1A = i * 42;
            spark->unk1B = node->index;
          }
          GardenSongStart(34);
        }
        gGarden.flags |= 0x20;
        if (++node->onScreenY > 15) {
          if (gUnknown_030009BC != 0) {
            node->onScreenY--;
          } else {
            gGarden.flags |= 0x40;
            node->unk1E = 1;
            TextBox(0x35, &width, &height);
            MapQueueAdd((u16 *)GARDEN_WORK, &LINK_MAP[(20 - (0xFE & height)) >> 1][(30 - (0xFE & width)) >> 1], width, height, 0x5000);
            GardenSongsStop();
            GardenSongStart(14);
            JoyBusSetState(5);
          }
        }
      }
    }
  } else {
    if (received == 1 || sent == 1) {
      if (node->unk19 == 0) {
        node->unk19 = 1;
        TextBox(0x37, &width, &height);
        MapQueueAdd((u16 *)GARDEN_WORK, &LINK_MAP[(20 - (0xFE & height)) >> 1][(30 - (0xFE & width)) >> 1], width, height, 0x5000);
        GardenSongStart(14);
      } else if (A_BUTTON & gGardenInput.pressed) {
        node->unk1E = 0;
        node->unk19 = 0;
        gGarden.flags &= 0xBF;
        MapQueueAdd(NULL, LINK_MAP[0], 0xFF, 0, 0);
        GardenSongContinue(1);
        REG_WRITE16(REG_IME, 0);
        gUnknown_03003818 = gUnknown_03003824 = 0;
        REG_WRITE16(REG_IME, 1);
      }
      DepthAdd(node->index, 160);
      goto end;
    }
    if (node->unk1E || node->unk1F) {
      if (node->unk1E) {
        node->unk1E = 0;
      } else {
        node->unk1F = 0;
        RegQueueAdd(0, gUnknown_030009BA);
      }
      gGarden.flags &= 0xBF;
      MapQueueAdd(NULL, LINK_MAP[0], 0xFF, 0, 0);
      GardenSongContinue(1);
    }
    if (node->onScreenY <= LINK_HIDDEN) goto end;
    if (node->onScreenY <= 15 || gUnknown_030009BC == 0) {
      if (--node->onScreenY > LINK_HIDDEN) goto draw;
      gGarden.flags &= 0xDF;
    }
  }
  if (node->onScreenY <= LINK_HIDDEN) goto end;
draw:
  DepthAdd(node->index, 160);
end:
  gUnknown_030009BC = 0;
}

/** Node_LinkSpark, 0x02002EF0: one of the six lights that go round the sign. */
void Node_LinkSpark(struct Node *node) {
  u8 depth;

  if (!(0x20 & gGarden.flags)) {
    NodeDestroy(node);
    return;
  }
  if (gGarden.frames & 0x28) node->palette = 0xAC;
  else node->palette = 0x8C;
  if ((s8)++node->unk1A < 0) depth = 159;
  else depth = 161;
  node->atX.fixed = GardenSin(node->unk1A) * 0x1400 + gNodes[node->unk1B].atX.fixed;
  node->atY.fixed = ((GardenCos(node->unk1A) << 16) >> 5) + ((gNodes[node->unk1B].onScreenY + 23) << 16);
  DepthAdd(node->index, depth);
}
