// The Tiny Chao Garden's own program: the cartridge holds it packed, and the game unpacks it to the console's work
// memory at 0x02000000 and starts it there, as it sends it to a second console. It shares nothing with the rest of
// Sonic Advance but the console: it has its own main loop, sound engine and save.
#ifndef GARDEN_H
#define GARDEN_H
#include "core.h"
#include "time.h"

#include "garden_calls.h"


void CpuFastSet(const void *src, void *dest, u32 control);
s32 Div(s32 number, s32 by);
s32 Mod(s32 number, s32 by);
void LZ77UnCompVram(const void *src, void *dest);
void LZ77UnCompWram(const void *src, void *dest);
void ObjAffineSet(const void *src, void *dest, s32 count, s32 apart);
u16 Sqrt(u32 number);
u16 ArcTan2(s16 x, s16 y);
void VBlankIntrWait(void);
void SoftResetRom(u32 flags);
void GardenSoundVSync(void);
void GardenSoundOpen(void);
void GardenSoundMain(void);
void GardenSongStart(u16 song);
void GardenSongStop(u16 song);
void GardenSongContinue(u16 song);
void GardenSongFadeOut(void *player, u16 speed);
void GardenSongsStop(void);
void GardenSongsContinue(void);
void GardenSoundVSyncOff(void);
void GardenSoundVSyncOn(void);
u16 GardenIdentifyFlash(void);
u16 GardenSetFlashTimer(u8 timer, IntrFunc *place);
void GardenReadFlash(u16 sector, u32 offset, void *dest, u32 size);
u32 GardenProgramFlash(u16 sector, const void *src, u32 size);

/** Copies or fills `size` bytes, eight words at a time. */
#define GARDEN_FAST_COPY(src, dest, size) CpuFastSet(src, dest, (size) / 4 & 0x1FFFFF)
#define GARDEN_FAST_FILL(value, dest, size)                             \
  {                                                                     \
    vu32 tmp = (vu32)(value);                                           \
    CpuFastSet((void *)&tmp, dest, CPU_SET_SRC_FIXED | ((size) / 4 & 0x1FFFFF)); \
  }
#define GARDEN_COPY16(src, dest, size) CpuSet(src, dest, (size) / 2 & 0x1FFFFF)
#define GARDEN_FILL16(value, dest, size)                                \
  {                                                                     \
    vu16 tmp = (vu16)(value);                                           \
    CpuSet((void *)&tmp, dest, CPU_SET_SRC_FIXED | ((size) / 2 & 0x1FFFFF)); \
  }

#ifndef DPAD_UP
#define DPAD_RIGHT 0x0010
#define DPAD_LEFT 0x0020
#define DPAD_UP 0x0040
#define DPAD_DOWN 0x0080
#define DPAD_ANY 0x00F0
#define L_BUTTON 0x0200
#endif

/** What the game hands the garden as it starts it: 0x02000008. */
struct GardenStartData {
  /* 0x00 */ u32 rings;
  /* 0x04 */ u32 language;
  /* 0x08 */ u32 seed;
};

/** The garden's main loop: 0x03002760. */
struct GardenState {
  /* 0x00 */ void (*frame)(void);
  /* 0x04 */ void (*next)(void);    // what comes once the screen has faded, or 0 to leave the garden
  /* 0x08 */ u32 frames;
  /* 0x0C */ s16 fade;
  /* 0x0E */ u8 busy;               // from the end of a frame's work to the V-blank
  /* 0x0F */ u8 flags;
  /* 0x10 */ u8 language;           // 0 in Japanese, 1 in English
  /* 0x11 */ u8 unk11[0xF];
  /* 0x20 */ u8 received[4];        // what comes from the other console's link
};

/** The buttons: 0x03003830. */
struct GardenInput {
  /* 0x00 */ u16 held;
  /* 0x02 */ u16 released;
  /* 0x04 */ u16 pressed;
  /* 0x06 */ u16 repeated;
  /* 0x08 */ u8 repeatIn;
  /* 0x09 */ u8 repeatFirst;
  /* 0x0A */ u8 repeatNext;
};

