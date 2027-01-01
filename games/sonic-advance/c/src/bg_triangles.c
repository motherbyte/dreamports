// What the screen shows of a background line by line: each line's scroll, copied to the background's registers at the
// end of the line before it (gHBlankCopyTarget), which is how the logos open and close as through a blind.
#include "core.h"
#include "time.h"
#include "bg_triangles.h"
#ifndef MATCHING
#include "wide_front.h"
#endif

extern const s16 gSineTable[];
u16 Sqrt(u32 n);

// the windows' horizontal registers, which a line's window edges go to: only ever named by where the console has them,
// as the H-blank's copy reaches them there (gHBlankCopyTarget), in the Dreamport too
#define REG_WIN0H (*(vu16 *)0x04000040)
#define REG_WIN1H (*(vu16 *)0x04000042)
typedef u8 int_vcount;
#define DISPLAY_WIDTH 240
#define MIN(a, b) (((a) < (b)) ? (a) : (b))
#define MAX(a, b) (((a) > (b)) ? (a) : (b))
typedef u16 winreg_t;
#define ABS(aValue) ((aValue) >= 0 ? (aValue) : -(aValue))
#define IncCursor(cur, offset) (int_vcount *)(((u8 *)(cur)) + (offset))
#ifdef MATCHING
typedef unsigned int uintptr_t;
void *memcpy(void *, const void *, unsigned int);
void *memset(void *, int, unsigned int);
extern const s16 sTriangleStep[2];
#define MATCH_BREAK asm("")
#else
#define MATCH_BREAK
#endif

// the first background's scroll registers, which each line's two values go to, one background further on for each
#define REG_BG0HOFS_BYTES ((u8 *)0x04000010)
// the first rotating background's numbers, the second one's sixteen bytes on
#define REG_BG2PA_BYTES ((u8 *)0x04000020)

/** 0x080067A0, sub_8007858: the lines from `minY` to `maxY` show the background from x and a y that goes back a line
 *  each line, so they all show its line y. */
void sub_8007858(u8 bg, u8 minY, u8 maxY, u16 x, u16 y) {
  u16 *cursor;

  gFlags |= FLAGS_EXECUTE_HBLANK_COPY;
  gHBlankCopyTarget = (void *)&REG_BG0HOFS_BYTES[bg * 4];
  gHBlankCopySize = 4;
  cursor = &((u16 *)gBgOffsetsHBlankPrimary)[minY * 2];
  y = (y - minY) & 0x1FF;
  x &= 0x1FF;
  TIME(0x080067A0, 0x080067E0, minY >= maxY ? 0x080067FDu : 0x080067E3u, IW, IW, IW, IW, IW);
  while (minY < maxY) {
    *cursor = x;
    cursor++;
    *cursor = y--;
    cursor++;
    minY++;
    TIME(0x080067E2, 0x080067FA, minY < maxY ? 0x080067E3u : 0x080067FDu, IW, IW);
  }
  TIME(0x080067FC, 0x08006800, BACK);
}

/** 0x0800681C, sub_80078D4: the lines from `minY` to `maxY` all scrolled by the same x and y. */
void sub_80078D4(u8 bg, u8 minY, u8 maxY, u16 x, u16 y) {
  s32 fillVal;

  gFlags |= FLAGS_EXECUTE_HBLANK_COPY;
  gHBlankCopyTarget = (void *)&REG_BG0HOFS_BYTES[bg * 4];
  gHBlankCopySize = 4;
  TIME(0x0800681C, 0x0800684E, minY >= maxY ? 0x0800687Du : 0x08006851u, IW, IW, IW, IW);
  if (minY < maxY) {
    fillVal = (x %= 512u) | ((y % 512u) << 16);
    DMA3_FILL32(fillVal, &((u16 *)gBgOffsetsHBlankPrimary)[minY * 2], (maxY - minY) * 4);
    TIME(0x08006850, 0x0800687A, 0x0800687Du, 0x040000D4u, IW, 0x040000D8u, 0x040000DCu, 0x040000DCu);
  }
  TIME(0x0800687C, 0x08006882, BACK);
}

/** 0x080068A0, sub_8007958: the lines from `minY` to `maxY` pushed left and right in turn, by `width` and then
 *  `-(width + step)`, and so on, with `step` turning each line too. */
void sub_8007958(u8 bg, u8 minY, u8 maxY, s16 width, s8 step, u16 x, u16 y) {
  u16 *cursor;

  gFlags |= FLAGS_EXECUTE_HBLANK_COPY;
  gHBlankCopyTarget = (void *)&REG_BG0HOFS_BYTES[bg * 4];
  gHBlankCopySize = 4;
  cursor = &((u16 *)gBgOffsetsHBlankPrimary)[minY * 2];
#ifndef MATCHING
  TIME(0x080068A0, 0x080068F4, minY >= maxY ? 0x08006929u : 0x080068F7u, IW, IW, IW, IW, IW);
  if (minY < maxY) TIME(0x080068F6, 0x080068F8, 0x080068FBu);
#endif
  while (minY < maxY) {
#ifndef MATCHING
    sa_wide_line_true(cursor, width + x); // for the widescreen view: where it really is, past the register's 9 bits
#endif
    *cursor = (width + x) & 0x1FF;
    cursor++;
    *cursor = y;
    cursor++;
    width = -(width + step);
    step = -step;
    minY++;
    TIME(0x080068FA, 0x08006926, minY < maxY ? 0x080068FBu : 0x08006929u, IW, IW);
  }
  TIME(0x08006928, 0x08006934, BACK);
}

