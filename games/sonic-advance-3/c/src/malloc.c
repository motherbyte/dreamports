// The heap in the slow work memory and the heap of the sprites' tiles.
#include "malloc.h"
#include "time.h"

/** EwramInitHeap, 0x080C673C: the slow work memory's heap as one free stretch. */
void EwramInitHeap(void) {
  struct EwramNode *root = (struct EwramNode *)gEwramHeap;

  root->next = NULL;
  root->state = EWRAM_HEAP_SIZE;
  TIME(0x080C673C, 0x080C6746, BACK, EW, EW);
}

/** EwramMalloc, 0x080C6750: allocates `req` bytes from the slow work memory's heap, rounded up to words, or returns
 *  gVramHeapNone if no free stretch fits. */
void *EwramMalloc(u32 req) {
  struct EwramNode *cur, *next, *following;
  s32 words = req;

  words = (req + 3) / 4;
  TIME(0x080C6750, 0x080C675A, words == 0 ? 0x080C67A7 : 0x080C675D);
  if (words == 0) {
    TIME(0x080C67A6, 0x080C67AC, BACK, EW);
    return gVramHeapNone;
  }
  words = words * 4 + sizeof(struct EwramNode);
  cur = (struct EwramNode *)gEwramHeap;
  TIME(0x080C675C, 0x080C6762, 0x080C6765);

  while (1) {
    TIME(0x080C6764, 0x080C6768, (u32)words <= (u32)cur->state ? 0x080C676B : 0x080C679D, EW);
    if ((u32)words <= (u32)cur->state) {
      TIME(0x080C676A, 0x080C676C, words == cur->state ? 0x080C676F : 0x080C677D);
      if (words == cur->state) {
        cur->state = -words;
        TIME(0x080C676E, 0x080C6776, 0x080C67AB, EW);
        TIME(0x080C67AA, 0x080C67AC, BACK);
        return cur->space;
      }
      TIME(0x080C677C, 0x080C6782, words + (s32)sizeof(struct EwramNode) <= cur->state ? 0x080C6785 : 0x080C679D);
      if (words + (s32)sizeof(struct EwramNode) <= cur->state) {
        next = (struct EwramNode *)((u8 *)cur + words);
        next->next = cur->next;
#ifdef MATCHING
        ++cur, --cur; // read again here, as the original reads it
#endif
        next->state = cur->state - words;
        cur->next = next;
        cur->state = -words;
        TIME(0x080C6784, 0x080C679A, 0x080C67AB, EW, EW, EW, EW, EW, EW);
        TIME(0x080C67AA, 0x080C67AC, BACK);
        return cur->space;
      }
    }
    following = cur->next;
    TIME(0x080C679C, 0x080C67A0, following == NULL ? 0x080C67A7 : 0x080C67A3, EW);
    if (following == NULL) {
      TIME(0x080C67A6, 0x080C67AC, BACK, EW);
      return gVramHeapNone;
    }
    cur = following;
    TIME(0x080C67A2, 0x080C67A4, 0x080C6765);
  }
}

/** EwramFree, 0x080C67B4: gives back a stretch EwramMalloc gave, joined with the free stretch before it and the one
 *  after it where they touch. Nothing, and what EwramMalloc gives when none fits, give back nothing. */
void EwramFree(void *p) {
  struct EwramNode *node, *slow, *fast, *tmp;

  TIME(0x080C67B4, 0x080C67BA, p ? 0x080C67BD : 0x080C6811);
  if (p) {
    TIME(0x080C67BC, 0x080C67C2, gVramHeapNone == p ? 0x080C6811 : 0x080C67C5, EW);
  }
  if (p && gVramHeapNone != p) {
    node = (struct EwramNode *)((u8 *)p - sizeof(struct EwramNode));

    // the stretch before it in the list
    slow = fast = (struct EwramNode *)gEwramHeap;
    TIME(0x080C67C4, 0x080C67CC, node == fast ? 0x080C67D7 : 0x080C67CF);
    while (node != fast) {
      slow = fast;
      fast = fast->next;
      TIME(0x080C67CE, 0x080C67D4, node != fast ? 0x080C67CF : 0x080C67D7, EW);
    }

    TIME(0x080C67D6, 0x080C67DA, node->state < 0 ? 0x080C67DD : 0x080C67E1, EW);
    if (node->state < 0) {
      node->state = -node->state;
      TIME(0x080C67DC, 0x080C67DE, 0x080C67E1, EW);
    }

    // joined with the stretch before it, where that one is free and ends where it starts
    TIME(0x080C67E0, 0x080C67E6, (struct EwramNode *)((u8 *)slow + slow->state) == node ? 0x080C67E9 : 0x080C67F9,
         EW);
    if ((struct EwramNode *)((u8 *)slow + slow->state) == node) {
      TIME(0x080C67E8, 0x080C67EA, slow->state > 0 ? 0x080C67ED : 0x080C67F9);
    }
    if ((struct EwramNode *)((u8 *)slow + slow->state) == node && slow->state > 0) {
      slow->next = fast->next;
      slow->state += node->state;
      node = slow;
      TIME(0x080C67EC, 0x080C67F6, 0x080C67F9, EW, EW, EW, EW);
    }

    // and with the one after it, where that one is free and starts where it ends
    tmp = (struct EwramNode *)((u8 *)node + node->state);
    TIME(0x080C67F8, 0x080C6800, tmp == node->next ? 0x080C6803 : 0x080C6811, EW, EW);
    if (tmp == node->next) {
      TIME(0x080C6802, 0x080C6806, tmp->state > 0 ? 0x080C6809 : 0x080C6811, EW);
    }
    if (tmp == node->next && tmp->state > 0) {
      node->state += tmp->state;
      node->next = tmp->next;
      TIME(0x080C6808, 0x080C680E, 0x080C6811, EW, EW, EW);
    }
  }
  TIME(0x080C6810, 0x080C6814, BACK);
}

