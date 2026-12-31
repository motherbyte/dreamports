// The Tiny Chao Garden's screen where the Chao gets its name: letters in a square, and three words beside them.
#include "garden.h"

#define NAME_LETTERS 7
#define NAME_BLANK 0x5F
#define NAME_VOICED 0xEF                // the two marks that change the letter before them
#define NAME_HALF_VOICED 0xF0
#define NAME_MAP(column, row) ((u16 *)GARDEN_WORK + (row) * 32 + (column))

extern const u8 gUnknown_0201B12C[];
extern const u16 gUnknown_02018E40[];
extern const u16 gUnknown_02018E94[];
extern const u16 gUnknown_02018ED0[];
extern const u16 gUnknown_02018EDC[];
extern const u16 gUnknown_02018EE8[];
extern const u16 gUnknown_02018EF4[][12];
extern const u16 gUnknown_02018F24[][36];
extern const u16 gUnknown_02018FB4[];
extern const u8 gUnknown_02018FCC[21];          // the letters that take the first mark, and from 16 the second
extern const u8 gUnknown_02018D50[15][16];      // the letters on the screen
extern u8 gUnknown_03000DD8[NAME_LETTERS];      // the name so far
extern const u8 gUnknown_0200E970[4];
extern const u8 gUnknown_0200E974[4];
extern const s8 gUnknown_0200E978[4][2][2];

/** NameScreen, 0x0200761C: unpacks and draws it, with the name the Chao has. */
void NameScreen(void) {
  s32 i, j;
  u16 *at;

  WriteRegisters(gUnknown_02018FB4, 6);
  LZ77UnCompWram(gUnknown_0201B12C, (void *)GARDEN_WORK);
  at = (u16 *)GARDEN_WORK;
  for (j = 0; j < 0x2A0; j++) *at++ += 0x820F;
  MapCopy(gUnknown_02018E40, NAME_MAP(21, 1), 7, 6, 0x920F);
  MapCopy(gUnknown_02018E94, NAME_MAP(20, 7), 10, 3, 0x920F);
  MapCopy(gUnknown_02018ED0, NAME_MAP(20, 10), 3, 2, 0xA20F);
  MapCopy(gUnknown_02018EDC, NAME_MAP(26, 10), 3, 2, 0xA20F);
  MapCopy(gUnknown_02018EE8, NAME_MAP(20, 12), 3, 2, 0xA20F);
  MapCopy(gUnknown_02018EF4[gGarden.language], NAME_MAP(23, 12), 6, 2, 0xA20F);
  MapCopy(gUnknown_02018F24[gGarden.language], NAME_MAP(20, 15), 9, 4, 0xA20F);
  at = NAME_MAP(2, 3);
  for (i = 0; i < 15; i++) {
    for (j = 0; j < 16; j++) *at++ = gUnknown_02018D50[i][j] + 0x8000 + GARDEN_FONT;
    at += 16;
  }
  at = NAME_MAP(21, 8);
  for (j = 0; j < NAME_LETTERS; j++) {
    u8 letter = gGardenSave.name[j];

    if (letter == 0) letter = NAME_BLANK;
    gUnknown_03000DD8[j] = letter;
    *at++ = letter + GARDEN_FONT - 0x7000;
  }
  NodeCreate(CODE(Node_NameHand), gNodes, 0);
  NodeCreate(CODE(Node_NameFade), gNodes, 0)->unk1A = 16;
  RegQueueStart(0, 0x1840);
  gGarden.flags = 0x91;
  gGarden.frame = CODE(NameScreenFrame);
}

/** NameScreenFrame, 0x020077D8: a frame of it. */
void NameScreenFrame(void) {
  RegQueueFlush();
  GardenOamCopy();
  GARDEN_FAST_COPY((void *)GARDEN_WORK, (void *)BG_MAP(27), 0x540);
  NodesRun();
  GardenOamBuild();
  if (2 & gGarden.flags) {
    gGarden.fade = 0;
    gGarden.frame = CODE(NameScreenFade);
  }
}