/** 0x08005170, sub_8006228: one edge of a window, line by line, along a straight line from (param1, param2) to (param3, param4), the other edge at param5. As SAT-R's decompilation writes it. */
void sub_8006228(u8 bg, u8 param1, u8 param2, u8 param3, u8 param4, u8 param5)
{
    int_vcount *cursor;
    s16 r1, r2, r4, r5, r7, r8;

    gFlags |= FLAGS_EXECUTE_HBLANK_COPY;

    if (bg >= 2) {
        gHBlankCopySize = sizeof(REG_WIN0H) * 2;

        if (bg & 1) {
            cursor = (int_vcount *)gBgOffsetsHBlankPrimary + sizeof(REG_WIN0H);
            gHBlankCopyTarget = (void *)&REG_WIN0H;
        } else {
            cursor = (int_vcount *)gBgOffsetsHBlankPrimary;
            gHBlankCopyTarget = (void *)&REG_WIN0H;
        }
    } else {
        volatile winreg_t *reg;
        gHBlankCopySize = sizeof(REG_WIN0H);
        cursor = (int_vcount *)gBgOffsetsHBlankPrimary;

        // Required for match
        reg = &REG_WIN1H;
        if (bg & 1) {
            gHBlankCopyTarget = (void *)reg;
        } else {
            gHBlankCopyTarget = (void *)&REG_WIN0H;
        }
    }

    r1 = (param3 - param1);
    r4 = (param4 - param2);
    r5 = (param4 - param2);

    r2 = r1;
    r8 = ABS(r2) * 2;
    r7 = ABS(r4) * 2;

    cursor = IncCursor(cursor, param2 * gHBlankCopySize);

    if (ABS(r2) > ABS(r4)) {
        r4 = -r2;

        if (r2 > 0) {
            cursor[1] = param5;

            for (r2 = 0; r2 < ABS(r1); r2++) {
                param1++;
                r4 += r7;

                if (r4 >= 0) {
                    r4 = ((r4 << 16) >> 16) - r8;
                    cursor[0] = param1;
                    cursor = IncCursor(cursor, gHBlankCopySize);
                    cursor[1] = param5;
                }
            }
            cursor[0] = param1;
        } else {
            cursor[0] = param1;
            cursor++;

            for (r2 = 0; r2 < ABS(r1); r2++) {
                param1--;
                r4 += r7;

                if (r4 >= 0) {
                    r4 -= r8;
                    *cursor = param5;
                    cursor = ({
                        uintptr_t r0 = (gHBlankCopySize);
                        r0 += (uintptr_t)cursor;
                        (void *)(r0 - 1);
                    });
                    *cursor = param1;
#ifdef MATCHING
                    asm("" : "=r"(cursor));
#endif
                    cursor++;
                }
            }
            *cursor = param5;
        }

    } else {
        r4 = -r4;
        if (r2 > 0) {
            for (r2 = 0; r2 < ABS(r5); r2++) {
                *cursor = param1 + 1;
                cursor++;
                *cursor = param5;
                cursor = ({
                    uintptr_t r0 = (gHBlankCopySize);
                    r0 += (uintptr_t)cursor;
                    (void *)(r0 - 1);
                });

                r4 += r8;

                if (r4 >= 0) {
                    param1++;
                    r4 -= r7;
                }
            }
        } else {
            for (r2 = 0; r2 < ABS(r5); r2++) {
                *cursor = param1 + 1;
                cursor++;
                *cursor = param5;

                cursor = ({
                    uintptr_t r0 = (gHBlankCopySize);
                    r0 += (uintptr_t)cursor;
                    (void *)(r0 - 1);
                });

                r4 += r8;

                if (r4 >= 0) {
                    param1--;
                    r4 -= r7;
                }
            }
        }
    }
}


