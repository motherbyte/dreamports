// The Tiny Chao Garden's own screen: how it is set up, what it does once a frame, how it fades, and its pause menu.
#include "garden.h"

void Node_Icon(struct Node *node);
void Node_Chao(struct Node *node);
void Node_ThingRun(struct Node *node);
void Node_Fruit(struct Node *node);
void Node_Egg(struct Node *node);
void Node_Shop(struct Node *node);

extern const u16 gUnknown_020199E0[];
extern const u8 gUnknown_0201C434[];
extern const u16 gUnknown_02018CD4[];
extern const u16 gUnknown_02018D08[];
extern const u16 gUnknown_02018D14[];
extern const u8 gUnknown_0201B218[];
extern const u8 gUnknown_0201B418[];
extern const u8 gUnknown_0201AA60[];
extern const u8 gUnknown_02019F08[];
extern const u8 gUnknown_02018FE4[];
extern const u8 gUnknown_0201C500[];
extern const u8 gUnknown_0201CA40[];
extern const u8 gUnknown_0201E6D0[];
extern const u16 gUnknown_0201C700[][16];
extern const u16 gUnknown_0201C8C0[][16];
extern const u8 gUnknown_020188B6[][10][7];
extern const u16 gUnknown_0201863E[][96];
extern const u16 gUnknown_020187BE[][2][24];
extern const u16 gUnknown_0201887E[][4];

