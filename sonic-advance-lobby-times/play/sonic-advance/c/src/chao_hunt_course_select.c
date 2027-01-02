// The Chao Hunt's course select, in a game over the link: its four courses, moved through by the first player and
// followed by the others, then where the three Chao start, picked for everyone.
#include "core.h"
#include "multi_sio.h"
#include "sprite.h"
#include "stage.h"
#include "task.h"
#include "ui.h"
#include "time.h"
#include "time_link.h"
#include "time_objects.h"

#define NUM_COURSES 4
#define NUM_COURSE_SPRITES 5
#define NUM_CHAO 3
#define FIRST_CHAO_HUNT_LEVEL 14
#define MUS_COURSE_SELECTION 4
#define MUS_CHARACTER_SELECTION 3
#define SE_SELECT 106
#define DPAD_UP 0x0040
#define DPAD_DOWN 0x0080
#define ANIM_VS_MENU_WAIT 903
#define IS_MULTI_PLAYER (gGameMode > 1)
#define SIO_PARENT 0x80
// how many frames a console may say nothing before the link counts as lost
#define MAX_SILENT_FRAMES 180

// what a console says of this screen: choosing, chosen, and where the Chao start
#define PACKET_CHOOSING 0x50
#define PACKET_CHOSEN 0x51
#define PACKET_CHAO 0x52

/** What the consoles send each other here: what it is, the course, and where each Chao starts, one of eight places. */
struct ChaoHuntPacket {
  /* 0x00 */ u16 kind;
  /* 0x02 */ u8 course;
  /* 0x03 */ u8 chao[NUM_CHAO];
  /* 0x06 */ u8 filler6[14];
};

#define gChaoHuntSend (*(struct ChaoHuntPacket *)gMultiSioSend)
#define gChaoHuntRecv ((struct ChaoHuntPacket *)gMultiSioRecv)

/** The screen's second task, which has nothing left to draw. */
struct ChaoHuntArrows {
  /* 0x00 */ u8 filler0[0x48];
  /* 0x48 */ s32 frame;
  /* 0x4C */ s16 scroll;
  /* 0x4E */ u8 unk4E;
  /* 0x4F */ u8 course;
  /* 0x50 */ u8 unk50;
  /* 0x51 */ u8 numCourses;
};

/** The screen's own task: its fade, its two other tasks, the "please wait" of whoever can't choose, the frame, how far
 *  the list is scrolled and is to be, the course, and whether it is chosen. */
struct ChaoHuntCourseSelect {
  /* 0x00 */ struct StrcUi_805423C fade;
  /* 0x0C */ struct Task *arrowsTask;
  /* 0x10 */ struct Task *coursesTask;
  /* 0x14 */ u8 filler14[8];
  /* 0x1C */ struct Sprite wait;
  /* 0x4C */ s32 frame;
  /* 0x50 */ s16 scroll;
  /* 0x52 */ s16 scrollTo;
  /* 0x54 */ u8 unk54;
  /* 0x55 */ u8 course;
  /* 0x56 */ u8 unk56;
  /* 0x57 */ u8 chosen;
  /* 0x58 */ u8 numCourses;
};

/** The task of the courses' pictures. */
struct ChaoHuntCourses {
  /* 0x000 */ struct Sprite sprites[NUM_COURSE_SPRITES];
  /* 0x0F0 */ u8 fillerF0[0x1E0];
  /* 0x2D0 */ s32 frame;
  /* 0x2D4 */ s16 scroll;
  /* 0x2D6 */ u8 unk2D6;
  /* 0x2D7 */ u8 course;
  /* 0x2D8 */ u8 unk2D8;
  /* 0x2D9 */ u8 chosen;
  /* 0x2DA */ u8 numCourses;
};

/** A picture of the screen's: where its tiles go, its animation and which of it. */
struct StaticTileInfo {
  /* 0x00 */ void *vram;
  /* 0x04 */ u32 anim;
  /* 0x08 */ u32 variant;
};