/** 0x080053F0, sub_80064A8: the same, with the line drawn the other way. As SAT-R's decompilation writes it. */
void sub_80064A8(u8 bg, u8 param1, u8 param2, u8 param3, u8 param4, u8 param5)
{
    int_vcount *cursor;
    s16 r1, r2, r4, r5, r7, r8;

    gFlags |= FLAGS_EXECUTE_HBLANK_COPY;

    if (bg >= 2) {
        gHBlankCopySize = sizeof(REG_WIN0H) * 2;

        if (bg & 1) {
            cursor = (int_vcount *)gBgOffsetsHBlankPrimary + sizeof(winreg_t);
            gHBlankCopyTarget = (void *)&REG_WIN0H;
        } else {
            cursor = (int_vcount *)gBgOffsetsHBlankPrimary;
            gHBlankCopyTarget = (void *)&REG_WIN0H;
        }
    } else {
        volatile winreg_t *reg;
        gHBlankCopySize = sizeof(REG_WIN0H);
        cursor = (int_vcount *)gBgOffsetsHBlankPrimary;

        // Required for match
        reg = &REG_WIN1H;
        if (bg & 1) {
            gHBlankCopyTarget = (void *)reg;
        } else {
            gHBlankCopyTarget = (void *)&REG_WIN0H;
        }
    }

    r1 = (param3 - param1);
    r4 = (param4 - param2);
    r5 = (param4 - param2);

    r2 = r1;
    r8 = ABS(r2) * 2;
    r7 = ABS(r4) * 2;

    cursor = IncCursor(cursor, param2 * gHBlankCopySize);

    if (ABS(r2) > ABS(r4)) {
        r4 = -r2;

        if (r2 > 0) {
            cursor[1] = param1;

            for (r2 = 0; r2 < ABS(r1); r2++) {
                param1++;
                r4 += r7;

                if (r4 >= 0) {
                    r4 -= r8;
                    cursor[0] = param5;
                    cursor = IncCursor(cursor, gHBlankCopySize);
                    cursor[1] = param1;
                }
            }
            cursor[0] = param5;
        } else {
            cursor[0] = param5;
            cursor++;

            for (r2 = 0; r2 < ABS(r1); r2++) {
                param1--;
                r4 += r7;

                if (r4 >= 0) {
                    r4 -= r8;
                    *cursor = param1;
                    cursor = ({
                        uintptr_t r0 = (gHBlankCopySize);
                        r0 += (uintptr_t)cursor;
                        (void *)(r0 - 1);
                    });
                    *cursor = param5;
#ifdef MATCHING
                    asm("" : "=r"(cursor));
#endif
                    cursor++;
                }
            }
            *cursor = param1;
        }

    } else {
        r4 = -r4;
        if (r2 > 0) {
            for (r2 = 0; r2 < ABS(r5); r2++) {
                *cursor = param5;
                cursor++;
                *cursor = param1;
                cursor = ({
                    uintptr_t r0 = (gHBlankCopySize);
                    r0 += (uintptr_t)cursor;
                    (void *)(r0 - 1);
                });

                r4 += r8;

                if (r4 >= 0) {
                    param1++;
                    r4 -= r7;
                }
            }
        } else {
            for (r2 = 0; r2 < ABS(r5); r2++) {
                *cursor = param5;
                cursor++;
                *cursor = param1;

                cursor = ({
                    uintptr_t r0 = (gHBlankCopySize);
                    r0 += (uintptr_t)cursor;
                    (void *)(r0 - 1);
                });

                r4 += r8;

                if (r4 >= 0) {
                    param1--;
                    r4 -= r7;
                }
            }
        }
    }
}

