// The heap in the slow work memory and the heap of the sprites' tiles.
#include "malloc.h"
#include "time.h"

/** EwramInitHeap, 0x08006A74: the slow work memory's heap as one free stretch. */
void EwramInitHeap(void) {
  struct EwramNode *root = (struct EwramNode *)gEwramHeap;

  root->next = NULL;
  root->state = EWRAM_HEAP_SIZE;
  TIME(0x08006A74, 0x08006A7E, BACK, EW, EW);
}

/** EwramMalloc, 0x08006A88: allocates `req` bytes from the slow work memory's heap, rounded up to words, or returns
 *  gVramHeapNone if no free stretch fits. */
void *EwramMalloc(u32 req) {
#ifdef MATCHING
  register struct EwramNode *cur asm("r3");
#else
  struct EwramNode *cur;
#endif
  struct EwramNode *next, *following;
  u32 words = req;

  words = (words + 3) >> 2;
  TIME(0x08006A88, 0x08006A90, words == 0 ? 0x08006ADF : 0x08006A93);
  if (words == 0) {
    TIME(0x08006ADE, 0x08006AE2, BACK, EW);
    return gVramHeapNone;
  }
  words = words * 4 + sizeof(struct EwramNode);
  cur = (struct EwramNode *)gEwramHeap;
  TIME(0x08006A92, 0x08006A98, 0x08006A9B);

  while (1) {
    TIME(0x08006A9A, 0x08006A9E, words <= (u32)cur->state ? 0x08006AA1 : 0x08006AD5, EW);
    if (words <= (u32)cur->state) {
      TIME(0x08006AA0, 0x08006AA2, (s32)words == cur->state ? 0x08006AA5 : 0x08006AB5);
      if ((s32)words == cur->state) {
        cur->state = -(s32)words;
        TIME(0x08006AA4, 0x08006AAC, 0x08006AE3, EW);
        TIME(0x08006AE2, 0x08006AE2, BACK);
        return cur->space;
      }
      TIME(0x08006AB4, 0x08006ABA, (s32)(words + sizeof(struct EwramNode)) <= cur->state ? 0x08006ABD : 0x08006AD5);
      if ((s32)(words + sizeof(struct EwramNode)) <= cur->state) {
        next = (struct EwramNode *)((u8 *)cur + words);
        next->next = cur->next;
        next->state = cur->state - words;
        cur->next = next;
        cur->state = -(s32)words;
        TIME(0x08006ABC, 0x08006AD2, 0x08006AE3, EW, EW, EW, EW, EW, EW);
        TIME(0x08006AE2, 0x08006AE2, BACK);
        return cur->space;
      }
    }
    following = cur->next;
    TIME(0x08006AD4, 0x08006AD8, following == NULL ? 0x08006ADF : 0x08006ADB, EW);
    if (following == NULL) {
      TIME(0x08006ADE, 0x08006AE2, BACK, EW);
      return gVramHeapNone;
    }
    cur = following;
    TIME(0x08006ADA, 0x08006ADC, 0x08006A9B);
  }
}

/** EwramFree, 0x08006AE8: gives back a stretch EwramMalloc gave, joined with the free stretch before it and the one
 *  after it where they touch. Nothing, and what EwramMalloc gives when none fits, give back nothing. */
void EwramFree(void *p) {
  struct EwramNode *node, *slow, *fast, *tmp;

  TIME(0x08006AE8, 0x08006AEE, p ? 0x08006AF1 : 0x08006B45);
  if (p) {
    TIME(0x08006AF0, 0x08006AF6, gVramHeapNone == p ? 0x08006B45 : 0x08006AF9, EW);
  }
  if (p && gVramHeapNone != p) {
    node = (struct EwramNode *)((u8 *)p - sizeof(struct EwramNode));

    // the stretch before it in the list
    slow = fast = (struct EwramNode *)gEwramHeap;
    TIME(0x08006AF8, 0x08006B00, node == fast ? 0x08006B0B : 0x08006B03);
    while (node != fast) {
      slow = fast;
      fast = fast->next;
      TIME(0x08006B02, 0x08006B08, node != fast ? 0x08006B03 : 0x08006B0B, EW);
    }

    TIME(0x08006B0A, 0x08006B0E, node->state < 0 ? 0x08006B11 : 0x08006B15, EW);
    if (node->state < 0) {
      node->state = -node->state;
      TIME(0x08006B10, 0x08006B12, 0x08006B15, EW);
    }

    // joined with the stretch before it, where that one is free and ends where it starts
    TIME(0x08006B14, 0x08006B1A, (struct EwramNode *)((u8 *)slow + slow->state) == node ? 0x08006B1D : 0x08006B2D,
         EW);
    if ((struct EwramNode *)((u8 *)slow + slow->state) == node) {
      TIME(0x08006B1C, 0x08006B1E, slow->state > 0 ? 0x08006B21 : 0x08006B2D);
    }
    if ((struct EwramNode *)((u8 *)slow + slow->state) == node && slow->state > 0) {
      slow->next = fast->next;
      slow->state += node->state;
      node = slow;
      TIME(0x08006B20, 0x08006B2A, 0x08006B2D, EW, EW, EW, EW);
    }

    // and with the one after it, where that one is free and starts where it ends
    tmp = (struct EwramNode *)((u8 *)node + node->state);
    TIME(0x08006B2C, 0x08006B34, tmp == node->next ? 0x08006B37 : 0x08006B45, EW, EW);
    if (tmp == node->next) {
      TIME(0x08006B36, 0x08006B3A, tmp->state > 0 ? 0x08006B3D : 0x08006B45, EW);
    }
    if (tmp == node->next && tmp->state > 0) {
      node->state += tmp->state;
      node->next = tmp->next;
      TIME(0x08006B3C, 0x08006B42, 0x08006B45, EW, EW, EW);
    }
  }
  TIME(0x08006B44, 0x08006B48, BACK);
}