/** NameScreenFade, 0x02007820: to black, and back to the garden. */
void NameScreenFade(void) {
  REG_WRITE16(0x054, ++gGarden.fade);
  if (gGarden.fade > 15) gGarden.frame = CODE(GardenBack);
}

/** Node_NameHand, 0x02007848: where the player is on the screen, first on the last of the words. */
void Node_NameHand(struct Node *node) {
  s32 i;
  struct Node *other;

  node->onScreenX = 2;
  node->onScreenY = 1;
  node->atY.part.fraction = 7;
  node->unk1A = 0;
  node->unk19 = NAME_LETTERS - 1;
  if (gUnknown_03000DD8[NAME_LETTERS - 1] == NAME_BLANK) {
    for (i = NAME_LETTERS - 2; i >= 0; i--) {
      if (gUnknown_03000DD8[i] != NAME_BLANK) break;
      node->unk19--;
    }
  }
  i = NodeCreate(CODE(Node_NameEyes), node, 0)->index;
  node->more.bytes[0] = i;
  other = NodeCreate(CODE(Node_NameChao), node, 0);
  other->unk1B = i;
  node->more.bytes[3] = other->index;
  node->run = CODE(Node_NameHandRun);
}

/** Node_NameHandRun, 0x020078C8: Up, Down, Left and Right go over the letters and the words; A types the letter or does
 * what the word says, B takes a letter away, and START keeps the name. */
void Node_NameHandRun(struct Node *node) {
  u16 keys;
  s32 i;
  u16 *at;

  if (1 & gGarden.flags) return;
  keys = gGardenInput.pressed;
  if (START_BUTTON & keys) {
    if (node->onScreenX == 2 && node->onScreenY == 1) NameLeave(node);
    else NameKeep(node);
    return;
  }
  if (B_BUTTON & keys) {
    NameDelete(node);
  } else if (keys & A_BUTTON) {
    if (node->onScreenX != 0) {
      if (node->onScreenX == 1) {
        if (node->onScreenY != 0) {
          NameKeep(node);
          return;
        }
        NameDelete(node);
      } else {
        if (node->onScreenY != 0) {
          NameLeave(node);
          return;
        }
        if (node->unk19 == NAME_LETTERS - 1 && gUnknown_03000DD8[NAME_LETTERS - 1] == NAME_BLANK) GardenSongStart(14);
        else NameType(node, NAME_BLANK);
      }
    } else {
      if (node->atX.part.fraction == 13 && node->atY.part.fraction == 2) gNodes[node->more.bytes[3]].unk7 = 1;
      NameType(node, gUnknown_02018D50[node->atY.part.fraction][node->atX.part.fraction]);
    }
  }
  NameLight(node, 0);
  keys = gGardenInput.repeated;
  if (node->onScreenX != 0) {
    if ((DPAD_UP | DPAD_DOWN) & keys) node->onScreenY = node->onScreenY == 0;
    if (DPAD_LEFT & keys) {
      if (--node->onScreenX == 0) node->atX.part.fraction = 15;
    } else if (DPAD_RIGHT & keys) {
      if (++node->onScreenX > 2) node->onScreenX = node->atX.part.fraction = 0;
    }
  } else {
    if (DPAD_UP & keys) {
      if (--node->atY.part.fraction > 14) node->atY.part.fraction = 14;
    } else if (DPAD_DOWN & keys) {
      if (++node->atY.part.fraction > 14) node->atY.part.fraction = 0;
    }
    if (DPAD_LEFT & keys) {
      if (--node->atX.part.fraction > 15) node->onScreenX = 2;
    } else if (DPAD_RIGHT & keys) {
      if (++node->atX.part.fraction > 15) node->onScreenX = 1;
    }
  }
  if (DPAD_ANY & keys) {
    GardenSongStart(11);
    node->unk1A = 0;
  }
  if (!(0x10 & node->unk1A++)) NameLight(node, 1);
  at = NAME_MAP(21, 8);
  for (i = 0; i < NAME_LETTERS; i++) *at++ = gUnknown_03000DD8[i] + 0x9000 + GARDEN_FONT;
  if (gGarden.frames & 0x10) {
    at = NAME_MAP(21, 8) + node->unk19;
    *at = (0xFFF & *at) | 0xA000;
  }
}

