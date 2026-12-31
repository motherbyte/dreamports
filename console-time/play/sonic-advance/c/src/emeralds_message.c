// The message after the staff credits while a Chaos Emerald is missing: Eggman holding one, and the words to go and
// collect them all.
#include "core.h"
#include "logos.h"
#include "save.h"
#include "sprite.h"
#include "staff_credits.h"
#include "ui.h"

// how long the message stays, and when it starts to fade
#define MESSAGE_OVER 400
#define MESSAGE_FADE 340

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

/** The message's task: its words and Eggman's two sprites, its fade, and its frame. */
struct EmeraldsMessage {
  /* 0x00 */ struct Sprite sprites[3];
  /* 0x90 */ struct StrcUi_805423C fade;
  /* 0x9C */ u32 frame;
};

extern const struct UiGraphics gUiGraphics[];
// the message's words in each language
extern const u16 gUnknown_08684550[2];
extern const u8 gUnknown_08684554[2];
extern const u16 gUnknown_086C5650[];
extern const u8 gUnknown_086C5710[];

/** EmeraldsMessageLoadGraphics, 0x08069658: the message's background: its tiles, colours and map. */
void EmeraldsMessageLoadGraphics(void) {
  struct Strc_80528AC gfx;

  UiGfxStackInit();
  gfx.uiGfxID = 0x80;
  gfx.unk2B = 0;
  gfx.uiGfxID = 43;
  gfx.tiles = gUiGraphics[gfx.uiGfxID].tiles;
  gfx.tilesSize = 0x20;
  gfx.palette = gUnknown_086C5650;
  gfx.paletteSize = 0x20;
  gfx.layout = gUnknown_086C5710;
  gfx.layoutSize = 0x500;
  gfx.unk28 = 0;
  gfx.unk29 = 0;
  gfx.unk2A = 5;
  sub_80528AC(&gfx);

  gBgSprites_Unknown1[0] = 1;
  gBgSprites_Unknown2[0][0] = 0;
  gBgSprites_Unknown2[0][1] = 0;
  gBgSprites_Unknown2[0][2] = 0xFF;
  gBgSprites_Unknown2[0][3] = 20;
}

/** CreateEmeraldsMessage, 0x080696DC: the message: its background, its words in the save's language, Eggman's two
 *  sprites, and its fade in from black. */
void CreateEmeraldsMessage(void) {
  struct EmeraldsMessage *message;
  struct StrcUi_805423C *fade;
  struct Sprite *s;

  sub_80535FC();
  gDispCnt = 0x1140;
  gBgCntRegs[0] = 0x1D03;
  gBgScrollRegs[0][0] = 0;
  gBgScrollRegs[0][1] = 0;
  EmeraldsMessageLoadGraphics();

  message = TASK_DATA(TaskCreate(CODE(Task_EmeraldsMessage), sizeof(struct EmeraldsMessage), 0x2000, 0, NULL));
  fade = &message->fade;

  s = &message->sprites[0];
  s->graphics.dest = (void *)OBJ_VRAM0;
  s->graphics.anim = gUnknown_08684550[gLoadedSaveGame.uiLanguage];
  s->variant = gUnknown_08684554[gLoadedSaveGame.uiLanguage];
  s->x = 120;
  s->y = 120;
  s->graphics.size = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->oamFlags = SPRITE_OAM_ORDER(18);
  s->frameFlags = 0x2000;
  UpdateSpriteAnimation(s);

  s = &message->sprites[1];
  s->graphics.dest = (void *)(OBJ_VRAM0 + 0x2000);
  s->graphics.anim = 739;
  s->variant = 0;
  s->x = 136;
  s->y = 90;
  s->graphics.size = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = -1;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->oamFlags = SPRITE_OAM_ORDER(18);
  s->frameFlags = 0x2000;
  UpdateSpriteAnimation(s);

  s = &message->sprites[2];
  s->graphics.dest = (void *)(OBJ_VRAM0 + 0x4000);
  s->graphics.anim = 739;
  s->variant = 1;
  s->x = 136;
  s->y = 90;
  s->graphics.size = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = -1;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->oamFlags = SPRITE_OAM_ORDER(18);
  s->frameFlags = 0x2000;
  UpdateSpriteAnimation(s);

  message->frame = 0;
  fade->unk0 = 0;
  fade->unk2 = 1;
  fade->unk4 = 2;
  fade->unk6 = 0;
  fade->unk8 = 0x100;
  fade->unkA = 8;
  sub_805423C(fade);
}

/** Task_EmeraldsMessage, 0x080698C0: the message for 400 frames, fading to black from frame 340, and then SEGA's
 *  logo. */
void Task_EmeraldsMessage(void) {
  struct EmeraldsMessage *message = TASK_DATA(gCurTask);
  struct StrcUi_805423C *fade = &message->fade;

  if (++message->frame > MESSAGE_OVER) {
    gDispCnt &= 0x1FFF;
    gBldRegs.bldCnt = 0;
    gBldRegs.bldY = 0;
    TaskDestroy(gCurTask);
    CreateSegaLogo();
    return;
  }

  if (message->frame == MESSAGE_FADE) {
    fade->unk6 = 0;
    fade->unk4 = 1;
  }
  sub_805423C(fade);
  EmeraldsMessageDraw();
}

/** EmeraldsMessageDraw, 0x08069930: draws the message's three sprites. */
void EmeraldsMessageDraw(void) {
  struct EmeraldsMessage *message = TASK_DATA(gCurTask);
  u8 i;

  for (i = 0; i < 3; i++) DisplaySprite(&message->sprites[i]);
}
