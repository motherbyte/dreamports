// The character select: its screen and its tasks, made when the main menu's first line is chosen.
#include "console.h"
#include "core.h"
#include "save.h"
#include "sprite.h"
#include "stage.h"
#include "task.h"
#include "time_link.h"
#include "time_memcpy.h"
#include "time_objects.h"
#include "ui.h"
#include "ui_draw.h"
#include "time.h"
#ifdef MATCHING
void *memcpy(void *, const void *, unsigned int);
void m4aSongNumStop(u16 n);
#else
void *memcpy(void *dest, const void *src, unsigned long n);
void m4aSongNumStop(u16 n);
#endif

// the four character sprites, by where each is
#define CIDX_LEFT 0
#define CIDX_MIDDLE 1
#define CIDX_RIGHT 2
#define CIDX_BLOCK 3   // shown over a character someone else has taken
#define CIDX_COUNT 4

#define ANIM_CHAR_SELECT_CHARACTERS 722
#define ANIM_CHAR_SELECT_BACKGROUND 723
#define ANIM_CHAR_SELECT_BLOCK 730
#define MUS_CHARACTER_SELECTION 3
#define SE_SHIFT 103
#define SE_SELECT 106
#define SE_RETURN 107
#define SE_RING_COPY 117
#define DPAD_RIGHT 0x0010
#define DPAD_LEFT 0x0020
#define DPAD_UP 0x0040
#define DISPLAY_WIDTH 240
#define GAME_MODE_SINGLE_PLAYER 0
#define GAME_MODE_TIME_ATTACK 1
#define IS_SINGLE_PLAYER (gGameMode <= 1)
#define IS_MULTI_PLAYER (gGameMode > 1)
#define WIN_RANGE(a, b) (((a) << 8) | (b))
enum { WINREG_WIN0H, WINREG_WIN1H, WINREG_WIN0V, WINREG_WIN1V, WINREG_WININ, WINREG_WINOUT };

/** Where a background's block of tiles is in video memory, as its control register says. */
#define BG_TILES(bg) (VRAM + ((gBgCntRegs[bg] & 0xC) << 12))

/** One multiplayer packet slot in gMultiSioSend / gMultiSioRecv. */
struct MultiSioSlot {
  /* 0x00 */ u16 unk0;
  /* 0x02 */ u8 unk2;
  /* 0x03 */ u8 unk3;
  /* 0x04 */ u8 pad[16];
};

#ifdef MATCHING
struct SioMultiCntBits {
  u32 baudRate : 2;
  u32 si : 1;
  u32 sd : 1;
  u32 id : 2;
  u32 error : 1;
  u32 enable : 1;
  u32 unused : 6;
  u32 intrEnable : 1;
};
#define SIO_MULTI_ID (((volatile struct SioMultiCntBits *)0x04000128)->id)
#else
#define SIO_MULTI_ID ((u32)((REG_READ16(REG_SIOCNT) >> 4) & 3))
#endif

/** A task of one picture. */
struct CharSelect_20 {
  /* 0x00 */ struct GameOverB overB;
  /* 0x18 */ s32 unk18;
  /* 0x1C */ u16 unk1C;
  /* 0x1E */ s16 unk1E;
};

/** The task of the sprite drawn into the screen's background. */
struct CharSelect_34 {
  /* 0x00 */ struct Sprite s;
  /* 0x30 */ u16 unk30;
  /* 0x32 */ u16 unk32;
};

/** The character select's own task: its fade, its other tasks, and which character the wheel is on. */
struct CharSelect_3C {
  /* 0x00 */ struct StrcUi_805423C strc0;
  /* 0x0C */ struct Task *taskC;    // the four character sprites
  /* 0x10 */ struct Task *task10;
  /* 0x14 */ struct Task *task14;   // the two pictures
  /* 0x18 */ struct Task *task18;
  /* 0x1C */ struct Task *task1C;
  /* 0x20 */ struct Task *task20;   // the background's sprite
  /* 0x24 */ u32 unk24;
  /* 0x28 */ s16 unk28;
  /* 0x2A */ s8 unk2A;
  /* 0x2B */ s8 unk2B;
  /* 0x2C */ u8 unk2C;
  /* 0x2D */ u8 unk2D;
  /* 0x2E */ u8 unk2E;
  /* 0x2F */ u8 unk2F;
  /* 0x30 */ u8 filler30[9];
  /* 0x39 */ u8 unk39;
};

/** A task of two pictures. */
struct CharSelect_44 {
  /* 0x00 */ struct GameOverB overB;
  /* 0x18 */ struct GameOverB overB2;
  /* 0x30 */ u32 unk30;
  /* 0x34 */ u32 unk34;
  /* 0x38 */ u32 unk38;
  /* 0x3C */ s32 unk3C;
  /* 0x40 */ s16 unk40;
};

/** The task of the four character sprites. */
struct CharSelect_Chars {
  /* 0x00 */ struct Sprite sprites[CIDX_COUNT];
  /* 0xC0 */ u32 unkC0;
  /* 0xC4 */ s16 unkC4;
  /* 0xC6 */ u8 unkC6;
  /* 0xC7 */ u8 unkC7;
  /* 0xC8 */ u8 unkC8;
  /* 0xC9 */ u8 unkC9;
};

/** One of the menus' sets of tiles: the tiles, their colours, and where a picture made of them is. */
struct UiGraphics {
  /* 0x00 */ const u8 *tiles;
  /* 0x04 */ const u16 *palette;
  /* 0x08 */ s32 unk8;
  /* 0x0C */ s32 unkC;
  /* 0x10 */ s32 unk10;
  /* 0x14 */ s32 unk14;
  /* 0x18 */ s32 unk18;
};

extern const struct UiGraphics gUiGraphics[];
extern const s16 gSineTable[1280];
extern s8 gSelectedCharacter;
extern u8 gCurrentLevel;
extern u8 gMultiplayerCurrentLevel;
extern u8 gMultiplayerConnections;

// read-only tables and tile strips in the cartridge
extern const u16 gUnknown_0868146C[4];
extern const u8 gUnknown_08681474[4];
extern const u8 gUnknown_08681478[4];
extern const char gUnknown_0868147C[25];
extern const char gUnknown_08681498[9];
extern const u8 gUnknown_086814A4[25];
extern const char gUnknown_086814C0[9];
extern const u16 gUnknown_086814CA[16];
extern const u8 gUnknown_086814EA[14];
extern const char gUnknown_086814F8[2];
extern const char gUnknown_086814FC[2];
extern const u8 gUnknown_086814FE[2][3];
extern const u8 gUnknown_08681504[2][8];
extern const u16 gUnknown_08681514[10];

s32 Div(s32 num, s32 denom);
s32 Mod(s32 num, s32 denom);
void m4aSongNumStartOrContinue(u16 n);
s32 UpdateSpriteAnimation_BG(struct Sprite *s);
void DisplaySprite_BG(struct Sprite *s);
void CreateMainMenu(u32 param0);
// functions outside the character select, reached only on exits that aren't ported yet
void LinkCommunicationError(void);
void Task_805A54C(void);
void sub_801C9D8(void);
void ApplyGameStageSettingsAndStart(void);
void CreateCourseSelect(u8 param0);
void CreateTimeAttackMenu(void);

// the character select's own task and helper twins
void Task_8059F9C(void);
void Task_805A060(void);
void sub_805A9A4(void);
void Task_805AAF8(void);
void Task_805AC00(void);
void Task_805ACD8(void);
void sub_805ADF0(void);
void Task_805AE84(void);
void Task_805AF24(void);
void sub_805AFC4(void);
void Task_805B11C(void);
void Task_805B1E0(void);
void sub_805B324(void);
void Task_805B52C(void);
void sub_805B694(void);
void CheckCPUPartnerUnlock(void);
void sub_805B858(void);
void Task_805B880(void);
void Task_805B8C0(void);
void Task_805B930(void);
void Task_nullsub_805B980(void);
void Task_805B984(void);

// (for the console's time: how many bytes a memcpy takes is given as a number, as a macro that names a local keeps it
// off the console's stack)
// (for the console's time: the compiler's memcpy, at 0x0809B2C4, from an address no word starts at, a byte at a time)
#ifdef MATCHING
#define TIME_MEMCPY_BYTES(count)
#else
#define TIME_MEMCPY_BYTES(count)                                            \
  do {                                                                      \
    TIME(0x0809B2C4, 0x0809B2CE, 0x0809B2D1u);                              \
    TIME(0x0809B2D0, 0x0809B2DA, 0x0809B305u);                              \
    TIME(0x0809B304, 0x0809B30C, 0x0809B30Fu);                              \
    TIME(0x0809B30E, 0x0809B30E, 0x0809B311u);                              \
    for (u32 left = (count); left; left--)                                  \
      TIME(0x0809B310, 0x0809B31C, left > 1 ? 0x0809B311u : 0x0809B31Fu, ROM, IW); \
    TIME(0x0809B31E, 0x0809B320, BACK);                                     \
  } while (0)
#endif

/** CreateCharacterSelectionScreen, 0x080597A8: the character select's screen, its own task and the six it keeps, the
 *  sprite of its background, the five sets of tiles of its pictures, with the colours and the name of the character
 *  it starts on, the four character sprites, its music and the first step of its fade. */
