// The task list of Sonic Advance's engine: every screen and object of the game is a task, run once a frame in the
// order of its priority, with memory of its own from a small heap in the fast work memory.
#include "task.h"
#include "time.h"

/** TasksInit, 0x080014A8: an empty list between its two ends, every slot free, and the tasks' memory one free stretch. */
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
    if (i == MAX_TASKS - 1) TIME(0x080014A8, 0x080014E0, 0x080014D9, IW, IW, IW, DMA3, IW);
    else if (i != 0) TIME(0x080014D8, 0x080014E0, 0x080014D9, IW);
    else TIME(0x080014D8, 0x080014E4, 0x08001931, IW);
  }
#endif

  cur = TaskGetNextSlot();
  if (cur == NULL) return FALSE;
  cur->main = CODE(TaskMainDummy1);
  cur->priority = 0;
  cur->flags = 0;
  cur->parent = 0;
  cur->prev = 0;
  TIME(0x080014E6, 0x080014FC, 0x08001931, IW, IW, IW, IW, IW);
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
  gEmptyTask.data = gUnknown_0300642C;

  gIwramHeap.next = 0;
  gIwramHeap.size = 0x2204;
  TIME(0x080014FE, 0x0800153C, 0x0800157F, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  TIME(0x0800157E, 0x08001584, 0x080006B1);
  return TRUE;
}

/** TaskCreate, 0x08001588: a task after every task of the same or a lower priority, or the empty task when all are taken. */
struct Task *TaskCreate(TaskMain main, u16 dataSize, u16 priority, u16 flags, TaskDestructor dtor) {
  struct Task *slow;
  struct Task *task = NULL;

#ifndef MATCHING
  if (gNumTasks >= MAX_TASKS) {
    TIME(0x08001588, 0x080015A0, 0x080015B1, IW);
    TIME(0x080015B0, 0x080015B6, 0x08001613);
  }
#endif
  if (gNumTasks < MAX_TASKS) {
    struct Task *slot = gTaskPtrs[gNumTasks];
    gNumTasks++;
    task = slot;
    TIME(0x08001588, slot != NULL ? 0x080015B2 : 0x080015B6, slot != NULL ? 0x080015D1 : 0x08001613, IW, IW, IW);
  }
#ifndef MATCHING
  if (task == NULL) TIME(0x08001612, 0x08001616, BACK);
#endif
  if (task == NULL) return &gEmptyTask;

  task->main = main;
  task->dtor = dtor;
  task->priority = priority;
  task->flags = flags;
  TIME(0x080015D0, 0x080015E0, 0x08001781, IW, IW, IW, IW);
  task->data = (u32)IwramMalloc(dataSize);
  task->parent = (u32)gCurTask;

  slow = gTaskPtrs[0];
#ifndef MATCHING
  if (TASK_AT(slow->next) == TASK_AT(0)) TIME(0x080015E2, 0x080015F8, 0x08001611, IW, IW, IW, IW, IW);
#endif
  while (TASK_AT(slow->next) != TASK_AT(0)) {
    struct Task *fast = TASK_AT(slow->next);
#ifndef MATCHING
    // the first task after the list's first end is looked at in the run that comes back from IwramMalloc, and each
    // after it in a run of its own; one that comes before the new task ends the run there
    if (fast->priority > priority) {
      if (slow == gTaskPtrs[0]) TIME(0x080015E2, 0x08001600, 0x080015C5, IW, IW, IW, IW, IW, IW);
      else TIME(0x080015FA, 0x08001600, 0x080015C5, IW);
    } else if (slow == gTaskPtrs[0]) {
      TIME(0x080015E2, 0x0800160E, fast->next != 0 ? 0x080015FB : 0x08001611, IW, IW, IW, IW, IW, IW, IW);
    } else {
      TIME(0x080015FA, 0x0800160E, fast->next != 0 ? 0x080015FB : 0x08001611, IW, IW);
    }
#endif
    if (fast->priority > priority) {
      fast->prev = (u32)task;
      task->next = slow->next;
      task->prev = (u32)slow;
      slow->next = (u32)task;
      TIME(0x080015C4, 0x080015CE, 0x08001611, IW, IW, IW, IW, IW);
      break;
    }
    slow = fast;
  }
  TIME(0x08001610, 0x08001616, BACK);
  return task;
}

