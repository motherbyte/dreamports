// The heap in the slow work memory and the heap of the sprites' tiles.
#include "malloc.h"
#include "time.h"

/** EwramInitHeap, 0x08007B2C: the slow work memory's heap as one free stretch. */
void EwramInitHeap(void) {
  struct EwramNode *root = (struct EwramNode *)gEwramHeap;

  root->next = NULL;
  root->state = EWRAM_HEAP_SIZE;
  TIME(0x08007B2C, 0x08007B36, BACK, EW, EW);
}

/** EwramMalloc, 0x08007B40: allocates `req` bytes from the slow work memory's heap, rounded up to words, or returns
 *  gVramHeapNone if no free stretch fits. */
void *EwramMalloc(u32 req) {
  struct EwramNode *cur, *next, *following;
  s32 words = req;

  words = (req + 3) / 4;
  TIME(0x08007B40, 0x08007B4A, words == 0 ? 0x08007B97 : 0x08007B4D);
  if (words == 0) {
    TIME(0x08007B96, 0x08007B9C, BACK, EW);
    return gVramHeapNone;
  }
  words = words * 4 + sizeof(struct EwramNode);
  cur = (struct EwramNode *)gEwramHeap;
  TIME(0x08007B4C, 0x08007B52, 0x08007B55);

  while (1) {
    TIME(0x08007B54, 0x08007B58, (u32)words <= (u32)cur->state ? 0x08007B5B : 0x08007B8D, EW);
    if ((u32)words <= (u32)cur->state) {
      TIME(0x08007B5A, 0x08007B5C, words == cur->state ? 0x08007B5F : 0x08007B6D);
      if (words == cur->state) {
        cur->state = -words;
        TIME(0x08007B5E, 0x08007B66, 0x08007B9B, EW);
        TIME(0x08007B9A, 0x08007B9C, BACK);
        return cur->space;
      }
      TIME(0x08007B6C, 0x08007B72, words + (s32)sizeof(struct EwramNode) <= cur->state ? 0x08007B75 : 0x08007B8D);
      if (words + (s32)sizeof(struct EwramNode) <= cur->state) {
        next = (struct EwramNode *)((u8 *)cur + words);
        next->next = cur->next;
#ifdef MATCHING
        ++cur, --cur; // read again here, as the original reads it
#endif
        next->state = cur->state - words;
        cur->next = next;
        cur->state = -words;
        TIME(0x08007B74, 0x08007B8A, 0x08007B9B, EW, EW, EW, EW, EW, EW);
        TIME(0x08007B9A, 0x08007B9C, BACK);
        return cur->space;
      }
    }
    following = cur->next;
    TIME(0x08007B8C, 0x08007B90, following == NULL ? 0x08007B97 : 0x08007B93, EW);
    if (following == NULL) {
      TIME(0x08007B96, 0x08007B9C, BACK, EW);
      return gVramHeapNone;
    }
    cur = following;
    TIME(0x08007B92, 0x08007B94, 0x08007B55);
  }
}

/** EwramFree, 0x08007BA4: gives back a stretch EwramMalloc gave, joined with the free stretch before it and the one
 *  after it where they touch. Nothing, and what EwramMalloc gives when none fits, give back nothing. */
void EwramFree(void *p) {
  struct EwramNode *node, *slow, *fast, *tmp;

  TIME(0x08007BA4, 0x08007BAA, p ? 0x08007BAD : 0x08007C01);
  if (p) {
    TIME(0x08007BAC, 0x08007BB2, gVramHeapNone == p ? 0x08007C01 : 0x08007BB5, EW);
  }
  if (p && gVramHeapNone != p) {
    node = (struct EwramNode *)((u8 *)p - sizeof(struct EwramNode));

    // the stretch before it in the list
    slow = fast = (struct EwramNode *)gEwramHeap;
    TIME(0x08007BB4, 0x08007BBC, node == fast ? 0x08007BC7 : 0x08007BBF);
    while (node != fast) {
      slow = fast;
      fast = fast->next;
      TIME(0x08007BBE, 0x08007BC4, node != fast ? 0x08007BBF : 0x08007BC7, EW);
    }

    TIME(0x08007BC6, 0x08007BCA, node->state < 0 ? 0x08007BCD : 0x08007BD1, EW);
    if (node->state < 0) {
      node->state = -node->state;
      TIME(0x08007BCC, 0x08007BCE, 0x08007BD1, EW);
    }

    // joined with the stretch before it, where that one is free and ends where it starts
    TIME(0x08007BD0, 0x08007BD6, (struct EwramNode *)((u8 *)slow + slow->state) == node ? 0x08007BD9 : 0x08007BE9,
         EW);
    if ((struct EwramNode *)((u8 *)slow + slow->state) == node) {
      TIME(0x08007BD8, 0x08007BDA, slow->state > 0 ? 0x08007BDD : 0x08007BE9);
    }
    if ((struct EwramNode *)((u8 *)slow + slow->state) == node && slow->state > 0) {
      slow->next = fast->next;
      slow->state += node->state;
      node = slow;
      TIME(0x08007BDC, 0x08007BE6, 0x08007BE9, EW, EW, EW, EW);
    }

    // and with the one after it, where that one is free and starts where it ends
    tmp = (struct EwramNode *)((u8 *)node + node->state);
    TIME(0x08007BE8, 0x08007BF0, tmp == node->next ? 0x08007BF3 : 0x08007C01, EW, EW);
    if (tmp == node->next) {
      TIME(0x08007BF2, 0x08007BF6, tmp->state > 0 ? 0x08007BF9 : 0x08007C01, EW);
    }
    if (tmp == node->next && tmp->state > 0) {
      node->state += tmp->state;
      node->next = tmp->next;
      TIME(0x08007BF8, 0x08007BFE, 0x08007C01, EW, EW, EW);
    }
  }
  TIME(0x08007C00, 0x08007C04, BACK);
}