/** What the garden keeps on the cartridge: 0x03002FC0. The Chao itself starts at 0x6A. */
struct GardenSaveData {
  /* 0x000 */ u16 checksum;
  /* 0x002 */ u16 magic;
  /* 0x004 */ u32 version;
  /* 0x008 */ u32 gameRings;        // the game's rings when the garden last started
  /* 0x00C */ u32 rings;
  /* 0x010 */ u32 unk10;
  /* 0x014 */ u32 unk14;
  /* 0x018 */ u32 seed;
  /* 0x01C */ u8 unk1C;
  /* 0x01D */ u8 unk1D;
  /* 0x01E */ u8 unk1E;
  /* 0x01F */ u8 unk1F;
  /* 0x020 */ u8 unk20;
  /* 0x021 */ u8 unk21[8][2];
  /* 0x031 */ u8 unk31[3][2];
  /* 0x037 */ u8 sprouts[16][2];    // where each sprout on the grass is, or 0
  /* 0x057 */ u8 unk57;
  /* 0x058 */ u8 unk58;
  /* 0x059 */ u8 unk59;
  /* 0x05A */ u8 unk5A[8];
  /* 0x062 */ u8 unk62;
  /* 0x063 */ u8 unk63;
  /* 0x064 */ u32 ringsForLink;     // the rings, in the other console's order of bytes
  /* 0x068 */ u8 unk68;
  /* 0x069 */ u8 unk69;
  /* 0x06A */ u8 name[7];
  /* 0x071 */ u8 unk71;
  /* 0x072 */ u8 unk72;
  /* 0x073 */ u8 unk73[2];
  /* 0x075 */ u8 unk75[3];
  /* 0x078 */ u8 progress[5];        // how far each ability is from its next level, of 100
  /* 0x07D */ u8 unk7D[3];
  /* 0x080 */ u8 unk80[8];
  /* 0x088 */ u8 levels[5];
  /* 0x08D */ u8 unk8D[3];
  /* 0x090 */ u16 unk90[8];         // what each ability is, its bytes the other way round
  /* 0x0A0 */ u8 unkA0[16][2];      // the colours of a Chao that came by the link
  /* 0x0C0 */ u8 unkC0[12];         // the remarks it has made, a bit each
  /* 0x0CC */ u8 unkCC;             // and how many
  /* 0x0CD */ u8 unkCD[3];
  /* 0x0D0 */ u32 unkD0;
  /* 0x0D4 */ u8 unkD4[0x784];
};

/** A part of one of the garden's sprites, as the hardware's list has it. */
struct NodePart {
  /* 0x00 */ u16 tile;
  /* 0x02 */ u8 shape;
  /* 0x03 */ u8 size;
  /* 0x04 */ u8 palette;
  /* 0x05 */ s8 x;
  /* 0x06 */ s8 y;
  /* 0x07 */ u8 more;               // another part follows
};

/** Where one of the garden's things is, in 65536ths of a pixel, or its fraction and the pixel. */
union NodePlace {
  s32 fixed;
  struct {
    u16 fraction;
    s16 whole;
  } part;
};
#define onScreenX atX.part.whole
#define onScreenY atY.part.whole

/** One of the garden's things, run once a frame: 0x03003840 has 72 of them. */
struct Node {
  /* 0x00 */ void (*run)(struct Node *);
  /* 0x04 */ u8 index;
  /* 0x05 */ u8 prev;
  /* 0x06 */ u8 next;
  /* 0x07 */ u8 unk7;
  /* 0x08 */ union NodePlace atX;
  /* 0x0C */ union NodePlace atY;
  /* 0x10 */ const struct NodePart *parts;
  /* 0x14 */ u16 tile;
  /* 0x16 */ u8 shape;
  /* 0x17 */ u8 size;
  /* 0x18 */ u8 palette;
  /* 0x19 */ u8 unk19;
  /* 0x1A */ u8 unk1A;
  /* 0x1B */ u8 unk1B;
  /* 0x1C */ u8 kind;                // what the hand can do with it, or 0xFF
  /* 0x1D */ u8 unk1D;
  /* 0x1E */ s8 unk1E;
  /* 0x1F */ s8 unk1F;
  /* 0x20 */ union {
    u32 word;
    struct {
      s16 low;
      s16 high;
    } half;
    u8 bytes[4];
  } more;
};
#define moreLow more.half.low
#define moreHigh more.half.high

