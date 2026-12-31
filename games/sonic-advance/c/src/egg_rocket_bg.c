// Egg Rocket Zone act 1's background: the launch tower at sunset, the rocket's climb through the clouds as each stage
// of it drops away, and the stars above, with the sky's glow faded in line by line by an H-blank callback.
// Sources: SAT-R/sa1 at fdd8956, src/game/stage/backgrounds/zone_6.c and zone_6_hblank.c.
#include "core.h"
#include "stage.h"
#include "stage_init.h"
#include "egg_rocket_bg.h"
#include "time.h"

s32 Div(s32 num, s32 denom);

// a background's control: how big its map is, and which block of video memory holds it
#define BGCNT_SIZE_MASK 0xC000
#define BGCNT_SIZE_256x256 0x0000
#define BGCNT_SIZE_256x512 0x8000
#define BGCNT_MAP_MASK 0x1F00
#define BGCNT_MAP(block) ((block) << 8)
// the blocks of the background's three maps: the stars, the clouds, and the launch tower at sunset
#define MAP_STARS 26
#define MAP_CLOUDS 27
#define MAP_SUNSET 28
// the display's control: background 0 shown
#define DISPCNT_BG0_ON 0x0100
// the blend: background 0 made brighter
#define BLDCNT_BRIGHTEN_BG0 0x0081
// the hardware's registers the H-blank callback writes: background 0's control and its place, and the brightness
#define REG_BG0CNT 0x008
#define REG_BG0HOFS 0x010
#define REG_BLDY 0x054

/** The camera as this background reads it: its flags, which stage_init.h has as unk26 with a sign, as a field with
 *  none (the original reads and writes them so, and a cast of that field doesn't come out as the same bytes). */
struct StageCameraFlags {
  /* 0x00 */ u8 filler0[0x26];
  /* 0x26 */ u16 flags;
};
#define CAMERA_FLAGS(cam) (((struct StageCameraFlags *)(cam))->flags)
// the camera's flags: the background left alone, the rocket's first stage about to drop, and the background done
// with what it was waiting for
#define CAMERA_BG_HELD 0x2000
#define CAMERA_BG_STAGE_DROPS 0x4000
#define CAMERA_BG_DONE 0x8000

// how far the sunset moves across the whole stage: a pixel for each 51 of the camera's
#define SUNSET_SCROLL_DIVISOR 816
// the line of its map the sunset is shown from
#define BG_LINE_OUTSIDE_START 256
// the screen's line where the sky's glow starts, under the stars
#define GLOW_LINE 100

/** The sky over the rocket shown on background 0 and made brighter, its glow faded in by the H-blank callback in a
 *  game for one, and in a game for more left as its map's lower half. */
#define SHOW_GLOW()                                                             \
  {                                                                             \
    gBldRegs.bldCnt = BLDCNT_BRIGHTEN_BG0;                                      \
    gBldRegs.bldY = 0;                                                          \
    if (gGameMode < 2) {                                                        \
      gHBlankCallbacks[gNumHBlankCallbacks++] = CODE(HBlankCallback_803FA1C);   \
      gFlags |= FLAGS_EXECUTE_HBLANK_CALLBACKS;                                 \
    } else {                                                                    \
      gBgCntRegs[0] &= ~BGCNT_SIZE_MASK;                                        \
      gBgCntRegs[0] |= BGCNT_SIZE_256x512;                                      \
      gBgScrollRegs[0][1] = DISPLAY_HEIGHT;                                     \
    }                                                                           \
  }

/** StageBgUpdate_Zone6Act1, 0x0803EE50: Egg Rocket Zone act 1's background, by how far up the rocket the stage is: on
 *  the ground the launch tower at sunset, moved slowly across; then the sunset left behind as the map scrolls down;
 *  then the clouds; and at the top the stars, with the sky's glow under them on background 0. */