/** VramResetHeapState, 0x08007CC8: every stretch of the sprites' tiles free. */
void VramResetHeapState(void) {
  DMA3_FILL16(0, gVramHeapState, sizeof(gVramHeapState));
  TIME(0x08007CC8, 0x08007CE2, BACK, IW, DMA3);
}

/** VramMalloc, 0x08007C10: the first run of free stretches of the sprites' tiles that holds `numTiles`, taken, or
 *  the heap's none when there's no such run. */
void *VramMalloc(u32 numTiles) {
  u16 i, j;
  u32 count = numTiles;

  count = (count + 3) / 4;
#ifndef MATCHING
  if (gVramHeapMaxTileSlots / 4 == 0) TIME(0x08007C10, 0x08007C2C, 0x08007CAF, IW);
#endif
  for (i = 0; i < gVramHeapMaxTileSlots / 4; i++) {
#ifndef MATCHING
    // the first stretch is looked at in the run that starts the function, and each after it in a run of its own
    if (i == 0) {
      TIME(0x08007C10, gVramHeapState[i] == 0 ? 0x08007C4A : 0x08007C3C,
           gVramHeapState[i] == 0 ? 0x08007C5F : 0x08007C95, IW, IW);
    } else {
      TIME(0x08007C32, gVramHeapState[i] == 0 ? 0x08007C4A : 0x08007C3C,
           gVramHeapState[i] == 0 ? 0x08007C5F : 0x08007C95, IW);
    }
#endif
    if (gVramHeapState[i] == 0) {
      for (j = 0; j < count; j++) {
#ifndef MATCHING
        if (i + j >= gVramHeapMaxTileSlots / 4) {
          TIME(j == 0 ? 0x08007C5E : 0x08007C58, 0x08007C70, 0x08007CB3, IW, EW);
          TIME(0x08007CB2, 0x08007CBE, BACK);
        } else {
          TIME(j == 0 ? 0x08007C5E : 0x08007C58, 0x08007C6C, 0x08007C73, IW);
          TIME(0x08007C72, gVramHeapState[i + j] != 0 ? 0x08007C7E : 0x08007C7A,
               gVramHeapState[i + j] != 0 ? 0x08007C9F : 0x08007C59, IW);
        }
#endif
        if (i + j >= gVramHeapMaxTileSlots / 4) return gVramHeapNone;
        if (gVramHeapState[i + j] != 0) break;
      }
#ifndef MATCHING
      if (j == count) {
        TIME(j == 0 ? 0x08007C5E : 0x08007C58, 0x08007C60, 0x08007C7D);
      } else {
        TIME(0x08007C9E, 0x08007CAC, (u16)(i + 1) < gVramHeapMaxTileSlots / 4 ? 0x08007C33 : 0x08007CAF, IW);
      }
#endif
      if (j == count) {
        gVramHeapState[i] = count;
        TIME(0x08007C7C, 0x08007C8E, 0x08007CB3, IW, IW);
        TIME(0x08007CB2, 0x08007CBE, BACK);
        return gVramHeapStartAddr + i * VRAM_HEAP_SEGMENT_SIZE;
      }
    } else {
      i = (gVramHeapState[i] - 1) + i;
      TIME(0x08007C94, 0x08007CAC, (u16)(i + 1) < gVramHeapMaxTileSlots / 4 ? 0x08007C33 : 0x08007CAF, IW);
    }
  }
  TIME(0x08007CAE, 0x08007CBE, BACK, EW);
  return gVramHeapNone;
}

/** VramFree, 0x08007CF0: frees the tiles VramMalloc gave, by where they start. */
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
    TIME(0x08007CF0, 0x08007D12, BACK, EW, IW, IW);
  }
#ifndef MATCHING
  else {
    TIME(0x08007CF0, 0x08007CFA, 0x08007D11, EW);
    TIME(0x08007D10, 0x08007D12, BACK);
  }
#endif
}