/** NameLight, 0x02007AFC: colours the letter or word the player is on. */
void NameLight(struct Node *node, u8 lit) {
  u8 x, y, width, height;
  u16 colour;
  u16 *row, *at;
  s32 i;

  if (node->onScreenX != 0) {
    x = 20;
    width = 3;
    height = 2;
    colour = lit ? 0xB000 : 0xA000;
    if (node->onScreenY != 0) {
      y = 12;
      if (node->onScreenX == 2) {
        x = 23;
        width = 6;
      }
    } else {
      y = 10;
      if (node->onScreenX == 2) x = 26;
    }
  } else {
    x = node->atX.part.fraction + 2;
    y = node->atY.part.fraction + 3;
    height = 1;
    width = 1;
    colour = lit ? 0xA000 : 0x8000;
  }
  row = NAME_MAP(x, y);
  while (--height != (u8)-1) {
    at = row;
    row += 32;
    for (i = 0; i < width; i++) {
      *at = (0xFFF & *at) | colour;
      at++;
    }
  }
}

/** NameType, 0x02007BAC: a letter goes in the name, or a mark changes the last one. */
void NameType(struct Node *node, u8 letter) {
  s32 song;

  if (letter == NAME_VOICED || letter == NAME_HALF_VOICED) {
    if (gUnknown_03000DD8[node->unk19] != NAME_BLANK) NameMark(node, letter, 0, 1);
    else if (node->unk19 == 0) GardenSongStart(14);
    else NameMark(node, letter, 1, 0);
    return;
  }
  song = 13;
  if (letter != NAME_BLANK) {
    song = 12;
    gNodes[node->more.bytes[0]].unk7 = 20;
  }
  GardenSongStart(song);
  gUnknown_03000DD8[node->unk19++] = letter;
  if (node->unk19 > NAME_LETTERS - 1) node->unk19 = NAME_LETTERS - 1;
}

/** NameMark, 0x02007C44: changes the letter `back` places before the hand for the one with the mark. */
void NameMark(struct Node *node, u8 mark, u8 back, u8 forward) {
  s32 i;
  u8 letter = gUnknown_03000DD8[node->unk19 - back];

  if (mark == NAME_VOICED) {
    for (i = 0; i < 21; i++) {
      if (letter == gUnknown_02018FCC[i]) break;
    }
    if (i > 20) {
      GardenSongStart(14);
      return;
    }
    if (letter == 0xA5) letter = 0xFE;
    else if (letter == 0xC2) letter = 0xC4;
    else letter++;
  } else {
    for (i = 16; i < 21; i++) {
      if (letter == gUnknown_02018FCC[i]) break;
    }
    if (i > 20) {
      GardenSongStart(14);
      return;
    }
    letter += 2;
  }
  GardenSongStart(12);
  gNodes[node->more.bytes[0]].unk7 = 20;
  gUnknown_03000DD8[node->unk19 - back] = letter;
  node->unk19 += forward;
  if (node->unk19 > NAME_LETTERS - 1) node->unk19 = NAME_LETTERS - 1;
}