void StageBgUpdate_Zone6Act1(s32 x, s32 y) {
  struct StageCamera *cam = &gStageCamera;

  x -= cam->unk10;

  if (CAMERA_FLAGS(cam) & CAMERA_BG_HELD) {
    TIME(0x0803EE50, 0x0803EE78, 0x0803EE7Bu, IW, IW);
    TIME(0x0803EE7A, 0x0803EE7A, 0x0803F3BDu);
    TIME(0x0803F3BC, 0x0803F3CA, BACK);
    return;
  }

  if (gUnknown_03005148 == 0) {
    // on the ground: the whole map, 512 lines tall, shown from the launch tower
    gBgCntRegs[3] &= ~BGCNT_SIZE_MASK;
    gBgCntRegs[3] |= BGCNT_SIZE_256x512;
    gBgCntRegs[3] &= ~BGCNT_MAP_MASK;
    gBgCntRegs[3] |= BGCNT_MAP(MAP_SUNSET);

    TIME(0x0803EE50, 0x0803EE78, 0x0803EE7Du, IW, IW);
    TIME(0x0803EE7C, 0x0803EE82, 0x0803EE85u, IW);
    TIME(0x0803EE84, 0x0803EEAA, 0x080997E5u, IW, IW);
    gBgScrollRegs[3][0] = cam->unk28 = Div(x * 16, SUNSET_SCROLL_DIVISOR);
#ifndef MATCHING
    if (gba_clock_swi(0x080997E4, 6, (u32)(x * 16), SUNSET_SCROLL_DIVISOR, 0, NULL) == 0) TIME(0x080997E6, 0x080997E6, BACK);
#endif

    cam->unk2A = BG_LINE_OUTSIDE_START;
    gBgScrollRegs[3][1] = cam->unk2A;
    TIME(0x0803EEAC, 0x0803EEBC, 0x0803F3BDu, IW, IW, IW, IW);
    TIME(0x0803F3BC, 0x0803F3CA, BACK);
  } else if (gUnknown_03005148 < 3) {
    if (!(CAMERA_FLAGS(cam) & CAMERA_BG_DONE)) {
      // lifting off: the sunset still, until the scrolling the stage's time gives comes round to where it is
      gBgCntRegs[3] &= ~BGCNT_SIZE_MASK;
      gBgCntRegs[3] |= BGCNT_SIZE_256x512;
      gBgCntRegs[3] &= ~BGCNT_MAP_MASK;
      gBgCntRegs[3] |= BGCNT_MAP(MAP_SUNSET);

      gBgScrollRegs[3][0] = cam->unk28 = Div(x * 16, SUNSET_SCROLL_DIVISOR);

      if ((-(gUnknown_03005120 * 2) & 0x1FF) == gBgScrollRegs[3][1]) {
        CAMERA_FLAGS(cam) |= CAMERA_BG_DONE;
      }
    } else {
      // climbing: the map scrolls down two lines a frame, and once round is only its upper half, over and over
      if ((-(gUnknown_03005120 * 2) & 0x1FF) == 0) {
        gBgCntRegs[3] &= ~BGCNT_SIZE_MASK;
        gBgCntRegs[3] |= BGCNT_SIZE_256x256;
      }

      gBgCntRegs[3] &= ~BGCNT_MAP_MASK;
      gBgCntRegs[3] |= BGCNT_MAP(MAP_SUNSET);

      gBgScrollRegs[3][0] = cam->unk28 = 0;

      if ((gBgCntRegs[3] & BGCNT_SIZE_MASK) == BGCNT_SIZE_256x256) {
        gBgScrollRegs[3][1] = cam->unk2A = -(gUnknown_03005120 * 2) & 0xFF;
      } else {
        gBgScrollRegs[3][1] = cam->unk2A = -(gUnknown_03005120 * 2) & 0x1FF;
      }
    }
  } else if (gUnknown_03005148 == 3) {
    if ((gBgCntRegs[3] & BGCNT_MAP_MASK) == BGCNT_MAP(MAP_SUNSET)) {
      // the sunset's sky still going by, until the first stage drops: then the clouds' map, from its lower half
      gBgScrollRegs[3][0] = cam->unk28 = 0;
      gBgScrollRegs[3][1] = cam->unk2A = -(gUnknown_03005120 * 2) & 0xFF;

      if ((-(gUnknown_03005120 * 2) & 0x1FF) == 256) {
        if (CAMERA_FLAGS(cam) & CAMERA_BG_STAGE_DROPS) {
          gBgScrollRegs[3][1] = cam->unk2A = BG_LINE_OUTSIDE_START;

          gBgCntRegs[3] &= ~BGCNT_SIZE_MASK;
          gBgCntRegs[3] |= BGCNT_SIZE_256x512;

          gBgCntRegs[3] &= ~BGCNT_MAP_MASK;
          gBgCntRegs[3] |= BGCNT_MAP(MAP_CLOUDS);
        }
      }
    } else if ((gBgCntRegs[3] & BGCNT_MAP_MASK) == BGCNT_MAP(MAP_CLOUDS)) {
      // the clouds going by, until their map has come round: then the stars' map, from its lower half
      u16 mask;

      gBgScrollRegs[3][0] = cam->unk28 = 0;
      gBgScrollRegs[3][1] = cam->unk2A = -(gUnknown_03005120 * 2) & 0x1FF;

      mask = 0x1FF;
      if ((-(gUnknown_03005120 * 2) & mask) == 0) {
        gBgScrollRegs[3][1] = cam->unk2A = -(gUnknown_03005120 * 2 + 256) & mask;

        gBgCntRegs[3] &= ~BGCNT_SIZE_MASK;
        gBgCntRegs[3] |= BGCNT_SIZE_256x512;

        gBgCntRegs[3] &= ~BGCNT_MAP_MASK;
        gBgCntRegs[3] |= BGCNT_MAP(MAP_STARS);
      }
    } else if ((gBgCntRegs[3] & BGCNT_SIZE_MASK) == BGCNT_SIZE_256x512) {
      // the last of the clouds leaving the screen's bottom, with the stars coming in on background 0 over them
      gBgScrollRegs[3][0] = cam->unk28 = 0;
      gBgScrollRegs[3][1] = cam->unk2A = -(gUnknown_03005120 * 2 + 256) & 0x1FF;

      if (gBgScrollRegs[3][1] < DISPLAY_HEIGHT) {
        gDispCnt |= DISPCNT_BG0_ON;

        gBgCntRegs[0] = gBgCntRegs[3] & ~BGCNT_SIZE_MASK;
        gBgCntRegs[0] |= BGCNT_SIZE_256x256;

        gBgCntRegs[0] &= ~BGCNT_MAP_MASK;
        gBgCntRegs[0] |= BGCNT_MAP(MAP_STARS);

        gBgScrollRegs[0][0] = cam->unk28 = 0;
        gBgScrollRegs[0][1] = cam->unk2A = (gUnknown_03005120 >> 3) & 0xFF;

        SHOW_GLOW();
      }

      if (gBgScrollRegs[3][1] == 0) {
        // the clouds gone: background 3 is the stars' upper half from now on
        gBgScrollRegs[3][1] = cam->unk2A = -(gUnknown_03005120 * 2) & 0xFF;

        gBgCntRegs[3] &= ~BGCNT_SIZE_MASK;
        gBgCntRegs[3] |= BGCNT_SIZE_256x256;

        gBgCntRegs[3] &= ~BGCNT_MAP_MASK;
        gBgCntRegs[3] |= BGCNT_MAP(MAP_STARS);

        gBgScrollRegs[0][0] = cam->unk28 = 0;
        gBgScrollRegs[0][1] = cam->unk2A = (gUnknown_03005120 >> 1) & 0xFF;

        SHOW_GLOW();
      }
    } else {
      // in space: the stars drifting slowly on background 3, and nearer ones on background 0 over the glow
      gBgCntRegs[3] &= ~BGCNT_SIZE_MASK;
      gBgCntRegs[3] |= BGCNT_SIZE_256x256;

      gBgCntRegs[3] &= ~BGCNT_MAP_MASK;
      gBgCntRegs[3] |= BGCNT_MAP(MAP_STARS);

      gBgScrollRegs[3][0] = cam->unk28 = 0;
      gBgScrollRegs[3][1] = cam->unk2A = (gUnknown_03005120 >> 6) & 0xFF;

      gBgCntRegs[0] &= ~BGCNT_SIZE_MASK;
      gBgCntRegs[0] |= BGCNT_SIZE_256x256;

      gBgCntRegs[0] &= ~BGCNT_MAP_MASK;
      gBgCntRegs[0] |= BGCNT_MAP(MAP_STARS);

      gBgScrollRegs[0][0] = cam->unk28 = 116;
      gBgScrollRegs[0][1] = cam->unk2A = (gUnknown_03005120 >> 3) & 0xFF;

      SHOW_GLOW();

      if (!(CAMERA_FLAGS(cam) & CAMERA_BG_DONE)) {
        // background 0 line by line: the near stars down to the glow, the glow's edge, and under it the planet,
        // which rises a line each 32 frames and wraps round once it is 72 lines up
        sub_80078D4(0, 0, GLOW_LINE, (u16)gBgScrollRegs[0][0], (u16)gBgScrollRegs[0][1]);
        sub_80078D4(0, GLOW_LINE, GLOW_LINE + 4, 0, DISPLAY_HEIGHT);

        if (128 - ((gUnknown_03005120 >> 5) & 0x7F) > 56) {
          sub_80078D4(0, GLOW_LINE + 4, DISPLAY_HEIGHT, 0, ((gUnknown_03005120 >> 5) & 0x7F) + 160);
        } else {
          u8 split = 232 - ((gUnknown_03005120 >> 5) & 0x7F);
          u8 from;

          sub_80078D4(0, GLOW_LINE + 4, split, 0, ((gUnknown_03005120 >> 5) & 0x7F) + 160);

          from = 232 - ((gUnknown_03005120 >> 5) & 0x7F);
          sub_80078D4(0, from, DISPLAY_HEIGHT, 0, ((gUnknown_03005120 >> 5) & 0x7F) + 32);
        }
      }
    }
  }
}