void CreateCharacterSelectionScreen(u8 selectedCharacter) {
  struct Strc_80528AC gfx;
  struct Task *t;
  struct Task *t2;
  struct CharSelect_3C *select;
  struct CharSelect_20 *line;
  struct CharSelect_20 *line2;
  struct CharSelect_20 *line3;
  struct CharSelect_44 *pair;
  struct CharSelect_34 *back;
  struct CharSelect_Chars *chars;
  struct Sprite *s;
  s8 wheel;

  gTailsEnabled = FALSE;
  gMultiplayerMissingHeartbeats[3] = 0;
  gMultiplayerMissingHeartbeats[2] = 0;
  gMultiplayerMissingHeartbeats[1] = 0;
  gMultiplayerMissingHeartbeats[0] = 0;
  TIME(0x080597A8, 0x080597CE, 0x080535C9u, IW, IW, IW, IW, IW);
  sub_80535FC();
  TIME(0x080597D0, 0x080597D2, 0x08053641u);
  UiGfxStackInit();
  gDispCnt = 0x1240;
  gBgCntRegs[1] = 0x1907;
  gBgScrollRegs[1][0] = 0;
  gBgScrollRegs[1][1] = 0;
  gBgScrollRegs[2][0] = 0;
  gBgScrollRegs[2][1] = 0;

  TIME(0x080597D4, 0x08059800, 0x08001589u, IW, IW, IW, IW, IW, IW);
  select = TASK_DATA(TaskCreate(CODE(Task_8059F9C), sizeof(struct CharSelect_3C), 0x2000U, 0U, NULL));
  select->unk28 = 0x2000 + ((selectedCharacter & 3) << 8);
  wheel = (selectedCharacter & 3) + 0x20;
  select->unk2A = wheel;
  select->unk2B = wheel;
  select->unk2C = 0;
  select->unk2D = 0;
  select->unk2E = 0;
  select->unk24 = 0;
  select->unk39 = 0xFF;
  select->unk2F = 0;
  select->strc0.unk0 = 0;
  select->strc0.unk2 = 0;
  select->strc0.unk4 = 2;
  select->strc0.unk6 = 0;
  select->strc0.unk8 = 0x200;
  select->strc0.unkA = 1;

  TIME(0x08059802, 0x0805986C, 0x08001589u, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  t = TaskCreate(CODE(Task_nullsub_805B980), sizeof(struct CharSelect_20), 0x2030U, 0U, NULL);
  line = TASK_DATA(t);
  line->overB.qUnkA = 0x100;
  line->overB.unkC = 0x40;
  line->overB.unkE = 8;
  line->overB.unk10 = 0;
  line->overB.unk12 = 0xF;
  line->overB.unk16 = 1;
  line->overB.unk8 = 0x5A;
  line->unk18 = 0;
  line->unk1C = select->unk28;
  line->unk1E = select->unk28;
  select->task10 = t;

  TIME(0x0805986E, 0x080598AC, 0x08001589u, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  t = TaskCreate(CODE(Task_nullsub_805B980), sizeof(struct CharSelect_20), 0x2040U, 0U, NULL);
  line2 = TASK_DATA(t);
  line2->overB.qUnkA = 0x100;
  line2->overB.unkC = 0x28;
  line2->overB.unkE = 1;
  line2->overB.unk10 = 1;
  line2->overB.unk12 = 0;
  line2->overB.unk16 = 1;
  line2->overB.unk8 = 0;
  line2->unk18 = 0;
  line2->unk1C = 0;
  select->task1C = t;

  TIME(0x080598AE, 0x080598E0, 0x08001589u, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  t = TaskCreate(CODE(Task_nullsub_805B980), sizeof(struct CharSelect_20), 0x2030U, 0U, NULL);
  line3 = TASK_DATA(t);
  line3->overB.qUnkA = 0;
  line3->overB.unkC = 0x54;
  line3->overB.unkE = 6;
  line3->overB.unk10 = 2;
  line3->overB.unk12 = 0;
  line3->overB.unk16 = 1;
  line3->overB.unk8 = 0x14;
  line3->unk18 = 0;
  line3->unk1C = 0;
  line3->unk1E = 0;
  select->task18 = t;

  TIME(0x080598E2, 0x08059918, 0x08001589u, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  t = TaskCreate(CODE(Task_nullsub_805B980), sizeof(struct CharSelect_44), 0x2030U, 0U, NULL);
  pair = TASK_DATA(t);
  pair->overB.unk16 = 1;
  pair->overB.unk10 = 3;
  pair->overB.qUnkA = 0;
  pair->overB.unkC = 0x38;
  pair->overB.unkE = 8;
  pair->overB.unk12 = 0;
  pair->overB.unk8 = 0x78;
  pair->overB2.qUnkA = 0x118;
  pair->overB2.unkC = 0x3A;
  pair->overB2.unkE = 9;
  pair->overB2.unk10 = 4;
  pair->overB2.unk12 = 0;
  pair->overB2.unk16 = 1;
  pair->overB2.unk8 = 0x64;
  pair->unk38 = 0;
  pair->unk30 = 0;
  pair->unk34 = 0x4600;
  pair->unk3C = 0x4600;
  pair->unk40 = 0;
  select->task14 = t;

  TIME(0x0805991A, 0x0805997A, 0x08001589u, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW,
       IW, IW);
  t = TaskCreate(CODE(Task_805B984), sizeof(struct CharSelect_34), 0x2020U, 0U, NULL);
  back = TASK_DATA(t);
  s = &back->s;
  back->unk30 = 0;
  back->unk32 = 0;
  s->graphics.dest = (void *)(BG_TILES(1) + 0x40);
  s->graphics.size = 0;
  s->frameFlags = 0x8000;
  s->x = 0;
  s->y = 0;
  s->oamFlags = 0;
  s->qAnimDelay = 0;
  s->prevVariant = -1;
  s->animSpeed = 0x10;
  s->palId = 0;
  s->graphics.anim = ANIM_CHAR_SELECT_BACKGROUND;
  s->variant = 0;
  select->task20 = t;
  TIME(0x0805997C, 0x080599D4, 0x08002659u, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  UpdateSpriteAnimation_BG(s);
  TIME(0x080599D6, 0x080599DA, 0x08002889u);
  DisplaySprite_BG(s);

  // the frame, in the colours of the character it starts on
  gfx.uiGfxID = 0x27;
  gfx.unk2B = 0;
  gfx.tiles = gUiGraphics[gfx.uiGfxID].tiles;
  gfx.palette = gUiGraphics[gfx.uiGfxID].palette + (selectedCharacter * 3);
  gfx.tilesSize = 0x400;
  gfx.paletteSize = 8;
  gfx.unk28 = 0xF;
  gfx.vramC = (u8 *)OBJ_VRAM0 + 0x0020;
  gfx.unk2A = 0xD;
  gfx.unk0.unk4 = gUiGraphics[gfx.uiGfxID].unk8;
  gfx.unk0.unk8 = gUiGraphics[gfx.uiGfxID].unkC;
  gfx.unk0.unk9 = gUiGraphics[gfx.uiGfxID].unk10;
  gfx.unk0.unkA = gUiGraphics[gfx.uiGfxID].unk14;
  gfx.unk0.unkB = gUiGraphics[gfx.uiGfxID].unk18;
  TIME(0x080599DC, 0x08059A94, 0x08052879u, IW, IW, IW, ROM, IW, ROM, IW, IW, IW, ROM, IW, ROM, IW, IW, ROM, IW, IW,
       ROM, IW, IW, ROM, IW);
  sub_80528AC(&gfx);

  gfx.uiGfxID = 0x28;
  gfx.unk2B = 1;
  gfx.tiles = gUiGraphics[gfx.uiGfxID].tiles;
  gfx.palette = gUiGraphics[gfx.uiGfxID].palette;
  gfx.tilesSize = 0x400;
  gfx.paletteSize = 0x20;
  gfx.unk28 = 0;
  gfx.vramC = (u8 *)OBJ_VRAM0 + 0x0420;
  gfx.unk2A = 0xD;
  gfx.unk0.unk4 = gUiGraphics[gfx.uiGfxID].unk8;
  gfx.unk0.unk8 = gUiGraphics[gfx.uiGfxID].unkC;
  gfx.unk0.unk9 = gUiGraphics[gfx.uiGfxID].unk10;
  gfx.unk0.unkA = gUiGraphics[gfx.uiGfxID].unk14;
  gfx.unk0.unkB = gUiGraphics[gfx.uiGfxID].unk18;
  TIME(0x08059A96, 0x08059B2E, 0x08052879u, IW, IW, IW, ROM, IW, ROM, IW, IW, IW, ROM, IW, ROM, IW, IW, ROM, IW, IW,
       ROM, IW, IW, ROM, IW);
  sub_80528AC(&gfx);

  // the name of the character it starts on
  gfx.uiGfxID = 0x29;
  gfx.unk2B = 2;
  gfx.tiles = gUiGraphics[gfx.uiGfxID].tiles + (selectedCharacter * 0xC00);
  gfx.palette = gUiGraphics[gfx.uiGfxID].palette;
  gfx.tilesSize = 0xC00;
  gfx.vramC = (u8 *)OBJ_VRAM0 + 0x1120;
  gfx.paletteSize = 0x20;
  gfx.unk28 = 0;
  gfx.unk2A = 9;
  gfx.unk0.unk4 = gUiGraphics[gfx.uiGfxID].unk8;
  gfx.unk0.unk8 = gUiGraphics[gfx.uiGfxID].unkC;
  gfx.unk0.unk9 = gUiGraphics[gfx.uiGfxID].unk10;
  gfx.unk0.unkA = gUiGraphics[gfx.uiGfxID].unk14;
  gfx.unk0.unkB = gUiGraphics[gfx.uiGfxID].unk18;
  TIME(0x08059C28, 0x08059C58, 0x08052879u, ROM, IW, IW, ROM, IW, IW, ROM, IW);
  sub_80528AC(&gfx);

  TIME(0x08059B30, 0x08059BA0, 0x08059C29u, IW, IW, IW, ROM, IW, ROM, IW, IW, IW, ROM, IW, ROM, IW, IW);
  // the last two keep the colours given before them
  gfx.uiGfxID = 0x2B;
  gfx.unk2B = 3;
  gfx.tiles = gUiGraphics[gfx.uiGfxID].tiles;
  gfx.tilesSize = 0x100;
  gfx.vramC = (u8 *)OBJ_VRAM0 + 0x820;
  gfx.paletteSize = 0x20;
  gfx.unk28 = 0;
  gfx.unk2A = 9;
  gfx.unk0.unk4 = gUiGraphics[gfx.uiGfxID].unk8;
  gfx.unk0.unk8 = gUiGraphics[gfx.uiGfxID].unkC;
  gfx.unk0.unk9 = gUiGraphics[gfx.uiGfxID].unk10;
  gfx.unk0.unkA = gUiGraphics[gfx.uiGfxID].unk14;
  gfx.unk0.unkB = gUiGraphics[gfx.uiGfxID].unk18;
  TIME(0x08059C5A, 0x08059CE2, 0x08052879u, IW, IW, IW, ROM, IW, IW, IW, ROM, IW, ROM, IW, IW, ROM, IW, IW, ROM, IW, IW,
       ROM, IW);
  sub_80528AC(&gfx);

  gfx.uiGfxID = 0x2A;
  gfx.unk2B = 4;
  gfx.tiles = gUiGraphics[gfx.uiGfxID].tiles;
  gfx.tilesSize = 0x800;
  gfx.vramC = (u8 *)OBJ_VRAM0 + 0x920;
  gfx.paletteSize = 0x20;
  gfx.unk28 = 0;
  gfx.unk2A = 9;
  gfx.unk0.unk4 = gUiGraphics[gfx.uiGfxID].unk8;
  gfx.unk0.unk8 = gUiGraphics[gfx.uiGfxID].unkC;
  gfx.unk0.unk9 = gUiGraphics[gfx.uiGfxID].unk10;
  gfx.unk0.unkA = gUiGraphics[gfx.uiGfxID].unk14;
  gfx.unk0.unkB = gUiGraphics[gfx.uiGfxID].unk18;
  TIME(0x08059CE4, 0x08059D6C, 0x08052879u, IW, IW, IW, ROM, IW, IW, IW, ROM, IW, ROM, IW, IW, ROM, IW, IW, ROM, IW, IW,
       ROM, IW);
  sub_80528AC(&gfx);

  TIME(0x08059D6E, 0x08059D7A, 0x08001589u);
  t2 = TaskCreate(CODE(Task_nullsub_805B980), sizeof(struct CharSelect_Chars), 0x2010U, 0U, NULL);
  chars = TASK_DATA(t2);
  chars->unkC0 = 0;
  chars->unkC4 = 0;
  chars->unkC6 = 0;
  chars->unkC8 = 0;
  select->taskC = t2;

  {
    struct Sprite *s = &chars->sprites[CIDX_MIDDLE];
    s->graphics.dest = (void *)(OBJ_VRAM0 + 0x2520);
    s->graphics.size = 0;
    s->frameFlags = 0;
    s->x = 280;
    s->y = 110;
    s->oamFlags = 0x7C0;
    s->qAnimDelay = 0;
    s->prevVariant = -1;
    s->animSpeed = 0x10;
    s->palId = 0;
    s->graphics.anim = ANIM_CHAR_SELECT_CHARACTERS;
    s->variant = 0;
  }

  {
    struct Sprite *s = &chars->sprites[CIDX_LEFT];
    s->graphics.dest = (void *)(OBJ_VRAM0 + 0x3920);
    s->graphics.size = 0;
    s->frameFlags = 0;
    s->x = -50;
    s->y = 110;
    s->oamFlags = 0x7C0;
    s->qAnimDelay = 0;
    s->prevVariant = -1;
    s->animSpeed = 0x10;
    s->palId = 0;
    s->graphics.anim = ANIM_CHAR_SELECT_CHARACTERS;
    s->variant = 6;
  }

  {
    struct Sprite *s = &chars->sprites[CIDX_RIGHT];
    s->graphics.dest = (void *)(OBJ_VRAM0 + 0x4D20);
    s->graphics.size = 0;
    s->frameFlags = 0;
    s->x = 290;
    s->y = 110;
    s->oamFlags = 0x7C0;
    s->qAnimDelay = 0;
    s->prevVariant = -1;
    s->animSpeed = 0x10;
    s->palId = 0;
    s->graphics.anim = ANIM_CHAR_SELECT_CHARACTERS;
    s->variant = 2;
  }

  {
    struct Sprite *s = &chars->sprites[CIDX_BLOCK];
    s->graphics.dest = (void *)(OBJ_VRAM0 + 0x6120);
    s->graphics.size = 0;
    s->frameFlags = 0;
    s->x = 290;
    s->y = 110;
    s->oamFlags = 0x700;
    s->qAnimDelay = 0;
    s->prevVariant = -1;
    s->animSpeed = 0x10;
    s->palId = 0;
    s->graphics.anim = ANIM_CHAR_SELECT_BLOCK;
    s->variant = 0;
    TIME(0x08059D7C, 0x08059EA8, 0x080034CDu, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW,
         IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW,
         IW, IW, IW, IW, IW, IW, IW, IW);
    UpdateSpriteAnimation(s);
  }

  gBgSprites_Unknown1[1] = 0;
  gBgSprites_Unknown2[1][0] = 0;
  gBgSprites_Unknown2[1][1] = 0;
  gBgSprites_Unknown2[1][2] = -1;
  gBgSprites_Unknown2[1][3] = 0x20;
  TIME(0x08059EAA, 0x08059EC2, 0x0809785Du, IW, IW, IW, IW, IW);
  m4aSongNumStartOrContinue(MUS_CHARACTER_SELECTION);
  TIME(0x08059EC4, 0x08059EC8, 0x08054209u);
  sub_805423C(&select->strc0);
  TIME(0x08059ECA, 0x08059ED8, BACK);
}

/** Task_8059F9C, 0x08059F68: steps the fade-in from white; once done, sets up the side darkening windows and starts
 *  the five child display tasks and the wheel input task. */
void Task_8059F9C(void) {
  struct CharSelect_3C *select = TASK_DATA(gCurTask);

  if (sub_805423C(&select->strc0)) {
    select->strc0.unk0 = 0;
    select->strc0.unk2 = 1;
    select->strc0.unk4 = 1;
    select->strc0.unk6 = 0;
    select->strc0.unk8 = 0x200;
    select->strc0.unkA = 1;
    gDispCnt |= 0x6000;

    gWinRegs[WINREG_WIN0H] = WIN_RANGE(0, 40);
    gWinRegs[WINREG_WIN0V] = WIN_RANGE(0, 240);
    gWinRegs[WINREG_WIN1H] = WIN_RANGE(DISPLAY_WIDTH - 40, DISPLAY_WIDTH);
    gWinRegs[WINREG_WIN1V] = WIN_RANGE(0, 240);
    gWinRegs[WINREG_WININ] = 0x3F3F;
    gWinRegs[WINREG_WINOUT] = 0x1F;
    gBldRegs.bldCnt = 0x1290;
    gBldRegs.bldAlpha = 0x10;
    gBldRegs.bldY = 8;

    select->taskC->main = CODE(Task_805B1E0);
    select->task10->main = CODE(Task_805B52C);
    select->task1C->main = CODE(Task_805B11C);
    select->task18->main = CODE(Task_805AF24);
    select->task14->main = CODE(Task_805ACD8);

    gCurTask->main = CODE(Task_805A060);
  }
}

/** Task_805A060, 0x0805A02C: main character wheel input and multiplayer heartbeat monitor. Handles Left/Right
 *  rotation, A to confirm, B to return in single player, wheel wraparound, and syncing state to the child tasks. */
void Task_805A060(void) {
  struct CharSelect_20 *frame;
  struct CharSelect_44 *banner;
  struct CharSelect_20 *name;
  struct CharSelect_34 *back;
  struct CharSelect_3C *select;
  struct CharSelect_Chars *chars;
  s16 target;
  u32 i;
  u8 *pUnk2F;

  select = TASK_DATA(gCurTask);
  name = TASK_DATA(select->task18);
  frame = TASK_DATA(select->task10);
  chars = TASK_DATA(select->taskC);
  banner = TASK_DATA(select->task14);
  back = TASK_DATA(select->task20);

  TIME(0x0805A02C, 0x0805A072, !IS_MULTI_PLAYER ? 0x0805A15Bu : 0x0805A075u, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW,
       IW, IW);
  if (IS_MULTI_PLAYER) {
    TIME_LINK(0x0805A074, 0x0805A0F4, 0x0805A108, 0x0805A10A);
    for (i = 0; i < 4 && ((gMultiplayerConnections >> i) & 1); i++) {
      if (!(gMultiSioStatusFlags & (1 << i))) {
        if (gMultiplayerMissingHeartbeats[i]++ > 0xB4U) {
          TasksDestroyInPriorityRange(0U, 0xFFFFU);
          gBackgroundsCopyQueueCursor = gBackgroundsCopyQueueIndex;
          gBgSpritesCount = 0;
          gVramGraphicsCopyCursor = gVramGraphicsCopyQueueIndex;
          LinkCommunicationError();
          return;
        }
      } else {
        gMultiplayerMissingHeartbeats[i] = 0;
      }
    }

    TIME(0x0805A10A, 0x0805A110, !IS_MULTI_PLAYER ? 0x0805A15Bu : 0x0805A113u, IW);
    if (IS_MULTI_PLAYER) {
      select->unk2F = 0;
      TIME(0x0805A112, 0x0805A122, 0x0805A125u, IW);
      for (i = 0; i < 4; i++) {
        TIME(0x0805A124, 0x0805A12E, i == SIO_MULTI_ID ? 0x0805A153u : 0x0805A131u, 0x04000128u);
        if (i != SIO_MULTI_ID) {
          TIME(0x0805A130, 0x0805A13A, !((gMultiplayerConnections >> i) & 1) ? 0x0805A153u : 0x0805A13Du, IW);
          if ((gMultiplayerConnections >> i) & 1) {
#ifdef MATCHING
            register struct MultiSioSlot *data asm("r2") = &((struct MultiSioSlot *)gMultiSioRecv)[i];
#else
            struct MultiSioSlot *data = &((struct MultiSioSlot *)gMultiSioRecv)[i];
#endif
            TIME(0x0805A13C, 0x0805A144, data->unk0 <= 0x20U ? 0x0805A153u : 0x0805A147u, IW);
            if (data->unk0 > 0x20U) {
              select->unk2F |= (1 << data->unk2);
              TIME(0x0805A146, 0x0805A150, 0x0805A153u, IW, IW, IW);
            }
          }
        }
        TIME(0x0805A152, 0x0805A158, i + 1 < 4 ? 0x0805A125u : 0x0805A15Bu);
      }
    }
  }

  target = select->unk2B;
  TIME(0x0805A15A, 0x0805A16A, 0x0805B7B1u, IW);
  CheckCPUPartnerUnlock();
#ifndef MATCHING
  TIME(0x0805A16C, 0x0805A17C, !(B_BUTTON & gRepeatedKeys) ? 0x0805A1C5u : 0x0805A17Fu, IW);
  if (B_BUTTON & gRepeatedKeys) TIME(0x0805A17E, 0x0805A182, select->unk24 <= 0x21U ? 0x0805A1C5u : 0x0805A185u, IW);
  if ((B_BUTTON & gRepeatedKeys) && select->unk24 > 0x21U) TIME(0x0805A184, 0x0805A190, target != select->unk2A ?
                                                                0x0805A1C5u : 0x0805A193u, IW);
  if ((B_BUTTON & gRepeatedKeys) && select->unk24 > 0x21U && target == select->unk2A) TIME(0x0805A192, 0x0805A198,
                                                                                           !IS_SINGLE_PLAYER ?
                                                                                           0x0805A1C5u : 0x0805A19Bu,
                                                                                           IW);
#endif
  if ((B_BUTTON & gRepeatedKeys) && (select->unk24 > 0x21U) && (target == select->unk2A) && IS_SINGLE_PLAYER) {
    TIME(0x0805A19A, 0x0805A19E, 0x080977E5u);
    m4aSongNumStart(SE_RETURN);
    TIME(0x0805A1A0, 0x0805A1A2, 0x0805B825u);
    sub_805B858();
    pUnk2F = &select->unk2F;
    TIME(0x0805A1A4, 0x0805A1B0, 0x0805A325u);
  } else {
#ifdef MATCHING
    if (A_BUTTON & gRepeatedKeys) {
      pUnk2F = &select->unk2F;
    } else {
      pUnk2F = &select->unk2F;
    }
#else
    pUnk2F = &select->unk2F;
#endif
#ifndef MATCHING
    TIME(0x0805A1C4, 0x0805A1DA, !(A_BUTTON & gRepeatedKeys) ? 0x0805A23Du : 0x0805A1DDu, IW);
    if (A_BUTTON & gRepeatedKeys) TIME(0x0805A1DC, 0x0805A1E4, target != select->unk2A ? 0x0805A23Du : 0x0805A1E7u, IW);
    if ((A_BUTTON & gRepeatedKeys) && target == select->unk2A) TIME(0x0805A1E6, 0x0805A1EA, select->unk24 <= 0x21U ?
                                                                    0x0805A23Du : 0x0805A1EDu, IW);
    if ((A_BUTTON & gRepeatedKeys) && target == select->unk2A && select->unk24 > 0x21U) TIME(0x0805A1EC, 0x0805A1FA,
                                                                                             (*pUnk2F >> (target & 3)) &
                                                                                             1 ? 0x0805A23Du :
                                                                                             0x0805A1FDu, IW);
#endif
    if ((A_BUTTON & gRepeatedKeys) && (target == select->unk2A) && (select->unk24 > 0x21U) &&
        !((*pUnk2F >> (target & 3)) & 1)) {
      TIME(0x0805A1FC, 0x0805A200, 0x080977E5u);
      m4aSongNumStart(SE_SELECT);
      TIME(0x0805A202, 0x0805A208, !IS_SINGLE_PLAYER ? 0x0805A219u : 0x0805A20Bu, IW);
      if (IS_SINGLE_PLAYER) {
        TIME(0x0805A20A, 0x0805A20C, 0x0805A971u);
        sub_805A9A4();
        TIME(0x0805A20E, 0x0805A20E, 0x0805A22Bu);
      } else {
        select->task1C->flags |= TASK_INACTIVE;
        TIME(0x0805A218, 0x0805A228, 0x0805A22Bu, IW, IW, IW, IW, IW);
        gCurTask->main = CODE(Task_805A54C);
      }
      TIME(0x0805A22A, 0x0805A232, 0x0805A325u);
    } else if ((DPAD_LEFT & gRepeatedKeys) && (select->unk24 > 0x21U)) {
      target--;
      TIME(0x0805A23C, 0x0805A244, 0x0805A247u, IW);
      TIME(0x0805A246, 0x0805A24A, 0x0805A24Du, IW);
      TIME(0x0805A24C, 0x0805A254, 0x0805A2B5u);
      TIME(0x0805A2B4, 0x0805A2C2, select->unk2C != 0 ? 0x0805A325u : 0x0805A2C5u, IW);
      if (select->unk2C == 0) {
        select->unk2C = 2;
        select->unk2E = 0x10;
        TIME(0x0805A2C4, 0x0805A2C4, 0x0805A2C7u);
        TIME(0x0805A2C6, 0x0805A2CC, 0x0805A2CFu, IW);
        TIME(0x0805A2CE, 0x0805A2D4, 0x080977E5u, IW);
        m4aSongNumStart(SE_SHIFT);
        TIME(0x0805A2D6, 0x0805A2D6, 0x0805A325u);
      }
    } else if ((DPAD_RIGHT & gRepeatedKeys) && (select->unk24 > 0x21U)) {
      target++;
#ifndef MATCHING
      TIME(0x0805A23C, 0x0805A244, !(DPAD_LEFT & gRepeatedKeys) ? 0x0805A25Du : 0x0805A247u, IW);
      if (DPAD_LEFT & gRepeatedKeys) TIME(0x0805A246, 0x0805A24A, 0x0805A25Du, IW);
      TIME(0x0805A25C, 0x0805A264, 0x0805A267u, IW);
      TIME(0x0805A266, 0x0805A26A, 0x0805A26Du, IW);
      TIME(0x0805A26C, 0x0805A284, select->unk2C != 0 ? 0x0805A325u : 0x0805A287u, IW);
#endif
      if (select->unk2C == 0) {
        select->unk2C = 1;
        select->unk2E = 0x10;
        TIME(0x0805A286, 0x0805A290, 0x0805A2CFu, IW);
        TIME(0x0805A2CE, 0x0805A2D4, 0x080977E5u, IW);
        m4aSongNumStart(SE_SHIFT);
        TIME(0x0805A2D6, 0x0805A2D6, 0x0805A325u);
      }
    } else {
#ifndef MATCHING
      TIME(0x0805A23C, 0x0805A244, !(DPAD_LEFT & gRepeatedKeys) ? 0x0805A25Du : 0x0805A247u, IW);
      if (DPAD_LEFT & gRepeatedKeys) TIME(0x0805A246, 0x0805A24A, 0x0805A25Du, IW);
      TIME(0x0805A25C, 0x0805A264, !(DPAD_RIGHT & gRepeatedKeys) ? 0x0805A293u : 0x0805A267u, IW);
      if (DPAD_RIGHT & gRepeatedKeys) TIME(0x0805A266, 0x0805A26A, 0x0805A293u, IW);
      TIME(0x0805A292, 0x0805A29A, target <= select->unk2A ? 0x0805A2B1u : 0x0805A29Du, IW);
      if (target <= select->unk2A) TIME(0x0805A2B0, 0x0805A2B2, target >= select->unk2A ? 0x0805A2D9u : 0x0805A2B5u);
#endif
      if (target > select->unk2A) {
        TIME(0x0805A29C, 0x0805A2AA, select->unk2C != 0 ? 0x0805A325u : 0x0805A2ADu, IW);
        if (select->unk2C == 0) {
          select->unk2C = 1;
          select->unk2E = 0x10;
          TIME(0x0805A2AC, 0x0805A2AE, 0x0805A2C7u);
          TIME(0x0805A2C6, 0x0805A2CC, 0x0805A2CFu, IW);
          TIME(0x0805A2CE, 0x0805A2D4, 0x080977E5u, IW);
          m4aSongNumStart(SE_SHIFT);
          TIME(0x0805A2D6, 0x0805A2D6, 0x0805A325u);
        }
      } else if (target < select->unk2A) {
        TIME(0x0805A2B4, 0x0805A2C2, select->unk2C != 0 ? 0x0805A325u : 0x0805A2C5u, IW);
        if (select->unk2C == 0) {
          select->unk2C = 2;
          select->unk2E = 0x10;
          TIME(0x0805A2C4, 0x0805A2C4, 0x0805A2C7u);
          TIME(0x0805A2C6, 0x0805A2CC, 0x0805A2CFu, IW);
          TIME(0x0805A2CE, 0x0805A2D4, 0x080977E5u, IW);
          m4aSongNumStart(SE_SHIFT);
          TIME(0x0805A2D6, 0x0805A2D6, 0x0805A325u);
        }
      } else if (((*pUnk2F >> (target & 3)) & 1) && (select->unk24 > 0x21U)) {
        TIME(0x0805A2D8, 0x0805A2F0, 0x0805A2F3u, IW);
        TIME(0x0805A2F2, 0x0805A2F6, 0x0805A2F9u, IW);
        TIME(0x0805A2F8, 0x0805A2FC, select->unk2D == 0 ? 0x0805A315u : 0x0805A2FFu, IW);
        if (select->unk2D != 0) {
#ifndef MATCHING
          TIME(0x0805A2FE, 0x0805A304, !(select->unk2D & 1) ? 0x0805A30Bu : 0x0805A307u);
          if (select->unk2D & 1) TIME(0x0805A306, 0x0805A308, 0x0805A30Du);
          else TIME(0x0805A30A, 0x0805A30A, 0x0805A30Du);
          TIME(0x0805A30C, 0x0805A312, 0x0805A325u);
#endif
          if (select->unk2D & 1) target++;
          else target--;
        } else {
          select->unk2C = 1;
          select->unk2E = 0x10;
          TIME(0x0805A314, 0x0805A322, 0x080977E5u, IW, IW);
          m4aSongNumStart(SE_SHIFT);
        }
      }
#ifndef MATCHING
      else {
        TIME(0x0805A2D8, 0x0805A2F0, !((*pUnk2F >> (target & 3)) & 1) ? 0x0805A325u : 0x0805A2F3u, IW);
        if ((*pUnk2F >> (target & 3)) & 1) TIME(0x0805A2F2, 0x0805A2F6, 0x0805A325u, IW);
      }
#endif
    }
  }

  select->unk2D = select->unk2C;
  TIME(0x0805A324, 0x0805A32C, select->unk2C == 0 ? 0x0805A367u : 0x0805A32Fu, IW, IW, IW);
  if (select->unk2C != 0) {
    TIME(0x0805A32E, 0x0805A334, !(select->unk2C & 1) ? 0x0805A347u : 0x0805A337u);
    if (select->unk2C & 1) {
      TIME(0x0805A336, 0x0805A33E, select->unk2E == 0 ? 0x0805A367u : 0x0805A341u, IW);
      if (select->unk2E != 0) {
        select->unk28 += 0x10;
#ifndef MATCHING
        TIME(0x0805A340, 0x0805A344, 0x0805A355u, IW);
        TIME(0x0805A354, 0x0805A360, select->unk2E != 1 ? 0x0805A367u : 0x0805A363u, IW, IW, IW);
        if (select->unk2E == 1) TIME(0x0805A362, 0x0805A364, 0x0805A367u, IW);
#endif
        if (--select->unk2E == 0) select->unk2C = 0;
      }
    } else {
      TIME(0x0805A346, 0x0805A34E, select->unk2E == 0 ? 0x0805A367u : 0x0805A351u, IW);
      if (select->unk2E != 0) {
        select->unk28 -= 0x10;
#ifndef MATCHING
        TIME(0x0805A350, 0x0805A352, 0x0805A355u, IW);
        TIME(0x0805A354, 0x0805A360, select->unk2E != 1 ? 0x0805A367u : 0x0805A363u, IW, IW, IW);
        if (select->unk2E == 1) TIME(0x0805A362, 0x0805A364, 0x0805A367u, IW);
#endif
        if (--select->unk2E == 0) select->unk2C = 0;
      }
    }
  }

  select->unk28 = (u16)(select->unk28 & 0x3FFF);
  select->unk2B = (s8)(target & 0x3F);
  TIME(0x0805A366, 0x0805A37E, select->unk2A > select->unk2B ? 0x0805A38Du : 0x0805A381u, IW, IW, IW, IW);
  if (select->unk2A <= select->unk2B) {
    TIME(0x0805A380, 0x0805A384, 0x0805A3A1u, IW);
    select->unk2A = (u16)select->unk28 >> 8;
  } else {
    s32 high = ((s32)((u16)select->unk28) << 16) >> 24;
    select->unk2A = high;
#ifndef MATCHING
    TIME(0x0805A38C, 0x0805A39C, !(select->unk28 & 0xFF) ? 0x0805A3A3u : 0x0805A39Fu, IW, IW, IW);
    if (select->unk28 & 0xFF) TIME(0x0805A39E, 0x0805A39E, 0x0805A3A1u);
#endif
    if (select->unk28 & 0xFF) select->unk2A = (s8)(high + 1);
  }
#ifndef MATCHING
  if (select->unk2A <= select->unk2B || (select->unk28 & 0xFF)) TIME(0x0805A3A0, 0x0805A3A0, 0x0805A3A3u, IW);
#endif
  select->unk2A &= 0x3F;

#ifndef MATCHING
  TIME(0x0805A3A2, 0x0805A3AE, select->unk2A <= 0x24 ? 0x0805A425u : 0x0805A3B1u, IW, IW);
  if (select->unk2A > 0x24) TIME(0x0805A3B0, 0x0805A3B8, select->unk2B <= 0x24 ? 0x0805A425u : 0x0805A3BBu, IW);
  if (select->unk2A > 0x24 && select->unk2B > 0x24) TIME(0x0805A3BA, 0x0805A3D6, select->unk28 <= 0x2400 ? 0x0805A425u :
                                                         0x0805A3D9u, IW);
#endif
  if (select->unk2A > 0x24 && select->unk2B > 0x24 && select->unk28 > 0x2400) {
    while (select->unk2A > 0x24) {
      select->unk2A -= 4;
      TIME(0x0805A3D8, 0x0805A3E4, select->unk2A > 0x24 ? 0x0805A3D9u : 0x0805A3E7u, IW, IW);
    }
    TIME(0x0805A3E6, 0x0805A3EE, select->unk2B <= 0x24 ? 0x0805A3FFu : 0x0805A3F1u, IW);
    while (select->unk2B > 0x24) {
      select->unk2B -= 4;
      TIME(0x0805A3F0, 0x0805A3FC, select->unk2B > 0x24 ? 0x0805A3F1u : 0x0805A3FFu, IW, IW);
    }
    TIME(0x0805A3FE, 0x0805A40A, select->unk28 <= 0x2400 ? 0x0805A49Du : 0x0805A40Du, IW);
#ifndef MATCHING
    if (select->unk28 > 0x2400) TIME(0x0805A40C, 0x0805A40E, 0x0805A411u);
#endif
    while (select->unk28 > 0x2400) {
      select->unk28 -= 0x400;
      TIME(0x0805A410, 0x0805A41C, select->unk28 > 0x2400 ? 0x0805A411u : 0x0805A41Fu, IW);
#ifndef MATCHING
      if (select->unk28 <= 0x2400) TIME(0x0805A41E, 0x0805A41E, 0x0805A49Du);
#endif
    }
  } else if (select->unk2A < 0x1C && select->unk2B < 0x1C && select->unk28 < 0x1C00) {
    TIME(0x0805A424, 0x0805A43E, 0x0805A441u, IW);
    TIME(0x0805A440, 0x0805A448, 0x0805A44Bu, IW);
    TIME(0x0805A44A, 0x0805A452, 0x0805A455u, IW);
    while (select->unk2A < 0x1C) {
      select->unk2A += 4;
      TIME(0x0805A454, 0x0805A460, select->unk2A < 0x1C ? 0x0805A455u : 0x0805A463u, IW, IW);
    }
    TIME(0x0805A462, 0x0805A46A, select->unk2B >= 0x1C ? 0x0805A47Bu : 0x0805A46Du, IW);
    while (select->unk2B < 0x1C) {
      select->unk2B += 4;
      TIME(0x0805A46C, 0x0805A478, select->unk2B < 0x1C ? 0x0805A46Du : 0x0805A47Bu, IW, IW);
    }
    TIME(0x0805A47A, 0x0805A484, select->unk28 >= 0x1C00 ? 0x0805A49Du : 0x0805A487u, IW);
#ifndef MATCHING
    if (select->unk28 < 0x1C00) TIME(0x0805A486, 0x0805A48C, 0x0805A48Fu);
#endif
    while (select->unk28 < 0x1C00) {
      select->unk28 += 0x400;
      TIME(0x0805A48E, 0x0805A498, select->unk28 < 0x1C00 ? 0x0805A48Fu : 0x0805A49Bu);
#ifndef MATCHING
      if (select->unk28 >= 0x1C00) TIME(0x0805A49A, 0x0805A49A, 0x0805A49Du, IW);
#endif
    }
  }
#ifndef MATCHING
  else {
    TIME(0x0805A424, 0x0805A43E, select->unk2A >= 0x1C ? 0x0805A49Du : 0x0805A441u, IW);
    if (select->unk2A < 0x1C) TIME(0x0805A440, 0x0805A448, select->unk2B >= 0x1C ? 0x0805A49Du : 0x0805A44Bu, IW);
    if (select->unk2A < 0x1C && select->unk2B < 0x1C) TIME(0x0805A44A, 0x0805A452, 0x0805A49Du, IW);
  }
#endif

  name->unk1C = select->unk28 & 0x3FF;
  frame->unk1C = select->unk28 & 0x3FF;
  chars->unkC4 = select->unk28 & 0x3FF;
  chars->unkC6 = select->unk2C;
  back->unk32 = select->unk28 & 0x3FF;
  chars->unkC8 = *pUnk2F;
  banner->unk38 = ++select->unk24;
  TIME(0x0805A49C, 0x0805A4E2, !IS_MULTI_PLAYER ? 0x0805A4F9u : 0x0805A4E5u, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW,
       IW, IW, IW, IW, IW);
  if (IS_MULTI_PLAYER) {
    ((struct MultiSioSlot *)gMultiSioSend)->unk0 = 0x20;
    ((struct MultiSioSlot *)gMultiSioSend)->unk2 = (u8)((u32)(0x300 & name->unk1C) >> 8);
    TIME(0x0805A4E4, 0x0805A4F6, 0x0805A4F9u, IW, IW, IW);
  }
  TIME(0x0805A4F8, 0x0805A506, BACK);
}

/** sub_805A9A4, 0x0805A970: locks in the selected character, plays their victory pose, swaps the child tasks to their
 *  confirmed animations, removes the arrows and background sprite, loads the confirmed banner tiles, and switches to
 *  the exit countdown task. */
void sub_805A9A4(void) {
  struct Strc_80528AC gfx;
  struct CharSelect_3C *select = TASK_DATA(gCurTask);
  struct CharSelect_Chars *chars = TASK_DATA(select->taskC);
  struct CharSelect_44 *banner = TASK_DATA(select->task14);

  gSelectedCharacter = (s8)((u32)(0x300 & (u16)select->unk28) >> 8);
  chars->sprites[CIDX_MIDDLE].variant = (s8)(((u32)(0x300 & (u16)select->unk28) >> 7) + 1);
  select->task14->main = CODE(Task_805AE84);
  select->taskC->main = CODE(Task_805B8C0);
  select->task18->main = CODE(Task_805B880);
  select->task10->main = CODE(Task_805B930);
  TIME(0x0805A970, 0x0805A9CA, 0x08001621u, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  TaskDestroy(select->task1C);
  TIME(0x0805A9CC, 0x0805A9D0, 0x08001621u, IW);
  TaskDestroy(select->task20);
  select->unk24 = 0;
  banner->unk40 = 0xB4;
  gBldRegs.bldY = 0;
  banner->unk40 = 0xB4;

  gfx.uiGfxID = 0x2C;
  gfx.unk2B = 4;
  gfx.tiles = gUiGraphics[gfx.uiGfxID].tiles;
  gfx.tilesSize = 0x200;
  gfx.vramC = (u8 *)OBJ_VRAM0 + 0x920;
  gfx.paletteSize = 0x20;
  gfx.unk28 = 0;
  gfx.unk2A = 9;
  gfx.unk0.unk4 = gUiGraphics[gfx.uiGfxID].unk8;
  gfx.unk0.unk8 = gUiGraphics[gfx.uiGfxID].unkC;
  gfx.unk0.unk9 = gUiGraphics[gfx.uiGfxID].unk10;
  gfx.unk0.unkA = gUiGraphics[gfx.uiGfxID].unk14;
  gfx.unk0.unkB = gUiGraphics[gfx.uiGfxID].unk18;
  TIME(0x0805A9D2, 0x0805AA7C, 0x08052879u, IW, IW, IW, IW, IW, IW, IW, ROM, IW, IW, IW, ROM, IW, ROM, IW, IW, ROM, IW,
       IW, ROM, IW, IW, ROM, IW);
  sub_80528AC(&gfx);

  gCurTask->main = CODE(Task_805AAF8);
  TIME(0x0805AA7E, 0x0805AA90, BACK, IW, IW);
}

/** Task_805AAF8, 0x0805AAC4: counts through the confirmed pose and fade to white, then tears down the screen and
 *  launches the stage, course select, or multiplayer setup. */
void Task_805AAF8(void) {
  u8 fadeStart[4];
  struct CharSelect_3C *select;
  struct Task *nameTask;

  TIME(0x0805AAC4, 0x0805AAD0, 0x0809B2C5u);
  memcpy(fadeStart, gUnknown_08681478, sizeof(fadeStart));
  TIME_MEMCPY(IW, ROM, 4);
  select = TASK_DATA(gCurTask);
  nameTask = select->task18;

  if (++select->unk24 > 0x38U) {
    u8 unlockState = select->unk39;

    TIME(0x0805AAD2, 0x0805AAE8, 0x0805AAEBu, IW, IW, IW, IW, IW);
    TIME(0x0805AAEA, 0x0805AAF4, 0x08001621u, IW);
    TaskDestroy(nameTask);
    TIME(0x0805AAF6, 0x0805AAFA, 0x08001621u, IW);
    TaskDestroy(select->task10);
    TIME(0x0805AAFC, 0x0805AB00, 0x08001621u, IW);
    TaskDestroy(select->taskC);
    TIME(0x0805AB02, 0x0805AB06, 0x08001621u, IW);
    TaskDestroy(select->task14);
    TIME(0x0805AB08, 0x0805AB0C, 0x08001621u, IW);
    TaskDestroy(gCurTask);

    gDispCnt &= 0xFFF;
    gBldRegs.bldCnt = 0;
    gBldRegs.bldY = 0;

    TIME(0x0805AB0E, 0x0805AB28, IS_MULTI_PLAYER ? 0x0805AB2Bu : 0x0805AB4Du, IW, IW, IW, IW, IW);
    if (IS_MULTI_PLAYER) {
      TIME(0x0805AB2A, 0x0805AB2C, 0x0801C9A9u);
      sub_801C9D8();
      TIME(0x0805AB2E, 0x0805AB2E, 0x0805ABBFu);
    } else {
      TIME(0x0805AB4C, 0x0805AB4E, gGameMode == GAME_MODE_SINGLE_PLAYER ? 0x0805AB51u : 0x0805ABA1u);
      if (gGameMode == GAME_MODE_SINGLE_PLAYER) {
        TIME(0x0805AB50, 0x0805AB52, unlockState == 8 ? 0x0805AB55u : 0x0805AB61u);
        if (unlockState == 8) {
          TIME(0x0805AB54, 0x0805AB58, 0x080977E5u);
          m4aSongNumStart(SE_RING_COPY);
          gTailsEnabled = 1;
          TIME(0x0805AB5A, 0x0805AB5E, 0x0805AB61u, IW);
        }
        TIME(0x0805AB60, 0x0805AB64, gGameMode == GAME_MODE_SINGLE_PLAYER ? 0x0805AB67u : 0x0805ABA1u, IW);
        if ((gGameMode == GAME_MODE_SINGLE_PLAYER) && (gLoadedSaveGame.unlockedLevels[gSelectedCharacter] == 0)) {
          TIME(0x0805AB66, 0x0805AB7A, 0x0805AB7Du, IW, IW);
          gCurrentLevel = 0;
          gMultiplayerCurrentLevel = 0;
          TIME(0x0805AB7C, 0x0805AB86, 0x0803DBA1u, IW, IW);
          ApplyGameStageSettingsAndStart();
          TIME(0x0805AB88, 0x0805AB88, 0x0805ABBFu);
          TIME(0x0805ABBE, 0x0805ABC4, BACK);
          return;
        }
#ifndef MATCHING
        if (gGameMode == GAME_MODE_SINGLE_PLAYER) TIME(0x0805AB66, 0x0805AB7A, 0x0805ABA1u, IW, IW);
#endif
      }
      TIME(0x0805ABA0, 0x0805ABA4, 0x08061915u);
      CreateCourseSelect(0);
      TIME(0x0805ABA6, 0x0805ABA6, 0x0805ABBFu);
    }
  } else {
#ifndef MATCHING
    TIME(0x0805AAD2, 0x0805AAE8, 0x0805ABA9u, IW, IW, IW, IW, IW);
    TIME(0x0805ABA8, 0x0805ABB6, select->unk24 > fadeStart[gSelectedCharacter] ? 0x0805ABB9u : 0x0805ABBFu, IW, IW);
#endif
    if (select->unk24 > fadeStart[gSelectedCharacter]) {
      TIME(0x0805ABB8, 0x0805ABBC, 0x08054209u);
      sub_805423C(&select->strc0);
    }
  }
  TIME(0x0805ABBE, 0x0805ABC4, BACK);
}

/** Task_805AC00, 0x0805ABCC: fades out when B cancels the character select, destroying all child tasks halfway
 *  through and returning to the main menu or time attack menu. */
void Task_805AC00(void) {
  struct CharSelect_3C *select = TASK_DATA(gCurTask);

  select->unk24 += 1;
  select->strc0.unk8 = 0x180;
  select->strc0.unkA = 0x10;

  if (sub_805423C(&select->strc0)) {
    m4aSongNumStop(MUS_CHARACTER_SELECTION);
    gDispCnt &= 0xFFF;
    gBldRegs.bldCnt = 0;
    gBldRegs.bldY = 0;
    TaskDestroy(gCurTask);

    if (gGameMode == GAME_MODE_TIME_ATTACK) {
      CreateTimeAttackMenu();
    } else {
      CreateMainMenu(1U);
    }
    return;
  } else if (select->unk24 == 0x10) {
    TaskDestroy(select->task18);
    TaskDestroy(select->task10);
    TaskDestroy(select->taskC);
    TaskDestroy(select->task14);
    TaskDestroy(select->task1C);
    TaskDestroy(select->task20);

    gBgSprites_Unknown1[0] = 0;
    gBgSprites_Unknown2[0][0] = 0;
    gBgSprites_Unknown2[0][1] = 0;
    gBgSprites_Unknown2[0][2] = -1;
    gBgSprites_Unknown2[0][3] = 0x14;

    gBgSprites_Unknown1[1] = 0;
    gBgSprites_Unknown2[1][0] = 0;
    gBgSprites_Unknown2[1][1] = 0;
    gBgSprites_Unknown2[1][2] = -1;
    gBgSprites_Unknown2[1][3] = 0x14;

    gBgSprites_Unknown1[2] = 0;
    gBgSprites_Unknown2[2][0] = 0;
    gBgSprites_Unknown2[2][1] = 0;
    gBgSprites_Unknown2[2][2] = -1;
    gBgSprites_Unknown2[2][3] = 0x14;
  }
}

/** Task_805ACD8, 0x0805ACA4: animates the top banner bar sliding in and rising into place while scrolling its text. */
void Task_805ACD8(void) {
  char strip[25];
  struct CharSelect_44 *banner;
  s16 step;
  s16 phase;

  TIME(0x0805ACA4, 0x0805ACB0, 0x0809B2C5u);
  memcpy(strip, gUnknown_0868147C, sizeof(strip));
  TIME_MEMCPY(IW, ROM, 25);
  banner = TASK_DATA(gCurTask);

  step = banner->unk38;
#ifndef MATCHING
  TIME(0x0805ACB2, 0x0805ACC4, step <= 0x20 ? 0x0805ACE9u : 0x0805ACC7u, IW, IW, IW);
  if (step <= 0x20) TIME(0x0805ACE8, 0x0805ACEA, step <= 0xC ? 0x0805AD1Du : 0x0805ACEDu);
  if (step <= 0xC) TIME(0x0805AD1C, 0x0805AD1E, step <= 9 ? 0x0805AD2Bu : 0x0805AD21u);
#endif
  if (step > 0x20) {
    banner->overB.unkC = 6;
    banner->unk38 = 0;
    banner->unk3C = banner->unk3C - 0xB4;
    gCurTask->main = CODE(sub_805ADF0);
    TIME(0x0805ACC6, 0x0805ACD8, 0x0805AD45u, IW, IW, IW, IW, IW);
  } else if (step > 0xC) {
    phase = step - 0xD;
    TIME(0x0805ACEC, 0x0805ACFA, 0x080997E5u);
    TIME_DIV(phase, 10);
    TIME(0x0805ACFC, 0x0805AD16, 0x0805AD43u, (u32)(phase / 10 + 0x11), ROM, IW, IW);
    TIME(0x0805AD42, 0x0805AD42, 0x0805AD45u, IW);
    banner->overB.unkC = (u16)(0x38 - ((s32)((u16)gSineTable[phase * (Div(phase, 10) + 0x11)] << 16) >> 24));
    banner->unk3C = banner->unk3C - 0xB4;
  } else if (step > 9) {
    banner->overB.qUnkA = 0;
    TIME(0x0805AD20, 0x0805AD28, 0x0805AD43u, IW, IW);
    TIME(0x0805AD42, 0x0805AD42, 0x0805AD45u, IW);
    banner->unk3C = banner->unk3C - 0xB4;
  } else {
    TIME(0x0805AD2A, 0x0805AD30, 0x080997E5u);
    TIME_DIV(step << 8, 10);
    TIME(0x0805AD32, 0x0805AD40, 0x0805AD43u, IW, IW);
    TIME(0x0805AD42, 0x0805AD42, 0x0805AD45u, IW);
    banner->overB.qUnkA = 0x100 - Div(step << 8, 10);
    banner->unk3C = banner->unk3C - 0x640;
  }

  TIME(0x0805AD44, 0x0805AD4A, 0x08052F45u);
  sub_8052F78(gUnknown_08681498, &banner->overB);
  TIME(0x0805AD4C, 0x0805AD50, banner->unk3C <= 0 ? 0x0805AD6Du : 0x0805AD53u, IW);
  if (banner->unk3C > 0) {
    TIME(0x0805AD52, 0x0805AD58, 0x080997E5u);
    TIME_DIV(banner->unk3C >> 6, 32);
    TIME(0x0805AD5A, 0x0805AD60, 0x0805AD71u, IW);
    banner->overB2.unkE = (u16)(9 - Div(banner->unk3C >> 6, 32));
  } else {
    TIME(0x0805AD6C, 0x0805AD6E, 0x0805AD71u, IW);
    banner->overB2.unkE = 9;
  }
  TIME(0x0805AD70, 0x0805AD78, banner->unk3C <= 0x3C00 ? 0x0805AD7Fu : 0x0805AD7Bu, IW);
  if (banner->unk3C > 0x3C00) {
    TIME(0x0805AD7A, 0x0805AD7C, 0x0805AD7Fu, IW);
    banner->overB2.unkE = 0;
  }

  TIME(0x0805AD7E, 0x0805AD84, banner->unk3C >= -1984 ? 0x0805AD99u : 0x0805AD87u, IW);
  if (banner->unk3C < -1984) {
    TIME(0x0805AD86, 0x0805AD96, 0x0805AD99u, IW, IW, IW);
    banner->unk3C = banner->unk3C + 0x800;
    banner->unk30 = (banner->unk30 + 1) & 7;
  }
  banner->overB2.qUnkA = banner->unk3C >> 6;
  banner->overB2.unkC = banner->overB.unkC;
  TIME(0x0805AD98, 0x0805ADAC, 0x08052F45u, IW, IW, IW, IW, IW);
  sub_8052F78(&strip[banner->unk30], &banner->overB2);
  TIME(0x0805ADAE, 0x0805ADB4, BACK);
}

/** sub_805ADF0, 0x0805ADBC: continuously scrolls the top banner text at a steady speed during selection. */
void sub_805ADF0(void) {
  char strip[25];
  struct CharSelect_44 *banner;

  TIME(0x0805ADBC, 0x0805ADC8, 0x0809B2C5u);
  memcpy(strip, gUnknown_0868147C, sizeof(strip));
  TIME_MEMCPY(IW, ROM, 25);
  banner = TASK_DATA(gCurTask);
  banner->overB.qUnkA = 0;

  TIME(0x0805ADCA, 0x0805ADE0, 0x08052F45u, IW, IW, IW);
  sub_8052F78(gUnknown_08681498, &banner->overB);

  banner->unk34++;
  banner->overB2.unkC = 6;
  banner->unk3C -= 0xB4;

  TIME(0x0805ADE2, 0x0805ADF4, banner->unk3C <= 0 ? 0x0805AE15u : 0x0805ADF7u, IW, IW, IW, IW, IW);
  if (banner->unk3C > 0) {
    TIME(0x0805ADF6, 0x0805ADFC, 0x080997E5u);
    TIME_DIV(banner->unk3C >> 6, 32);
    TIME(0x0805ADFE, 0x0805AE04, 0x0805AE19u, IW);
    banner->overB2.unkE = (u16)(9 - Div(banner->unk3C >> 6, 32));
  } else {
    TIME(0x0805AE14, 0x0805AE16, 0x0805AE19u, IW);
    banner->overB2.unkE = 9;
  }

  TIME(0x0805AE18, 0x0805AE1E, banner->unk3C >= -1984 ? 0x0805AE33u : 0x0805AE21u, IW);
  if (banner->unk3C < -1984) {
    TIME(0x0805AE20, 0x0805AE30, 0x0805AE33u, IW, IW, IW);
    banner->unk3C = banner->unk3C + 0x800;
    banner->unk30 = (banner->unk30 + 1) & 7;
  }
  banner->overB2.qUnkA = banner->unk3C >> 6;
  TIME(0x0805AE32, 0x0805AE42, 0x08052F45u, IW, IW, IW);
  sub_8052F78(&strip[banner->unk30], &banner->overB2);
  TIME(0x0805AE44, 0x0805AE4A, BACK);
}

/** Task_805AE84, 0x0805AE50: decelerates the top banner text to a stop after a character is confirmed. */
void Task_805AE84(void) {
  u8 strip[25];
  struct CharSelect_44 *banner;
  s32 i;

  TIME(0x0805AE50, 0x0805AE5C, 0x0809B2C5u);
  memcpy(strip, gUnknown_086814A4, sizeof(strip));
  TIME_MEMCPY(IW, ROM, 25);
  banner = TASK_DATA(gCurTask);

  banner->unk34++;
  banner->overB.qUnkA = 0;
  TIME(0x0805AE5E, 0x0805AE7A, 0x080531E9u, IW, IW, IW, IW, IW);
  sub_805321C((const u8 *)gUnknown_08681498, &banner->overB);
  banner->overB2.unkC = 6;
  banner->unk3C -= banner->unk40;
  TIME(0x0805AE7C, 0x0805AE92, 0x0805AE95u, IW, IW, IW, IW);

  for (i = 0; i < 3; i++) {
    TIME(0x0805AE94, 0x0805AE9C, banner->unk40 != 0 ? 0x0805AE9Fu : 0x0805AEA3u, IW, IW);
#ifndef MATCHING
    if (banner->unk40 != 0) TIME(0x0805AE9E, 0x0805AEA0, 0x0805AEA3u, IW);
#endif
    if (banner->unk40 != 0) banner->unk40--;
    TIME(0x0805AEA2, 0x0805AEA6, i < 2 ? 0x0805AE95u : 0x0805AEA9u);
  }

  TIME(0x0805AEA8, 0x0805AEAE, banner->unk3C < -1984 ? 0x0805AEB1u : 0x0805AEC3u, IW);
  if (banner->unk3C < -1984) {
    banner->unk3C += 0x800;
    banner->unk30 = (banner->unk30 + 1) & 7;
    TIME(0x0805AEB0, 0x0805AEC0, 0x0805AEC3u, IW, IW, IW);
  }
  banner->overB2.qUnkA = banner->unk3C >> 6;
  TIME(0x0805AEC2, 0x0805AED2, 0x080531E9u, IW, IW, IW);
  sub_805321C(&strip[banner->unk30], &banner->overB2);
  TIME(0x0805AED4, 0x0805AEDA, BACK);
}

/** Task_805AF24, 0x0805AEF0: slides the character's name in from the right and drops it into its lower position. */
void Task_805AF24(void) {
  struct CharSelect_20 *name = TASK_DATA(gCurTask);
  s16 step = ++name->unk18;

#ifndef MATCHING
  TIME(0x0805AEF0, 0x0805AF0A, step <= 0x21 ? 0x0805AF25u : 0x0805AF0Du, IW, IW, IW, IW);
  if (step <= 0x21) TIME(0x0805AF24, 0x0805AF26, step <= 13 ? 0x0805AF51u : 0x0805AF29u);
  if (step <= 13) TIME(0x0805AF50, 0x0805AF52, step <= 0xA ? 0x0805AF61u : 0x0805AF55u);
#endif
  if (step > 0x21) {
    TIME(0x0805AF0C, 0x0805AF18, 0x0805AF7Bu, IW, IW, IW);
    name->overB.unkC = 0x84;
    name->unk18 = 0;
    gCurTask->main = CODE(sub_805AFC4);
  } else if (step > 13) {
    TIME(0x0805AF28, 0x0805AF30, 0x080997E5u, 103);
    TIME_DIV(step * 103, 110);
    TIME(0x0805AF32, 0x0805AF48, 0x0805AF7Bu, ROM, IW);
    name->overB.unkC = (gSineTable[(Div(step * 103, 110) - 10) * 17] >> 8) + 0x54;
  } else if (step > 0xA) {
    TIME(0x0805AF54, 0x0805AF5A, 0x0805AF7Bu, ROM, IW);
    name->overB.qUnkA = gUnknown_0868146C[0];
  } else {
    TIME(0x0805AF60, 0x0805AF66, 0x080997E5u);
    TIME_DIV(step << 8, 10);
    TIME(0x0805AF68, 0x0805AF78, 0x0805AF7Bu, IW, ROM, IW);
    name->overB.qUnkA = 0x100 - Div(step << 8, 10);
    name->overB.qUnkA += gUnknown_0868146C[0];
  }
  TIME(0x0805AF7A, 0x0805AF80, 0x08052F45u);
  sub_8052F78(gUnknown_086814C0, &name->overB);
  TIME(0x0805AF82, 0x0805AF86, BACK);
}

/** sub_805AFC4, 0x0805AF90: updates the character name strip while the wheel spins, shaking it horizontally and
 *  swapping its tiles halfway between characters. */
void sub_805AFC4(void) {
  struct Strc_80528AC gfx;
  u16 shake[16];
  struct CharSelect_20 *name;
  s16 frac;
  s16 dist;
  u32 charIdx;

  TIME(0x0805AF90, 0x0805AF9E, 0x0809B2C5u);
  memcpy(shake, gUnknown_086814CA, sizeof(shake));
  TIME_MEMCPY_BYTES(32);
  name = TASK_DATA(gCurTask);

  frac = name->unk1C % 256U;
  TIME(0x0805AFA0, 0x0805AFB4, frac != 0 ? 0x0805AFB9u : 0x0805AFB7u, IW, IW, IW, IW);
  if (frac != 0) {
#ifndef MATCHING
    TIME(0x0805AFB8, 0x0805AFC6, frac - 0x7F >= 0 ? 0x0805AFCDu : 0x0805AFC9u);
    if (frac - 0x7F < 0) TIME(0x0805AFC8, 0x0805AFCA, 0x0805AFCDu);
#endif
    u32 masked = 0x300;
    s16 dist0;
    masked &= name->unk1C;
    charIdx = masked >> 8;

    if (frac - 0x7F < 0) dist0 = (0x7F - frac) >> 1;
    else dist0 = (frac - 0x7F) >> 1;
    dist = dist0;

    TIME(0x0805AFCC, 0x0805AFD8, name->unk1E != 0 ? 0x0805B093u : 0x0805AFDBu, IW);
    if (name->unk1E == 0) {
#ifndef MATCHING
      TIME(0x0805AFDA, 0x0805AFEA, (s16)(0xFF & name->unk1C) <= 128 ? 0x0805AFEFu : 0x0805AFEDu, IW);
      if ((s16)(0xFF & name->unk1C) > 128) TIME(0x0805AFEC, 0x0805AFEC, 0x0805AFEFu);
#endif
      charIdx = (u32)(0x300 & name->unk1C) >> 8;
      if ((s16)(0xFF & name->unk1C) > 128) charIdx += 1;
      charIdx &= 3;

      TIME(0x0805AFEE, 0x0805AFF4, 0x08053641u);
      UiGfxStackInit();

      gfx.uiGfxID = 0x29;
      gfx.unk2B = 2;
      gfx.tiles = gUiGraphics[gfx.uiGfxID].tiles + (charIdx * 0xC00);
      gfx.tilesSize = 0xC00;
      gfx.vramC = (u8 *)OBJ_VRAM0 + 0x1120;
      gfx.unk2A = 9;
      gfx.unk0.unk4 = gUiGraphics[gfx.uiGfxID].unk8;
      gfx.unk0.unk8 = gUiGraphics[gfx.uiGfxID].unkC;
      gfx.unk0.unk9 = gUiGraphics[gfx.uiGfxID].unk10;
      gfx.unk0.unkA = gUiGraphics[gfx.uiGfxID].unk14;
      gfx.unk0.unkB = gUiGraphics[gfx.uiGfxID].unk18;
      TIME(0x0805AFF6, 0x0805B090, 0x08052879u, IW, IW, IW, ROM, IW, IW, ROM, IW, ROM, IW, IW, ROM, IW, IW, ROM, IW, IW,
           ROM, IW);
      sub_80528AC(&gfx);
    }
    TIME(0x0805B092, 0x0805B0A8, 0x0805B0CFu, IW, IW, IW, ROM);
    name->unk1E = dist;
    name->overB.qUnkA = gUnknown_0868146C[charIdx] + shake[(name->unk1C % 256U) >> 4];
  } else {
    const u16 *xTable = gUnknown_0868146C;
#ifndef MATCHING
    TIME(0x0805AFB6, 0x0805AFB6, 0x0805B0C1u);
    TIME(0x0805B0C0, 0x0805B0CC, 0x0805B0CFu, ROM);
#endif
    s32 masked = 0x300;
    masked &= name->unk1C;
    name->overB.qUnkA = xTable[masked >> 8];
  }
  TIME(0x0805B0CE, 0x0805B0D6, 0x08052F45u, IW);
  sub_8052F78(gUnknown_086814C0, &name->overB);
  TIME(0x0805B0D8, 0x0805B0DE, BACK);
}

/** Task_805B11C, 0x0805B0E8: slides the left and right arrows in from the screen edges, then bounces them periodically. */
void Task_805B11C(void) {
  u8 offsets[14];
  struct CharSelect_20 *arrows;
  s32 prev;
  s32 next;
  s16 step;
  s16 phase;

  memcpy(offsets, gUnknown_086814EA, sizeof(offsets));
  TIME(0x0805B0E8, 0x0805B0F4, 0x0809B2C5u);
  TIME_MEMCPY(IW, ROM, 14);
  arrows = TASK_DATA(gCurTask);
  prev = arrows->unk18;
  next = prev + 1;
  arrows->unk18 = next;
  step = (s16)next;

  TIME(0x0805B0F6, 0x0805B10E, step <= 0x26 ? 0x0805B16Du : 0x0805B111u, IW, IW, IW, IW);
  if (step > 0x26) {
    s32 idx;
    u8 *rightOffsets;

#ifndef MATCHING
    TIME(0x0805B110, 0x0805B112, step <= 0x62 ? 0x0805B11Bu : 0x0805B115u);
    if (step > 0x62) TIME(0x0805B114, 0x0805B118, 0x0805B11Bu, IW);
#endif
    if (step > 0x62) arrows->unk18 = prev - 0x3B;
    TIME(0x0805B11A, 0x0805B120, 0x080997E9u);
    TIME_MOD(step, 0x3C);
    phase = (s16)Mod(step, 0x3C);
    TIME(0x0805B122, 0x0805B12E, 0x080997E5u);
    TIME_DIV(phase, 10);
    arrows->overB.qUnkA = offsets[Div(phase, 10)];
    TIME(0x0805B130, 0x0805B13C, 0x08052F45u, IW, IW);
    sub_8052F78(gUnknown_086814F8, &arrows->overB);
    TIME(0x0805B13E, 0x0805B144, 0x080997E5u);
    TIME_DIV(phase, 10);
    idx = Div(phase, 10);
    rightOffsets = &offsets[7];
    arrows->overB.qUnkA = rightOffsets[idx];
    TIME(0x0805B146, 0x0805B156, 0x08052F45u, IW, IW);
    sub_8052F78(gUnknown_086814FC, &arrows->overB);
    TIME(0x0805B158, 0x0805B158, 0x0805B19Du);
    TIME(0x0805B19C, 0x0805B1A2, BACK);
    return;
  }

  TIME(0x0805B16C, 0x0805B16E, (u32)next <= 30 ? 0x0805B19Du : 0x0805B171u);
  if ((u32)next > 30) {
    arrows->overB.qUnkA = (s16)(((prev - 0x1D) * 6) - 0x24);
    TIME(0x0805B170, 0x0805B182, 0x08052F45u, IW);
    sub_8052F78(gUnknown_086814F8, &arrows->overB);
    arrows->overB.qUnkA = (s16)(0xF0 - ((arrows->unk18 - 0x1E) * 6));
    TIME(0x0805B184, 0x0805B19A, 0x08052F45u, IW, IW);
    sub_8052F78(gUnknown_086814FC, &arrows->overB);
  }
  TIME(0x0805B19C, 0x0805B1A2, BACK);
}

/** Task_805B1E0, 0x0805B1AC: slides the three character portraits into place, opens the right darkening window, and
 *  hands off to the steady wheel-drawing task. */
void Task_805B1E0(void) {
  struct CharSelect_Chars *chars = TASK_DATA(gCurTask);
  u32 selected = (u32)(0x300 & (u16)chars->unkC4) >> 8;
  u32 prevCount = chars->unkC0;
  u32 nextCount = prevCount + 1;
  u32 mask;

  chars->unkC0 = nextCount;
  TIME(0x0805B1AC, 0x0805B1DE, nextCount <= 0x11U ? 0x0805B269u : 0x0805B1E1u, IW, IW, IW, IW, IW);
  if (nextCount > 0x11U) {
    s32 step = prevCount - 0x10;
#ifndef MATCHING
    TIME(0x0805B1E0, 0x0805B1EA, 0x080997E5u);
    TIME_DIV(step << 7, 11);
    TIME(0x0805B1EC, 0x0805B202, 0x080997E5u, IW);
    TIME_DIV(step << 5, 11);
    TIME(0x0805B204, 0x0805B218, 0x080997E5u, IW);
    TIME_DIV(step << 5, 11);
    TIME(0x0805B21A, 0x0805B228, step > 4 ? 0x0805B255u : 0x0805B22Bu, IW, IW);
    if (step <= 4) TIME(0x0805B22A, 0x0805B230, 0x0805B269u, IW);
    else TIME(0x0805B254, 0x0805B266, 0x0805B269u, IW);
#endif
    chars->sprites[CIDX_MIDDLE].x = 256 - Div(step << 7, 11);
    chars->sprites[CIDX_RIGHT].x = 284 - Div(step << 5, 11);
    chars->sprites[CIDX_LEFT].x = Div(step << 5, 11) - 32;
    chars->sprites[CIDX_MIDDLE].y = 110;
    if (step <= 4) {
      gWinRegs[WINREG_WIN1H] = WIN_RANGE(DISPLAY_WIDTH, DISPLAY_WIDTH);
    } else {
      gWinRegs[WINREG_WIN1H] = (((DISPLAY_WIDTH - ((prevCount - 0x15) * 5)) << 8) + DISPLAY_WIDTH);
    }
  }

  TIME(0x0805B268, 0x0805B270, chars->unkC0 <= 28 ? 0x0805B285u : 0x0805B273u, IW);
  if (chars->unkC0 > 28) {
    TIME(0x0805B272, 0x0805B282, 0x0805B285u, IW, IW, IW, IW);
    chars->unkC0 = 0;
    gWinRegs[WINREG_WIN1H] = WIN_RANGE(DISPLAY_WIDTH - 40, DISPLAY_WIDTH);
    gCurTask->main = CODE(sub_805B324);
  }

  mask = 3;
  chars->sprites[CIDX_MIDDLE].variant = selected * 2;
  chars->sprites[CIDX_RIGHT].variant = ((selected + 1) & mask) * 2;
  chars->sprites[CIDX_LEFT].variant = ((selected + 3) & mask) * 2;
  TIME(0x0805B284, 0x0805B2AE, 0x080034CDu, IW, IW, IW);
  UpdateSpriteAnimation(&chars->sprites[CIDX_LEFT]);
  TIME(0x0805B2B0, 0x0805B2B4, 0x08004159u);
  DisplaySprite(&chars->sprites[CIDX_LEFT]);
  TIME(0x0805B2B6, 0x0805B2BE, 0x080034CDu);
  UpdateSpriteAnimation(&chars->sprites[CIDX_MIDDLE]);
  TIME(0x0805B2C0, 0x0805B2C4, 0x08004159u);
  DisplaySprite(&chars->sprites[CIDX_MIDDLE]);
  TIME(0x0805B2C6, 0x0805B2CC, 0x080034CDu);
  UpdateSpriteAnimation(&chars->sprites[CIDX_RIGHT]);
  TIME(0x0805B2CE, 0x0805B2D2, 0x08004159u);
  DisplaySprite(&chars->sprites[CIDX_RIGHT]);
  TIME(0x0805B2D4, 0x0805B2DE, BACK);
}

/** sub_805B324, 0x0805B2F0: positions and draws the three character portraits (and multiplayer block overlays) as the
 *  wheel rests or turns left and right. */
void sub_805B324(void) {
  u8 variants[2][3];
  struct CharSelect_Chars *chars;
  s16 step;
  u32 selected;
  s32 dirIdx;
  s32 dir;
  s32 blockOff;

  TIME(0x0805B2F0, 0x0805B304, 0x0809B2C5u);
  memcpy(variants, gUnknown_086814FE, sizeof(variants));
  TIME_MEMCPY(IW, ROM, 6);
  chars = TASK_DATA(gCurTask);
  step = ((u8)chars->unkC4 % 256U) >> 4;
  selected = (u32)(0x300 & (u16)chars->unkC4) >> 8;

  TIME(0x0805B306, 0x0805B32E, chars->unkC6 != 0 ? 0x0805B365u : 0x0805B331u, IW, IW, IW, IW, IW);
  if (chars->unkC6 == 0) {
    TIME(0x0805B330, 0x0805B346, 0x0805B401u, IW, IW, IW);
    chars->sprites[CIDX_LEFT].x = -8;
    chars->sprites[CIDX_MIDDLE].x = 120;
    chars->sprites[CIDX_RIGHT].x = 248;
    dir = 0;
  } else {
    TIME(0x0805B364, 0x0805B36A, !(chars->unkC6 & 1) ? 0x0805B373u : 0x0805B36Du);
    if (chars->unkC6 & 1) {
      TIME(0x0805B36C, 0x0805B370, 0x0805B383u);
      dirIdx = 1;
      dir = -1;
    } else {
      dirIdx = 0;
      dir = 1;
      step = 0x10 - step;
      TIME(0x0805B372, 0x0805B380, 0x0805B383u);
    }
#ifndef MATCHING
    TIME(0x0805B382, 0x0805B38A, step != 4 ? 0x0805B3E3u : 0x0805B38Du);
    if (step == 4) TIME(0x0805B38C, 0x0805B3E0, 0x0805B3E3u, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
    TIME(0x0805B3E2, 0x0805B3E4, step > 8 ? 0x0805B401u : 0x0805B3E7u);
    if (step <= 8) TIME(0x0805B3E6, 0x0805B3FE, 0x0805B401u, IW, IW, IW, IW, IW, IW);
#endif

    if (step == 4) {
      s32 jump = dir * 128;
      chars->sprites[CIDX_MIDDLE].variant = ((variants[dirIdx][0] + selected) & 3) * 2;
      chars->sprites[CIDX_RIGHT].variant = ((variants[dirIdx][1] + selected) & 3) * 2;
      chars->sprites[CIDX_LEFT].variant = ((variants[dirIdx][2] + selected) & 3) * 2;
      chars->sprites[CIDX_LEFT].x -= jump;
      chars->sprites[CIDX_MIDDLE].x -= jump;
      chars->sprites[CIDX_RIGHT].x -= jump;
    }
    if (step <= 8) {
      s32 delta = dir * 16;
      chars->sprites[CIDX_LEFT].x += delta;
      chars->sprites[CIDX_MIDDLE].x += delta;
      chars->sprites[CIDX_RIGHT].x += delta;
    }
  }

  TIME(0x0805B400, 0x0805B404, dir != 1 ? 0x0805B415u : 0x0805B407u);
  if (dir == 1) {
#ifndef MATCHING
    TIME(0x0805B406, 0x0805B40E, step > 3 ? 0x0805B429u : 0x0805B411u);
    if (step <= 3) TIME(0x0805B410, 0x0805B412, 0x0805B429u);
#endif
    if (step <= 3) blockOff = 1;
    else blockOff = 0;
  } else if (dir == -1 && step > 3) {
    TIME(0x0805B414, 0x0805B41A, 0x0805B41Du);
    TIME(0x0805B41C, 0x0805B424, 0x0805B429u);
    blockOff = 1;
  } else {
#ifndef MATCHING
    TIME(0x0805B414, 0x0805B41A, dir != -1 ? 0x0805B427u : 0x0805B41Du);
    if (dir == -1) TIME(0x0805B41C, 0x0805B424, 0x0805B427u);
    TIME(0x0805B426, 0x0805B426, 0x0805B429u);
#endif
    blockOff = 0;
  }

  TIME(0x0805B428, 0x0805B444, !((chars->unkC8 >> (((blockOff - 1) + selected) & 3)) & 1) ? 0x0805B45Du : 0x0805B447u,
       IW);
  if ((chars->unkC8 >> (((blockOff - 1) + selected) & 3)) & 1) {
    chars->sprites[CIDX_BLOCK].x = chars->sprites[CIDX_LEFT].x;
    chars->sprites[CIDX_BLOCK].y = chars->sprites[CIDX_LEFT].y;
    TIME(0x0805B446, 0x0805B45A, 0x08004159u, IW, IW, IW, IW);
    DisplaySprite(&chars->sprites[CIDX_BLOCK]);
  }
  TIME(0x0805B45C, 0x0805B460, 0x080034CDu);
  UpdateSpriteAnimation(&chars->sprites[CIDX_LEFT]);
  TIME(0x0805B462, 0x0805B466, 0x08004159u);
  DisplaySprite(&chars->sprites[CIDX_LEFT]);

  TIME(0x0805B468, 0x0805B47A, !((chars->unkC8 >> (((blockOff + 0) + selected) & 3)) & 1) ? 0x0805B499u : 0x0805B47Du,
       IW);
  if ((chars->unkC8 >> ((selected + blockOff) & 3)) & 1) {
    chars->sprites[CIDX_BLOCK].x = chars->sprites[CIDX_MIDDLE].x;
    chars->sprites[CIDX_BLOCK].y = chars->sprites[CIDX_MIDDLE].y;
    TIME(0x0805B47C, 0x0805B496, 0x08004159u, IW, IW, IW, IW);
    DisplaySprite(&chars->sprites[CIDX_BLOCK]);
  }
  TIME(0x0805B498, 0x0805B4A0, 0x080034CDu);
  UpdateSpriteAnimation(&chars->sprites[CIDX_MIDDLE]);
  TIME(0x0805B4A2, 0x0805B4A6, 0x08004159u);
  DisplaySprite(&chars->sprites[CIDX_MIDDLE]);

  TIME(0x0805B4A8, 0x0805B4BA, !((chars->unkC8 >> (((blockOff + 1) + selected) & 3)) & 1) ? 0x0805B4D9u : 0x0805B4BDu,
       IW);
  if ((chars->unkC8 >> ((blockOff + 1 + selected) & 3)) & 1) {
    chars->sprites[CIDX_BLOCK].x = chars->sprites[CIDX_RIGHT].x;
    chars->sprites[CIDX_BLOCK].y = chars->sprites[CIDX_RIGHT].y;
    TIME(0x0805B4BC, 0x0805B4D6, 0x08004159u, IW, IW, IW, IW);
    DisplaySprite(&chars->sprites[CIDX_BLOCK]);
  }
  TIME(0x0805B4D8, 0x0805B4E0, 0x080034CDu);
  UpdateSpriteAnimation(&chars->sprites[CIDX_RIGHT]);
  TIME(0x0805B4E2, 0x0805B4E6, 0x08004159u);
  DisplaySprite(&chars->sprites[CIDX_RIGHT]);
  TIME(0x0805B4E8, 0x0805B4F6, BACK);
}

/** Task_805B52C, 0x0805B4F8: slides the two-row colour bar in, loads the starting character's bar palette on frame 1,
 *  and hands off to the steady colour bar task. */
void Task_805B52C(void) {
  u8 rows[2][8];
  struct CharSelect_20 *bar;
  struct Strc_80528AC gfx;
  s16 step;

  TIME(0x0805B4F8, 0x0805B504, 0x0809B2C5u);
  memcpy(rows, gUnknown_08681504, sizeof(rows));
  TIME_MEMCPY(IW, ROM, 16);
  bar = TASK_DATA(gCurTask);
  step = ++bar->unk18;

#ifndef MATCHING
  TIME(0x0805B506, 0x0805B51E, step <= 0x21 ? 0x0805B53Du : 0x0805B521u, IW, IW, IW, IW);
  if (step <= 0x21) TIME(0x0805B53C, 0x0805B53E, step <= 0xD ? 0x0805B569u : 0x0805B541u);
  if (step <= 0xD) TIME(0x0805B568, 0x0805B56A, step <= 0xA ? 0x0805B573u : 0x0805B56Du);
#endif
  if (step > 0x21) {
    TIME(0x0805B520, 0x0805B52C, 0x0805B633u, IW, IW, IW);
    bar->unk18 = 0;
    bar->overB.unkC = 0x70;
    gCurTask->main = CODE(sub_805B694);
  } else if (step > 0xD) {
    TIME(0x0805B540, 0x0805B548, 0x080997E5u, 0x67);
    TIME_DIV(step * 0x67, 0x6E);
    TIME(0x0805B54A, 0x0805B560, 0x0805B633u, ROM, IW);
    bar->overB.unkC = (gSineTable[(Div(step * 0x67, 0x6E) - 0xA) * 0x11] >> 8) + 0x40;
  } else if (step > 0xA) {
    TIME(0x0805B56C, 0x0805B570, 0x0805B633u, IW);
    bar->overB.qUnkA = 0;
  } else {
    TIME(0x0805B572, 0x0805B578, 0x080997E5u);
    TIME_DIV(step << 8, 0xA);
    bar->overB.qUnkA = (u16)(0x100 - Div(step << 8, 0xA));
    TIME(0x0805B57A, 0x0805B586, step != 1 ? 0x0805B633u : 0x0805B589u, IW);
    if (step == 1) {
      u16 charIdx = bar->unk1C & 0x300;
      charIdx >>= 8;
      gfx.uiGfxID = 0x27;
      gfx.unk2B = 0;
      gfx.palette = gUiGraphics[gfx.uiGfxID].palette + (charIdx * 3);
      gfx.vramC = (u8 *)OBJ_VRAM0 + 0x20;
      gfx.paletteSize = 8;
      gfx.unk28 = 0xF;
      gfx.unk2A = 0xC;
      gfx.unk0.unk4 = gUiGraphics[gfx.uiGfxID].unk8;
      gfx.unk0.unk8 = gUiGraphics[gfx.uiGfxID].unkC;
      gfx.unk0.unk9 = gUiGraphics[gfx.uiGfxID].unk10;
      gfx.unk0.unkA = gUiGraphics[gfx.uiGfxID].unk14;
      gfx.unk0.unkB = gUiGraphics[gfx.uiGfxID].unk18;
      TIME(0x0805B588, 0x0805B630, 0x08052879u, IW, IW, IW, IW, ROM, IW, IW, IW, IW, IW, IW, ROM, IW, IW, ROM, IW, IW,
           ROM, IW, IW, ROM, IW, IW, ROM, IW);
      sub_80528AC(&gfx);
    }
  }

  TIME(0x0805B632, 0x0805B638, 0x08052F45u);
  sub_8052F78((const char *)rows[0], &bar->overB);
  bar->overB.unkC += 0x20;
  TIME(0x0805B63A, 0x0805B646, 0x08052F45u, IW, IW);
  sub_8052F78((const char *)rows[1], &bar->overB);
  bar->overB.unkC -= 0x20;
  TIME(0x0805B648, 0x0805B654, BACK, IW, IW);
}

/** sub_805B694, 0x0805B660: dips the two-row colour bar during wheel rotation and updates its palette at the midpoint. */
void sub_805B694(void) {
  struct Strc_80528AC gfx;
  u8 rows[2][8];
  struct CharSelect_20 *bar;
  u8 frac;

  TIME(0x0805B660, 0x0805B66E, 0x0809B2C5u);
  memcpy(rows, gUnknown_08681504, sizeof(rows));
  TIME_MEMCPY(IW, ROM, 16);
  bar = TASK_DATA(gCurTask);
  bar->overB.qUnkA = 0;
  frac = bar->unk1C;

#ifndef MATCHING
  TIME(0x0805B670, 0x0805B686, frac == 0 ? 0x0805B77Du : 0x0805B689u, IW, IW, IW, IW);
  if (frac == 0) TIME(0x0805B77C, 0x0805B77E, 0x0805B781u, IW);
#endif
  if (frac != 0) {
    s16 dist0;
    s32 dist;
#ifdef MATCHING
    register s32 baseY asm("r0");
    register s32 signedDist asm("r1");
#else
    s32 baseY;
    s32 signedDist;
#endif

#ifndef MATCHING
    TIME(0x0805B688, 0x0805B68E, frac - 0x7F >= 0 ? 0x0805B695u : 0x0805B691u);
    if (frac - 0x7F < 0) TIME(0x0805B690, 0x0805B692, 0x0805B695u);
#endif
    if (frac - 0x7F < 0) dist0 = (0x7F - frac) >> 1;
    else dist0 = (frac - 0x7F) >> 1;
    dist = (u16)dist0;
    baseY = 168;
    signedDist = (s32)((u32)dist << 16) >> 16;
    bar->overB.unkC = baseY - signedDist;

    TIME(0x0805B694, 0x0805B6AA, bar->unk1E != 0 ? 0x0805B767u : 0x0805B6ADu, IW, IW);
    if (bar->unk1E == 0) {
      u32 charIdx = (u32)(0x300 & bar->unk1C) >> 8;
#ifndef MATCHING
      TIME(0x0805B6AC, 0x0805B6BC, (s16)(0xFF & bar->unk1C) <= 0x80 ? 0x0805B6C1u : 0x0805B6BFu, IW);
      if ((s16)(0xFF & bar->unk1C) > 0x80) TIME(0x0805B6BE, 0x0805B6BE, 0x0805B6C1u);
#endif
      if ((s16)(0xFF & bar->unk1C) > 0x80) charIdx += 1;
      charIdx &= 3;

      gfx.uiGfxID = 0x27;
      gfx.unk2B = 0;
      gfx.palette = gUiGraphics[gfx.uiGfxID].palette + (charIdx * 3);
      gfx.vramC = (u8 *)OBJ_VRAM0 + 0x20;
      gfx.paletteSize = 8;
      gfx.unk28 = 0xF;
      gfx.unk2A = 0xC;
      gfx.unk0.unk4 = gUiGraphics[gfx.uiGfxID].unk8;
      gfx.unk0.unk8 = gUiGraphics[gfx.uiGfxID].unkC;
      gfx.unk0.unk9 = gUiGraphics[gfx.uiGfxID].unk10;
      gfx.unk0.unkA = gUiGraphics[gfx.uiGfxID].unk14;
      gfx.unk0.unkB = gUiGraphics[gfx.uiGfxID].unk18;
      TIME(0x0805B6C0, 0x0805B764, 0x08052879u, IW, IW, IW, ROM, IW, IW, IW, ROM, IW, ROM, IW, IW, ROM, IW, IW, ROM, IW,
           IW, ROM, IW);
      sub_80528AC(&gfx);
    }
    TIME(0x0805B766, 0x0805B768, 0x0805B781u, IW);
    bar->unk1E = (u16)dist;
  } else {
    bar->overB.unkC = 0x70;
  }

#ifndef MATCHING
  TIME(0x0805B780, 0x0805B786, bar->overB.unkC >= 0x70 ? 0x0805B78Du : 0x0805B789u, IW);
  if (bar->overB.unkC < 0x70) TIME(0x0805B788, 0x0805B78A, 0x0805B78Du, IW);
#endif
  if (bar->overB.unkC < 0x70) bar->overB.unkC = 0x70;

  TIME(0x0805B78C, 0x0805B792, 0x08052F45u);
  sub_8052F78((const char *)rows[0], &bar->overB);
  bar->overB.unkC += 0x20;
  TIME(0x0805B794, 0x0805B7A0, 0x08052F45u, IW, IW);
  sub_8052F78((const char *)rows[1], &bar->overB);
  bar->overB.unkC -= 0x20;
  TIME(0x0805B7A2, 0x0805B7AE, BACK, IW, IW);
}

/** CheckCPUPartnerUnlock, 0x0805B7B0: advances or resets the secret button sequence that enables CPU Tails alongside Sonic. */
void CheckCPUPartnerUnlock(void) {
  struct CharSelect_3C *select = TASK_DATA(gCurTask);
  s32 charIdx = (0x300 & select->unk28) >> 8;

  TIME(0x0805B7B0, 0x0805B7D0, gPressedKeys == 0 ? 0x0805B81Du : 0x0805B7D3u, IW, IW, IW, IW);
  if (gPressedKeys != 0) {
#ifndef MATCHING
    TIME(0x0805B7D2, 0x0805B7D8, !(DPAD_UP & gPressedKeys) ? 0x0805B7F5u : 0x0805B7DBu);
    if (DPAD_UP & gPressedKeys) TIME(0x0805B7DA, 0x0805B7DC, charIdx != 0 ? 0x0805B7F5u : 0x0805B7DFu);
#endif
    if ((DPAD_UP & gPressedKeys) && (charIdx == 0)) {
      select->unk39 = 0;
      TIME(0x0805B7DE, 0x0805B7E4, 0x0805B81Du, IW);
      TIME(0x0805B81C, 0x0805B820, BACK);
      return;
    } else if (select->unk39 != 0xFF) {
#ifndef MATCHING
      TIME(0x0805B7F4, 0x0805B7FA, 0x0805B7FDu, IW);
      TIME(0x0805B7FC, 0x0805B80C, !(gPressedKeys & gUnknown_08681514[select->unk39]) ? 0x0805B819u : 0x0805B80Fu, IW,
           ROM);
      if (gPressedKeys & gUnknown_08681514[select->unk39]) TIME(0x0805B80E, 0x0805B810, 0x0805B81Bu);
      else TIME(0x0805B818, 0x0805B818, 0x0805B81Bu);
      TIME(0x0805B81A, 0x0805B81A, 0x0805B81Du, IW);
#endif
      if (gPressedKeys & gUnknown_08681514[select->unk39]) select->unk39++;
      else select->unk39 = 0xFF;
    }
#ifndef MATCHING
    else TIME(0x0805B7F4, 0x0805B7FA, 0x0805B81Du, IW);
#endif
  }
  TIME(0x0805B81C, 0x0805B820, BACK);
}

/** sub_805B858, 0x0805B824: begins fading out of the character select after B is pressed. */
void sub_805B858(void) {
  struct CharSelect_3C *select = TASK_DATA(gCurTask);

  select->unk24 = 0;
  gBldRegs.bldY = 0;
  gCurTask->main = CODE(Task_805AC00);
}

/** Task_805B880, 0x0805B84C: draws the confirmed character's name as opaque sprites. */
void Task_805B880(void) {
  struct CharSelect_20 *name = TASK_DATA(gCurTask);

  name->unk18++;
  TIME(0x0805B84C, 0x0805B866, 0x080531E9u, IW, IW, IW, IW);
  sub_805321C((const u8 *)gUnknown_086814C0, &name->overB);
  name->overB.qUnkA = gUnknown_0868146C[(name->unk1C & 0x300) >> 8];
  TIME(0x0805B868, 0x0805B87E, BACK, IW, ROM, IW);
}

/** Task_805B8C0, 0x0805B88C: slides the unselected side portraits off screen while playing the chosen character's pose. */
void Task_805B8C0(void) {
  struct CharSelect_Chars *chars = TASK_DATA(gCurTask);

  TIME(0x0805B88C, 0x0805B8A2, chars->unkC0 < 5 ? 0x0805B8A5u : 0x0805B8B5u, IW, IW, IW);
  if (chars->unkC0 < 5) {
    chars->sprites[CIDX_LEFT].x -= 0x14;
    chars->sprites[CIDX_RIGHT].x += 0x14;
    TIME(0x0805B8A4, 0x0805B8B2, 0x0805B8B5u, IW, IW, IW, IW);
  }
  chars->unkC0++;

  TIME(0x0805B8B4, 0x0805B8BE, 0x080034CDu, IW, IW);
  UpdateSpriteAnimation(&chars->sprites[CIDX_LEFT]);
  TIME(0x0805B8C0, 0x0805B8C4, 0x08004159u);
  DisplaySprite(&chars->sprites[CIDX_LEFT]);
  TIME(0x0805B8C6, 0x0805B8CE, 0x080034CDu);
  UpdateSpriteAnimation(&chars->sprites[CIDX_MIDDLE]);
  TIME(0x0805B8D0, 0x0805B8D4, 0x08004159u);
  DisplaySprite(&chars->sprites[CIDX_MIDDLE]);
  TIME(0x0805B8D6, 0x0805B8DE, 0x080034CDu);
  UpdateSpriteAnimation(&chars->sprites[CIDX_RIGHT]);
  TIME(0x0805B8E0, 0x0805B8E4, 0x08004159u);
  DisplaySprite(&chars->sprites[CIDX_RIGHT]);
  TIME(0x0805B8E6, 0x0805B8EA, BACK);
}

/** Task_805B930, 0x0805B8FC: draws the confirmed two-row colour bar as opaque sprites. */
void Task_805B930(void) {
  u8 rows[2][8];
  struct CharSelect_20 *bar;

  TIME(0x0805B8FC, 0x0805B908, 0x0809B2C5u);
  memcpy(rows, gUnknown_08681504, sizeof(rows));
  TIME_MEMCPY(IW, ROM, 16);
  bar = TASK_DATA(gCurTask);

  bar->unk18++;
  bar->overB.qUnkA = 0;

  TIME(0x0805B90A, 0x0805B926, 0x080531E9u, IW, IW, IW, IW, IW);
  sub_805321C(rows[0], &bar->overB);
  bar->overB.unkC += 0x20;
  TIME(0x0805B928, 0x0805B934, 0x080531E9u, IW, IW);
  sub_805321C(rows[1], &bar->overB);
  bar->overB.unkC -= 0x20;
  TIME(0x0805B936, 0x0805B942, BACK, IW, IW);
}

/** Task_nullsub_805B980, 0x0805B94C: placeholder task while the screen fades in. */
void Task_nullsub_805B980(void) {}

/** Task_805B984, 0x0805B950: updates and draws the background animation sprite according to wheel rotation. */
void Task_805B984(void) {
  u8 variants[4];
  struct CharSelect_34 *back;
  struct Sprite *s;
  u32 index;

  TIME(0x0805B950, 0x0805B95C, 0x0809B2C5u);
  memcpy(variants, gUnknown_08681474, sizeof(variants));
  TIME_MEMCPY(IW, ROM, 4);
  back = TASK_DATA(gCurTask);
  s = &back->s;

  index = (back->unk32 & 0xFF) >> 6;
  s->prevVariant = -1;
  s->graphics.anim = ANIM_CHAR_SELECT_BACKGROUND;
  s->variant = variants[index];
  TIME(0x0805B95E, 0x0805B98E, 0x08002659u, IW, IW, IW, IW, IW, IW, IW);
  UpdateSpriteAnimation_BG(s);
  TIME(0x0805B990, 0x0805B994, 0x08002889u);
  DisplaySprite_BG(s);
  TIME(0x0805B996, 0x0805B99C, BACK);
}
