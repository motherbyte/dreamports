// The intro's characters, one after another, each running into a strip of the screen over a picture of their own.
#include "background.h"
#include "core.h"
#include "sprite.h"
#include "task.h"
#include "time.h"

#define TM_INTRO_SONIC 303

/** One of the characters' pictures: its animation, and how many tiles it has. */
struct IntroPicture {
  /* 0x00 */ u16 anim;
  /* 0x02 */ u8 variant;
  /* 0x04 */ u32 numTiles;
};

/** A character's scene, as its task keeps it. Its places are in 1/256ths of a pixel. */
struct IntroCharacter {
  /* 0x00 */ u8 unk0;
  /* 0x01 */ u8 speed;
  /* 0x02 */ u8 character;
  /* 0x03 */ u8 unk3;
  /* 0x04 */ u16 unk4;
  /* 0x06 */ u16 unk6;
  /* 0x08 */ u16 unk8;
  /* 0x0C */ s32 stripHeight;
  /* 0x10 */ s32 unk10;
  /* 0x14 */ s32 stripY;
  /* 0x18 */ s32 pictureX;
  /* 0x1C */ s32 pictureY;
  /* 0x20 */ s32 x;
  /* 0x24 */ s32 y;
  /* 0x28 */ u8 *tiles;          // where the next sprite's tiles go in video memory
  /* 0x2C */ struct Sprite runner;
  /* 0x54 */ struct Background picture;
};

extern const struct IntroPicture sIntroCharacters[];

void Task_IntroCharacterStart(void);
void TaskDestructor_IntroCharacter(struct Task *t);
void IntroSonicCreate(struct IntroCharacter *scene);
u16 ColorForScreen(u16 color);

/** CreateIntroSonic, 0x080A3B90: Sonic's scene, the first of the characters'. */
void CreateIntroSonic(void) {
  struct IntroCharacter *scene;

  gDispCnt = 0x1040;
  TIME(0x080A3B90, 0x080A3BAE, 0x080BCB6D, IW);
  scene = TASK_DATA(TaskCreate(CODE(Task_IntroCharacterStart), sizeof(struct IntroCharacter), 0x100, 0, CODE(TaskDestructor_IntroCharacter)));
  scene->stripY = 0x5000;
  scene->stripHeight = 0;
  scene->pictureX = -0x7800;
  scene->x = 0x12C00;
  scene->y = 0x5000;
  scene->pictureY = 0x5000;
  scene->unk0 = 4;
  scene->unk3 = 1;
  scene->character = 0;
  scene->speed = 25;
  scene->unk8 = 0;
  scene->unk6 = 0;
  scene->unk4 = 0;
  TIME(0x080A3BB0, 0x080A3BEA, 0x080A3C55, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  IntroSonicCreate(scene);

  TIME(0x080A3BEC, 0x080A3BF0, 0x080C4885);
  gBgPalette[0] = ColorForScreen(0xFFFF);
  gFlags |= FLAGS_UPDATE_BACKGROUND_PALETTES;
  gBgSprites_Unknown1[0] = 0;
  gBgSprites_Unknown2[0][0] = 0;
  gBgSprites_Unknown2[0][1] = 0;
  gBgSprites_Unknown2[0][2] = -1;
  gBgSprites_Unknown2[0][3] = 64;
  gWinRegs[2] = ((scene->stripY >> 8) << 8) + (scene->stripY >> 8) + (scene->stripHeight >> 8);
  TIME(0x080A3BF2, 0x080A3C28, BACK, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
}

/** IntroSonicCreate, 0x080A3C54: Sonic's sprite, and the picture behind him. */
void IntroSonicCreate(struct IntroCharacter *scene) {
  u8 character = scene->character;
  u8 *tiles = (u8 *)OBJ_VRAM0;
  struct Sprite *s = &scene->runner;

  s->tiles = tiles;
  tiles += 52 * 32;
  scene->tiles = tiles;
  s->anim = sIntroCharacters[character].anim;
  s->variant = sIntroCharacters[character].variant;
  s->prevVariant = -1;
  s->x = scene->x >> 8;
  s->y = scene->y >> 8;
  s->oamFlags = SPRITE_OAM_ORDER(10);
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->animSpeed = 0x10;
  s->palId = 0;
  s->frameFlags = 0;
  TIME(0x080A3C54, 0x080A3C9E, 0x080BF0C5, IW, IW, IW, ROM, IW, ROM, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  UpdateSpriteAnimation(s);

  gDispCnt |= DISPCNT_BG0_ON;
  gBgCntRegs[0] = 0x5888;
  gBgScrollRegs[0][0] = 0;
  gBgScrollRegs[0][1] = 110;
  {
    struct Background *bg = &scene->picture;
    bg->graphics.dest = (void *)(VRAM + 0x8000);
    bg->graphics.anim = 0;
    bg->layoutVram = (u16 *)(VRAM + 24 * 0x800);
    bg->unk18 = 0;
    bg->unk1A = 0;
    bg->tilemapId = TM_INTRO_SONIC;
    bg->unk1E = 0;
    bg->unk20 = 0;
    bg->unk22 = 0;
    bg->unk24 = 0;
    bg->targetTilesX = 32;
    bg->targetTilesY = 32;
    bg->paletteOffset = 0;
    bg->flags = 4;
    TIME(0x080A3CA0, 0x080A3CEC, 0x080BCFFD, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
    DrawBackground(bg);
  }
  TIME(0x080A3CEE, 0x080A3CF2, BACK);
}