/** 0x08006194, sub_800724C: both edges of a window, line by line, along the sides of a triangle whose corners `arg1` holds. As SAT-R's decompilation writes it. */
void sub_800724C(u8 bg, TriParam1 *arg1)
{
    s16 sp0[2];
#ifdef MATCHING
    // agbcc copies sp4's start from a constant of the cartridge's, which match places only by a name, so the
    // matching build writes the copies the compiler makes
    s16 sp4[2];
    s16 sp8[2];
    s16 spC[2];
    s16 sp10[2];
#else
    s16 sp4[2] = { 1, 1 };
    s16 sp8[2];
    s16 spC[2] = { 0 };
    s16 sp10[2] = { 0 };
#endif
    int_vcount sp14[2];
    int_vcount *cursor;
    int_vcount minVal;
    int_vcount maxVal;

#ifdef MATCHING
    memcpy(sp4, sTriangleStep, sizeof(sp4));
    memset(spC, 0, sizeof(spC));
    memset(sp10, 0, sizeof(sp10));
#endif
    gFlags |= FLAGS_EXECUTE_HBLANK_COPY;

    if (bg >= 2) {
        gHBlankCopySize = sizeof(REG_WIN0H) * 2;

        if (bg & 1) {
            cursor = &((int_vcount *)gBgOffsetsHBlankPrimary)[2];
            gHBlankCopyTarget = (void *)&REG_WIN0H;
        } else {
            cursor = &((int_vcount *)gBgOffsetsHBlankPrimary)[0];
            gHBlankCopyTarget = (void *)&REG_WIN0H;
        }
    } else {
        gHBlankCopySize = sizeof(REG_WIN0H);
        cursor = &((int_vcount *)gBgOffsetsHBlankPrimary)[0];

        if (bg & 1) {
            gHBlankCopyTarget = (void *)&REG_WIN1H;
        } else {
            gHBlankCopyTarget = (void *)&REG_WIN0H;
        }
    }

    minVal = MIN(arg1->unk1, arg1->unk5);
    maxVal = MAX(arg1->unk1, arg1->unk5);

    cursor = IncCursor(cursor, minVal * gHBlankCopySize);
    sp0[0] = (arg1->unk2 - arg1->unk0);
    sp4[0] = (arg1->unk3 - arg1->unk1);
    spC[0] = (ABS(sp0[0]) * 2);
    sp10[0] = (ABS(sp4[0]) * 2);
    sp0[1] = (arg1->unk6 - arg1->unk4);
    sp4[1] = (arg1->unk7 - arg1->unk5);

    spC[1] = (ABS(sp0[1]) * 2);
    sp10[1] = (ABS(sp4[1]) * 2);
    sp14[0] = arg1->unk0;
    sp14[1] = arg1->unk4;
    sp8[0] = -sp4[0];
    sp8[1] = -sp4[1];

    if ((minVal != maxVal) && (arg1->unk1 < arg1->unk5)) {
        while (minVal < maxVal) {
            cursor[0] = DISPLAY_WIDTH;
            cursor[1] = sp14[0];
            sp8[0] += spC[0];

            while (sp8[0] >= 0) {
                if (sp0[0] > 0) {
                    sp14[0]++;
                    sp8[0] -= sp10[0];
                } else {
                    sp14[0]--;

                    sp8[0] -= sp10[0];
                    if (sp8[0] >= 0) {
                        cursor[1] = sp14[0];
                    }
                }
                MATCH_BREAK;
            }

            cursor = IncCursor(cursor, gHBlankCopySize);
            minVal++;
        }
    } else {
        while (minVal < maxVal) {
            cursor[0] = sp14[1];
            cursor[1] = 0;
            sp8[1] += spC[1];
            if (sp8[1] >= 0) {
                while (sp8[1] >= 0) {
                    if (sp0[1] > 0) {
                        sp14[1]++;

                        sp8[1] -= sp10[1];
                        if (sp8[1] >= 0) {
                            cursor[0] = (sp14[1] + 1);
                        }
                    } else {
                        sp14[1]--;
                        sp8[1] -= sp10[1];
                    }

                    MATCH_BREAK;
                }
            }

            cursor = IncCursor(cursor, gHBlankCopySize);
            minVal++;
        }
    }

    maxVal = MIN(arg1->unk3, arg1->unk7);

    while (minVal < maxVal) {
        cursor[0] = sp14[1];
        cursor[1] = sp14[0];
        sp8[0] += spC[0];
        sp8[1] += spC[1];

        while (sp8[0] >= 0) {
            if (sp0[0] > 0) {
                sp14[0]++;
                sp8[0] -= sp10[0];
            } else {
                sp14[0]--;

                sp8[0] -= sp10[0];
                if (sp8[0] >= 0) {
                    cursor[1] = sp14[0];
                }
            }
            MATCH_BREAK;
        }

        while (sp8[1] >= 0) {
            if (sp0[1] > 0) {
                sp14[1]++;

                sp8[1] -= sp10[1];
                if (sp8[1] >= 0) {
                    cursor[0] = (sp14[1] + 1);
                }
            } else {
                sp14[1]--;
                sp8[1] -= sp10[1];
            }
            MATCH_BREAK;
        }

        cursor = IncCursor(cursor, gHBlankCopySize);
        minVal++;
    }
}

// The lines from minVal up to maxVal of a four-cornered window: each line takes both edges as they stand, then each
// edge steps along its side, the left one (sp14[0], the line's second byte) never below 0. The left edge writes a line
// again where it moves left; the right edge one further on where it moves right.
#define QUAD_LINES()                                                                                                   \
    while (minVal < maxVal) {                                                                                          \
        cursor[0] = sp14[1];                                                                                           \
        cursor[1] = sp14[0];                                                                                           \
        sp8[0] += spC[0];                                                                                              \
        sp8[1] += spC[1];                                                                                              \
                                                                                                                       \
        while (sp8[0] >= 0) {                                                                                          \
            if (sp0[0] > 0) {                                                                                          \
                sp14[0]++;                                                                                             \
                sp8[0] -= sp10[0];                                                                                     \
            } else {                                                                                                   \
                if (sp14[0] != 0) {                                                                                    \
                    sp14[0]--;                                                                                         \
                }                                                                                                      \
                sp8[0] -= sp10[0];                                                                                     \
                if (sp8[0] >= 0) {                                                                                     \
                    cursor[1] = sp14[0];                                                                               \
                }                                                                                                      \
            }                                                                                                          \
            MATCH_BREAK;                                                                                               \
        }                                                                                                              \
                                                                                                                       \
        while (sp8[1] >= 0) {                                                                                          \
            if (sp0[1] > 0) {                                                                                          \
                sp14[1]++;                                                                                             \
                sp8[1] -= sp10[1];                                                                                     \
                if (sp8[1] >= 0) {                                                                                     \
                    cursor[0] = (sp14[1] + 1);                                                                         \
                }                                                                                                      \
            } else {                                                                                                   \
                if (sp14[1] != 0) {                                                                                    \
                    sp14[1]--;                                                                                         \
                }                                                                                                      \
                sp8[1] -= sp10[1];                                                                                     \
            }                                                                                                          \
            MATCH_BREAK;                                                                                               \
        }                                                                                                              \
                                                                                                                       \
        cursor = IncCursor(cursor, gHBlankCopySize);                                                                   \
        minVal++;                                                                                                      \
    }

