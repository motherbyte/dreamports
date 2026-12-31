// The sheet at the left of the Tiny Chao Garden: the rings, and the Chao's name, face and abilities.
#include "garden.h"

extern const u16 gUnknown_0201860E[][4];
extern const u16 gUnknown_02018D20[5][2];
extern const u8 gUnknown_02018942[][8][7];
extern const u16 gUnknown_02018574[][7];
extern u16 gUnknown_030009D8[7];
extern u16 gUnknown_03000A20[5];

// an ability's level and how far it is from the next, by its line of the sheet, 2 to 6
#define LEVEL(line) ((gGardenSave.unk80 + 6)[line])
#define PROGRESS(line) ((gGardenSave.unk75 + 1)[line])
#define SHEET(x, y) ((void *)(BG_MAP(30) + (y) * 64 + (x) * 2))

/** Node_Status, 0x02002464: the sheet, all of it to be drawn. */
void Node_Status(struct Node *node) {
  node->unk7 = 0x80;
  node->more.word = gGardenRings + 1;
  node->unk19 = 6;
  node->unk1A = 1;
  node->run = CODE(Node_StatusRun);
}

/** Node_StatusRun, 0x02002488: what changed since the last frame, a step at a time. */
void Node_StatusRun(struct Node *node) {
  u8 digits[5];
  s32 i, j;

  if (--node->unk1A == 0) {
    node->unk1A = 6;
    if (++node->unk19 > 5) node->unk19 = 0;
    MapQueueAdd(gUnknown_0201860E[node->unk19], SHEET(1, 18), 2, 2, 0x712A);
  }

  i = gGardenRings - node->more.word;
  if (i != 0) {
    gGardenSave.ringsForLink = (gGardenRings & 0xFF) << 24 | (gGardenRings & 0xFF00) << 8 | (gGardenRings & 0xFF0000) >> 8
      | gGardenRings >> 24;
    if (i > 0) {
      for (j = 0; j < 5; j++) {
        if (i >= gUnknown_02018D20[j][0]) {
          i -= gUnknown_02018D20[j][1];
          node->more.word += gUnknown_02018D20[j][1];
        }
      }
    } else {
      i = -i;
      for (j = 0; j < 5; j++) {
        if (i >= gUnknown_02018D20[j][0]) {
          i -= gUnknown_02018D20[j][1];
          node->more.word -= gUnknown_02018D20[j][1];
        }
      }
    }
    NumberTiles(node->more.word, digits, 5, 1);
    for (i = 0; i < 5; i++) {
      if (digits[i] != 0) gUnknown_03000A20[i] = digits[i] + 0x2141;
      else gUnknown_03000A20[i] = 0xE1;
    }
    if (gUnknown_03000A20[0] == 0xE1) gUnknown_03000A20[0] += 0x20;
    MapQueueAdd(gUnknown_03000A20, SHEET(3, 19), 5, 1, 0);
  }

  if (gUnknown_030009BF == node->unk7) {
    if (gUnknown_030009BF == 0xFF) return;
    if (!(0x95 & gGarden.flags)) {
      if (gUnknown_0300099C->onScreenX > 181) {
        i = 0;
        if (gUnknown_0300099C->onScreenX > 186 && gUnknown_0300099C->onScreenY < 8 && !(0x20 & gGarden.flags) && gUnknown_03000999 == 0)
          i = 0xA000;
        MapQueueAdd(gUnknown_030009C8, SHEET(1, 1), 7, 1, i);
        if (i != 0 && (A_BUTTON & gGardenInput.pressed) && !(0xF0 & gGardenInput.held) && !(2 & gGarden.flags)) {
          GardenSongStart(12);
          gGarden.next = CODE(NameScreen);
          gGarden.frame = CODE(GardenFadeWhiteStart);
          gGarden.flags |= 3;
        }
      }
    }
    if (0xD3 & gGarden.flags) return;

    for (i = 0; i < 2; i++) {
      if (*(i + gGardenSave.unk73) != gUnknown_030009E8[i].value) {
        if (*(i + gGardenSave.unk73) > gUnknown_030009E8[i].value) gUnknown_030009E8[i].value++;
        else gUnknown_030009E8[i].value--;
        if (StatusLineDraw(i)) GardenSongStart(22);
      }
    }
    for (; i < 7; i++) {
      if (gGarden.frames & 1) {
        if (LEVEL(i) > gUnknown_030009E8[i].level) {
          if (++gUnknown_030009E8[i].value > 99) {
            gUnknown_030009E8[i].value = 0;
            gUnknown_030009E8[i].level++;
            gUnknown_030009E8[i].flash = 120;
            GardenSongStart(35);
          }
          gUnknown_030009E8[i].changed = 1;
        } else if (PROGRESS(i) != gUnknown_030009E8[i].value) {
          if (PROGRESS(i) > gUnknown_030009E8[i].value) gUnknown_030009E8[i].value++;
          else gUnknown_030009E8[i].value--;
          gUnknown_030009E8[i].changed = 1;
        }
      }
      if (StatusLineDraw(i)) GardenSongStart(22);
    }
  } else {
    node->unk7 = gUnknown_030009BF;
    if (gUnknown_030009BF == 0xFF) {
      MapQueueAdd(NULL, SHEET(1, 1), 7, 2, 0xE1);
      for (i = 0; i < 7; i++) {
        gUnknown_030009E8[i].value = 0;
        gUnknown_030009E8[i].level = 0;
        gUnknown_030009E8[i].changed = 1;
        gUnknown_030009E8[i].flash = 1;
        gUnknown_030009E8[i].bar = 0xFF;
        StatusLineDraw(i);
      }
    } else {
#ifdef MATCHING
      register s32 rest asm("r1");
#else
      s32 rest;
#endif

      for (i = 0; i < 7; i++) gUnknown_030009C8[i] = gGardenSave.name[i] + GARDEN_FONT;
      MapQueueAdd(gUnknown_030009C8, SHEET(1, 1), 7, 1, 0);
      i = gGardenSave.unk71;
      if (i > 0x12) i = 0x13;
      if (i != 0) i += 2;
#ifdef MATCHING
      j = Div(i, 3);
#else
      j = Div(i, 3);
      rest = Mod(i, 3);
#endif
      for (i = 0; i < 7; i++) {
        gUnknown_030009D8[i] = gUnknown_02018942[gGarden.language][j][i];
        if (gUnknown_030009D8[i] == 0) gUnknown_030009D8[i] = (u8)rest + 0x1E68;
      }
      MapQueueAdd(gUnknown_030009D8, SHEET(1, 2), 7, 1, GARDEN_FONT);
      for (i = 0; i < 7; i++) {
        if (i < 2) {
          gUnknown_030009E8[i].value = *(i + gGardenSave.unk73);
        } else {
          gUnknown_030009E8[i].level = LEVEL(i);
          gUnknown_030009E8[i].value = PROGRESS(i);
        }
        gUnknown_030009E8[i].changed = 1;
        gUnknown_030009E8[i].flash = 1;
        gUnknown_030009E8[i].bar = 0xFF;
        StatusLineDraw(i);
      }
    }
  }
}

