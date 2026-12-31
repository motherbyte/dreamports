// A multiplayer game over one cartridge: the screen that looks for the other consoles and, once Start is pressed, has
// them boot the program the cartridge keeps for them.
#include "multiplayer_one_pak.h"
#include "multi_boot.h"
#include "sprite.h"

void Task_SinglePak(void);

#define MUS_VS_PLEASE_WAIT 5
#define ANIM_PLEASE_WAIT 886
#define ANIM_PLAYERS_FOUND 889
#define TILEMAP_WAIT 80
#define TILEMAP_BEING_SENT 83
// the serial port's place on the link, which only a broken cable gives this early
#define SIO_ID_BITS 0x30
#define PACKET_LOADING 0xF001
// gFlags: the sound's interrupts off while the program is sent
#define FLAGS_4000 0x4000
#define FLAGS_8000 0x8000

/** Each language's pictures: the waiting title, and "press Start". */
extern const u16 gUnknown_080B8354[2];
extern const u16 gUnknown_080B8358[2];
/** The program sent, its first 192 bytes the ones every cartridge has, and its end. */
extern const u8 gUnknown_087BA174[];
extern const u8 gUnknown_087BC214[];

#define CPU_FILL16(value, dest, size)                               \
  {                                                                 \
    vu16 tmp = (vu16)(value);                                       \
    CpuSet((void *)&tmp, dest, CPU_SET_SRC_FIXED | ((size) / 2 & 0x1FFFFF)); \
  }

#define INIT_SPRITE(s, vram, animation, picture, atX, atY, flags)   \
  s->x = (atX);                                                     \
  s->y = (atY);                                                     \
  s->graphics.dest = (vram);                                        \
  s->oamFlags = 0x3C0;                                              \
  s->graphics.size = 0;                                             \
  s->graphics.anim = (animation);                                   \
  s->variant = (picture);                                           \
  s->animCursor = 0;                                                \
  s->qAnimDelay = 0;                                                \
  s->prevVariant = -1;                                              \
  s->animSpeed = 0x10;                                              \
  s->palId = 0;                                                     \
  s->frameFlags = (flags);                                          \
  UpdateSpriteAnimation(s)

/** The four DMA channels stopped, each in the two steps the console needs, which its maker's library has. */
#ifdef MATCHING
#define STOP_DMA(dma)   \
  dma[5] &= 0xC5FF;     \
  dma[5] &= 0x7FFF;     \
  dma[5]
#define STOP_DMAS()                  \
  {                                  \
    vu16 *dma = (vu16 *)0x040000B0;  \
    STOP_DMA(dma);                   \
    dma += 6;                        \
    STOP_DMA(dma);                   \
    dma += 6;                        \
    STOP_DMA(dma);                   \
    dma = (vu16 *)0x040000D4;        \
    STOP_DMA(dma);                   \
  }
#else
#define STOP_DMAS()                                                            \
  {                                                                            \
    u32 at;                                                                    \
    for (at = 0xBA; at <= 0xDE; at += 12) {                                    \
      REG_WRITE16(at, REG_READ16(at) & 0xC5FF);                                \
      REG_WRITE16(at, REG_READ16(at) & 0x7FFF);                                \
    }                                                                          \
  }
#endif

/** ModeSelect_InitSinglePak, 0x0800F2E8: the screen's pictures and song, and the search started. */
void ModeSelect_InitSinglePak(void) {
  struct Background *bg;
  struct Sprite *s;
  struct ModeSelect *select;
  u8 *vram = (u8 *)OBJ_VRAM0;

  gBgSprites_Unknown1[0] = 0;
  gBgSprites_Unknown2[0][0] = 0;
  gBgSprites_Unknown2[0][1] = 0;
  gBgSprites_Unknown2[0][2] = -1;
  gBgSprites_Unknown2[0][3] = 32;
  gBgSprites_Unknown1[2] = 0;
  gBgSprites_Unknown2[2][0] = 0;
  gBgSprites_Unknown2[2][1] = 0;
  gBgSprites_Unknown2[2][2] = -1;
  gBgSprites_Unknown2[2][3] = 32;

  gDispCnt = 0x1141;
  gBgCntRegs[0] = 0x1E03;

  select = TASK_DATA(gCurTask);
  select->unk207 = 0;

  s = &select->s[0];
  INIT_SPRITE(s, vram, gUnknown_080B8354[gLoadedSaveGame.uiLanguage], 0, 120, 33, 0x2000);
  vram += 0x540;
  s = &select->s[1];
  INIT_SPRITE(s, vram, ANIM_PLEASE_WAIT, 0, 101, 41, 0x2000);
  vram += 0x460;
  s = &select->s[2];
  INIT_SPRITE(s, vram, ANIM_PLAYERS_FOUND, 4, 120, 109, 0x2000);
  vram += 0x80;
  s = &select->pressStart;
  INIT_SPRITE(s, vram, gUnknown_080B8358[gLoadedSaveGame.uiLanguage], 0, 120, 125, 0x2000);

  bg = &select->bg;
  bg->graphics.dest = (void *)VRAM;
  bg->graphics.anim = 0;
  bg->layoutVram = (u16 *)(VRAM + 0xF000);
  bg->unk18 = 0;
  bg->unk1A = 0;
  bg->tilemapId = TILEMAP_WAIT;
  bg->unk1E = 0;
  bg->unk20 = 0;
  bg->unk22 = 0;
  bg->unk24 = 0;
  bg->targetTilesX = 30;
  bg->targetTilesY = 20;
  bg->paletteOffset = 0;
  bg->flags = 0;
  DrawBackground(bg);

  gMultiSioEnabled = FALSE;
  m4aSongNumStart(MUS_VS_PLEASE_WAIT);

  gMultiBootParam.masterp = (u8 *)gUnknown_087BA174;
  gMultiBootParam.server_type = 0;
  MultiBootInit(&gMultiBootParam);

  gCurTask->main = CODE(Task_SinglePak);

  if (REG_READ8(REG_SIOCNT) & SIO_ID_BITS) {
    LINK_ERROR();
  }
}