/** The same as the hand has it, with its speeds in 256ths of a pixel. */
struct HandNode {
  /* 0x00 */ u8 node[0x20];
  /* 0x20 */ u16 diagonal;
  /* 0x22 */ u16 straight;
};

/** The size a sprite is drawn at: 0x03000A30. */
struct GardenScale {
  /* 0x00 */ s16 x;
  /* 0x02 */ s16 y;
  /* 0x04 */ u16 angle;
};

/** What the Chao does: its node's `size`. */
enum ChaoState {
  CHAO_STANDS = 0,
  CHAO_WAITS = 2,
  CHAO_LEAVES_UP = 3,
  CHAO_LEAVES_DOWN = 4,
  CHAO_COMES = 5,
  CHAO_HATCHED = 9,
  CHAO_GREETS = 10,
  CHAO_GIVEN = 13,
  CHAO_BITES = 14,
  CHAO_EATS = 15,
  CHAO_PETTED = 16,
  CHAO_ENJOYS = 17,
  CHAO_PLEASED = 18,
  CHAO_CHEERS = 19,
  CHAO_PLAYS = 20,
  CHAO_PLAYING = 21,
  CHAO_WALKS = 22,
  CHAO_SLEEPS = 23,
  CHAO_WAKES = 24,
  CHAO_SITS = 25,
  CHAO_SITS_DOWN = 26,
  CHAO_LIES = 27,
  CHAO_LOOKS = 28,
  CHAO_LOOKS_ABOUT = 29,
  CHAO_REMARKS = 30,
  CHAO_REMARKING = 31,
  CHAO_DYING = 32,
  CHAO_SAYS_GOODBYE = 33,
  CHAO_GOES_AWAY = 34,
  CHAO_STAYS = 35,
  CHAO_GOES_FOR_FRUIT = 36,
  CHAO_GOES_FOR_THING = 37,
  CHAO_LOOKS_AT_THING = 38,
  CHAO_SAYS = 39,
  CHAO_SAYING = 40,
  CHAO_SAYS_HUNGRY = 41,
  CHAO_SAYING_HUNGRY = 42,
  CHAO_STARVES = 43,
  CHAO_SULKS = 44,
  CHAO_CRIES = 45,
  CHAO_YAWNS = 46,
  CHAO_GRUMBLES = 47,
  CHAO_GLAD = 48,
  CHAO_SAD = 49,
  CHAO_BORED = 50
};

typedef void (*NodeFunc)(struct Node *);

/** A copy to a background's map that waits for the V-blank. */
struct MapCopyJob {
  /* 0x00 */ const u16 *src;        // 0 to fill
  /* 0x04 */ u16 *dest;
  /* 0x08 */ u8 width;
  /* 0x09 */ u8 height;
  /* 0x0A */ u16 add;
};

#define GARDEN_WORK 0x0203F800          // what is unpacked or put together before it goes to the screen
#define GARDEN_FONT 0x2AF               // the letters' first tile
#define BG_MAP(index) (VRAM + (index) * 0x800)