/** 0x08005674, sub_800672C: both edges of a window, line by line, along the sides of a four-cornered shape whose
 *  corners `arg1` holds: the top one (unk0, unk1), the left one (unk2, unk3), the right one (unk4, unk5) and the
 *  bottom one (unk6, unk7). The left edge runs from the top corner to the left one and on to the bottom one, the right
 *  edge from the top corner to the right one and on to the bottom one. */
void sub_800672C(u8 bg, TriParam1 *arg1)
{
    s16 sp0[2];
    s16 sp4[2];
    s16 sp8[2];
    s16 spC[2];
    s16 sp10[2];
    int_vcount sp14[2];
    int_vcount *cursor;
    int_vcount minVal;
    int_vcount maxVal;

    gFlags |= FLAGS_EXECUTE_HBLANK_COPY;

    if (bg >= 2) {
        gHBlankCopySize = sizeof(REG_WIN0H) * 2;

        if (bg & 1) {
            cursor = &((int_vcount *)gBgOffsetsHBlankPrimary)[2];
            gHBlankCopyTarget = (void *)&REG_WIN0H;
        } else {
            cursor = &((int_vcount *)gBgOffsetsHBlankPrimary)[0];
            gHBlankCopyTarget = (void *)&REG_WIN0H;
        }
    } else {
        gHBlankCopySize = sizeof(REG_WIN0H);
        cursor = &((int_vcount *)gBgOffsetsHBlankPrimary)[0];

        if (bg & 1) {
            gHBlankCopyTarget = (void *)&REG_WIN1H;
        } else {
            gHBlankCopyTarget = (void *)&REG_WIN0H;
        }
    }

    // both edges start at the top corner
    sp0[0] = (arg1->unk2 - arg1->unk0);
    sp4[0] = (arg1->unk3 - arg1->unk1);
    spC[0] = (ABS(sp0[0]) * 2);
    sp10[0] = (ABS(sp4[0]) * 2);
    sp0[1] = (arg1->unk4 - arg1->unk0);
    sp4[1] = (arg1->unk5 - arg1->unk1);
    spC[1] = (ABS(sp0[1]) * 2);
    sp10[1] = (ABS(sp4[1]) * 2);
    sp14[1] = arg1->unk0;
    sp14[0] = arg1->unk0;
    minVal = arg1->unk1;
    cursor = IncCursor(cursor, minVal * gHBlankCopySize);
    sp8[0] = -sp4[0];
    sp8[1] = -sp4[1];

    // down to the higher of the left and right corners
    maxVal = MIN(arg1->unk3, arg1->unk5);
    QUAD_LINES();

    if (arg1->unk3 != arg1->unk5) {
        if (maxVal == arg1->unk3) {
            // the left corner comes first: the left edge turns towards the bottom corner, down to the right corner
            sp0[0] = (arg1->unk6 - arg1->unk2);
            sp4[0] = (arg1->unk7 - arg1->unk3);
            spC[0] = (ABS(sp0[0]) * 2);
            sp10[0] = (ABS(sp4[0]) * 2);
            sp8[0] = -sp4[0];
            sp14[0] = arg1->unk2;
            maxVal = arg1->unk5;
            QUAD_LINES();

            // and then the right edge turns too
            sp0[1] = (arg1->unk6 - arg1->unk4);
            sp4[1] = (arg1->unk7 - arg1->unk5);
            spC[1] = (ABS(sp0[1]) * 2);
            sp10[1] = (ABS(sp4[1]) * 2);
            sp8[1] = -sp4[1];
            sp14[1] = arg1->unk4;
        } else {
            // the right corner comes first: the right edge turns towards the bottom corner, down to the left corner
            sp0[1] = (arg1->unk6 - arg1->unk4);
            sp4[1] = (arg1->unk7 - arg1->unk5);
            spC[1] = (ABS(sp0[1]) * 2);
            sp10[1] = (ABS(sp4[1]) * 2);
            sp8[1] = -sp4[1];
            sp14[1] = arg1->unk4;
            maxVal = arg1->unk3;
            QUAD_LINES();

            // and then the left edge turns too
            sp0[0] = (arg1->unk6 - arg1->unk2);
            sp4[0] = (arg1->unk7 - arg1->unk3);
            spC[0] = (ABS(sp0[0]) * 2);
            sp10[0] = (ABS(sp4[0]) * 2);
            sp8[0] = -sp4[0];
            sp14[0] = arg1->unk2;
        }
    } else {
        // the left and right corners are on one line: both edges turn there
        sp0[0] = (arg1->unk6 - arg1->unk2);
        sp4[0] = (arg1->unk7 - arg1->unk3);
        spC[0] = (ABS(sp0[0]) * 2);
        sp10[0] = (ABS(sp4[0]) * 2);
        sp8[0] = -sp4[0];
        sp14[0] = arg1->unk2;
        sp0[1] = (arg1->unk6 - arg1->unk4);
        sp4[1] = (arg1->unk7 - arg1->unk5);
        spC[1] = (ABS(sp0[1]) * 2);
        sp10[1] = (ABS(sp4[1]) * 2);
        sp8[1] = -sp4[1];
        sp14[1] = arg1->unk4;
    }

    // and on down to the bottom corner
    maxVal = arg1->unk7;
    QUAD_LINES();
}