/** InitGarden, 0x020014F8: the garden, with its things as the save has them. */
void InitGarden(void) {
  s32 i;
  struct Node *node;

  TIME(0x020014F8, 0x02001502, 0x02001865);
  GardenLoadScreen();
  TIME(0x02001504, 0x02001506, 0x02001339);
  MapQueueClear();
  TIME(0x02001508, 0x02001514, 0x0200DB05);
  GARDEN_FAST_FILL(0, (void *)BG_MAP(28), 0x2000);
  TIME(0x02001516, 0x0200151E, 0x0200DB1D);
  LZ77UnCompWram(gUnknown_0201C434, (void *)GARDEN_WORK);
  TIME(0x02001520, 0x0200153C, 0x020012AD, IW);
  MapCopy((u16 *)(GARDEN_WORK + gGarden.language * 0x168), (u16 *)BG_MAP(30), 9, 20, 0xE0);
  TIME(0x0200153E, 0x0200154E, 0x020012AD);
  MapCopy(gUnknown_020199E0, (u16 *)BG_MAP(31), 22, 20, 0x200);
  gUnknown_03000A38[3][0] = 0;
  gUnknown_03000A38[1][0] = 0;
  gUnknown_03000A38[2][0] = 0;
  gUnknown_03000A38[0][0] = 0;
  TIME(0x02001550, 0x0200155C, 0x02000BED, IW, IW, IW, IW);
  NodesInit();
  TIME(0x0200155E, 0x02001566, 0x02000C8D);
  NodeCreate(CODE(Node_Sprouts), &gNodes[1], 1);
  gUnknown_03000A2B = 0;
  TIME(0x02001568, 0x02001574, 0x02001577, IW);
  for (i = 0; i < 16; i++) {
    TIME(0x02001576, 0x0200157A, gGardenSave.sprouts[i][0] != 0 ? 0x0200157D : 0x02001591, IW);
    if (gGardenSave.sprouts[i][0] != 0) {
      TIME(0x0200157C, 0x02001584, 0x02000C8D);
      node = NodeCreate(CODE(Node_SproutStart), &gNodes[1], 1);
      node->unk1A = i;
      gUnknown_03000A2B += 1;
      TIME(0x02001586, 0x0200158E, 0x02001591, IW, IW, IW);
    }
    TIME(0x02001590, 0x02001596, i < 15 ? 0x02001577 : 0x02001599);
  }

  gUnknown_030009BF = gGardenSave.unk58;
  TIME(0x02001598, 0x020015B0, 0x02000C8D, IW, IW);
  node = NodeCreate(CODE(Node_Icon), &gNodes[0], 0);
  node->unk1A = 1;
  TIME(0x020015B2, 0x020015C2, 0x02000C8D, IW);
  node = NodeCreate(CODE(Node_Icon), &gNodes[0], 0);
  node->unk1A = 0;
  gUnknown_030009BD = 0;
  TIME(0x020015C4, 0x020015D4, 0x02000C8D, IW, IW);
  gUnknown_030009A0 = NodeCreate(CODE(Node_Chao), &gNodes[0], 0);
  TIME(0x020015D6, 0x020015E2, 0x02000C8D, IW);
  NodeCreate(CODE(Node_Status), &gNodes[0], 0);
  TIME(0x020015E4, 0x020015E8, 0x020015EB);
  for (i = 0; i < 3; i++) {
    TIME(0x020015EA, 0x020015EE, gGardenSave.unk31[i][0] != 0 ? 0x020015F1 : 0x020015FF, IW);
    if (gGardenSave.unk31[i][0] != 0) {
      TIME(0x020015F0, 0x020015F8, 0x02000C8D);
      node = NodeCreate(CODE(Node_ThingRun), &gNodes[0], 0);
      node->unk1A = i;
      TIME(0x020015FA, 0x020015FC, 0x020015FF, IW);
    }
    TIME(0x020015FE, 0x02001604, i < 2 ? 0x020015EB : 0x02001607);
  }

  gUnknown_03000A2A = 0;
  TIME(0x02001606, 0x02001610, 0x02001613, IW);
  for (i = 0; i < 8; i++) {
    TIME(0x02001612, 0x02001618, gGardenSave.unk5A[i] != 0xFF ? 0x0200161B : 0x02001633, IW);
    if (gGardenSave.unk5A[i] != 0xFF) {
      TIME(0x0200161A, 0x02001622, 0x02000C8D);
      node = NodeCreate(CODE(Node_Fruit), &gNodes[0], 0);
      node->unk19 = i;
      node->unk1A = gGardenSave.unk5A[i];
      gUnknown_03000A2A += 1;
      TIME(0x02001624, 0x02001630, 0x02001633, IW, IW, IW, IW, IW);
    }
    TIME(0x02001632, 0x02001636, i < 7 ? 0x02001613 : 0x02001639);
  }

  gUnknown_030009C0 = 0xFF;
  TIME(0x02001638, 0x02001648, gGardenSave.unk59 != 0xFF ? 0x0200164B : 0x0200165B, IW, IW);
  if (gGardenSave.unk59 != 0xFF) {
    TIME(0x0200164A, 0x02001652, 0x02000C8D);
    node = NodeCreate(CODE(Node_Egg), &gNodes[0], 0);
    node->unk1A = gGardenSave.unk59;
    TIME(0x02001654, 0x02001658, 0x0200165B, IW, IW);
  }
  TIME(0x0200165A, 0x02001664, 0x02000C8D);
  NodeCreate(CODE(Node_Shop), &gNodes[0], 0);
  TIME(0x02001666, 0x0200166E, 0x02000C8D);
  gUnknown_0300099C = NodeCreate(CODE(Node_Hand), &gNodes[0], 0);
  TIME(0x02001670, 0x0200167C, 0x02000C8D, IW);
  NodeCreate(CODE(Node_Pause), &gNodes[0], 0);
  TIME(0x0200167E, 0x02001686, 0x02000C8D);
  NodeCreate(CODE(Node_Link), &gNodes[0], 0);
  TIME(0x02001688, 0x02001690, 0x02000C8D);
  node = NodeCreate(CODE(Node_FadeIn), &gNodes[0], 0);
  node->unk1A = 16;
  gUnknown_03000999 = 0;
  gUnknown_030009BA = 0x1F40;
  TIME(0x02001692, 0x020016AE, 0x0200120D, IW, IW, IW, IW);
  RegQueueStart(0, gUnknown_030009BA);
  TIME(0x020016B0, 0x020016B4, 0x0200C691);
  GardenSongStart(1);
  gGarden.flags = 1;
  gGarden.frame = CODE(GardenFrame);
  TIME(0x020016B6, 0x020016CA, BACK, IW, IW);
}

