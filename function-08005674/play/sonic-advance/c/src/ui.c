// The screens of menus' graphics.
#include "ui.h"
#include "time.h"

/** 0x080535C8, sub_80535FC: once, a free list of ten entries and the stack's task, with its stack emptied. */
void sub_80535FC(void) {
  s32 i;

#ifndef MATCHING
  if (gTask_03006240 != NULL) TIME(0x080535C8, 0x080535D2, 0x0805361F, IW);
#endif
  if (gTask_03006240 == NULL) {
    // the list's entries: the console's compiler turns this loop around and links them from the last down, which the
    // kit's compiler doesn't, so the Dreamport's says so, as a frame can end in the middle of it
#ifdef MATCHING
    for (i = 0; i < 9; i++) gUnknown_03006250[i].next = &gUnknown_03006250[i + 1];
#else
    for (i = 8; i >= 0; i--) {
      gUnknown_03006250[i].next = &gUnknown_03006250[i + 1];
      if (i == 8) TIME(0x080535C8, 0x080535F4, 0x080535ED, IW, IW);
      else if (i != 0) TIME(0x080535EC, 0x080535F4, 0x080535ED, IW);
    }
#endif
    gUnknown_03006250[9].next = NULL;
    gUnknown_030063F0 = gUnknown_03006250;
    gUnknown_030063C0 = NULL;
    TIME(0x080535EC, 0x08053614, 0x08001589, IW, IW, IW, IW);
    gTask_03006240 = TaskCreate(CODE(Task_80536D4), sizeof(struct Task_3006240), 0x1800, 0, CODE(TaskDestructor_80536D8));
    TIME(0x08053616, 0x0805361C, 0x08053641, IW);
    UiGfxStackInit();
  }
  TIME(0x0805361E, 0x08053624, BACK);
}

/** UiGfxStackInit, 0x08053640: every entry of the stack free, each naming the next. */
u16 UiGfxStackInit(void) {
  struct Task_3006240 *strc = TASK_DATA(gTask_03006240);
  struct GfxSubstruct *curr = &strc->gfxList[0];
  struct GfxSubstruct *next = &strc->gfxList[1];
  u16 offset;
  s32 i;

#ifdef MATCHING
  for (i = 0; i < 14; curr++, next++, i++) curr->next = next;
#else
  for (i = 0; i < 14; curr++, next++, i++) {
    curr->next = next;
    if (i == 0) TIME(0x08053640, 0x0805365A, 0x08053651, IW, IW, IW);
    else if (i != 13) TIME(0x08053650, 0x0805365A, 0x08053651, IW);
  }
#endif
  curr->next = next;

  offset = gTask_03006240->data;
  strc = TASK_DATA(gTask_03006240);
  strc->first = &strc->gfxList[0];
  TIME(0x08053650, 0x0805366C, BACK, IW, IW, IW, IW, IW);
  return offset;
}

/** 0x0805367C, UiGfxStackPop: the stack's next free entry's tiles, or NULL when none is left. */
struct GraphicsData *UiGfxStackPop(void) {
  struct Task_3006240 *strc = TASK_DATA(gTask_03006240);
  struct GfxSubstruct *curr;

  curr = strc->first;
#ifndef MATCHING
  if (curr != NULL) TIME(0x0805367C, 0x0805368A, 0x08053699, IW, IW, IW);
  else {
    TIME(0x0805367C, 0x0805368E, 0x0805369F, IW, IW, IW);
    TIME(0x0805369E, 0x0805369E, BACK);
  }
#endif
  if (curr != NULL) strc->first = curr->next;
  else return NULL;
  TIME(0x08053698, 0x0805369E, BACK, IW, IW);
  return &curr->graphics;
}

/** 0x080536A0, Task_80536D4: the stack's task does nothing each frame. */
void Task_80536D4(void) { TIME(0x080536A0, 0x080536A0, BACK); }

/** 0x080536A4, TaskDestructor_80536D8: the stack is gone with its task. */
void TaskDestructor_80536D8(struct Task *t) {
  gTask_03006240 = NULL;
  TIME(0x080536A4, 0x080536AA, BACK, IW);
}
