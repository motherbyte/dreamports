// The task list of Sonic Advance 2's engine: every screen and object of the game is a task, run once a frame in the
// order of its priority, with memory of its own from a small heap in the fast work memory.
#include "task.h"
#include "time.h"

/** TasksInit, 0x08002504: an empty list between its two ends, every slot free, and the tasks' memory one free stretch. */
bool32 TasksInit(void) {
  struct Task *cur;
  s32 i;

  gCurTask = NULL;
  gNextTask = NULL;
  gNumTasks = 0;
  DMA3_FILL32(0, gTasks, 0x200);
  // every slot's task: the console's compiler turns this loop around and fills them from the last down, which the
  // kit's compiler doesn't, so the Dreamport's says so, as a frame of power-on ends in the middle of it
#ifdef MATCHING
  for (i = 0; i < MAX_TASKS; i++) gTaskPtrs[i] = &gTasks[i];
#else
  for (i = MAX_TASKS - 1; i >= 0; i--) {
    gTaskPtrs[i] = &gTasks[i];
    if (i == MAX_TASKS - 1) TIME(0x08002504, 0x0800253C, 0x08002535, IW, IW, IW, DMA3, IW);
    else if (i != 0) TIME(0x08002534, 0x0800253C, 0x08002535, IW);
    else TIME(0x08002534, 0x08002540, 0x080029A9, IW);
  }
#endif

  cur = TaskGetNextSlot();
  if (cur == NULL) return FALSE;
  cur->main = CODE(TaskMainDummy1);
  cur->priority = 0;
  cur->flags = 0;
  cur->parent = 0;
  cur->prev = 0;
  TIME(0x08002542, 0x08002558, 0x080029A9, IW, IW, IW, IW, IW);
  cur->next = (u32)TaskGetNextSlot();
  if (TASK_AT(cur->next) == TASK_AT(0)) return FALSE;
  TASK_AT(cur->next)->prev = (u32)cur;

  cur = TASK_AT(cur->next);
  cur->main = CODE(TaskMainDummy2);
  cur->priority = 0xFFFF;
  cur->flags = 0;
  cur->parent = 0;
  cur->next = 0;

  gEmptyTask.parent = 0;
  gEmptyTask.prev = 0;
  gEmptyTask.next = 0;
  gEmptyTask.data = gUnknown_03005BB4;

  gIwramHeap.next = 0;
  gIwramHeap.size = 0x2204;
  TIME(0x0800255A, 0x08002598, 0x080025DB, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  TIME(0x080025DA, 0x080025E0, 0x080016CD);
  return TRUE;
}

/** TaskCreate, 0x080025E4: a task after every task of the same or a lower priority, or the empty task when all are taken. */
struct Task *TaskCreate(TaskMain main, u16 dataSize, u16 priority, u16 flags, TaskDestructor dtor) {
  struct Task *slow;
  struct Task *task;

  do {} while (0);
  task = NULL;
  slow = NULL;
#ifndef MATCHING
  if (gNumTasks >= MAX_TASKS) {
    TIME(0x080025E4, 0x08002604, 0x08002615, IW);
    TIME(0x08002614, 0x0800261A, 0x08002683);
  }
#endif
  if (gNumTasks < MAX_TASKS) {
    struct Task *slot = gTaskPtrs[gNumTasks];
    gNumTasks++;
    task = slot;
    TIME(0x080025E4, slot != NULL ? 0x08002616 : 0x0800261A, slot != NULL ? 0x08002635 : 0x08002683, IW, IW, IW);
  }
#ifndef MATCHING
  if (task == NULL) TIME(0x08002682, 0x08002686, BACK);
#endif
  if (task == NULL) return &gEmptyTask;

  task->main = main;
  task->dtor = dtor;
  task->priority = priority;
  task->flags = flags;
  task->unk15 = 0;
  task->unk16 = 0;
  task->unk18 = 0;
  TIME(0x08002634, 0x0800264C, 0x080027F9, IW, IW, IW, IW, IW, IW, IW);
  task->data = (u32)IwramMalloc(dataSize);
  task->parent = (u32)gCurTask;

  slow = gTaskPtrs[0];
#ifndef MATCHING
  if (TASK_AT(slow->next) == TASK_AT(0)) TIME(0x0800264E, 0x08002664, 0x0800267D, IW, IW, IW, IW, IW);
#endif
  while (TASK_AT(slow->next) != TASK_AT(0)) {
    struct Task *fast = TASK_AT(slow->next);
#ifndef MATCHING
    // the first task after the list's first end is looked at in the run that comes back from IwramMalloc, and each
    // after it in a run of its own; one that comes before the new task ends the run there
    if (fast->priority > priority) {
      if (slow == gTaskPtrs[0]) TIME(0x0800264E, 0x0800266C, 0x08002629, IW, IW, IW, IW, IW, IW);
      else TIME(0x08002666, 0x0800266C, 0x08002629, IW);
    } else if (slow == gTaskPtrs[0]) {
      TIME(0x0800264E, 0x0800267A, fast->next != 0 ? 0x08002667 : 0x0800267D, IW, IW, IW, IW, IW, IW, IW);
    } else {
      TIME(0x08002666, 0x0800267A, fast->next != 0 ? 0x08002667 : 0x0800267D, IW, IW);
    }
#endif
    if (fast->priority > priority) {
      fast->prev = (u32)task;
      task->next = slow->next;
      task->prev = (u32)slow;
      slow->next = (u32)task;
      TIME(0x08002628, 0x08002632, 0x0800267D, IW, IW, IW, IW, IW);
      break;
    }
    slow = fast;
  }
  TIME(0x0800267C, 0x08002686, BACK);
  return task;
}

/** TaskDestroy, 0x08002690: takes a task out of the list, unless it may not be destroyed or is one of the list's ends. */
void TaskDestroy(struct Task *task) {
#ifndef MATCHING
  if (task->flags & TASK_DESTROY_DISABLED) {
    TIME(0x08002690, 0x080026A0, 0x0800270F, IW);
    TIME(0x0800270E, 0x08002712, BACK);
  }
#endif
  if (!(task->flags & TASK_DESTROY_DISABLED)) {
    struct Task *prev = TASK_AT(task->prev);
    struct Task *next = TASK_AT(task->next);
#ifndef MATCHING
    if (prev == TASK_AT(0)) {
      TIME(0x08002690, 0x080026B0, 0x0800270F, IW, IW, IW);
      TIME(0x0800270E, 0x08002712, BACK);
    } else if (next == TASK_AT(0)) {
      TIME(0x08002690, 0x080026B4, 0x0800270F, IW, IW, IW);
      TIME(0x0800270E, 0x08002712, BACK);
    }
#endif
    if (prev != TASK_AT(0) && next != TASK_AT(0)) {
#ifdef MATCHING
      if (task->dtor != NULL) CALL(task->dtor)(task);
#else
      if (task->dtor != NULL) {
        TIME(0x08002690, 0x080026C0, 0x080971B1, IW, IW, IW, IW);
        TIME(0x080971B0, 0x080971B0, (u32)task->dtor);
        CALL(task->dtor)(task);
      } else {
        TIME(0x08002690, 0x080026BA, 0x080026C3, IW, IW, IW, IW);
      }
#endif
#ifndef MATCHING
      if (task == gNextTask) TIME(0x080026C2, 0x080026D0, 0x080026D3, IW, IW, IW, IW);
      else TIME(0x080026C2, 0x080026CA, 0x080026D3, IW, IW);
#endif
      if (task == gNextTask) gNextTask = TASK_AT(task->next);
      prev = TASK_AT(task->prev);
      next = TASK_AT(task->next);
      prev->next = (u32)next;
      next->prev = (u32)prev;
#ifndef MATCHING
      if (task->data != 0) TIME(0x080026D2, 0x080026E6, 0x08002861, IW, IW, IW, IW);
      else TIME(0x080026D2, 0x080026E0, 0x080026E9, IW, IW, IW, IW);
#endif
      if (task->data != 0) IwramFree(NODE_AT(task->data));
      gTaskPtrs[--gNumTasks] = task;
      task->parent = 0;
      task->prev = 0;
      task->main = CODE(TaskMainDummy3);
      task->priority = 0;
      task->flags = 0;
      task->data = 0;
      task->unk15 = 0;
      task->unk16 = 0;
      task->unk18 = 0;
      TIME(0x080026E8, 0x08002712, BACK, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
    }
  }
}

/** TasksExec, 0x08002724: runs every task once, in order, and only those that run while paused when the game is paused. */
void TasksExec(void) {
  gCurTask = gTaskPtrs[0];
  if (!(gFlags & FLAGS_PAUSED)) {
    while (gCurTask != TASK_AT(0)) {
      gNextTask = TASK_AT(gCurTask->next);
      // (timed for tasks that run, with no sound asked for in the middle; its two calls are the same lines in both
      // builds, so what its registers hold at each is known for the console's stack)
      if (!(gCurTask->flags & TASK_INACTIVE)) {
#ifndef MATCHING
        if (gCurTask == gTaskPtrs[0]) TIME(0x08002724, 0x08002766, 0x080971AD, IW, IW, IW, IW, IW, IW, IW, IW);
        else TIME(0x08002750, 0x08002766, 0x080971AD, IW, IW, IW, IW, IW);
        TIME(0x080971AC, 0x080971AC, (u32)gCurTask->main);
#endif
        CALL(gCurTask->main)();
      }
#ifndef MATCHING
      else if (gCurTask == gTaskPtrs[0]) TIME(0x08002724, 0x08002760, 0x08002769, IW, IW, IW, IW, IW, IW, IW);
      else TIME(0x08002750, 0x08002760, 0x08002769, IW, IW, IW, IW);
#endif
      gCurTask = gNextTask;
#ifndef MATCHING
      if (gExecSoundMain == 0) {
        TIME(0x08002768, 0x08002772, 0x0800277D, IW, IW, IW);
        if (gCurTask != TASK_AT(0)) TIME(0x0800277C, 0x08002780, 0x08002751, IW);
        else TIME(0x0800277C, 0x08002786, 0x080027DD, IW);
      }
#endif
      if (gExecSoundMain != 0) {
        m4aSoundMain();
        gExecSoundMain = 0;
      }
    }
#ifndef MATCHING
    TIME(0x080027DC, 0x080027EE, BACK, IW, IW);
#endif
  } else {
    while (gCurTask != TASK_AT(0)) {
      gNextTask = TASK_AT(gCurTask->next);
      if ((gCurTask->flags & (TASK_INACTIVE | TASK_RUNS_PAUSED)) == TASK_RUNS_PAUSED) CALL(gCurTask->main)();
      gCurTask = gNextTask;
      if (gExecSoundMain != 0) {
        m4aSoundMain();
        gExecSoundMain = 0;
      }
    }
  }
  gCurTask = NULL;
  gNextTask = NULL;
}

/** IwramMalloc, 0x080027F8: the first free stretch of the tasks' memory that holds `size` bytes, or NULL. */
void *IwramMalloc(u16 size) {
  struct IwramNode *cur, *rest, *following;
  u16 words = size;

  words = (words + 3) >> 2;
#ifndef MATCHING
  if (words == 0) {
    TIME(0x080027F8, 0x08002804, 0x08002859);
    TIME(0x08002858, 0x0800285E, BACK);
  }
#endif
  if (words == 0) return NULL;
  words = words * 4 + 4;
  cur = &gIwramHeap;
  // each stretch is looked at in a run of its own, the first in the one that starts the function
  while (1) {
    if ((s16)words <= cur->size) {
      if ((s16)words == cur->size) {
        // each store starts a run of its own, as a frame can end between any two of them
        TIME(cur == &gIwramHeap ? 0x080027F8 : 0x08002812, 0x08002820, 0x0800283B, IW);
        TIME(0x0800283A, 0x0800283A, 0x0800283D);
        cur->size = -words;
        TIME(0x0800283C, 0x08002840, 0x0800285B, IW);
        TIME(0x0800285A, 0x0800285E, BACK);
        return cur->space;
      }
      if ((s16)(words + 4) <= cur->size) {
        rest = (struct IwramNode *)((u8 *)cur + words);
        TIME(cur == &gIwramHeap ? 0x080027F8 : 0x08002812, 0x0800282E, 0x08002831, IW, IW);
        rest->next = cur->next;
        TIME(0x08002830, 0x08002834, 0x08002837, IW, IW);
        rest->size = cur->size - words;
        TIME(0x08002836, 0x08002836, 0x08002839, IW);
        cur->next = (u32)rest;
        TIME(0x08002838, 0x0800283A, 0x0800283D, IW);
        cur->size = -words;
        TIME(0x0800283C, 0x08002840, 0x0800285B, IW);
        TIME(0x0800285A, 0x0800285E, BACK);
        return cur->space;
      }
    }
    TIME(cur == &gIwramHeap ? 0x080027F8 : 0x08002812, (s16)words > cur->size ? 0x0800281C : 0x0800282A,
         0x08002849, IW);
    following = NODE_AT(cur->next);
    TIME(0x08002848, following == NODE_AT(0) ? 0x08002852 : 0x08002856,
         following == NODE_AT(0) ? 0x08002859 : 0x08002813, IW);
#ifndef MATCHING
    if (following == NODE_AT(0)) TIME(0x08002858, 0x0800285E, BACK);
#endif
    if (following == NODE_AT(0)) return NULL;
    cur = following;
  }
}

/** IwramFree, 0x08002860: frees a stretch of the tasks' memory and joins it to the free stretches beside it. */
void IwramFree(void *space) {
  struct IwramNode *node = space, *fast;
  // the register only tells the console's compiler where to keep it, as the original does: the C is the same in both
#ifdef MATCHING
  register struct IwramNode *slow asm("r1");
#else
  struct IwramNode *slow;
#endif

  node--;
  slow = &gIwramHeap;
  fast = slow;
#ifndef MATCHING
  TIME(0x08002860, 0x0800286C, node == slow ? 0x0800287D : 0x0800286F);
#endif
  if (node != slow) {
#ifndef MATCHING
    TIME(0x0800286E, 0x08002870, 0x08002873);
#endif
    do {
      slow = fast;
      fast = NODE_AT(slow->next);
      TIME(0x08002872, 0x0800287A, node != fast ? 0x08002873 : 0x0800287D, IW);
    } while (node != fast);
  }
#ifndef MATCHING
  TIME(0x0800287C, 0x08002884, node->size < 0 ? 0x08002887 : 0x0800288B, IW, IW);
#endif
  if (node->size < 0) {
    node->size = -node->size;
    TIME(0x08002886, 0x08002888, 0x0800288B, IW);
  }

#ifndef MATCHING
  TIME(0x0800288A, 0x08002892,
       (struct IwramNode *)((u8 *)slow + slow->size) == node ? 0x08002895 : 0x080028AB, IW);
#endif
  if ((struct IwramNode *)((u8 *)slow + slow->size) == node) {
    // its size read once as it's added, before its sign is tested, as the original reads it
    u16 size = slow->size;

#ifndef MATCHING
    TIME(0x08002894, 0x0800289C, slow->size > 0 ? 0x0800289F : 0x080028AB, IW, IW);
#endif
    if (slow->size > 0) {
      slow->next = fast->next;
      slow->size = size + node->size;
      node = slow;
      TIME(0x0800289E, 0x080028A8, 0x080028AB, IW, IW, IW, IW);
    }
  }
  fast = (struct IwramNode *)((u8 *)node + node->size);
#ifndef MATCHING
  TIME(0x080028AA, 0x080028BA, fast == NODE_AT(node->next) ? 0x080028BD : 0x080028D1, IW, IW);
#endif
  if (fast == NODE_AT(node->next)) {
#ifndef MATCHING
    TIME(0x080028BC, 0x080028C4, fast->size > 0 ? 0x080028C7 : 0x080028D1, IW, IW);
#endif
    if (fast->size > 0) {
      node->size += fast->size;
      node->next = fast->next;
      TIME(0x080028C6, 0x080028CE, 0x080028D1, IW, IW, IW, IW);
    }
  }
  TIME(0x080028D0, 0x080028D4, BACK);
}

/** 0x080028DC: moves each taken stretch of the tasks' memory down over the free one before it, and points its task at
 *  where it now is. As the original has it: the stretch it leaves free names itself as the next. */
void IwramDefrag(void) {
  struct IwramNode *cur = &gIwramHeap;
  s32 freed;
  s32 i;
  u16 next;
  void *from;
  void *to;

  while (NODE_AT(cur->next) != NODE_AT(0)) {
    if (cur->size >= 0) {
#ifdef MATCHING
      cur->next += 0; // read again here, as the original reads it
#endif
      next = cur->next;
      if (NODE_AT(cur->next)->size >= 0) {
        cur->size += NODE_AT(cur->next)->size;
        cur->next = NODE_AT(cur->next)->next;
      } else {
        from = (void *)(cur->next + IWRAM_START + 4);
        to = cur->space;
        freed = cur->size;
        cur->size = NODE_AT(cur->next)->size;
#ifdef MATCHING
        ++next, --next; // kept in its register here, as the original keeps it
#endif
        cur->next = NODE_AT(next)->next;
        for (i = 0; i < MAX_TASKS; i++) {
          if (gTasks[i].data == (u16)(u32)from) {
            gTasks[i].data = (u32)to;
            break;
          }
        }
        DMA3_COPY32(from, to, cur->size + sizeof(struct IwramNode));
        {
          struct IwramNode *rest = (struct IwramNode *)((u8 *)cur + cur->size);
          rest->next = cur->next;
          rest->size = freed;
          cur = rest;
          cur->next = (u32)cur;
        }
      }
    } else {
      cur = NODE_AT(cur->next);
    }
  }
}

/** TaskGetNextSlot, 0x080029A8: a free task, or NULL when all 128 are taken. */
struct Task *TaskGetNextSlot(void) {
  if (gNumTasks >= MAX_TASKS) {
    TIME(0x080029A8, 0x080029B0, 0x080029C9, IW);
    TIME(0x080029C8, 0x080029CC, BACK);
    return NULL;
  } else {
    TIME(0x080029A8, 0x080029BE, 0x080029CB, IW, IW, IW);
    TIME(0x080029CA, 0x080029CC, BACK);
    return gTaskPtrs[gNumTasks++];
  }
}

/** TasksDestroyInPriorityRange, 0x080029D0: destroys the tasks from the first of priority `lowest` or more, up to one of `highest` or more. */
void TasksDestroyInPriorityRange(u16 lowest, u16 highest) {
  struct Task *task, *cur = gTaskPtrs[0];
  u16 offset = (u32)gTaskPtrs[0];
  u16 priority;

  TIME(0x080029D0, 0x080029E2, offset != 0 ? 0x080029E5 : 0x08002A29, IW, IW);
  while (offset != 0) {
    priority = cur->priority;
    TIME(0x080029E4, 0x080029E8, priority >= lowest ? 0x080029EB : 0x08002A1D, IW);
    if (priority >= lowest) {
      do {
        TIME(0x080029EA, 0x080029EC, priority >= highest ? 0x08002A29 : 0x080029EF);
        if (priority >= highest) {
          TIME(0x08002A28, 0x08002A2C, BACK);
          return;
        }
        task = cur;
        cur = TASK_AT(task->next);
#ifndef MATCHING
        TIME(0x080029EE, 0x080029FE, task == gTaskPtrs[0] ? 0x08002A0D : 0x08002A01, IW, IW);
        if (task != gTaskPtrs[0]) {
          TIME(0x08002A00, 0x08002A04, task == gTaskPtrs[1] ? 0x08002A0D : 0x08002A07, IW);
          if (task != gTaskPtrs[1]) {
            TIME(0x08002A06, 0x08002A0A, 0x08002691);
          }
        }
#endif
        if (task != gTaskPtrs[0] && task != gTaskPtrs[1]) TaskDestroy(task);
        TIME(0x08002A0C, 0x08002A12, cur == TASK_AT(0) ? 0x08002A29 : 0x08002A15);
        if (cur == TASK_AT(0)) {
          TIME(0x08002A28, 0x08002A2C, BACK);
          return;
        }
        priority = cur->priority;
        TIME(0x08002A14, 0x08002A16, 0x080029EB, IW);
      } while (1);
    }
    offset = cur->next;
    cur = TASK_AT(offset);
    TIME(0x08002A1C, 0x08002A26, offset != 0 ? 0x080029E5 : 0x08002A29, IW);
  }
  TIME(0x08002A28, 0x08002A2C, BACK);
}

/** 0x08002A30: what the list's first end runs. */
void TaskMainDummy1(void) { TIME(0x08002A30, 0x08002A30, BACK); }

/** 0x08002A34: what the list's last end runs. */
void TaskMainDummy2(void) { TIME(0x08002A34, 0x08002A34, BACK); }

/** 0x08002A38: what a destroyed task is left with. */
void TaskMainDummy3(void) {}
