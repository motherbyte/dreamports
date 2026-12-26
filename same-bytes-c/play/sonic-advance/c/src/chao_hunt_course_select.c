// The Chao Hunt's course select, in a game over the link: its four courses, moved through by the first player and
// followed by the others, then where the three Chao start, picked for everyone.
#include "core.h"
#include "multi_sio.h"
#include "sprite.h"
#include "stage.h"
#include "task.h"
#include "ui.h"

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
  sub_80528AC(&gfx);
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

  m4aSongNumStart(MUS_COURSE_SELECTION);
  numCourses = NUM_COURSES;
  sub_80535FC();
  gDispCnt = 0x1340;
  gBgCntRegs[0] = 0x1D83;
  gBgCntRegs[1] = 0x1886;
  gBgScrollRegs[0][0] = 0;
  gBgScrollRegs[0][1] = 0;
  gBgScrollRegs[1][0] = 0;
  gBgScrollRegs[1][1] = 0;
  sub_8062EDC();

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

  t = TaskCreate(CODE(Task_8063914), sizeof(struct ChaoHuntArrows), 0x2030, 0, NULL);
  arrows = TASK_DATA(t);
  arrows->frame = 0;
  arrows->scroll = 0;
  arrows->unk4E = 0;
  arrows->numCourses = numCourses;
  arrows->course = 0;
  select->arrowsTask = t;

  t = TaskCreate(CODE(Task_8063824), sizeof(struct ChaoHuntCourses), 0x2030, 0, NULL);
  courses = TASK_DATA(t);
  courses->frame = 0;
  courses->scroll = 0;
  courses->unk2D6 = 0;
  courses->course = 0;
  courses->numCourses = numCourses;
  courses->chosen = 0;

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
    UpdateSpriteAnimation(s);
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
  UpdateSpriteAnimation(s);

  sub_805423C(&select->fade);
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
  sub_805423C(&select->fade);

  if ((frame == 64) || (A_BUTTON & gPressedKeys)) {
    select->frame = 64;
    courses->frame = 64;
    gDispCnt &= 0x1FFF;
    gBldRegs.bldCnt = 0;
    gBldRegs.bldY = 0;
    gCurTask->main = CODE(Task_80632B4);
  }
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

  if (IS_MULTI_PLAYER) {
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
  if (!(gMultiSioStatusFlags & SIO_PARENT)) {
    struct Sprite *s;

    if (packet->kind >= PACKET_CHOOSING) {
      select->course = packet->course;
    }

    s = &select->wait;
    UpdateSpriteAnimation(s);
    DisplaySprite(s);
  }

  frame = select->frame;
  frame++;

  if ((gMultiSioStatusFlags & SIO_PARENT) && (select->numCourses > 1U)) {
    if (DPAD_DOWN & gRepeatedKeys) {
      if (select->course < NUM_COURSES - 1) {
        select->course++;
      }
    } else if (DPAD_UP & gRepeatedKeys) {
      if (select->course != 0) {
        select->course--;
      }
    }
  }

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
  sub_805423C(&select->fade);

  gChaoHuntSend.kind = PACKET_CHOOSING;
  gChaoHuntSend.course = select->course;
  if ((gMultiSioStatusFlags & SIO_PARENT) && (A_BUTTON & gPressedKeys)) {
    gChaoHuntSend.kind = PACKET_CHOSEN;
  }

  packet = &gChaoHuntRecv[0];
  if (packet->kind == PACKET_CHOSEN) {
    select->chosen = 1;
    gCurTask->main = CODE(Task_80634EC);
    m4aSongNumStart(SE_SELECT);
    m4aSongNumStop(MUS_CHARACTER_SELECTION);
    select->fade.unk4 = 1;
    select->fade.unk6 = 0x2000 - (u16)select->fade.unk6;
  }
}

/** Task_80634EC, 0x080634B8: a course chosen: the screen fades out. */
void Task_80634EC(void) {
  s32 frame;
  struct ChaoHuntPacket *packet;
  u32 i;
  struct ChaoHuntCourseSelect *select = TASK_DATA(gCurTask);
  struct ChaoHuntArrows *arrows = TASK_DATA(select->arrowsTask);
  struct ChaoHuntCourses *courses = TASK_DATA(select->coursesTask);

  if (IS_MULTI_PLAYER) {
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
  if (!(gMultiSioStatusFlags & SIO_PARENT)) {
    if (packet->kind >= PACKET_CHOOSING) {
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
  sub_805423C(&select->fade);

  if ((select->fade.unk6 > 0x1800) && ((s16)select->fade.unk4 == 1)) {
    gCurTask->main = CODE(Task_8063638);
  }
}

/** Task_8063638, 0x08063604: the screen faded out, waiting for every console to say it has the course: the first then
 *  picks three different places of eight for the Chao, and once a console hears of them it keeps them and goes on. */
void Task_8063638(void) {
  struct ChaoHuntPacket *packet;
  u32 i;
  u32 n;   // a console, a Chao, then a random number
  struct ChaoHuntCourseSelect *select = TASK_DATA(gCurTask);

  if (IS_MULTI_PLAYER) {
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
  if (packet->kind == PACKET_CHAO) {
    gCurTask->main = CODE(Task_80638B0);
    for (n = 0; n < NUM_CHAO; n++) {
      gUnknown_03004FF0[n] = packet->chao[n];
    }
  }

  if (gMultiSioStatusFlags & SIO_PARENT) {
    for (n = 1; n < 4; n++) {
      if ((gMultiplayerConnections >> n) & 1) {
        packet = &gChaoHuntRecv[n];
        if (packet->kind != PACKET_CHOSEN) {
          break;
        }
      }
    }

    if (n == 4) {
      packet = &gChaoHuntSend;
      packet->kind = PACKET_CHAO;
      packet->course = select->course;

      n = PseudoRandom32();
      packet->chao[0] = n & 7;
      n >>= 8;
      while (packet->chao[0] == (n & 7)) {
        n = PseudoRandom32();
      }
      packet->chao[1] = n & 7;
      n >>= 8;
      while (packet->chao[0] == (n & 7) || packet->chao[1] == (n & 7)) {
        n = PseudoRandom32();
      }
      packet->chao[2] = n & 7;
      return;
    }
  }

  packet = &gChaoHuntSend;
  packet->kind = PACKET_CHOSEN;
  packet->course = select->course;
}

/** Task_8063824, 0x080637F0: the four courses drawn, the one picked further right and in its other colours, which
 *  flash once it is chosen. */
void Task_8063824(void) {
  struct Sprite *s;
  u8 i;
  struct ChaoHuntCourses *courses = TASK_DATA(gCurTask);

  for (i = 0; i < NUM_COURSES; i++) {
    s = &courses->sprites[i];

    if (i == courses->course) {
      if (courses->chosen != 0) {
        if ((courses->frame & 1) != 0) {
          s->palId = 1;
        } else {
          s->palId = 0;
        }
      } else {
        s->palId = 1;
      }
      s->x = 104;
    } else {
      s->x = 100;
      s->palId = 0;
    }
    s->y = (i * 32) + 24;

    UpdateSpriteAnimation(s);
    DisplaySprite(s);
  }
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

  ApplyGameStageSettingsAndStart();
  TaskDestroy(select->arrowsTask);
  TaskDestroy(select->coursesTask);
  TaskDestroy(gCurTask);
}

/** TaskDestructor_8063910, 0x080638DC: the screen gone, with nothing of its own to free. */
void TaskDestructor_8063910(struct Task *t) {
}

/** Task_8063914, 0x080638E0: the screen's second task, which draws nothing. */
void Task_8063914(void) {
}