/** The four courses' pictures, and one more. */
extern const struct StaticTileInfo gUnknown_0868413C[NUM_COURSE_SPRITES];
/** The two backgrounds' tiles, layouts and colours. */
extern const u8 gUnknown_0869A6D0[];
extern const u8 gUnknown_0869B410[];
extern const u8 gUnknown_0869DE90[];
extern const u16 gUnknown_0869DC90[];
extern const u8 gUnknown_0869E710[];

extern u8 gMultiplayerConnections;
extern s8 gCurrentLevel;
/** Where each Chao starts, until the stage makes its task and keeps that here. */
extern u32 gUnknown_03004FF0[NUM_CHAO];

s32 Div(s32 num, s32 denom);
void m4aSongNumStop(u16 n);
void LinkCommunicationError(void);
void ApplyGameStageSettingsAndStart(void);

void sub_8062EDC(void);
void sub_8062F90(void);
void Task_80631E8(void);
void Task_80632B4(void);
void Task_80634EC(void);
void Task_8063638(void);
void Task_8063824(void);
void Task_80638B0(void);
void TaskDestructor_8063910(struct Task *t);
void Task_8063914(void);

/** The next of the game's random numbers. */
#define PseudoRandom32() (gPseudoRandom = (gPseudoRandom * 0x196225) + 0x3C6EF35F)

/** sub_8062EDC, 0x08062EA8: the screen's two backgrounds. */
void sub_8062EDC(void) {
  struct Strc_80528AC gfx;

  TIME(0x08062EA8, 0x08062EB6, 0x08053641u);
  UiGfxStackInit();

  gfx.uiGfxID = 128;
  gfx.unk2B = 1;
  gfx.tiles = gUnknown_0869A6D0;
  gfx.tilesSize = 0xE00;
  gfx.layout = gUnknown_0869B410;
  gfx.layoutSize = 0x500;
  gfx.unk29 = 1;
  gfx.unk2A = 17;
  gfx.unk0.unk4 = 0;
  gfx.unk0.unk8 = 0;
  gfx.unk0.unk9 = 0;
  gfx.unk0.unkA = 0;
  gfx.unk0.unkB = 0;
  TIME(0x08062EB8, 0x08062EFE, 0x08052879u, IW, IW, IW, IW, IW, IW, IW, IW);
  sub_80528AC(&gfx);

  gfx.uiGfxID = 128;
  gfx.unk2B = 0;
  gfx.tiles = gUnknown_0869DE90;
  gfx.tilesSize = 0x1CC0;
  gfx.palette = gUnknown_0869DC90;
  gfx.paletteSize = 0x200;
  gfx.layout = gUnknown_0869E710;
  gfx.layoutSize = 0x1000;
  gfx.unk28 = 0;
  gfx.unk29 = 0;
  gfx.unk2A = 21;
  TIME(0x08062F00, 0x08062F36, 0x08052879u, IW, IW, IW, IW, IW);
  sub_80528AC(&gfx);
  TIME(0x08062F38, 0x08062F46, BACK);
}

/** sub_8062F90, 0x08062F5C: the screen made: its song, its backgrounds, its three tasks, the courses' pictures, the
 *  "please wait" and the first step of its fade. */