/** Task_SinglePak, 0x0800F5C0: a frame of the search, with how many consoles it has found: Start sends them the
 *  program, B goes back while it hasn't, a failure ends the link, and once they run it the sending of the game's parts
 *  opens. */
void Task_SinglePak(void) {
  struct Sprite *s;
  s32 numPlayers;
  s32 error;
  struct Background *bg;
  u8 i;
  struct ModeSelect *select;
  union SioPacket *recv;
  union SioPacket *send;

  numPlayers = 1;
  select = TASK_DATA(gCurTask);
  select->qFade -= 0x80;
  if (select->qFade < 0) {
    select->qFade = 0;
  }
  gBldRegs.bldY = select->qFade >> 8;

  for (i = 1; i < MAX_PLAYERS; i++) {
    if (((gMultiBootParam.response_bit >> i) & 1) && ((gMultiBootParam.client_bit >> i) & 1)) {
      numPlayers++;
    } else {
      break;
    }
  }

  select->s[2].variant = numPlayers + 3;
  for (i = 0; i < 3; i++) {
    s = &select->s[i];
    UpdateSpriteAnimation(s);
    DisplaySprite(s);
  }

  if (gMultiBootParam.client_bit & 0xE) {
    if (gMultiBootParam.probe_count == 0 && numPlayers > 1) {
      s = &select->pressStart;
      UpdateSpriteAnimation(s);
      DisplaySprite(s);
    }
#ifdef MATCHING
    asm("");
#endif
  } else {
    select->unk207 = 0;
    gFlags &= ~FLAGS_4000;
    gFlags &= ~FLAGS_8000;
    m4aSoundVSyncOn();
  }

  if (gMultiBootParam.probe_count == 0 && gMultiBootParam.client_bit != 0 && (gPressedKeys & START_BUTTON)) {
    const u8 *program;

    select->unk207 = 1;
    gFlags |= FLAGS_8000;
    gFlags |= FLAGS_4000;
    m4aMPlayAllStop();
    gFlags &= ~4;
    m4aSoundVSyncOff();
    STOP_DMAS();

    program = gUnknown_087BA174 + 0xC0;
    MultiBootStartMaster(&gMultiBootParam, program, (u32)gUnknown_087BC214 - (u32)program, 4, 1);
  }
  if (select->unk207 == 0 && (gPressedKeys & B_BUTTON)) {
    TaskDestroy(gCurTask);
    CreateMultiplayerModeSelectScreen();
    return;
  }

  error = MultiBootMain(&gMultiBootParam);
  if (error == ERROR_NO_PROBE_TARGET || error == ERROR_NO_DLREADY || error == ERROR_BOOT_FAILURE ||
      error == ERROR_HANDSHAKE_FAILURE) {
    LINK_ERROR_WITH_SOUND();
    return;
  }

  if (MultiBootCheckComplete(&gMultiBootParam) == 0) {
    return;
  }

  gDispCnt = 0x1341;
  gBgCntRegs[0] = 0x1E02;
  gBgCntRegs[1] = 0x1E03;
  gBgScrollRegs[0][0] = 0;
  gBgScrollRegs[0][1] = 0;
  gBgScrollRegs[1][0] = 0;
  gBgScrollRegs[1][1] = 0x80;

  select = TASK_DATA(gCurTask);
  bg = &select->bg;
  bg->graphics.dest = (void *)VRAM;
  bg->graphics.anim = 0;
  bg->layoutVram = (u16 *)(VRAM + 0xF000);
  bg->unk18 = 0;
  bg->unk1A = 0;
  bg->tilemapId = TILEMAP_BEING_SENT;
  bg->unk1E = 0;
  bg->unk20 = 0;
  bg->unk22 = 0;
  bg->unk24 = 0;
  bg->targetTilesX = 30;
  bg->targetTilesY = 27;
  bg->paletteOffset = 0;
  bg->flags = 0;
  DrawBackground(bg);

  if (gLoadedSaveGame.uiLanguage != 0) {
    gDispCnt |= 0x2000;
    gWinRegs[4] = 2;
    gWinRegs[5] = 1;
    gWinRegs[0] = 240;
    gWinRegs[2] = 32 << 8 | 88;
  } else {
    gDispCnt &= ~0x2000;
    gWinRegs[4] = 0;
    gWinRegs[5] = 0;
  }
  gFlags |= 1;

  CPU_FILL16(0, &gBgPalette[2 * 16], 0x20);
  gCurTask->main = CODE(OnePakLinkOpens);

  send = &gSioSend;
  *(u8 *)send = 0;

  recv = &gSioRecv[0];
  *(u8 *)&recv[0] = 0;
  *(u8 *)&recv[1] = 0;
  *(u8 *)&recv[2] = 0;
  *(u8 *)&recv[3] = 0;

  send->menu.value = 0;
  send->menu.kind = PACKET_LOADING;

  recv = &gSioRecv[0];
  recv[0].menu.value = 0;
  recv[1].menu.value = 0;
  recv[2].menu.value = 0;
  recv[3].menu.value = 0;
  select->unk204 = 0;
}