/** 0x08006680, sub_8007738: the lines from `first` to `last` waver: each line's scroll across is the background's
 *  across plus its sine wave of `amp1` at `angle1`, stepping by `step1` a line, masked to a turn of 1,024 and to
 *  512 across, and down likewise with `amp2`, `angle2` and `step2`. The water's task calls it for the lines under
 *  its line. */
void sub_8007738(u8 bg, u8 first, u8 last, u16 angle1, u8 amp1, u8 step1, u16 angle2, u8 amp2, u8 step2, s16 bgX,
                 s16 bgY) {
  u16 *cursor;

  gFlags |= FLAGS_EXECUTE_HBLANK_COPY;
  gHBlankCopyTarget = (void *)&REG_BG0HOFS_BYTES[bg * 4];
  gHBlankCopySize = 4;
  cursor = &((u16 *)gBgOffsetsHBlankPrimary)[first * 2];
#ifndef MATCHING
  TIME(0x08006680, 0x08006704, first < last ? 0x08006707u : 0x0800676Fu, IW, IW, IW, IW, IW);
  if (first < last) {
    TIME(0x08006706, 0x0800671A, 0x0800671Du);
  }
  while (first < last) {
    s32 s1 = gSineTable[angle1 & 0x3FF];
    s32 s2 = gSineTable[angle2 & 0x3FF];
    *cursor++ = ((s1 * amp1 >> 14) + bgX) & 0x1FF;
    *cursor++ = ((s2 * amp2 >> 14) + bgY) & 0x1FF;
    angle1 += step1;
    angle2 += step2;
    first++;
    TIME(0x0800671C, 0x0800676C, first < last ? 0x0800671Du : 0x0800676Fu,
         ROM, (u32)s1, IW, ROM, (u32)s2, IW);
  }
  TIME(0x0800676E, 0x0800677C, BACK);
#else
  while (first < last) {
    *cursor++ = ((gSineTable[angle1 & 0x3FF] * amp1 >> 14) + bgX) & 0x1FF;
    *cursor++ = ((gSineTable[angle2 & 0x3FF] * amp2 >> 14) + bgY) & 0x1FF;
    angle1 += step1;
    angle2 += step2;
    first++;
  }
#endif
}

// The lines from minVal up to maxVal where only the left edge (sp14[0], the line's second byte) follows its side, the
// right one held at `limit`: the edge never passes `limit` nor goes below 0, and writes a line again where it moves
// left.
#define LIMIT_LEFT_LINES()                                                                                             \
    while (minVal < maxVal) {                                                                                          \
        cursor[0] = limit;                                                                                             \
        cursor[1] = sp14[0];                                                                                           \
        sp8[0] += spC[0];                                                                                              \
                                                                                                                       \
        while (sp8[0] >= 0) {                                                                                          \
            if (sp0[0] > 0) {                                                                                          \
                if (limit > sp14[0]) {                                                                                 \
                    sp14[0]++;                                                                                         \
                }                                                                                                      \
                sp8[0] -= sp10[0];                                                                                     \
            } else {                                                                                                   \
                if (sp14[0] != 0) {                                                                                    \
                    sp14[0]--;                                                                                         \
                }                                                                                                      \
                sp8[0] -= sp10[0];                                                                                     \
                if (sp8[0] >= 0) {                                                                                     \
                    cursor[1] = sp14[0];                                                                               \
                }                                                                                                      \
            }                                                                                                          \
            MATCH_BREAK;                                                                                               \
        }                                                                                                              \
                                                                                                                       \
        cursor = IncCursor(cursor, gHBlankCopySize);                                                                   \
        minVal++;                                                                                                      \
    }

// The same for the right edge (sp14[1], the line's first byte), the left one held at 0: it writes a line again, one
// further on, where it moves right.
#define LIMIT_RIGHT_LINES()                                                                                            \
    while (minVal < maxVal) {                                                                                          \
        cursor[0] = sp14[1];                                                                                           \
        cursor[1] = 0;                                                                                                 \
        sp8[1] += spC[1];                                                                                              \
                                                                                                                       \
        while (sp8[1] >= 0) {                                                                                          \
            if (sp0[1] > 0) {                                                                                          \
                if (limit > sp14[1]) {                                                                                 \
                    sp14[1]++;                                                                                         \
                }                                                                                                      \
                sp8[1] -= sp10[1];                                                                                     \
                if (sp8[1] >= 0) {                                                                                     \
                    cursor[0] = (sp14[1] + 1);                                                                         \
                }                                                                                                      \
            } else {                                                                                                   \
                if (sp14[1] != 0) {                                                                                    \
                    sp14[1]--;                                                                                         \
                }                                                                                                      \
                sp8[1] -= sp10[1];                                                                                     \
            }                                                                                                          \
            MATCH_BREAK;                                                                                               \
        }                                                                                                              \
                                                                                                                       \
        cursor = IncCursor(cursor, gHBlankCopySize);                                                                   \
        minVal++;                                                                                                      \
    }