/** VramResetHeapState, 0x08006C0C: every stretch of the sprites' tiles free. */
void VramResetHeapState(void) {
  DMA3_FILL16(0, gVramHeapState, sizeof(gVramHeapState));
  TIME(0x08006C0C, 0x08006C26, BACK, IW, DMA3);
}

/** VramMalloc, 0x08006B54: the first run of free stretches of the sprites' tiles that holds `numTiles`, taken, or
 *  the heap's none when there's no such run. */
void *VramMalloc(u32 numTiles) {
  u16 i, j;
  u32 count = numTiles;

  count = (count + 3) / 4;
#ifndef MATCHING
  if (gVramHeapMaxTileSlots / 4 == 0) TIME(0x08006B54, 0x08006B70, 0x08006BF3, IW);
#endif
  for (i = 0; i < gVramHeapMaxTileSlots / 4; i++) {
#ifndef MATCHING
    // the first stretch is looked at in the run that starts the function, and each after it in a run of its own
    if (i == 0) {
      TIME(0x08006B54, gVramHeapState[i] == 0 ? 0x08006B8E : 0x08006B80,
           gVramHeapState[i] == 0 ? 0x08006BA3 : 0x08006BD9, IW, IW);
    } else {
      TIME(0x08006B76, gVramHeapState[i] == 0 ? 0x08006B8E : 0x08006B80,
           gVramHeapState[i] == 0 ? 0x08006BA3 : 0x08006BD9, IW);
    }
#endif
    if (gVramHeapState[i] == 0) {
      for (j = 0; j < count; j++) {
#ifndef MATCHING
        if (i + j >= gVramHeapMaxTileSlots / 4) {
          TIME(j == 0 ? 0x08006BA2 : 0x08006B9C, 0x08006BB4, 0x08006BF7, IW, EW);
          TIME(0x08006BF6, 0x08006C02, BACK);
        } else {
          TIME(j == 0 ? 0x08006BA2 : 0x08006B9C, 0x08006BB0, 0x08006BB7, IW);
          TIME(0x08006BB6, gVramHeapState[i + j] != 0 ? 0x08006BC2 : 0x08006BBE,
               gVramHeapState[i + j] != 0 ? 0x08006BE3 : 0x08006B9D, IW);
        }
#endif
        if (i + j >= gVramHeapMaxTileSlots / 4) return gVramHeapNone;
        if (gVramHeapState[i + j] != 0) break;
      }
#ifndef MATCHING
      if (j == count) {
        TIME(j == 0 ? 0x08006BA2 : 0x08006B9C, 0x08006BA4, 0x08006BC1);
      } else {
        TIME(0x08006BE2, 0x08006BF0, (u16)(i + 1) < gVramHeapMaxTileSlots / 4 ? 0x08006B77 : 0x08006BF3, IW);
      }
#endif
      if (j == count) {
        gVramHeapState[i] = count;
        TIME(0x08006BC0, 0x08006BD2, 0x08006BF7, IW, IW);
        TIME(0x08006BF6, 0x08006C02, BACK);
        return gVramHeapStartAddr + i * VRAM_HEAP_SEGMENT_SIZE;
      }
    } else {
      i = (gVramHeapState[i] - 1) + i;
      TIME(0x08006BD8, 0x08006BF0, (u16)(i + 1) < gVramHeapMaxTileSlots / 4 ? 0x08006B77 : 0x08006BF3, IW);
    }
  }
  TIME(0x08006BF2, 0x08006C02, BACK, EW);
  return gVramHeapNone;
}

/** VramFree, 0x08006C34: frees the tiles VramMalloc gave, by where they start. */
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
    TIME(0x08006C34, 0x08006C52, BACK, EW, IW, IW);
  }
#ifndef MATCHING
  else {
    TIME(0x08006C34, 0x08006C3C, 0x08006C53, EW);
    TIME(0x08006C52, 0x08006C52, BACK);
  }
#endif
}
