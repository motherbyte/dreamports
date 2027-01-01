// The task list of Sonic Advance 3's engine: every screen and object of the game is a task, run once a frame in the
// order of its priority, with memory of its own from a small heap in the fast work memory.
#include "task.h"
#include "time.h"

/** TasksInit, 0x080BCA84: an empty list between its two ends, every slot free, and the tasks' memory one free stretch. */
bool32 TasksInit(void) {
  struct Task *cur;
  s32 i;

  gCurTask = NULL;
  gNextTask = NULL;
  gNumTasks = 0;
  gNextTaskToCheckForDestruction = NULL;
  DMA3_FILL32(0, gTasks, 0x200);
  // every slot's task: the console's compiler turns this loop around and fills them from the last down, which the
  // kit's compiler doesn't, so the Dreamport's says so, as a frame of power-on ends in the middle of it
#ifdef MATCHING
  for (i = 0; i < MAX_TASKS; i++) gTaskPtrs[i] = &gTasks[i];
#else
  for (i = MAX_TASKS - 1; i >= 0; i--) {
    gTaskPtrs[i] = &gTasks[i];
    if (i == MAX_TASKS - 1) TIME(0x080BCA84, 0x080BCAC0, 0x080BCAB9, IW, IW, IW, IW, DMA3, IW);
    else if (i != 0) TIME(0x080BCAB8, 0x080BCAC0, 0x080BCAB9, IW);
    else TIME(0x080BCAB8, 0x080BCAC4, 0x080BCF25, IW);
  }
#endif

  cur = TaskGetNextSlot();
  if (cur == NULL) return FALSE;
  cur->main = CODE(TaskMainDummy1);
  cur->priority = 0;
  cur->flags = 0;
  cur->parent = 0;
  cur->prev = 0;
  TIME(0x080BCAC6, 0x080BCADC, 0x080BCF25, IW, IW, IW, IW, IW);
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
  gEmptyTask.data = iwram_end;

  gIwramHeap.next = 0;
  gIwramHeap.size = 0x2204;
  TIME(0x080BCADE, 0x080BCB1C, 0x080BCB63, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  TIME(0x080BCB62, 0x080BCB68, BACK);
  return TRUE;
}

/** TaskCreate, 0x080BCB6C: a task after every task of the same or a lower priority, or the empty task when all are taken. */
struct Task *TaskCreate(TaskMain main, u16 dataSize, u16 priority, u16 flags, TaskDestructor dtor) {
  struct Task *slow;
  struct Task *task;

  do {} while (0);
  task = NULL;
  slow = NULL;
#ifndef MATCHING
  if (gNumTasks >= MAX_TASKS) {
    TIME(0x080BCB6C, 0x080BCB84, 0x080BCB95, IW);
    TIME(0x080BCB94, 0x080BCB9A, 0x080BCBF7);
  }
#endif
  if (gNumTasks < MAX_TASKS) {
    struct Task *slot = gTaskPtrs[gNumTasks];
    gNumTasks++;
    task = slot;
    TIME(0x080BCB6C, slot != NULL ? 0x080BCB96 : 0x080BCB9A, slot != NULL ? 0x080BCBB5 : 0x080BCBF7, IW, IW, IW);
  }
#ifndef MATCHING
  if (task == NULL) TIME(0x080BCBF6, 0x080BCBFA, BACK);
#endif
  if (task == NULL) return &gEmptyTask;

  task->main = main;
  task->dtor = dtor;
  task->priority = priority;
  task->flags = flags;
  TIME(0x080BCBB4, 0x080BCBC4, 0x080BCD75, IW, IW, IW, IW);
  task->data = (u32)IwramMalloc(dataSize);
  task->parent = (u32)gCurTask;

  slow = gTaskPtrs[0];
#ifndef MATCHING
  if (TASK_AT(slow->next) == TASK_AT(0)) TIME(0x080BCBC6, 0x080BCBDC, 0x080BCBF5, IW, IW, IW, IW, IW);
#endif
  while (TASK_AT(slow->next) != TASK_AT(0)) {
    struct Task *fast = TASK_AT(slow->next);
#ifndef MATCHING
    // the first task after the list's first end is looked at in the run that comes back from IwramMalloc, and each
    // after it in a run of its own; one that comes before the new task ends the run there
    if (fast->priority > priority) {
      if (slow == gTaskPtrs[0]) TIME(0x080BCBC6, 0x080BCBE4, 0x080BCBA9, IW, IW, IW, IW, IW, IW);
      else TIME(0x080BCBDE, 0x080BCBE4, 0x080BCBA9, IW);
    } else if (slow == gTaskPtrs[0]) {
      TIME(0x080BCBC6, 0x080BCBF2, fast->next != 0 ? 0x080BCBDF : 0x080BCBF5, IW, IW, IW, IW, IW, IW, IW);
    } else {
      TIME(0x080BCBDE, 0x080BCBF2, fast->next != 0 ? 0x080BCBDF : 0x080BCBF5, IW, IW);
    }
#endif
    if (fast->priority > priority) {
      fast->prev = (u32)task;
      task->next = slow->next;
      task->prev = (u32)slow;
      slow->next = (u32)task;
      TIME(0x080BCBA8, 0x080BCBB2, 0x080BCBF5, IW, IW, IW, IW, IW);
      break;
    }
    slow = fast;
  }
  TIME(0x080BCBF4, 0x080BCBFA, BACK);
  return task;
}

/** TaskDestroy, 0x080BCC04: takes a task out of the list, unless it may not be destroyed or is one of the list's ends. */
void TaskDestroy(struct Task *task) {
#ifndef MATCHING
  if (task->flags & TASK_DESTROY_DISABLED) {
    TIME(0x080BCC04, 0x080BCC14, 0x080BCC87, IW);
    TIME(0x080BCC86, 0x080BCC8A, BACK);
  }
#endif
  if (!(task->flags & TASK_DESTROY_DISABLED)) {
    struct Task *prev = TASK_AT(task->prev);
    struct Task *next = TASK_AT(task->next);
#ifndef MATCHING
    if (prev == TASK_AT(0)) {
      TIME(0x080BCC04, 0x080BCC24, 0x080BCC87, IW, IW, IW);
      TIME(0x080BCC86, 0x080BCC8A, BACK);
    } else if (next == TASK_AT(0)) {
      TIME(0x080BCC04, 0x080BCC28, 0x080BCC87, IW, IW, IW);
      TIME(0x080BCC86, 0x080BCC8A, BACK);
    }
#endif
    if (prev != TASK_AT(0) && next != TASK_AT(0)) {
#ifdef MATCHING
      if (task->dtor != NULL) CALL(task->dtor)(task);
#else
      if (task->dtor != NULL) {
        TIME(0x080BCC04, 0x080BCC34, 0x080C816D, IW, IW, IW, IW);
        TIME(0x080C816C, 0x080C816C, (u32)task->dtor);
        CALL(task->dtor)(task);
      } else {
        TIME(0x080BCC04, 0x080BCC2E, 0x080BCC37, IW, IW, IW, IW);
      }
#endif
#ifndef MATCHING
      if (task == gNextTask) TIME(0x080BCC36, 0x080BCC44, 0x080BCC47, IW, IW, IW, IW);
      else TIME(0x080BCC36, 0x080BCC3E, 0x080BCC47, IW, IW);
#endif
      if (task == gNextTask) gNextTask = TASK_AT(task->next);
      // (a task destroyed by another's own end, while a range of them is being destroyed)
#ifndef MATCHING
      if (task == gNextTaskToCheckForDestruction) TIME(0x080BCC46, 0x080BCC50, 0x080BCC53, IW, IW);
      else TIME(0x080BCC46, 0x080BCC4C, 0x080BCC53, IW);
#endif
      if (task == gNextTaskToCheckForDestruction) gNextTaskToCheckForDestruction = TASK_AT(task->next);
      prev = TASK_AT(task->prev);
      next = TASK_AT(task->next);
      prev->next = (u32)next;
      next->prev = (u32)prev;
#ifndef MATCHING
      if (task->data != 0) TIME(0x080BCC52, 0x080BCC66, 0x080BCDDD, IW, IW, IW, IW);
      else TIME(0x080BCC52, 0x080BCC60, 0x080BCC69, IW, IW, IW, IW);
#endif
      if (task->data != 0) IwramFree(NODE_AT(task->data));
      gTaskPtrs[--gNumTasks] = task;
      task->parent = 0;
      task->prev = 0;
      task->main = CODE(TaskMainDummy3);
      task->priority = 0;
      task->flags = 0;
      task->data = 0;
      TIME(0x080BCC68, 0x080BCC8A, BACK, IW, IW, IW, IW, IW, IW, IW, IW, IW);
    }
  }
}

/** TasksExec, 0x080BCCA0: runs every task once, in order, and only those that run while paused when the game is paused. */
void TasksExec(void) {
  gCurTask = gTaskPtrs[0];
  if (!(gFlags & FLAGS_PAUSED)) {
    while (gCurTask != TASK_AT(0)) {
      gNextTask = TASK_AT(gCurTask->next);
      // (timed for tasks that run, with no sound asked for in the middle; its two calls are the same lines in both
      // builds, so what its registers hold at each is known for the console's stack)
      if (!(gCurTask->flags & TASK_INACTIVE)) {
#ifndef MATCHING
        if (gCurTask == gTaskPtrs[0]) TIME(0x080BCCA0, 0x080BCCE2, 0x080C8169, IW, IW, IW, IW, IW, IW, IW, IW);
        else TIME(0x080BCCCC, 0x080BCCE2, 0x080C8169, IW, IW, IW, IW, IW);
        TIME(0x080C8168, 0x080C8168, (u32)gCurTask->main);
#endif
        CALL(gCurTask->main)();
      }
#ifndef MATCHING
      else if (gCurTask == gTaskPtrs[0]) TIME(0x080BCCA0, 0x080BCCDC, 0x080BCCE5, IW, IW, IW, IW, IW, IW, IW);
      else TIME(0x080BCCCC, 0x080BCCDC, 0x080BCCE5, IW, IW, IW, IW);
#endif
      gCurTask = gNextTask;
#ifndef MATCHING
      if (gExecSoundMain == 0) {
        TIME(0x080BCCE4, 0x080BCCEE, 0x080BCCF9, IW, IW, IW);
        if (gCurTask != TASK_AT(0)) TIME(0x080BCCF8, 0x080BCCFC, 0x080BCCCD, IW);
        else TIME(0x080BCCF8, 0x080BCD02, 0x080BCD59, IW);
      }
#endif
      if (gExecSoundMain != 0) {
        m4aSoundMain();
        gExecSoundMain = 0;
      }
    }
#ifndef MATCHING
    TIME(0x080BCD58, 0x080BCD6A, BACK, IW, IW);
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

/** IwramMalloc, 0x080BCD74: the first free stretch of the tasks' memory that holds `size` bytes, or NULL. */
void *IwramMalloc(u16 size) {
  struct IwramNode *cur, *rest, *following;
  u16 words = size;

  words = (words + 3) >> 2;
#ifndef MATCHING
  if (words == 0) {
    TIME(0x080BCD74, 0x080BCD80, 0x080BCDD5);
    TIME(0x080BCDD4, 0x080BCDDA, BACK);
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
        TIME(cur == &gIwramHeap ? 0x080BCD74 : 0x080BCD8E, 0x080BCD9C, 0x080BCDB7, IW);
        TIME(0x080BCDB6, 0x080BCDB6, 0x080BCDB9);
        cur->size = -words;
        TIME(0x080BCDB8, 0x080BCDBC, 0x080BCDD7, IW);
        TIME(0x080BCDD6, 0x080BCDDA, BACK);
        return cur->space;
      }
      if ((s16)(words + 4) <= cur->size) {
        rest = (struct IwramNode *)((u8 *)cur + words);
        TIME(cur == &gIwramHeap ? 0x080BCD74 : 0x080BCD8E, 0x080BCDAA, 0x080BCDAD, IW, IW);
        rest->next = cur->next;
        TIME(0x080BCDAC, 0x080BCDB0, 0x080BCDB3, IW, IW);
        rest->size = cur->size - words;
        TIME(0x080BCDB2, 0x080BCDB2, 0x080BCDB5, IW);
        cur->next = (u32)rest;
        TIME(0x080BCDB4, 0x080BCDB6, 0x080BCDB9, IW);
        cur->size = -words;
        TIME(0x080BCDB8, 0x080BCDBC, 0x080BCDD7, IW);
        TIME(0x080BCDD6, 0x080BCDDA, BACK);
        return cur->space;
      }
    }
    TIME(cur == &gIwramHeap ? 0x080BCD74 : 0x080BCD8E, (s16)words > cur->size ? 0x080BCD98 : 0x080BCDA6,
         0x080BCDC5, IW);
    following = NODE_AT(cur->next);
    TIME(0x080BCDC4, following == NODE_AT(0) ? 0x080BCDCE : 0x080BCDD2,
         following == NODE_AT(0) ? 0x080BCDD5 : 0x080BCD8F, IW);
#ifndef MATCHING
    if (following == NODE_AT(0)) TIME(0x080BCDD4, 0x080BCDDA, BACK);
#endif
    if (following == NODE_AT(0)) return NULL;
    cur = following;
  }
}

/** IwramFree, 0x080BCDDC: frees a stretch of the tasks' memory and joins it to the free stretches beside it. */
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
  TIME(0x080BCDDC, 0x080BCDE8, node == slow ? 0x080BCDF9 : 0x080BCDEB);
#endif
  if (node != slow) {
#ifndef MATCHING
    TIME(0x080BCDEA, 0x080BCDEC, 0x080BCDEF);
#endif
    do {
      slow = fast;
      fast = NODE_AT(slow->next);
      TIME(0x080BCDEE, 0x080BCDF6, node != fast ? 0x080BCDEF : 0x080BCDF9, IW);
    } while (node != fast);
  }
#ifndef MATCHING
  TIME(0x080BCDF8, 0x080BCE00, node->size < 0 ? 0x080BCE03 : 0x080BCE07, IW, IW);
#endif
  if (node->size < 0) {
    node->size = -node->size;
    TIME(0x080BCE02, 0x080BCE04, 0x080BCE07, IW);
  }

#ifndef MATCHING
  TIME(0x080BCE06, 0x080BCE0E,
       (struct IwramNode *)((u8 *)slow + slow->size) == node ? 0x080BCE11 : 0x080BCE27, IW);
#endif
  if ((struct IwramNode *)((u8 *)slow + slow->size) == node) {
    // its size read once as it's added, before its sign is tested, as the original reads it
    u16 size = slow->size;

#ifndef MATCHING
    TIME(0x080BCE10, 0x080BCE18, slow->size > 0 ? 0x080BCE1B : 0x080BCE27, IW, IW);
#endif
    if (slow->size > 0) {
      slow->next = fast->next;
      slow->size = size + node->size;
      node = slow;
      TIME(0x080BCE1A, 0x080BCE24, 0x080BCE27, IW, IW, IW, IW);
    }
  }
  fast = (struct IwramNode *)((u8 *)node + node->size);
#ifndef MATCHING
  TIME(0x080BCE26, 0x080BCE36, fast == NODE_AT(node->next) ? 0x080BCE39 : 0x080BCE4D, IW, IW);
#endif
  if (fast == NODE_AT(node->next)) {
#ifndef MATCHING
    TIME(0x080BCE38, 0x080BCE40, fast->size > 0 ? 0x080BCE43 : 0x080BCE4D, IW, IW);
#endif
    if (fast->size > 0) {
      node->size += fast->size;
      node->next = fast->next;
      TIME(0x080BCE42, 0x080BCE4A, 0x080BCE4D, IW, IW, IW, IW);
    }
  }
  TIME(0x080BCE4C, 0x080BCE50, BACK);
}