/** StatusLineDraw, 0x020028C8: draws a line's bar and its level when they changed: whether the bar grew. */
s8 StatusLineDraw(u8 line) {
  s8 grew = 0;
  u8 bar;

  if (line < 2) {
    bar = Div(gUnknown_030009E8[line].value + 10, 20);
    if (bar != gUnknown_030009E8[line].bar) {
      MapQueueAdd(gUnknown_02018574[bar], SHEET(1, 5 + line * 2), 7, 1, 0x211A);
      if (bar > gUnknown_030009E8[line].bar) grew = 1;
      gUnknown_030009E8[line].bar = bar;
    }
  } else {
    if (gUnknown_030009E8[line].changed) {
      gUnknown_030009E8[line].changed = 0;
      bar = Div(gUnknown_030009E8[line].value + 9, 10);
      if (bar != gUnknown_030009E8[line].bar) {
        MapQueueAdd(gUnknown_02018574[bar], SHEET(1, 5 + line * 2), 7, 1, 0x111A);
        if (bar > gUnknown_030009E8[line].bar) grew = 1;
        gUnknown_030009E8[line].bar = bar;
      }
    }
    if (gUnknown_030009E8[line].flash) {
      if (--gUnknown_030009E8[line].flash & 8) MapQueueAdd(NULL, SHEET(7, 4 + line * 2), 1, 1, 0xE1);
      else MapQueueAdd(&gUnknown_030009E8[line].level, SHEET(7, 4 + line * 2), 1, 1, 0x7C);
    }
  }
  return grew;
}