/** 0x08005CFC, sub_8006DB4: both edges of a window, line by line, along two straight lines `arg1` holds, the left
 *  one from (unk0, unk1) to (unk2, unk3) and the right one from (unk4, unk5) to (unk6, unk7), neither edge past
 *  `limit` nor below 0. Where only one of the lines has started or is still going, the other edge is the screen's:
 *  `limit` on the right, 0 on the left. */
void sub_8006DB4(u8 bg, TriParam1 *arg1, u32 unused, s32 limit)
{
    s16 sp0[2];
#ifdef MATCHING
    // agbcc copies sp4's start from a constant of the cartridge's, which match places only by a name, so the
    // matching build writes the copies the compiler makes
    s16 sp4[2];
    s16 sp8[2];
    s16 spC[2];
    s16 sp10[2];
#else
    s16 sp4[2] = { 1, 1 };
    s16 sp8[2];
    s16 spC[2] = { 0 };
    s16 sp10[2] = { 0 };
#endif
    int_vcount sp14[2];
    int_vcount *cursor;
    int_vcount minVal;
    int_vcount maxVal;

#ifdef MATCHING
    memcpy(sp4, sTriangleStep, sizeof(sp4));
    memset(spC, 0, sizeof(spC));
    memset(sp10, 0, sizeof(sp10));
#endif
    gFlags |= FLAGS_EXECUTE_HBLANK_COPY;

    if (bg >= 2) {
        gHBlankCopySize = sizeof(REG_WIN0H) * 2;

        if (bg & 1) {
            cursor = &((int_vcount *)gBgOffsetsHBlankPrimary)[2];
            gHBlankCopyTarget = (void *)&REG_WIN0H;
        } else {
            cursor = &((int_vcount *)gBgOffsetsHBlankPrimary)[0];
            gHBlankCopyTarget = (void *)&REG_WIN0H;
        }
    } else {
        gHBlankCopySize = sizeof(REG_WIN0H);
        cursor = &((int_vcount *)gBgOffsetsHBlankPrimary)[0];

        if (bg & 1) {
            gHBlankCopyTarget = (void *)&REG_WIN1H;
        } else {
            gHBlankCopyTarget = (void *)&REG_WIN0H;
        }
    }

    minVal = MIN(arg1->unk1, arg1->unk5);
    maxVal = MAX(arg1->unk1, arg1->unk5);

    cursor = IncCursor(cursor, minVal * gHBlankCopySize);
    sp0[0] = (arg1->unk2 - arg1->unk0);
    sp4[0] = (arg1->unk3 - arg1->unk1);
    spC[0] = (ABS(sp0[0]) * 2);
    sp10[0] = (ABS(sp4[0]) * 2);
    sp0[1] = (arg1->unk6 - arg1->unk4);
    sp4[1] = (arg1->unk7 - arg1->unk5);

    spC[1] = (ABS(sp0[1]) * 2);
    sp10[1] = (ABS(sp4[1]) * 2);
    sp14[0] = arg1->unk0;
    sp14[1] = arg1->unk4;
    sp8[0] = -sp4[0];
    sp8[1] = -sp4[1];

    // down to where the second of the two lines starts, along the one that starts first
    if (minVal != maxVal) {
        if (arg1->unk1 < arg1->unk5) {
            LIMIT_LEFT_LINES();
        } else {
            LIMIT_RIGHT_LINES();
        }
    }

    // down to where the first of them ends, along both
    maxVal = MIN(arg1->unk3, arg1->unk7);

    while (minVal < maxVal) {
        cursor[0] = sp14[1];
        cursor[1] = sp14[0];
        sp8[0] += spC[0];
        sp8[1] += spC[1];

        while (sp8[0] >= 0) {
            if (sp0[0] > 0) {
                if (limit > sp14[0]) {
                    sp14[0]++;
                }
                sp8[0] -= sp10[0];
            } else {
                if (sp14[0] != 0) {
                    sp14[0]--;
                }
                sp8[0] -= sp10[0];
                if (sp8[0] >= 0) {
                    cursor[1] = sp14[0];
                }
            }
            MATCH_BREAK;
        }

        while (sp8[1] >= 0) {
            if (sp0[1] > 0) {
                if (limit > sp14[1]) {
                    sp14[1]++;
                }
                sp8[1] -= sp10[1];
                if (sp8[1] >= 0) {
                    cursor[0] = (sp14[1] + 1);
                }
            } else {
                if (sp14[1] != 0) {
                    sp14[1]--;
                }
                sp8[1] -= sp10[1];
            }
            MATCH_BREAK;
        }

        cursor = IncCursor(cursor, gHBlankCopySize);
        minVal++;
    }

    // and on down to where the other one ends, along it
    maxVal = MAX(arg1->unk3, arg1->unk7);

    if (arg1->unk3 <= arg1->unk7) {
        LIMIT_RIGHT_LINES();
    } else {
        LIMIT_LEFT_LINES();
    }
}