/** GardenBack, 0x0200175C: the garden again, from white, with the Chao's name. */
void GardenBack(void) {
  s32 i;

  WriteRegisters(gUnknown_02018CD4, 13);
  WriteRegisters(gUnknown_02018D14, 3);
  i = 0;
  for (i = 0; i < 7; i++) gUnknown_030009C8[i] = gGardenSave.name[i] + GARDEN_FONT;
  MapCopy(gUnknown_030009C8, (void *)(BG_MAP(30) + 0x42), 7, 1, 0xA000);
  NodeCreate(CODE(Node_FadeInWhite), gNodes, 0)->unk1A = 16;
  gUnknown_030009BA = 0x1F40;
  RegQueueStart(0, gUnknown_030009BA);
  gGarden.flags = 1;
  gGarden.frame = CODE(GardenFrame);
}

/** GardenReturn, 0x020017FC: the garden again, after another of its screens. */
void GardenReturn(void) {
  TIME(0x020017FC, 0x02001800, 0x02001865);
  GardenLoadScreen();
  gUnknown_03000A38[0][0] = gUnknown_03000A38[1][0];
  gUnknown_03000A38[2][0] = gUnknown_03000A38[3][0];
  gUnknown_030009C0 = 0xFF;
  TIME(0x02001802, 0x0200181A, 0x02000C8D, IW, IW, IW, IW, IW);
  NodeCreate(CODE(Node_FadeIn), gNodes, 0)->unk1A = 16;
  gUnknown_030009BA = 0x1F40;
  TIME(0x0200181C, 0x02001830, 0x0200120D, IW, IW, IW);
  RegQueueStart(0, gUnknown_030009BA);
  TIME(0x02001832, 0x02001836, 0x0200C691);
  GardenSongStart(1);
  gGarden.flags = 1;
  gGarden.frame = CODE(GardenFrame);
  TIME(0x02001838, 0x02001844, BACK, IW, IW);
}