/** TaskDestroy, 0x08001620: takes a task out of the list, unless it may not be destroyed or is one of the list's ends. */
void TaskDestroy(struct Task *task) {
#ifndef MATCHING
  if (task->flags & TASK_DESTROY_DISABLED) {
    TIME(0x08001620, 0x08001630, 0x08001697, IW);
    TIME(0x08001696, 0x0800169A, BACK);
  }
#endif
  if (!(task->flags & TASK_DESTROY_DISABLED)) {
    struct Task *prev = TASK_AT(task->prev);
    struct Task *next = TASK_AT(task->next);
#ifndef MATCHING
    if (prev == TASK_AT(0)) {
      TIME(0x08001620, 0x08001640, 0x08001697, IW, IW, IW);
      TIME(0x08001696, 0x0800169A, BACK);
    } else if (next == TASK_AT(0)) {
      TIME(0x08001620, 0x08001644, 0x08001697, IW, IW, IW);
      TIME(0x08001696, 0x0800169A, BACK);
    }
#endif
    if (prev != TASK_AT(0) && next != TASK_AT(0)) {
#ifdef MATCHING
      if (task->dtor != NULL) CALL(task->dtor)(task);
#else
      if (task->dtor != NULL) {
        TIME(0x08001620, 0x08001650, 0x08099849, IW, IW, IW, IW);
        TIME(0x08099848, 0x08099848, (u32)task->dtor);
        CALL(task->dtor)(task);
      } else {
        TIME(0x08001620, 0x0800164A, 0x08001653, IW, IW, IW, IW);
      }
#endif
#ifndef MATCHING
      if (task == gNextTask) TIME(0x08001652, 0x08001660, 0x08001663, IW, IW, IW, IW);
      else TIME(0x08001652, 0x0800165A, 0x08001663, IW, IW);
#endif
      if (task == gNextTask) gNextTask = TASK_AT(task->next);
      prev = TASK_AT(task->prev);
      next = TASK_AT(task->next);
      prev->next = (u32)next;
      next->prev = (u32)prev;
#ifndef MATCHING
      if (task->data != 0) TIME(0x08001662, 0x08001676, 0x080017E9, IW, IW, IW, IW);
      else TIME(0x08001662, 0x08001670, 0x08001679, IW, IW, IW, IW);
#endif
      if (task->data != 0) IwramFree(NODE_AT(task->data));
      gTaskPtrs[--gNumTasks] = task;
      task->parent = 0;
      task->prev = 0;
      task->main = CODE(TaskMainDummy3);
      task->priority = 0;
      task->flags = 0;
      task->data = 0;
      TIME(0x08001678, 0x0800169A, BACK, IW, IW, IW, IW, IW, IW, IW, IW, IW);
    }
  }
}