/** 0x08006518, sub_80075D0: both edges of a window, line by line, round a circle of `radius` whose middle is
 *  (`x`, `y`), from line `minY` up to `maxY` and no further than the circle reaches, each edge kept on the screen. */
void sub_80075D0(u8 bg, u8 minY, u8 maxY, s16 x, s16 y, u16 radius)
{
    int_vcount *cursor;
    u16 radiusSquared = radius * radius;

    gFlags |= FLAGS_EXECUTE_HBLANK_COPY;

    if (bg >= 2) {
        gHBlankCopySize = sizeof(REG_WIN0H) * 2;

        if (bg & 1) {
            cursor = &((int_vcount *)gBgOffsetsHBlankPrimary)[2];
            gHBlankCopyTarget = (void *)&REG_WIN0H;
        } else {
            cursor = &((int_vcount *)gBgOffsetsHBlankPrimary)[0];
            gHBlankCopyTarget = (void *)&REG_WIN0H;
        }
    } else {
        gHBlankCopySize = sizeof(REG_WIN0H);
        cursor = &((int_vcount *)gBgOffsetsHBlankPrimary)[0];

        if (bg & 1) {
            gHBlankCopyTarget = (void *)&REG_WIN1H;
        } else {
            gHBlankCopyTarget = (void *)&REG_WIN0H;
        }
    }

    if ((y - minY) > radius) {
        minY = y - radius;
    }

    if ((maxY - y) > radius) {
        maxY = y + radius;
    }

    cursor = IncCursor(cursor, gHBlankCopySize * minY);

    while (minY < maxY) {
        s16 down = minY - y;
        s16 across = Sqrt(radiusSquared - (s16)(down * down));
        s16 edge = x + across;

        if (edge < 0) {
            *cursor = 0;
        } else if (edge > DISPLAY_WIDTH) {
            *cursor = DISPLAY_WIDTH;
        } else {
            *cursor = edge;
        }
        cursor++;

        edge = x - across;
        if (edge > DISPLAY_WIDTH) {
            *cursor++ = DISPLAY_WIDTH;
        } else if (edge < 0) {
            *cursor++ = 0;
        } else {
            *cursor++ = edge;
        }

        cursor += gHBlankCopySize - 2;
        minY++;
    }
}

/** 0x08006950, sub_8007A08: both edges of a window the same on every line from `minY` up to `maxY`: `right` and
 *  then `left`. */
void sub_8007A08(u8 bg, u8 left, u8 minY, u8 right, u8 maxY)
{
    int_vcount *cursor;

    gFlags |= FLAGS_EXECUTE_HBLANK_COPY;

    if (bg >= 2) {
        gHBlankCopySize = sizeof(REG_WIN0H) * 2;

        if (bg & 1) {
            cursor = &((int_vcount *)gBgOffsetsHBlankPrimary)[2];
            gHBlankCopyTarget = (void *)&REG_WIN0H;
        } else {
            cursor = &((int_vcount *)gBgOffsetsHBlankPrimary)[0];
            gHBlankCopyTarget = (void *)&REG_WIN0H;
        }
    } else {
        gHBlankCopySize = sizeof(REG_WIN0H);
        cursor = &((int_vcount *)gBgOffsetsHBlankPrimary)[0];

        if (bg & 1) {
            gHBlankCopyTarget = (void *)&REG_WIN1H;
        } else {
            gHBlankCopyTarget = (void *)&REG_WIN0H;
        }
    }

    cursor = IncCursor(cursor, gHBlankCopySize * minY);

    while (minY < maxY) {
        *cursor = right;
        cursor++;
        *cursor = left;
        cursor = (int_vcount *)(gHBlankCopySize + (uintptr_t)cursor) - 1;
        minY++;
    }
}

/** 0x08006A08, sub_8007AC0: a rotating background drawn wider line by line from `minY` up to `maxY`: each line's
 *  first number is the background's own plus four for every line left to `maxY`. */
void sub_8007AC0(u8 bg, u8 minY, u8 maxY)
{
    u16 *cursor;
    u16 pa;

    gFlags |= FLAGS_EXECUTE_HBLANK_COPY;
    gHBlankCopyTarget = (void *)&REG_BG2PA_BYTES[(bg - 2) * 16];
    gHBlankCopySize = 2;
    cursor = &((u16 *)gBgOffsetsHBlankPrimary)[minY];
    pa = gBgAffineRegs[bg - 2].pa;

    while (minY < maxY) {
        *cursor++ = pa + (maxY - minY) * 4;
        minY++;
    }
}