/** GardenLoadScreen, 0x02001864: the garden's palettes and tiles, and its picture's frame drawn over ten others. */
void GardenLoadScreen(void) {
  s32 j, k, i;
  s32 *from, *to;

  TIME(0x02001864, 0x0200186E, 0x020011CD);
  WriteRegisters(gUnknown_02018CD4, 13);
  TIME(0x02001870, 0x02001876, 0x020011CD);
  WriteRegisters(gUnknown_02018D08, 3);
  TIME(0x02001878, 0x02001886, 0x0200DB05);
  GARDEN_FAST_FILL(0, (void *)VRAM, 64);
  TIME(0x02001888, 0x02001892, 0x0200DB05);
  GARDEN_FAST_COPY(gUnknown_0201B218, (void *)PLTT, 0x200);
  TIME(0x02001894, 0x0200189A, 0x0200DB19);
  LZ77UnCompVram(gUnknown_0201B418, (void *)(VRAM + 0x1C00));
  TIME(0x0200189C, 0x020018A2, 0x0200DB19);
  LZ77UnCompVram(gUnknown_0201AA60, (void *)(VRAM + 0x41E0));
  TIME(0x020018A4, 0x020018AA, 0x0200DB19);
  LZ77UnCompVram(gUnknown_02019F08, (void *)(VRAM + 0x55E0));
  TIME(0x020018AC, 0x020018B2, 0x0200DB19);
  LZ77UnCompVram(gUnknown_02018FE4, (void *)(VRAM + 0x8000));
  to = (void *)(VRAM + 0xF80);
  TIME(0x020018B4, 0x020018B6, 0x020018B9);
  for (i = 0; i < 10; i++) {
    TIME(0x020018B8, 0x020018C8, 0x0200DB05);
    CpuFastSet((void *)(VRAM + 0x2980), (u8 *)VRAM + 0xF80 + (i * 0x140), 0x50);
    from = (s32 *)((u8 *)VRAM + 0x2AC0 + (i * 32));
    TIME(0x020018CA, 0x020018D2, 0x020018D5);
    for (j = 0; j < 10; j++) {
      TIME(0x020018D4, 0x020018D6, 0x020018D9);
      for (k = 0; k < 8; k++) {
        *to++ |= *from++;
        TIME(0x020018D8, 0x020018E4, k < 7 ? 0x020018D9 : 0x020018E7, (u32)(to - 1), (u32)(from - 1), (u32)(to - 1));
      }
      from -= 8;
      TIME(0x020018E6, 0x020018EC, j < 9 ? 0x020018D5 : 0x020018EF);
    }
    TIME(0x020018EE, 0x020018F2, i < 9 ? 0x020018B9 : 0x020018F5);
  }
  TIME(0x020018F4, 0x020018FC, 0x0200DB05);
  CpuFastSet(gUnknown_0201C500, (void *)(PLTT + 0x200), 0x80);
  TIME(0x020018FE, 0x02001904, 0x0200DB19);
  LZ77UnCompVram(gUnknown_0201CA40, (void *)(OBJ_VRAM0 + 0x2D80));
  TIME(0x02001906, 0x0200190C, 0x0200DB19);
  LZ77UnCompVram(gUnknown_0201E6D0, (void *)(OBJ_VRAM0 + 0x1580));
  TIME(0x0200190E, 0x02001914, BACK);
}

/** GardenFrame, 0x0200196C: a frame of the garden: what waited for the V-blank, then everything in it. */
void GardenFrame(void) {
  RegQueueFlush();
  GardenOamCopy();
  MapQueueFlush();
  if (gUnknown_03000A38[0][0] != 0) {
    gUnknown_03000A38[0][0] = 0;
    gUnknown_03000A38[1][0] = 1;
    if (gUnknown_03000A38[0][1] > 13) GARDEN_COPY16(gUnknown_03000A40, (void *)(PLTT + 0x200), 32);
    else GARDEN_COPY16(gUnknown_0201C700[gUnknown_03000A38[0][1]], (void *)(PLTT + 0x200), 32);
  }
  if (gUnknown_03000A38[2][0] != 0) {
    gUnknown_03000A38[2][0] = 0;
    gUnknown_03000A38[3][0] = 1;
    GARDEN_COPY16(gUnknown_0201C8C0[gUnknown_03000A38[2][1]], (void *)(PLTT + 0x3C0), 32);
  }
  JoyBusFrame();
  DepthClear();
  NodesRun();
  DepthSort();
  GardenOamBuild();
}

#ifdef MATCHING
enum { REG_BLDCNT = 0x50, REG_BLDALPHA = 0x52, REG_BLDY = 0x54 };
#endif

/** GardenFadeOutStart, 0x02001A04: the screen begins to go to white. */
void GardenFadeOutStart(void) {
  gGarden.fade = 0;
  gGarden.frame = CODE(GardenFadeOut);
  CALL(gGarden.frame)();
}

/** GardenFadeOut, 0x02001A20: a step of it, and once it's done what comes next, or the console starts again. */
void GardenFadeOut(void) {
  REG_WRITE16(REG_BLDCNT, 0x8BF);
  REG_WRITE16(REG_BLDY, ++gGarden.fade);
  REG_WRITE16(REG_BLDALPHA, (((0x10 - gGarden.fade) & 0xFE) << 7) | gGarden.fade);
  if (gGarden.fade > 0xF) {
    void (*next)(void) = gGarden.next;
    if (next == NULL) {
      GardenSongsStop();
      GardenSoundMain();
      VBlankIntrWait();
      GardenSoundVSyncOff();
      REG_WRITE16(REG_IME, 0);
      REG_WRITE16(REG_IE, 0);
      SoftResetRom(0x20);
      return;
    }
    gGarden.frame = next;
  }
}