/** TasksExec, 0x080016AC: runs every task once, in order, and only those that run while paused when the game is paused. */
void TasksExec(void) {
  gCurTask = gTaskPtrs[0];
  if (!(gFlags & FLAGS_PAUSED)) {
    while (gCurTask != TASK_AT(0)) {
      gNextTask = TASK_AT(gCurTask->next);
#ifdef MATCHING
      if (!(gCurTask->flags & TASK_INACTIVE)) CALL(gCurTask->main)();
      gCurTask = gNextTask;
      if (gExecSoundMain != 0) {
        m4aSoundMain();
        gExecSoundMain = 0;
      }
#else
      // (timed for tasks that run, with no sound asked for in the middle)
      if (!(gCurTask->flags & TASK_INACTIVE)) {
        if (gCurTask == gTaskPtrs[0]) TIME(0x080016AC, 0x080016EE, 0x08099845, IW, IW, IW, IW, IW, IW, IW, IW);
        else TIME(0x080016D8, 0x080016EE, 0x08099845, IW, IW, IW, IW, IW);
        TIME(0x08099844, 0x08099844, (u32)gCurTask->main);
        CALL(gCurTask->main)();
        gCurTask = gNextTask;
        if (gExecSoundMain == 0) {
          TIME(0x080016F0, 0x080016FA, 0x08001705, IW, IW, IW);
          if (gCurTask != TASK_AT(0)) TIME(0x08001704, 0x08001708, 0x080016D9, IW);
          else TIME(0x08001704, 0x0800170E, 0x08001765, IW);
        }
      } else {
        if (gCurTask == gTaskPtrs[0]) TIME(0x080016AC, 0x080016E8, 0x080016F1, IW, IW, IW, IW, IW, IW, IW);
        else TIME(0x080016D8, 0x080016E8, 0x080016F1, IW, IW, IW, IW);
        gCurTask = gNextTask;
        if (gExecSoundMain == 0) {
          TIME(0x080016F0, 0x080016FA, 0x08001705, IW, IW, IW);
          if (gCurTask != TASK_AT(0)) TIME(0x08001704, 0x08001708, 0x080016D9, IW);
          else TIME(0x08001704, 0x0800170E, 0x08001765, IW);
        }
      }
      if (gExecSoundMain != 0) {
        m4aSoundMain();
        gExecSoundMain = 0;
      }
#endif
    }
#ifndef MATCHING
    TIME(0x08001764, 0x08001776, BACK, IW, IW);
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

/** IwramMalloc, 0x08001780: the first free stretch of the tasks' memory that holds `size` bytes, or NULL. */
void *IwramMalloc(u16 size) {
  struct IwramNode *cur, *rest, *following;
  u16 words = size;

  words = (words + 3) >> 2;
#ifndef MATCHING
  if (words == 0) {
    TIME(0x08001780, 0x0800178C, 0x080017E1);
    TIME(0x080017E0, 0x080017E6, BACK);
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
        TIME(cur == &gIwramHeap ? 0x08001780 : 0x0800179A, 0x080017A8, 0x080017C3, IW);
        TIME(0x080017C2, 0x080017C2, 0x080017C5);
        cur->size = -words;
        TIME(0x080017C4, 0x080017C8, 0x080017E3, IW);
        TIME(0x080017E2, 0x080017E6, BACK);
        return cur->space;
      }
      if ((s16)(words + 4) <= cur->size) {
        rest = (struct IwramNode *)((u8 *)cur + words);
        TIME(cur == &gIwramHeap ? 0x08001780 : 0x0800179A, 0x080017B6, 0x080017B9, IW, IW);
        rest->next = cur->next;
        TIME(0x080017B8, 0x080017BC, 0x080017BF, IW, IW);
        rest->size = cur->size - words;
        TIME(0x080017BE, 0x080017BE, 0x080017C1, IW);
        cur->next = (u32)rest;
        TIME(0x080017C0, 0x080017C2, 0x080017C5, IW);
        cur->size = -words;
        TIME(0x080017C4, 0x080017C8, 0x080017E3, IW);
        TIME(0x080017E2, 0x080017E6, BACK);
        return cur->space;
      }
    }
    TIME(cur == &gIwramHeap ? 0x08001780 : 0x0800179A, (s16)words > cur->size ? 0x080017A4 : 0x080017B2,
         0x080017D1, IW);
    following = NODE_AT(cur->next);
    TIME(0x080017D0, following == NODE_AT(0) ? 0x080017DA : 0x080017DE,
         following == NODE_AT(0) ? 0x080017E1 : 0x0800179B, IW);
#ifndef MATCHING
    if (following == NODE_AT(0)) TIME(0x080017E0, 0x080017E6, BACK);
#endif
    if (following == NODE_AT(0)) return NULL;
    cur = following;
  }
}

/** IwramFree, 0x080017E8: frees a stretch of the tasks' memory and joins it to the free stretches beside it. */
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
  TIME(0x080017E8, 0x080017F4, node == slow ? 0x08001805 : 0x080017F7);
#endif
  if (node != slow) {
#ifndef MATCHING
    TIME(0x080017F6, 0x080017F8, 0x080017FB);
#endif
    do {
      slow = fast;
      fast = NODE_AT(slow->next);
      TIME(0x080017FA, 0x08001802, node != fast ? 0x080017FB : 0x08001805, IW);
    } while (node != fast);
  }
#ifndef MATCHING
  TIME(0x08001804, 0x0800180C, node->size < 0 ? 0x0800180F : 0x08001813, IW, IW);
#endif
  if (node->size < 0) {
    node->size = -node->size;
    TIME(0x0800180E, 0x08001810, 0x08001813, IW);
  }

#ifndef MATCHING
  TIME(0x08001812, 0x0800181A,
       (struct IwramNode *)((u8 *)slow + slow->size) == node ? 0x0800181D : 0x08001833, IW);