extern struct GardenStartData gUnknown_02000008;
#define gGardenStart gUnknown_02000008
extern struct GardenState gUnknown_03002760;
#define gGarden gUnknown_03002760
extern IntrFunc gUnknown_03002F90[9];
#define gGardenIntrs gUnknown_03002F90
extern struct GardenSaveData gUnknown_03002FC0;
#define gGardenSave gUnknown_03002FC0
extern u32 gUnknown_030046B4;
#define gGardenRings gUnknown_030046B4
extern struct GardenInput gUnknown_03003830;
#define gGardenInput gUnknown_03003830
extern struct Node gUnknown_03003840[72];
#define gNodes gUnknown_03003840
extern struct Node *gUnknown_0300099C;
extern struct Node *gUnknown_030009A0;
extern struct Node *gUnknown_030009A4;
extern u16 gUnknown_030009A8[6];        // the frames until each of the Chao's needs changes
extern u16 gUnknown_030009B6;
extern u8 gUnknown_03000998;
extern u8 gUnknown_03000999;
extern u16 gUnknown_030009BA;
extern s8 gUnknown_030009B8;
extern u8 gUnknown_030009BC;
extern u8 gUnknown_030009BD;
extern u8 gUnknown_030009BF;
extern u8 gUnknown_030009C0;
extern u16 gUnknown_030009C8[];
extern u8 gUnknown_03000DD0[8];
extern u8 gUnknown_03000A2A;
extern u8 gUnknown_03000A2B;
extern u8 gUnknown_03000A38[4][2];      // two of the sprites' palettes: that each changes at the V-blank, and to which
extern struct GardenScale gUnknown_03000A30;
extern const struct NodePart gUnknown_020189B4[];
extern const struct NodePart gUnknown_020189D4[];
extern const struct NodePart gUnknown_020189FC[];
extern const struct NodePart gUnknown_02018B9C[];
extern const u8 gUnknown_02018D34[];    // each fruit's palette
extern const u8 gUnknown_02018D3B[];    // and each thing's
extern const s8 gUnknown_0200E8D4[][7]; // what each fruit does: to the mood, to the belly, and to the five abilities
extern u8 gUnknown_02019D50[];          // the tiles of the garden where nothing can stay
extern u16 gUnknown_03000A40[16];
extern u16 gUnknown_030042B6[];         // where the hardware's list of sprites has their sizes

/** One of the lines of the Chao's sheet, as the screen shows it: 0x030009E8. */
struct StatusLine {
  /* 0x00 */ u16 level;
  /* 0x02 */ u8 flash;
  /* 0x03 */ u8 value;
  /* 0x04 */ u8 changed;
  /* 0x05 */ u8 bar;
  /* 0x06 */ u16 unused;        // the console's compiler makes each a whole number of words
};
extern struct StatusLine gUnknown_030009E8[7];

void GardenSetVBlankIntr(IntrFunc func);
void GardenLoad(void);
void GardenClearSave(void);
void GardenSave(void);
void JoyBusInit(void);
void JoyBusFrame(void);
void JoyBusSetState(u8 state);
void GardenInputInit(void);
void GardenGetInput(void);

void NodesInit(void);
void NodesRun(void);
struct Node *NodeCreate(NodeFunc run, struct Node *beside, u8 before);
void NodeDestroy(struct Node *node);
void OrderAdd(u8 node, u8 layer);
void GardenOamInit(void);
void GardenOamBuild(void);
void GardenOamCopy(void);
s8 SlotTake(void);
void SlotFree(u8 slot);
void DepthClear(void);
void DepthAdd(u8 node, u8 depth);
void DepthSort(void);