void sub_8062F90(void) {
  struct Task *t;
  struct ChaoHuntArrows *arrows;
  struct ChaoHuntCourseSelect *select;
  struct ChaoHuntCourses *courses;
  struct Sprite *s;
  s32 numCourses;
  u8 i;

  gMultiplayerMissingHeartbeats[3] = 0;
  gMultiplayerMissingHeartbeats[2] = 0;
  gMultiplayerMissingHeartbeats[1] = 0;
  gMultiplayerMissingHeartbeats[0] = 0;

  TIME(0x08062F5C, 0x08062F78, 0x080977E5u, IW, IW, IW, IW);
  m4aSongNumStart(MUS_COURSE_SELECTION);
  numCourses = NUM_COURSES;
  TIME(0x08062F7A, 0x08062F80, 0x080535C9u);
  sub_80535FC();
  gDispCnt = 0x1340;
  gBgCntRegs[0] = 0x1D83;
  gBgCntRegs[1] = 0x1886;
  gBgScrollRegs[0][0] = 0;
  gBgScrollRegs[0][1] = 0;
  gBgScrollRegs[1][0] = 0;
  gBgScrollRegs[1][1] = 0;
  TIME(0x08062F82, 0x08062FA4, 0x08062EA9u, IW, IW, IW, IW, IW, IW, IW);
  sub_8062EDC();

  TIME(0x08062FA6, 0x08062FB6, 0x08001589u);
  select = TASK_DATA(TaskCreate(CODE(Task_80631E8), sizeof(struct ChaoHuntCourseSelect), 0x2000, 0, CODE(TaskDestructor_8063910)));
  select->frame = 0;
  select->chosen = 0;
  select->scroll = 20;
  select->scrollTo = 20;
  select->unk54 = 0;
  select->course = 0;
  select->numCourses = numCourses;

  select->fade.unk0 = 0;
  select->fade.unk2 = 1;
  select->fade.unk4 = 2;
  select->fade.unk6 = 0;
  select->fade.unk8 = 0x200;
  select->fade.unkA = 1;

  TIME(0x08062FB8, 0x08063010, 0x08001589u, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  t = TaskCreate(CODE(Task_8063914), sizeof(struct ChaoHuntArrows), 0x2030, 0, NULL);
  arrows = TASK_DATA(t);
  arrows->frame = 0;
  arrows->scroll = 0;
  arrows->unk4E = 0;
  arrows->numCourses = numCourses;
  arrows->course = 0;
  select->arrowsTask = t;

  TIME(0x08063012, 0x08063044, 0x08001589u, IW, IW, IW, IW, IW, IW, IW);
  t = TaskCreate(CODE(Task_8063824), sizeof(struct ChaoHuntCourses), 0x2030, 0, NULL);
  courses = TASK_DATA(t);
  courses->frame = 0;
  courses->scroll = 0;
  courses->unk2D6 = 0;
  courses->course = 0;
  courses->numCourses = numCourses;
  courses->chosen = 0;

  TIME(0x08063046, 0x0806307A, 0x0806307Du, IW, IW, IW, IW, IW, IW, IW);
  for (i = 0; i < NUM_COURSE_SPRITES; i++) {
    s = &courses->sprites[i];
    s->graphics.dest = gUnknown_0868413C[i].vram;
    s->graphics.anim = gUnknown_0868413C[i].anim;
    s->variant = gUnknown_0868413C[i].variant;
    s->oamFlags = 0x480;
    s->graphics.size = 0;
    s->animCursor = 0;
    s->qAnimDelay = 0;
    s->prevVariant = -1;
    s->animSpeed = 0x10;
    s->palId = 0;
    s->hitboxes[0].index = -1;
    s->frameFlags = 0x2000;
    TIME(0x0806307C, 0x080630E4, 0x080034CDu, ROM, IW, ROM, IW, ROM, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
    UpdateSpriteAnimation(s);
    TIME(0x080630E6, 0x080630F0, i + 1 < NUM_COURSE_SPRITES ? 0x0806307Du : 0x080630F3u);
  }

  select->coursesTask = t;

  s = &select->wait;
  s->x = 120;
  s->y = 80;
  s->graphics.dest = (void *)(OBJ_VRAM0 + 0xF00);
  s->oamFlags = 0x80;
  s->graphics.size = 0;
  s->graphics.anim = ANIM_VS_MENU_WAIT;
  s->variant = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = -1;
  s->animSpeed = 0x10;
  s->palId = 0;
  s->frameFlags = 0x2000;
  TIME(0x080630F2, 0x0806313A, 0x080034CDu, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  UpdateSpriteAnimation(s);

  TIME(0x0806313C, 0x08063140, 0x08054209u);
  sub_805423C(&select->fade);
  TIME(0x08063142, 0x08063150, BACK);
}

/** Task_80631E8, 0x080631B4: the screen fading in, for 64 frames or until A is pressed. */
void Task_80631E8(void) {
  s32 frame;
  struct ChaoHuntCourseSelect *select = TASK_DATA(gCurTask);
  struct ChaoHuntArrows *arrows = TASK_DATA(select->arrowsTask);
  struct ChaoHuntCourses *courses = TASK_DATA(select->coursesTask);

  frame = select->frame + 1;
  select->frame = frame;
  arrows->frame = frame;
  courses->frame = frame;
  arrows->course = select->course;
  courses->course = select->course;
  courses->chosen = select->chosen;
  TIME(0x080631B4, 0x0806320E, 0x08054209u, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  sub_805423C(&select->fade);

#ifndef MATCHING
  TIME(0x08063210, 0x08063212, frame == 64 ? 0x08063221u : 0x08063215u);
  if (frame != 64) TIME(0x08063214, 0x0806321E, !(A_BUTTON & gPressedKeys) ? 0x08063245u : 0x08063221u, IW);
#endif
  if ((frame == 64) || (A_BUTTON & gPressedKeys)) {
    select->frame = 64;
    courses->frame = 64;
    gDispCnt &= 0x1FFF;
    gBldRegs.bldCnt = 0;
    gBldRegs.bldY = 0;
    gCurTask->main = CODE(Task_80632B4);
    TIME(0x08063220, 0x08063242, 0x08063245u, IW, IW, IW, IW, IW, IW, IW, IW);
  }
  TIME(0x08063244, 0x08063250, BACK);
}

/** Task_80632B4, 0x08063280: the courses to choose from: the first player's Up, Down and A, which the others follow
 *  from what the first console sends. A console silent for three seconds ends the game with the link's error. */
void Task_80632B4(void) {
  s32 frame;
  struct ChaoHuntPacket *packet;
  u32 i;
  struct ChaoHuntCourseSelect *select = TASK_DATA(gCurTask);
  struct ChaoHuntArrows *arrows = TASK_DATA(select->arrowsTask);
  struct ChaoHuntCourses *courses = TASK_DATA(select->coursesTask);

  TIME(0x08063280, 0x080632B0, !IS_MULTI_PLAYER ? 0x08063347u : 0x080632B3u, IW, IW, IW, IW, IW, IW, IW);
  if (IS_MULTI_PLAYER) {
    TIME_LINK_TO(0x080632B2, 0x080632BE, 0x08063330, 0x08063344, 0x08063346);
    for (i = 0; i < 4 && ((gMultiplayerConnections >> i) & 1); i++) {
      if (!(gMultiSioStatusFlags & (1 << i))) {
        if (gMultiplayerMissingHeartbeats[i]++ > MAX_SILENT_FRAMES) {
          TasksDestroyInPriorityRange(0, 0xFFFF);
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
  }

  packet = &gChaoHuntRecv[0];
  TIME(0x08063346, 0x08063356, gMultiSioStatusFlags & SIO_PARENT ? 0x08063373u : 0x08063359u, IW);
  if (!(gMultiSioStatusFlags & SIO_PARENT)) {
    struct Sprite *s;

    TIME(0x08063358, 0x0806335C, packet->kind < PACKET_CHOOSING ? 0x08063363u : 0x0806335Fu, IW);
    if (packet->kind >= PACKET_CHOOSING) {
      TIME(0x0806335E, 0x08063360, 0x08063363u, IW, IW);
      select->course = packet->course;
    }

    s = &select->wait;
    TIME(0x08063362, 0x0806336A, 0x080034CDu);
    UpdateSpriteAnimation(s);
    TIME(0x0806336C, 0x08063370, 0x08004159u);
    DisplaySprite(s);
  }

  frame = select->frame;
  frame++;

#ifndef MATCHING
  TIME(0x08063372, 0x08063384, !(gMultiSioStatusFlags & SIO_PARENT) ? 0x080633C7u : 0x08063387u, IW, IW);
  if (gMultiSioStatusFlags & SIO_PARENT) TIME(0x08063386, 0x0806338E, select->numCourses <= 1U ? 0x080633C7u :
                                              0x08063391u, IW);
#endif
  if ((gMultiSioStatusFlags & SIO_PARENT) && (select->numCourses > 1U)) {
    TIME(0x08063390, 0x0806339A, !(DPAD_DOWN & gRepeatedKeys) ? 0x080633B5u : 0x0806339Du, IW);
    if (DPAD_DOWN & gRepeatedKeys) {
      TIME(0x0806339C, 0x080633A0, select->course >= NUM_COURSES - 1 ? 0x080633C7u : 0x080633A3u, IW);
      if (select->course < NUM_COURSES - 1) {
        select->course++;
        TIME(0x080633A2, 0x080633A4, 0x080633C5u);
        TIME(0x080633C4, 0x080633C4, 0x080633C7u, IW);
      }
    } else if (DPAD_UP & gRepeatedKeys) {
      TIME(0x080633B4, 0x080633BA, 0x080633BDu);
      TIME(0x080633BC, 0x080633C0, select->course == 0 ? 0x080633C7u : 0x080633C3u, IW);
      if (select->course != 0) {
        select->course--;
        TIME(0x080633C2, 0x080633C2, 0x080633C5u);
        TIME(0x080633C4, 0x080633C4, 0x080633C7u, IW);
      }
    }
#ifndef MATCHING
    else TIME(0x080633B4, 0x080633BA, 0x080633C7u);
#endif
  }
#ifndef MATCHING

  TIME(0x080633C6, 0x080633D4, 0x080997E5u, IW, IW);
  TIME_DIV(select->scrollTo, 24);
  TIME(0x080633D6, 0x080633DA, select->course <= select->scrollTo / 24 + 5 ? 0x080633E3u : 0x080633DDu);
  if (select->course <= select->scrollTo / 24 + 5) {
    TIME(0x080633E2, 0x080633EC, 0x080997E5u, IW, IW);
    TIME_DIV(select->scrollTo, 24);
    TIME(0x080633EE, 0x080633F0, select->course > select->scrollTo / 24 ? 0x080633FFu : 0x080633F3u);
    if (select->course <= select->scrollTo / 24) TIME(0x080633F2, 0x080633F2, 0x080633F5u, IW);
  } else TIME(0x080633DC, 0x080633E0, 0x080633F5u, IW);
  if (select->course > select->scrollTo / 24 + 5 || select->course <= select->scrollTo / 24) TIME(0x080633F4,
                                                                                                  0x080633FC,
                                                                                                  0x080633FFu, IW);
#endif

  if (select->course > (Div(select->scrollTo, 24) + 5)) {
    select->scrollTo = ((select->course - 5) * 24) - 8;
  } else if (select->course <= Div(select->scrollTo, 24)) {
    select->scrollTo = (select->course * 24) - 8;
  }

  select->frame = frame;
  arrows->frame = frame;
  courses->frame = frame;
  arrows->course = select->course;
  courses->course = select->course;
  courses->chosen = select->chosen;
  TIME(0x080633FE, 0x08063430, 0x08054209u, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  sub_805423C(&select->fade);

  gChaoHuntSend.kind = PACKET_CHOOSING;
  gChaoHuntSend.course = select->course;
#ifndef MATCHING
  TIME(0x08063432, 0x08063448, !(gMultiSioStatusFlags & SIO_PARENT) ? 0x0806345Bu : 0x0806344Bu, IW, IW, IW, IW);
  if (gMultiSioStatusFlags & SIO_PARENT) TIME(0x0806344A, 0x08063454, !(A_BUTTON & gPressedKeys) ? 0x0806345Bu :
                                              0x08063457u, IW);
#endif
  if ((gMultiSioStatusFlags & SIO_PARENT) && (A_BUTTON & gPressedKeys)) {
    TIME(0x08063456, 0x08063458, 0x0806345Bu, IW);
    gChaoHuntSend.kind = PACKET_CHOSEN;
  }

  packet = &gChaoHuntRecv[0];
  TIME(0x0806345A, 0x08063460, packet->kind != PACKET_CHOSEN ? 0x08063489u : 0x08063463u, IW);
  if (packet->kind == PACKET_CHOSEN) {
    select->chosen = 1;
    gCurTask->main = CODE(Task_80634EC);
    TIME(0x08063462, 0x08063472, 0x080977E5u, IW, IW, IW);
    m4aSongNumStart(SE_SELECT);
    TIME(0x08063474, 0x08063478, 0x080978B1u);
    m4aSongNumStop(MUS_CHARACTER_SELECTION);
    select->fade.unk4 = 1;
    select->fade.unk6 = 0x2000 - (u16)select->fade.unk6;
    TIME(0x0806347A, 0x08063486, 0x08063489u, IW, IW, IW);
  }
  TIME(0x08063488, 0x08063494, BACK);
}

/** Task_80634EC, 0x080634B8: a course chosen: the screen fades out. */
void Task_80634EC(void) {
  s32 frame;
  struct ChaoHuntPacket *packet;
  u32 i;
  struct ChaoHuntCourseSelect *select = TASK_DATA(gCurTask);
  struct ChaoHuntArrows *arrows = TASK_DATA(select->arrowsTask);
  struct ChaoHuntCourses *courses = TASK_DATA(select->coursesTask);

  TIME(0x080634B8, 0x080634E4, !IS_MULTI_PLAYER ? 0x0806357Du : 0x080634E7u, IW, IW, IW, IW, IW, IW, IW);
  if (IS_MULTI_PLAYER) {
    TIME_LINK(0x080634E6, 0x08063564, 0x0806357A, 0x0806357C);
    for (i = 0; i < 4 && ((gMultiplayerConnections >> i) & 1); i++) {
      if (!(gMultiSioStatusFlags & (1 << i))) {
        if (gMultiplayerMissingHeartbeats[i]++ > MAX_SILENT_FRAMES) {
          TasksDestroyInPriorityRange(0, 0xFFFF);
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
  }

  packet = &gChaoHuntRecv[0];
  TIME(0x0806357C, 0x0806358C, gMultiSioStatusFlags & SIO_PARENT ? 0x08063599u : 0x0806358Fu, IW);
  if (!(gMultiSioStatusFlags & SIO_PARENT)) {
    TIME(0x0806358E, 0x08063592, packet->kind < PACKET_CHOOSING ? 0x08063599u : 0x08063595u, IW);
    if (packet->kind >= PACKET_CHOOSING) {
      TIME(0x08063594, 0x08063596, 0x08063599u, IW, IW);
      select->course = packet->course;
    }
  }

  frame = select->frame;
  frame++;

  select->frame = frame;
  arrows->frame = frame;
  courses->frame = frame;
  arrows->course = select->course;
  courses->course = select->course;
  courses->chosen = select->chosen;
  TIME(0x08063598, 0x080635CA, 0x08054209u, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  sub_805423C(&select->fade);
#ifndef MATCHING
  TIME(0x080635CC, 0x080635D6, select->fade.unk6 <= 0x1800 ? 0x080635E9u : 0x080635D9u, IW);
  if (select->fade.unk6 > 0x1800) TIME(0x080635D8, 0x080635DE, (s16)select->fade.unk4 != 1 ? 0x080635E9u : 0x080635E1u,
                                       IW);
#endif

  if ((select->fade.unk6 > 0x1800) && ((s16)select->fade.unk4 == 1)) {
    TIME(0x080635E0, 0x080635E6, 0x080635E9u, IW, IW);
    gCurTask->main = CODE(Task_8063638);
  }
  TIME(0x080635E8, 0x080635F2, BACK);
}

/** Task_8063638, 0x08063604: the screen faded out, waiting for every console to say it has the course: the first then
 *  picks three different places of eight for the Chao, and once a console hears of them it keeps them and goes on. */
void Task_8063638(void) {
  struct ChaoHuntPacket *packet;
  u32 i;
  u32 n;   // a console, a Chao, then a random number
  struct ChaoHuntCourseSelect *select = TASK_DATA(gCurTask);

  TIME(0x08063604, 0x08063624, !IS_MULTI_PLAYER ? 0x080636BBu : 0x08063627u, IW, IW, IW);
  if (IS_MULTI_PLAYER) {
    TIME_LINK(0x08063626, 0x080636A4, 0x080636B8, 0x080636BA);
    for (i = 0; i < 4 && ((gMultiplayerConnections >> i) & 1); i++) {
      if (!(gMultiSioStatusFlags & (1 << i))) {
        if (gMultiplayerMissingHeartbeats[i]++ > MAX_SILENT_FRAMES) {
          TasksDestroyInPriorityRange(0, 0xFFFF);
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
  }

  packet = &gChaoHuntRecv[0];
  TIME(0x080636BA, 0x080636CA, packet->kind != PACKET_CHAO ? 0x080636E7u : 0x080636CDu, IW);
  if (packet->kind == PACKET_CHAO) {
    TIME(0x080636CC, 0x080636D8, 0x080636DBu, IW, IW);
    gCurTask->main = CODE(Task_80638B0);
    for (n = 0; n < NUM_CHAO; n++) {
      gUnknown_03004FF0[n] = packet->chao[n];
      TIME(0x080636DA, 0x080636E4, n + 1 < NUM_CHAO ? 0x080636DBu : 0x080636E7u, IW, IW);
    }
  }

  TIME(0x080636E6, 0x080636EE, !(gMultiSioStatusFlags & SIO_PARENT) ? 0x080637D9u : 0x080636F1u, IW);
  if (gMultiSioStatusFlags & SIO_PARENT) {
    for (n = 1; n < 4; n++) {
#ifndef MATCHING
      if (n == 1) TIME(0x080636F0, 0x080636FE, !((gMultiplayerConnections >> n) & 1) ? 0x08063707u : 0x08063701u, IW);
      else TIME(0x0806370C, 0x08063716, !((gMultiplayerConnections >> n) & 1) ? 0x08063707u : 0x08063719u, IW);
#endif
      if ((gMultiplayerConnections >> n) & 1) {
        packet = &gChaoHuntRecv[n];
#ifndef MATCHING
        if (n == 1) TIME(0x08063700, 0x08063704, packet->kind != PACKET_CHOSEN ? 0x08063727u : 0x08063707u, IW);
        else TIME(0x08063718, 0x08063724, packet->kind == PACKET_CHOSEN ? 0x08063707u : 0x08063727u, IW);
#endif
        if (packet->kind != PACKET_CHOSEN) {
          break;
        }
      }
      TIME(0x08063706, 0x0806370A, n + 1 >= 4 ? 0x08063727u : 0x0806370Du);
    }

    TIME(0x08063726, 0x08063728, n != 4 ? 0x080637D9u : 0x0806372Bu);
    if (n == 4) {
      packet = &gChaoHuntSend;
      packet->kind = PACKET_CHAO;
      packet->course = select->course;

      n = PseudoRandom32();
      packet->chao[0] = n & 7;
      n >>= 8;
#ifndef MATCHING
      TIME(0x0806372A, 0x0806375E, packet->chao[0] != (n & 7) ? 0x0806377Bu : 0x08063761u, IW, IW, IW, IW, 0x00196225u,
           IW, IW, IW);
      if (packet->chao[0] == (n & 7)) TIME(0x08063760, 0x08063762, 0x08063765u);
#endif
      while (packet->chao[0] == (n & 7)) {
        n = PseudoRandom32();
        TIME(0x08063764, 0x08063778, packet->chao[0] == (n & 7) ? 0x08063765u : 0x0806377Bu, IW, 0x00196225u, IW, IW);
      }
      packet->chao[1] = n & 7;
      n >>= 8;
#ifndef MATCHING
      TIME(0x0806377A, 0x08063784, 0x080637B7u, IW);
      TIME(0x080637B6, 0x080637BE, packet->chao[0] == (n & 7) ? 0x080637A9u : 0x080637C1u, IW);
      if (packet->chao[0] != (n & 7)) TIME(0x080637C0, 0x080637C4, packet->chao[1] == (n & 7) ? 0x080637A9u :
                                           0x080637C7u, IW);
#endif
      while (packet->chao[0] == (n & 7) || packet->chao[1] == (n & 7)) {
        n = PseudoRandom32();
#ifndef MATCHING
        TIME(0x080637A8, 0x080637B4, 0x080637B7u, IW, 0x00196225u, IW);
        TIME(0x080637B6, 0x080637BE, packet->chao[0] == (n & 7) ? 0x080637A9u : 0x080637C1u, IW);
        if (packet->chao[0] != (n & 7)) TIME(0x080637C0, 0x080637C4, packet->chao[1] == (n & 7) ? 0x080637A9u :
                                             0x080637C7u, IW);
#endif
      }
      packet->chao[2] = n & 7;
      TIME(0x080637C6, 0x080637CC, 0x080637E5u, IW);
      TIME(0x080637E4, 0x080637EE, BACK);
      return;
    }
  }

  TIME(0x080637D8, 0x080637E2, 0x080637E5u, IW, IW, IW);
  packet = &gChaoHuntSend;
  packet->kind = PACKET_CHOSEN;
  packet->course = select->course;
  TIME(0x080637E4, 0x080637EE, BACK);
}

/** Task_8063824, 0x080637F0: the four courses drawn, the one picked further right and in its other colours, which
 *  flash once it is chosen. */
void Task_8063824(void) {
  struct Sprite *s;
  u8 i;
  struct ChaoHuntCourses *courses = TASK_DATA(gCurTask);

  TIME(0x080637F0, 0x08063800, 0x08063803u, IW, IW);
  for (i = 0; i < NUM_COURSES; i++) {
    s = &courses->sprites[i];

    TIME(0x08063802, 0x08063812, i != courses->course ? 0x08063851u : 0x08063815u, IW);
    if (i == courses->course) {
      TIME(0x08063814, 0x0806381C, courses->chosen == 0 ? 0x08063843u : 0x0806381Fu, IW);
      if (courses->chosen != 0) {
        TIME(0x0806381E, 0x0806382A, !(courses->frame & 1) ? 0x0806383Du : 0x0806382Du, IW);
        if ((courses->frame & 1) != 0) {
          TIME(0x0806382C, 0x08063832, 0x0806384Bu, IW);
          s->palId = 1;
        } else {
          TIME(0x0806383C, 0x08063840, 0x08063849u);
          TIME(0x08063848, 0x08063848, 0x0806384Bu, IW);
          s->palId = 0;
        }
      } else {
        TIME(0x08063842, 0x08063846, 0x08063849u);
        TIME(0x08063848, 0x08063848, 0x0806384Bu, IW);
        s->palId = 1;
      }
      TIME(0x0806384A, 0x0806384E, 0x0806385Bu, IW);
      s->x = 104;
    } else {
      TIME(0x08063850, 0x08063858, 0x0806385Bu, IW, IW);
      s->x = 100;
      s->palId = 0;
    }
    s->y = (i * 32) + 24;

    TIME(0x0806385A, 0x08063864, 0x080034CDu, IW);
    UpdateSpriteAnimation(s);
    TIME(0x08063866, 0x0806386A, 0x08004159u);
    DisplaySprite(s);
    TIME(0x0806386C, 0x08063874, i + 1 < NUM_COURSES ? 0x08063803u : 0x08063877u);
  }
  TIME(0x08063876, 0x0806387A, BACK);
}

/** Task_80638B0, 0x0806387C: the course chosen starts, and the screen's tasks go. */
void Task_80638B0(void) {
  u16 course;
  struct ChaoHuntCourseSelect *select = TASK_DATA(gCurTask);

  gDispCnt &= 0x1FFF;
  gBldRegs.bldCnt = 0;
  gBldRegs.bldY = 0;
  course = select->course;
  gCurrentLevel = FIRST_CHAO_HUNT_LEVEL + course;

  TIME(0x0806387C, 0x080638AA, 0x0803DBA1u, IW, IW, IW, IW, IW, IW, IW, IW);
  ApplyGameStageSettingsAndStart();
  TIME(0x080638AC, 0x080638B0, 0x08001621u, IW);
  TaskDestroy(select->arrowsTask);
  TIME(0x080638B2, 0x080638B6, 0x08001621u, IW);
  TaskDestroy(select->coursesTask);
  TIME(0x080638B8, 0x080638BC, 0x08001621u, IW);
  TaskDestroy(gCurTask);
  TIME(0x080638BE, 0x080638C2, BACK);
}

/** TaskDestructor_8063910, 0x080638DC: the screen gone, with nothing of its own to free. */
void TaskDestructor_8063910(struct Task *t) {
}

/** Task_8063914, 0x080638E0: the screen's second task, which draws nothing. */
void Task_8063914(void) {
  TIME(0x080638E0, 0x080638E0, BACK);
}