#endif
  if ((struct IwramNode *)((u8 *)slow + slow->size) == node) {
    // its size read once as it's added, before its sign is tested, as the original reads it
    u16 size = slow->size;

#ifndef MATCHING
    TIME(0x0800181C, 0x08001824, slow->size > 0 ? 0x08001827 : 0x08001833, IW, IW);
#endif
    if (slow->size > 0) {
      slow->next = fast->next;
      slow->size = size + node->size;
      node = slow;
      TIME(0x08001826, 0x08001830, 0x08001833, IW, IW, IW, IW);
    }
  }
  fast = (struct IwramNode *)((u8 *)node + node->size);
#ifndef MATCHING
  TIME(0x08001832, 0x08001842, fast == NODE_AT(node->next) ? 0x08001845 : 0x08001859, IW, IW);
#endif
  if (fast == NODE_AT(node->next)) {
#ifndef MATCHING
    TIME(0x08001844, 0x0800184C, fast->size > 0 ? 0x0800184F : 0x08001859, IW, IW);
#endif
    if (fast->size > 0) {
      node->size += fast->size;
      node->next = fast->next;
      TIME(0x0800184E, 0x08001856, 0x08001859, IW, IW, IW, IW);
    }
  }
  TIME(0x08001858, 0x0800185C, BACK);
}

/** 0x08001864: moves each taken stretch of the tasks' memory down over the free one before it, and points its task at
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

/** TaskGetNextSlot, 0x08001930: a free task, or NULL when all 128 are taken. */
struct Task *TaskGetNextSlot(void) {
  struct Task *slot;
  if (gNumTasks >= MAX_TASKS) return NULL;
  slot = gTaskPtrs[gNumTasks++];
  TIME(0x08001930, 0x08001944, 0x08001953, IW, IW, IW);
  TIME(0x08001952, 0x08001952, BACK);
  return slot;
}

/** TasksDestroyInPriorityRange, 0x08001954: destroys the tasks from the first of priority `lowest` or more, up to one of `highest` or more. */
void TasksDestroyInPriorityRange(u16 lowest, u16 highest) {
  struct Task *task, *cur = gTaskPtrs[0];
  u16 offset = (u32)gTaskPtrs[0];
  u16 priority;

  TIME(0x08001954, 0x08001966, offset != 0 ? 0x08001969 : 0x080019AD, IW, IW);
  while (offset != 0) {
    priority = cur->priority;
    TIME(0x08001968, 0x0800196C, priority >= lowest ? 0x0800196F : 0x080019A1, IW);
    if (priority >= lowest) {
      do {
        TIME(0x0800196E, 0x08001970, priority >= highest ? 0x080019AD : 0x08001973);
        if (priority >= highest) {
          TIME(0x080019AC, 0x080019B0, BACK);
          return;
        }
        task = cur;
        cur = TASK_AT(task->next);
#ifndef MATCHING
        TIME(0x08001972, 0x08001982, task == gTaskPtrs[0] ? 0x08001991 : 0x08001985, IW, IW);
        if (task != gTaskPtrs[0]) {
          TIME(0x08001984, 0x08001988, task == gTaskPtrs[1] ? 0x08001991 : 0x0800198B, IW);
          if (task != gTaskPtrs[1]) {
            TIME(0x0800198A, 0x0800198E, 0x08001621);
          }
        }
#endif
        if (task != gTaskPtrs[0] && task != gTaskPtrs[1]) TaskDestroy(task);
        TIME(0x08001990, 0x08001996, cur == TASK_AT(0) ? 0x080019AD : 0x08001999);
        if (cur == TASK_AT(0)) {
          TIME(0x080019AC, 0x080019B0, BACK);
          return;
        }
        priority = cur->priority;
        TIME(0x08001998, 0x0800199A, 0x0800196F, IW);
      } while (1);
    }
    offset = cur->next;
    cur = TASK_AT(offset);
    TIME(0x080019A0, 0x080019AA, offset != 0 ? 0x08001969 : 0x080019AD, IW);
  }
  TIME(0x080019AC, 0x080019B0, BACK);
}

/** 0x080019B4: what the list's first end runs. */
void TaskMainDummy1(void) { TIME(0x080019B4, 0x080019B4, BACK); }

/** 0x080019B8: what the list's last end runs. */
void TaskMainDummy2(void) { TIME(0x080019B8, 0x080019B8, BACK); }

/** 0x080019BC: what a destroyed task is left with. */
void TaskMainDummy3(void) {}
