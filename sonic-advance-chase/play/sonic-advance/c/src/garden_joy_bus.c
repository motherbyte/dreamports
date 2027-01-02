// The Tiny Chao Garden's link with the console under the television, through which a Chao goes to the garden of
// another game and back: the serial port as a joypad's.
#include "garden.h"
#include "multiplayer.h"

enum { REG_JOYCNT = 0x140, REG_JOY_RECV = 0x150, REG_JOY_TRANS = 0x154, REG_JOYSTAT = 0x158 };

// "Chao" and "CHAO", what the other console asks with, and "CK" before the buttons in the answer
#define LINK_CHAO_LOWER 0x6F616843
#define LINK_CHAO_UPPER 0x4F414843
#define LINK_BUTTONS                          \
  ({                                          \
    u16 held = gGardenInput.held;             \
    ((0xFF00 & held) << 8) | 0x4B43 | (held << 0x18); \
  })

extern s32 gUnknown_030005D8;   // the game's code, and the one the other console answers with
extern s32 gUnknown_030005DC;
extern vu8 gUnknown_030005E0;   // frames since the last interrupt
extern vu8 gUnknown_030005E1;   // frames since the last word that was right
extern u8 *gUnknown_030005E4;   // where the next two bytes go to or come from
extern u16 gUnknown_030005E8;   // how many halfwords there are, and how many have gone
extern u16 gUnknown_030005EA;
extern s32 gUnknown_030005EC;   // the last word sent
extern vu8 gUnknown_03003818;
extern vu8 gUnknown_0300381C;   // the step the link is at
extern s32 gUnknown_03003820;
extern vu8 gUnknown_03003824;
extern vu8 gUnknown_03003828;
extern vu8 gUnknown_0300382C;
extern u32 gUnknown_030000B8[0x148];   // the interrupt's code, in the fast work memory

void JoyBusReset(void);
void JoyBusIntr(void);
void JoyBusStartReceive(u32 word);
s32 JoyBusReceive(s32 word);
void JoyBusStartSend(u32 word);
s32 JoyBusSend(s32 word);
void JoyBusAnswerReset(void);

/** JoyBusInit, 0x0200043C: the serial port as a joypad's, and its interrupt. */
void JoyBusInit(void) {
  REG_WRITE16(REG_IME, 0);
  REG_WRITE16(REG_IE, REG_READ16(REG_IE) & 0xFF7F);
  REG_WRITE16(REG_RCNT, 0xC000);
  REG_WRITE16(REG_JOYSTAT, 0);
  REG_READ32(REG_JOY_RECV);
  REG_WRITE32(REG_JOY_TRANS, 0);
  REG_WRITE16(REG_JOYCNT, 0x47);
  TIME(0x0200043C, 0x02000480, 0x0200DB09, 0x04000208, 0x04000200, 0x04000200, 0x04000134, 0x04000158, 0x04000150, 0x04000154,
       0x04000140);
  CpuCopy32(CODE(JoyBusIntr), gUnknown_030000B8, sizeof(gUnknown_030000B8));
  gGardenIntrs[0] = (IntrFunc)((u8 *)gUnknown_030000B8 + 1);
  gUnknown_0300381C = 0;
  gUnknown_0300382C = 0;
  gUnknown_030005E1 = 10;
  gUnknown_03003828 = 0;
  gUnknown_03003818 = gUnknown_03003824 = 0;
  gUnknown_030005E0 = 0;
  gUnknown_030005EC = 0;
  gUnknown_030005D8 = *(u32 *)0x080000AC;
  gUnknown_030005DC = 0x45425347;
  REG_WRITE16(REG_IF, INTR_FLAG_SERIAL);
  REG_WRITE16(REG_IE, REG_READ16(REG_IE) | INTR_FLAG_SERIAL);
  REG_WRITE16(REG_IME, 1);
  TIME(0x02000482, 0x020004D8, BACK, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, ROM, IW, IW, 0x04000202, 0x04000200, 0x04000200,
       0x04000208);
}

/** JoyBusReset, 0x0200053C: the link from its start again. */
void JoyBusReset(void) {
  u16 before = REG_READ16(REG_IME);

  REG_WRITE16(REG_IME, 0);
  REG_WRITE16(REG_RCNT, 0x8000);
  REG_WRITE16(REG_RCNT, 0xC000);
  REG_WRITE16(REG_JOYSTAT, 0);
  REG_READ32(REG_JOY_RECV);
  REG_WRITE32(REG_JOY_TRANS, 0);
  REG_WRITE16(REG_JOYCNT, 0x47);
  gUnknown_0300381C = 0;
  gUnknown_0300382C = 0;
  gUnknown_030005E1 = 10;
  gUnknown_03003828 = 0;
  gUnknown_030005E0 = 0;
  gUnknown_030005EC = 0;
  REG_WRITE16(REG_IF, INTR_FLAG_SERIAL);
  REG_WRITE16(REG_IME, before);
}