/** GardenFadeWhiteStart, 0x02001A94: the same with everything on the screen, to change it at once. */
void GardenFadeWhiteStart(void) {
  gGarden.fade = 0;
  gGarden.frame = CODE(GardenFadeWhite);
  CALL(gGarden.frame)();
}

/** GardenFadeWhite, 0x02001AB0: a step of it. */
void GardenFadeWhite(void) {
  REG_WRITE16(REG_BLDCNT, 0x8FF);
  REG_WRITE16(REG_BLDY, ++gGarden.fade);
  REG_WRITE16(REG_BLDALPHA, ((0x10 - gGarden.fade) & 0xFE) << 7);
  if (gGarden.fade > 0xF) gGarden.frame = gGarden.next;
}

#define ABILITY(i) (i + gGardenSave.unk80)

/** GardenNewChao, 0x02001AFC: a new Chao, with a name and what it's good at by chance. */
void GardenNewChao(void) {
  s32 number;
  s32 i;
  u8 order[5];

  GARDEN_FILL16(0, gGardenSave.name, 0x7EE);
  gGardenSave.unk72 = gGardenSave.unk59;
  gUnknown_030009BF = gGardenSave.unk62 = gGardenSave.unk69 = 0;
  gGardenSave.unk58 = 0;
  gUnknown_030009BD = 9;
  number = RandomBelow(10);
  for (i = 0; i < 7; i++) gGardenSave.name[i] = gUnknown_020188B6[gGarden.language][number][i];
  gGardenSave.unk73[1] = 100;
  gGardenSave.unk73[0] = 100;

  switch (RandomBelow(3)) {
    case 0:
      for (i = 0; i < 5; i++) order[i] = i;
      for (i = 0; i < 4; i++) {
        number = RandomBelow(5 - i);
        *ABILITY(i) = order[number];
        for (; number <= 3; number++) order[number] = order[number + 1];
      }
      gGardenSave.unk80[4] = order[0];
      break;
    case 1:
      for (i = 0; i < 5; i++) *ABILITY(i) = RandomBelow(3) + 1;
      break;
    case 2: {
      u8 left;

      for (i = 0; i < 5; i++) *ABILITY(i) = 0;
      left = 12;
      while (TRUE) {
        for (i = 0; i < 5; i++) {
          if (*ABILITY(i) > 4) continue;
          if (left > 4) number = RandomBelow(6);
          else number = RandomBelow(left + 1);
          if (*ABILITY(i) + number > 5) continue;
          *ABILITY(i) += number;
          left -= number;
          if (left == 0) goto done;
        }
      }
    }
  }
done:
  for (i = 0; i < 3; i++) i[gGardenSave.unk80 + 5] = 0xFF;
  for (i = 0; i < 8; i++) i[gGardenSave.unk80 + 8] = 1;
}

/** GardenRandomWait, 0x02001CB0: 60 to 89 seconds, in frames. */
s32 GardenRandomWait(void) {
#ifdef MATCHING
  return (RandomBelow(30) + 60) * 60;
#else
  s32 seconds;

  TIME(0x02001CB0, 0x02001CB6, 0x02001135);
  seconds = RandomBelow(30) + 60;
  TIME(0x02001CB8, 0x02001CC8, BACK);
  return seconds * 60;
#endif
}

/** Node_FadeIn, 0x02001CCC: the garden from white. */
void Node_FadeIn(struct Node *node) {
  u8 fade = --node->unk1A;

  RegQueueAdd(REG_BLDY, fade);
  RegQueueAdd(REG_BLDALPHA, (((16 - node->unk1A) & 0xFE) << 7) | node->unk1A);
  if (node->unk1A == 0) {
    NodeDestroy(node);
    gGarden.flags &= 0xFE;
  }
}