/** 0x080BCE58: moves each taken stretch of the tasks' memory down over the free one before it, and points its task at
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

/** TaskGetNextSlot, 0x080BCF24: a free task, or NULL when all 128 are taken. */
struct Task *TaskGetNextSlot(void) {
  if (gNumTasks >= MAX_TASKS) {
    TIME(0x080BCF24, 0x080BCF2C, 0x080BCF45, IW);
    TIME(0x080BCF44, 0x080BCF48, BACK);
    return NULL;
  } else {
    TIME(0x080BCF24, 0x080BCF3A, 0x080BCF47, IW, IW, IW);
    TIME(0x080BCF46, 0x080BCF48, BACK);
    return gTaskPtrs[gNumTasks++];
  }
}

/** TasksDestroyInPriorityRange, 0x080BCF4C: destroys the tasks from the first of priority `lowest` or more, up to one
 *  of `highest` or more. The next to look at is kept where TaskDestroy can move it on, as a task's own end can destroy
 *  others. */
void TasksDestroyInPriorityRange(u16 lowest, u16 highest) {
  struct Task *cur = gTaskPtrs[0];
  u16 offset = (u32)gTaskPtrs[0];
#ifdef MATCHING
  asm("" ::: "r5"); // a register the original keeps, and doesn't use until the tasks are destroyed
#endif

  TIME(0x080BCF4C, 0x080BCF60, offset != 0 ? 0x080BCF63 : 0x080BCFB9, IW, IW);
  while (offset != 0) {
    TIME(0x080BCF62, 0x080BCF66, cur->priority >= lowest ? 0x080BCF69 : 0x080BCFAD, IW);
    if (cur->priority >= lowest) {
      lowest = 0;
      TIME(0x080BCF68, 0x080BCF6A, 0x080BCF6D);
#ifndef MATCHING
      if (cur->priority >= highest) TIME(0x080BCF6C, 0x080BCF70, 0x080BCF9F, IW);
#endif
      while (cur->priority < highest) {
        gNextTaskToCheckForDestruction = TASK_AT(cur->next);
#ifndef MATCHING
        if (cur == gTaskPtrs[0]) TIME(0x080BCF6C, 0x080BCF82, 0x080BCF91, IW, IW, IW, IW);
        else if (cur == gTaskPtrs[1]) TIME(0x080BCF6C, 0x080BCF88, 0x080BCF91, IW, IW, IW, IW, IW);
        else TIME(0x080BCF6C, 0x080BCF8E, 0x080BCC05, IW, IW, IW, IW, IW);
#endif
        if (cur != gTaskPtrs[0] && cur != gTaskPtrs[1]) TaskDestroy(cur);
        cur = gNextTaskToCheckForDestruction;
        TIME(0x080BCF90, 0x080BCF9C, cur == TASK_AT(0) ? 0x080BCF9F : 0x080BCF6D, IW);
        if (cur == TASK_AT(0)) break;
#ifdef MATCHING
        ++cur;
        --cur;
        gNextTaskToCheckForDestruction += 0;
#else
        if (cur->priority >= highest) TIME(0x080BCF6C, 0x080BCF70, 0x080BCF9F, IW);
#endif
      }
      gNextTaskToCheckForDestruction = (struct Task *)(u32)lowest;
      TIME(0x080BCF9E, 0x080BCFA0, 0x080BCFBD, IW);
      TIME(0x080BCFBC, 0x080BCFC0, BACK);
      return;
    }
    offset = cur->next;
    cur = TASK_AT(offset);
    TIME(0x080BCFAC, 0x080BCFB6, offset != 0 ? 0x080BCF63 : 0x080BCFB9, IW);
  }
  gNextTaskToCheckForDestruction = NULL;
  TIME(0x080BCFB8, 0x080BCFC0, BACK, IW);
}

/** IwramActiveNodeTotalSize, 0x080BCFC4: how much of the tasks' memory is taken. */
s32 IwramActiveNodeTotalSize(void) {
  s32 size = 0;
  struct IwramNode *cur = &gIwramHeap;
  struct IwramNode *next;

  while (1) {
    if (cur->size < 0) size -= cur->size;
    next = NODE_AT(cur->next);
    if (next == NODE_AT(0)) break;
    cur = next;
  }
  return size;
}

/** TaskMainDummy1, 0x080BCFF0: what the list's first end runs. */
void TaskMainDummy1(void) { TIME(0x080BCFF0, 0x080BCFF0, BACK); }

/** TaskMainDummy2, 0x080BCFF4: what the list's last end runs. */
void TaskMainDummy2(void) { TIME(0x080BCFF4, 0x080BCFF4, BACK); }

/** TaskMainDummy3, 0x080BCFF8: what a destroyed task is left with. */
void TaskMainDummy3(void) {}