/** JoyBusFrame, 0x020005C0: once a frame, starts the link again when nothing right has come for a while. */
void JoyBusFrame(void) {
  REG_WRITE16(REG_IME, 0);
  TIME(0x020005C0, 0x020005CE, gUnknown_030005E1 < 10 ? 0x020005F5 : 0x020005D1, 0x04000208, IW);
  if (gUnknown_030005E1 < 10) {
    gUnknown_030005E1++;
    TIME(0x020005F4, 0x020005FA, 0x02000605, IW, IW);
  } else {
    TIME(0x020005D0, 0x020005D6, gUnknown_0300382C != 0 ? 0x020005D9 : 0x020005ED, IW);
    if (gUnknown_0300382C != 0) {
      TIME(0x020005D8, 0x020005DA, 0x0200053D);
      JoyBusReset();
      TIME(0x020005DC, 0x020005DC, 0x02000605);
    } else {
      TIME(0x020005EC, 0x020005F2, gUnknown_030005E0 < 11 ? 0x020005F5 : 0x02000601, IW);
      if (gUnknown_030005E0 < 11) {
        gUnknown_030005E0++;
        TIME(0x020005F4, 0x020005FA, 0x02000605, IW, IW);
      } else {
        TIME(0x02000600, 0x02000602, 0x0200053D);
        JoyBusReset();
      }
    }
  }
  REG_WRITE16(REG_IME, 1);
}

/** JoyBusSetState, 0x02000614: the step the link is at. */
void JoyBusSetState(u8 state) {
  REG_WRITE16(REG_IME, 0);
  gUnknown_0300381C = state;
  REG_WRITE16(REG_IME, 1);
}

/** JoyBusIntr, 0x02000630: a word from the other console, or one it took: the answer to it. */
void JoyBusIntr(void) {
  s32 word;
  u16 control = REG_READ16(REG_JOYCNT);

  switch (gUnknown_0300381C) {
    case 0:
    default:
      if (control & 1) {
        JoyBusAnswerReset();
        gUnknown_0300381C += 1;
      }
      break;
    case 1:
      if (!(control & 4)) {
        if (control & 1) JoyBusAnswerReset();
        else gUnknown_0300381C = 0;
      } else gUnknown_0300381C++;
      break;
    case 2:
      if (control & 2) {
        if (REG_READ32(REG_JOY_RECV) == (u32)gUnknown_030005DC) {
          REG_WRITE16(REG_JOYSTAT, 0x30);
          gUnknown_0300381C++;
          break;
        }
        gUnknown_0300381C = 0;
        break;
      }
      if (control & 1) {
        JoyBusAnswerReset();
        gUnknown_0300381C = 1;
      } else gUnknown_0300381C = 0;
      break;
    case 3:
      gUnknown_0300381C++;
      break;
    case 4:
      if (control & 4) {
        REG_WRITE32(REG_JOY_TRANS, gUnknown_030005EC);
      } else if (2 & control) {
        word = REG_READ32(REG_JOY_RECV);
        if (word == LINK_CHAO_LOWER) {
          gUnknown_030005E1 = 0;
          gUnknown_0300382C = 1;
        } else word = 0;
        REG_WRITE32(REG_JOY_TRANS, word);
        gUnknown_030005EC = word;
      }
      break;
    case 5:
      if ((control & 4) != 0) {
        REG_WRITE32(REG_JOY_TRANS, gUnknown_030005EC);
        break;
      }
      if (2 & control) {
        word = REG_READ32(REG_JOY_RECV);
        if (word == LINK_CHAO_LOWER) {
          gUnknown_030005E1 = 0;
          gUnknown_03003828 = 0;
          word = LINK_BUTTONS;
        } else if (word == LINK_CHAO_UPPER) {
          gUnknown_030005E1 = 0;
          gUnknown_03003828 = 1;
          word = LINK_BUTTONS;
        } else {
          if ((word & 0xFF) == 0x2A) {
            JoyBusStartReceive(word);
            gUnknown_0300381C = 6;
          } else if ((word & 0xFF) == 0x22) {
            JoyBusStartSend(word);
            gUnknown_0300381C = 8;
          } else word = 0;
        }
        REG_WRITE32(REG_JOY_TRANS, word);
        gUnknown_030005EC = word;
      }
      break;
    case 6:
      if (!(control & 4)) {
        if (control & 2) {
          word = REG_READ32(REG_JOY_RECV);
          if (!(word & 0xFFFF)) {
            word = JoyBusReceive(word);
            gUnknown_0300381C = 7;
          } else if ((word & 0xFF) == 0x2A) {
            JoyBusStartReceive(word);
          } else word = 0;
          REG_WRITE32(REG_JOY_TRANS, word);
          gUnknown_030005EC = word;
        }
      } else {
        REG_WRITE32(REG_JOY_TRANS, gUnknown_030005EC);
        break;
      }
      break;
    case 7:
      if (!(control & 4)) {
        if (control & 2) {
          word = JoyBusReceive(REG_READ32(REG_JOY_RECV));
          REG_WRITE32(REG_JOY_TRANS, word);
          gUnknown_030005EC = word;
        }
      } else {
        REG_WRITE32(REG_JOY_TRANS, gUnknown_030005EC);
        break;
      }
      break;
    case 8:
      if (!(control & 4)) {
        if (control & 2) {
          word = REG_READ32(REG_JOY_RECV);
          if ((word & 0xFF) == 0x22) {
            JoyBusStartSend(word);
          } else if ((word & 0xFF) == 0x26) {
            word = JoyBusSend(word);
            gUnknown_0300381C = 9;
          } else word = 0;
          REG_WRITE32(REG_JOY_TRANS, word);
          gUnknown_030005EC = word;
        }
      } else {
        REG_WRITE32(REG_JOY_TRANS, gUnknown_030005EC);
        break;
      }
      break;
    case 9:
      if (control & 4) {
        REG_WRITE32(REG_JOY_TRANS, gUnknown_030005EC);
        break;
      }
      if (control & 2) {
        word = JoyBusSend(REG_READ32(REG_JOY_RECV));
        REG_WRITE32(REG_JOY_TRANS, word);
        gUnknown_030005EC = word;
        break;
      }
      break;
  }
  gUnknown_030005E0 = 0;
  REG_WRITE16(REG_JOYCNT, control);
}