/** HBlankCallback_803FA1C, 0x0803F9E8: on the screen's line 100 makes background 0 its map's lower half, from its
 *  top, and on the 32 lines from 102 makes the sky less bright by a step each two lines. */
void HBlankCallback_803FA1C(u8 vcount) {
  // (timed a store at a time, as where in its line each lands is what the picture shows)
  TIME(0x0803F9E8, 0x0803F9F0, vcount == GLOW_LINE ? 0x0803F9F3 : 0x0803FA21);
  if (vcount == GLOW_LINE) {
    REG_WRITE16(REG_BG0CNT, REG_READ16(REG_BG0CNT) & ~BGCNT_SIZE_MASK);
    TIME(0x0803F9F2, 0x0803F9FA, 0x0803F9FD, 0x04000008, 0x04000008);
    REG_WRITE16(REG_BG0CNT, REG_READ16(REG_BG0CNT) | BGCNT_SIZE_256x512);
    TIME(0x0803F9FC, 0x0803FA06, 0x0803FA09, 0x04000008, 0x04000008);
    REG_WRITE32(REG_BG0HOFS, DISPLAY_HEIGHT << 16);
    TIME(0x0803FA08, 0x0803FA10, 0x0803FA39, 0x04000010);
  } else if (vcount > GLOW_LINE + 1 && vcount < GLOW_LINE + 34) {
    TIME(0x0803FA20, 0x0803FA2A, 0x0803FA2D);
    REG_WRITE16(REG_BLDY, 16 - ((vcount - (GLOW_LINE + 1)) >> 1));
    TIME(0x0803FA2C, 0x0803FA36, 0x0803FA39, 0x04000054);
  } else {
    TIME(0x0803FA20, 0x0803FA2A, 0x0803FA39);
  }
  TIME(0x0803FA38, 0x0803FA38, BACK);
}