/** NameDelete, 0x02007D14: takes away the last letter. */
void NameDelete(struct Node *node) {
  s32 song = 13;

  if (node->unk19 == 0) {
    if (gUnknown_03000DD8[0] != NAME_BLANK) gUnknown_03000DD8[0] = NAME_BLANK;
    else song = 14;
  } else {
    gUnknown_03000DD8[node->unk19 - 1] = gUnknown_03000DD8[node->unk19];
    gUnknown_03000DD8[node->unk19--] = NAME_BLANK;
  }
  GardenSongStart(song);
}

/** NameLeave, 0x02007D68: back to the garden, with the name it had. */
void NameLeave(struct Node *node) {
  GardenSongStart(13);
  NodeDestroy(node);
  gGarden.flags |= 2;
}

/** NameKeep, 0x02007D8C: back to the garden, with the new name. */
void NameKeep(struct Node *node) {
  s32 i;

  i = NAME_LETTERS - 1;
  if (gUnknown_03000DD8[i] == NAME_BLANK) {
    do {
      gUnknown_03000DD8[i] = 0;
      if (--i < 0) break;
    } while (gUnknown_03000DD8[i] == NAME_BLANK);
  }
  for (i = 0; i < NAME_LETTERS; i++) gGardenSave.name[i] = gUnknown_03000DD8[i];
  GardenSongStart(12);
  NodeDestroy(node);
  gGarden.flags |= 2;
  gGardenSave.unkCD[0] = 1;
}

/** Node_NameFade, 0x02007DFC: the screen comes from black. */
void Node_NameFade(struct Node *node) {
  node->unk1A--;
  RegQueueAdd(0x54, node->unk1A);
  if (node->unk1A == 0) {
    NodeDestroy(node);
    gGarden.flags &= ~1;
  }
}

/** Node_NameEyes, 0x02007E30: the eyes of the Chao that sits by the letters: they shut as a letter is typed. */
void Node_NameEyes(struct Node *node) {
  node->tile = 0x16C;
  if (node->unk7 != 0) {
    node->unk7--;
    node->parts = &gUnknown_020189FC[1];
  } else {
    node->parts = &gUnknown_020189FC[0];
  }
  NamePartDraw(node);
}

/** Node_NameChao, 0x02007E60: that Chao. */
void Node_NameChao(struct Node *node) {
  node->onScreenX = 197;
  node->onScreenY = 43;
  node->unk1A = 1;
  node->more.bytes[3] = 0;
  node->run = CODE(Node_NameChaoRun);
  Node_NameChaoRun(node);
}

/** Node_NameChaoRun, 0x02007E88: sways, and turns with one of the letters. */
void Node_NameChaoRun(struct Node *node) {
  u8 steps[4];
  u8 sides[4];
  s8 eyes[4][2][2];
  struct Node *other;

  memcpy(steps, gUnknown_0200E970, sizeof(steps));
  memcpy(sides, gUnknown_0200E974, sizeof(sides));
  memcpy(eyes, gUnknown_0200E978, sizeof(eyes));
  if (node->unk7 != 0) {
    node->unk7 = 0;
    if (++node->more.bytes[3] > 3) node->more.bytes[3] = 0;
  }
  if (node->more.bytes[3] == 3) node->parts = gUnknown_020189D4;
  else node->parts = gUnknown_020189B4;
  if (--node->unk1A == 0) {
    node->unk1A = 18;
    if (++node->unk19 > 3) node->unk19 = 0;
  }
  node->tile = steps[node->unk19] + (sides[node->more.bytes[3]] + 0x1A4);
  other = &gNodes[node->unk1B];
  other->onScreenX = eyes[node->more.bytes[3]][1 & node->unk19][0] + node->onScreenX;
  other->onScreenY = eyes[node->more.bytes[3]][1 & node->unk19][1] + node->onScreenY;
  NamePartDraw(node);
}

/** NamePartDraw, 0x02007F8C: draws either, until the screen goes. */
void NamePartDraw(struct Node *node) {
  if (2 & gGarden.flags) node->run = CODE(NodeDestroy);
  OrderAdd(node->index, 0);
}