/** JoyBusStartReceive, 0x02000900: how many halfwords come next, a Chao's picture or its garden's. */
void JoyBusStartReceive(u32 word) {
  gUnknown_030005E1 = 0;
  gUnknown_030005E4 = gGarden.received;
  gUnknown_030005E8 = ((word >> 8) & 0xFF00) | (word >> 0x18);
  gUnknown_030005EA = 0;
  gUnknown_03003820 = gUnknown_030005E8 * 2;
  gUnknown_03003818 = 1;
}

/** JoyBusReceive, 0x02000958: two bytes and their number: kept when they are the next, and the word is the answer. */
s32 JoyBusReceive(s32 in) {
  u32 word = in;

  if (gUnknown_030005E8 == gUnknown_030005EA + 1 && word == LINK_CHAO_LOWER) {
    gUnknown_030005E1 = 0;
    word = LINK_BUTTONS;
    gUnknown_0300381C = 5;
    gUnknown_03003818 = 2;
  } else {
    u16 number = ((word & 0xFF) << 8) | ((word >> 8) & 0xFF);
    if (number - gUnknown_030005EA == 1) {
      gUnknown_030005EA = number;
      gUnknown_030005E4 += 2;
    }
    if (number == gUnknown_030005EA) {
      gUnknown_030005E1 = 0;
      gUnknown_030005E4[0] = word >> 0x10;
      gUnknown_030005E4[1] = word >> 0x18;
    } else word = 0;
  }
  return word;
}

/** JoyBusStartSend, 0x02000A10: how many halfwords of the save the other console takes next. */
void JoyBusStartSend(u32 word) {
  gUnknown_030005E1 = 0;
  gUnknown_030005E4 = &gGardenSave.unk58;
  gUnknown_030005E8 = ((word >> 8) & 0xFF00) | (word >> 0x18);
  gUnknown_030005EA = 0;
  gUnknown_03003824 = 1;
}

/** JoyBusSend, 0x02000A5C: the next two bytes and their number, once the ones before were taken. */
s32 JoyBusSend(s32 in) {
  s32 word = in;

  if (gUnknown_030005E8 == gUnknown_030005EA + 1 && gUnknown_030005EC == word) {
    gUnknown_030005E1 = 0;
    word = LINK_BUTTONS;
    gUnknown_0300381C = 5;
    gUnknown_03003824 = 2;
  } else {
    if (gUnknown_030005EC == word) {
      gUnknown_030005E1 = 0;
      gUnknown_030005EA += 1;
      gUnknown_030005E4 += 2;
    }
    word = (gUnknown_030005E4[0] << 0x10) | (gUnknown_030005E4[1] << 0x18) | ((u16)gUnknown_030005EA >> 8)
      | ((0xFF & gUnknown_030005EA) << 8);
  }
  return word;
}

/** JoyBusAnswerReset, 0x02000B0C: the other console starts the link: the game's code is the answer. */
void JoyBusAnswerReset(void) {
  REG_READ32(REG_JOY_RECV);
  REG_WRITE32(REG_JOY_TRANS, gUnknown_030005D8);
  REG_WRITE16(REG_JOYSTAT, 0x20);
}