u32 GardenGetSeed(void);
void GardenSetSeed(u32 seed);
s16 GardenRandom(void);
s16 RandomBelow(u16 limit);
u8 NumberDigits(s32 number, u8 *digits, u8 count);
void NumberTiles(s32 number, u8 *digits, u8 count, u8 tile);
void WriteRegisters(const u16 *list, u8 count);
void RegQueueClear(void);
void RegQueueStart(u16 at, u16 value);
bool32 RegQueueAdd(u16 at, u16 value);
void RegQueueFlush(void);
void MapCopy(const u16 *src, u16 *dest, u8 width, u8 height, u16 add);
void MapFill(u16 *dest, u8 width, u8 height, u16 value);
void MapQueueClear(void);
bool32 MapQueueAdd(const u16 *src, u16 *dest, u8 width, u8 height, u16 add);
void MapQueueFlush(void);
s16 GardenSin(u8 angle);
s16 GardenCos(u8 angle);
u16 GardenCrc(const u8 *data, s32 size);
void GardenSoundInit(void);
void GardenVBlank(void);
void InitGarden(void);
void GardenBack(void);
void GardenReturn(void);
void GardenLoadScreen(void);
void GardenFrame(void);
void GardenFadeOutStart(void);
void GardenFadeOut(void);
void GardenFadeWhiteStart(void);
void GardenFadeWhite(void);
void GardenNewChao(void);
s32 GardenRandomWait(void);
void Node_FadeIn(struct Node *node);
void Node_FadeInWhite(struct Node *node);
void Node_Pause(struct Node *node);
void Node_PauseMenu(struct Node *node);
void Node_PauseLeave(struct Node *node);
void Node_Status(struct Node *node);
void Node_StatusRun(struct Node *node);
s8 StatusLineDraw(u8 line);
void Node_Link(struct Node *node);
void Node_LinkRun(struct Node *node);
void Node_LinkSpark(struct Node *node);
void Node_Sprouts(struct Node *node);
void Node_SproutGrow(struct Node *node);
void Node_SproutStart(struct Node *node);
void Node_Sprout(struct Node *node);
void Node_SproutHole(struct Node *node);
void Node_Hand(struct Node *node);
void Node_HandMove(struct Node *node);
void Node_HandPull(struct Node *node);
void Node_HandStroke(struct Node *node);
void Node_Egg(struct Node *node);
void Node_EggWait(struct Node *node);
void Node_EggHatch(struct Node *node);
void Node_EggShell(struct Node *node);
void Node_EggLift(struct Node *node);
void Node_Chao(struct Node *node);
void Node_ChaoRun(struct Node *node);
void ChaoStep(struct Node *node);
void ChaoThink(struct Node *node);
void ChaoTurn(struct Node *node);
s32 ChaoFacing(u8 heading);
void Node_ChaoBody(struct Node *node);
void Node_ChaoBall(struct Node *node);
void Node_ChaoEyes(struct Node *node);
void Node_ChaoShadow(struct Node *node);
void Node_FruitEaten(struct Node *node);
void Node_ThingRun(struct Node *node);
void Node_ThingWait(struct Node *node);
void Node_FruitShrink(struct Node *node);
void Node_Icon(struct Node *node);
void Node_IconRun(struct Node *node);
void Node_Shop(struct Node *node);
void Node_ShopRun(struct Node *node);
void Node_FruitForSale(struct Node *node);
void Node_FruitForSaleRun(struct Node *node);
void Node_EggForSale(struct Node *node);
void Node_EggForSaleRun(struct Node *node);
void Node_ThingForSale(struct Node *node);
void Node_ThingForSaleRun(struct Node *node);
void PriceCreate(struct Node *of, u8 price);
void Node_Price(struct Node *node);
void Node_FruitHeld(struct Node *node);
void Node_FruitHeldRun(struct Node *node);
void Node_EggHeld(struct Node *node);
void Node_EggHeldRun(struct Node *node);
void Node_ThingHeld(struct Node *node);
void Node_ThingHeldRun(struct Node *node);
void Node_Fruit(struct Node *node);
void Node_FruitWait(struct Node *node);
void Node_EggFall(struct Node *node);
void Node_EggRise(struct Node *node);
void Node_Still(struct Node *node);
void NameScreen(void);
void NameScreenFrame(void);
void NameScreenFade(void);
void Node_NameHand(struct Node *node);
void Node_NameHandRun(struct Node *node);
void NameLight(struct Node *node, u8 lit);
void NameType(struct Node *node, u8 letter);
void NameMark(struct Node *node, u8 mark, u8 back, u8 forward);
void NameDelete(struct Node *node);
void NameLeave(struct Node *node);
void NameKeep(struct Node *node);
void Node_NameFade(struct Node *node);
void Node_NameEyes(struct Node *node);
void Node_NameChao(struct Node *node);
void Node_NameChaoRun(struct Node *node);
void NamePartDraw(struct Node *node);
void TextTiles(const u8 *text, u8 width, u8 height, u8 row);
void TextBox(u8 id, u8 *width, u8 *height);
void TextWindow(u8 id, u8 *width, u8 *height);
u8 TextBubble(u8 id, u8 *width, u8 *height);

#endif