/** Node_FadeInWhite, 0x02001D14: the same, after a change of everything on the screen. */
void Node_FadeInWhite(struct Node *node) {
  u8 fade = --node->unk1A;

  RegQueueAdd(REG_BLDY, fade);
  RegQueueAdd(REG_BLDALPHA, ((16 - node->unk1A) & 0xFE) << 7);
  if (node->unk1A == 0) {
    NodeDestroy(node);
    gGarden.flags &= 0xFE;
  }
}

/** Node_Pause, 0x02001D5C: Start stops the garden, when nothing else has it. */
void Node_Pause(struct Node *node) {
  if (!(gGarden.flags & -(0x81))) {
    if ((node->unk19 == 0 || --node->unk19 == 0) && (START_BUTTON & gGardenInput.pressed)) {
      GardenSongsStop();
      GardenSongStart(14);
      node->onScreenY = 0;
      node->unk19 = 8;
      node->run = CODE(Node_PauseMenu);
      gGarden.flags |= 0x80;
    } else {
      gGarden.flags &= ~0x80;
    }
  }
}

/** Node_PauseMenu, 0x02001DC4: go on, or leave the garden. */
void Node_PauseMenu(struct Node *node) {
  const u16 *arrow;
  u16 song;

  if ((node->unk19 == 0 || --node->unk19 == 0) && (gGardenInput.pressed & (START_BUTTON | A_BUTTON | B_BUTTON))) {
    if (!(gGardenInput.held & B_BUTTON)) {
      if (node->onScreenY == 1) {
        GardenSongStart(12);
        node->unk19 = 45;
        node->run = CODE(Node_PauseLeave);
        return;
      }
      song = 12;
    } else {
      song = 13;
    }
    GardenSongsContinue();
    GardenSongStart(song);
    node->unk19 = 8;
    node->run = CODE(Node_Pause);
    MapQueueAdd(NULL, (void *)BG_MAP(28), 0xFF, 0, 0);
    return;
  }

  if (gGardenInput.pressed & DPAD_DOWN) {
    if (++node->onScreenY > 1) node->onScreenY = 1;
    else GardenSongStart(11);
  } else if (DPAD_UP & gGardenInput.pressed) {
    if (--node->onScreenY < 0) node->onScreenY = 0;
    else GardenSongStart(11);
  }
  MapQueueAdd(gUnknown_020187BE[gGarden.language][node->onScreenY], (void *)(BG_MAP(28) + 0x14 + (node->onScreenY * 2 + 1) * 64), 12, 2, 0x416B);
  arrow = gUnknown_0201887E[0];
  if (!(gGarden.frames & 0x10)) arrow = gUnknown_0201887E[1];
  MapQueueAdd(arrow, (void *)(BG_MAP(28) + 0x10 + (node->onScreenY * 2 + 1) * 64), 2, 2, 0x31E5);
  MapQueueAdd(gUnknown_0201863E[gGarden.language], (void *)(BG_MAP(28) + 0xE), 16, 6, 0x316B);
}

/** Node_PauseLeave, 0x02001F34: saves, and leaves the garden. */
void Node_PauseLeave(struct Node *node) {
  const u16 *arrow = gUnknown_0201887E[0];

  if (!(gGarden.frames & 0x10)) arrow = gUnknown_0201887E[1];
  MapQueueAdd(arrow, (void *)(BG_MAP(28) + 0x10 + (node->onScreenY * 2 + 1) * 64), 2, 2, 0x31E5);
  if (node->unk19 != 0) {
    node->unk19--;
  } else {
    GardenSave();
    gGarden.next = NULL;
    gGarden.frame = CODE(GardenFadeOutStart);
    gGarden.flags |= 3;
  }
}