/** VramResetHeapState, 0x080C2F54: every stretch of the sprites' tiles free. */
void VramResetHeapState(void) {
  DMA3_FILL16(0, gVramHeapState, sizeof(gVramHeapState));
  TIME(0x080C2F54, 0x080C2F6E, BACK, IW, DMA3);
}

/** VramMalloc, 0x080C2E9C: the first run of free stretches of the sprites' tiles that holds `numTiles`, taken, or
 *  the heap's none when there's no such run. */
void *VramMalloc(u32 numTiles) {
  u16 i, j;
  u32 count = numTiles;

  count = (count + 3) / 4;
#ifndef MATCHING
  if (gVramHeapMaxTileSlots / 4 == 0) TIME(0x080C2E9C, 0x080C2EB8, 0x080C2F3B, IW);
#endif
  for (i = 0; i < gVramHeapMaxTileSlots / 4; i++) {
#ifndef MATCHING
    // the first stretch is looked at in the run that starts the function, and each after it in a run of its own
    if (i == 0) {
      TIME(0x080C2E9C, gVramHeapState[i] == 0 ? 0x080C2ED6 : 0x080C2EC8,
           gVramHeapState[i] == 0 ? 0x080C2EEB : 0x080C2F21, IW, IW);
    } else {
      TIME(0x080C2EBE, gVramHeapState[i] == 0 ? 0x080C2ED6 : 0x080C2EC8,
           gVramHeapState[i] == 0 ? 0x080C2EEB : 0x080C2F21, IW);
    }
#endif
    if (gVramHeapState[i] == 0) {
      for (j = 0; j < count; j++) {
#ifndef MATCHING
        if (i + j >= gVramHeapMaxTileSlots / 4) {
          TIME(j == 0 ? 0x080C2EEA : 0x080C2EE4, 0x080C2EFC, 0x080C2F3F, IW, EW);
          TIME(0x080C2F3E, 0x080C2F4A, BACK);
        } else {
          TIME(j == 0 ? 0x080C2EEA : 0x080C2EE4, 0x080C2EF8, 0x080C2EFF, IW);
          TIME(0x080C2EFE, gVramHeapState[i + j] != 0 ? 0x080C2F0A : 0x080C2F06,
               gVramHeapState[i + j] != 0 ? 0x080C2F2B : 0x080C2EE5, IW);
        }
#endif
        if (i + j >= gVramHeapMaxTileSlots / 4) return gVramHeapNone;
        if (gVramHeapState[i + j] != 0) break;
      }
#ifndef MATCHING
      if (j == count) {
        TIME(j == 0 ? 0x080C2EEA : 0x080C2EE4, 0x080C2EEC, 0x080C2F09);
      } else {
        TIME(0x080C2F2A, 0x080C2F38, (u16)(i + 1) < gVramHeapMaxTileSlots / 4 ? 0x080C2EBF : 0x080C2F3B, IW);
      }
#endif
      if (j == count) {
        gVramHeapState[i] = count;
        TIME(0x080C2F08, 0x080C2F1A, 0x080C2F3F, IW, IW);
        TIME(0x080C2F3E, 0x080C2F4A, BACK);
        return gVramHeapStartAddr + i * VRAM_HEAP_SEGMENT_SIZE;
      }
    } else {
      i = (gVramHeapState[i] - 1) + i;
      TIME(0x080C2F20, 0x080C2F38, (u16)(i + 1) < gVramHeapMaxTileSlots / 4 ? 0x080C2EBF : 0x080C2F3B, IW);
    }
  }
  TIME(0x080C2F3A, 0x080C2F4A, BACK, EW);
  return gVramHeapNone;
}

/** VramFree, 0x080C2F7C: frees the tiles VramMalloc gave, by where they start. */
void VramFree(void *addr) {
  u16 segment;

  if (gVramHeapNone != addr) {
    segment = (u32)((u8 *)addr - gVramHeapStartAddr) / VRAM_HEAP_SEGMENT_SIZE;
#ifdef MATCHING
    gVramHeapState[segment] = 0;
#else
    // tiles before the heap's start, which a small bubble taken for a big one gives back (air_bubbles.c), come out 64 KB
    // of segments too far, where the console's work memory repeats: the same place as so many before the first
    gVramHeapState[(s16)segment] = 0;
#endif
    TIME(0x080C2F7C, 0x080C2F9E, BACK, EW, IW, IW);
  }
#ifndef MATCHING
  else {
    TIME(0x080C2F7C, 0x080C2F86, 0x080C2F9D, EW);
    TIME(0x080C2F9C, 0x080C2F9E, BACK);
  }
#endif
}
