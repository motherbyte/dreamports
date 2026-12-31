// The stage's camera in C: each frame it follows the player, draws the level's two map layers where it looks, and
// moves the stage's own background.
#include "stage_init.h"
#include "time.h"
#include "extra_hooks.h"

// (for the console's time: a remainder by the BIOS's stub at 0x080997E8, its swi and its way back)
#ifdef MATCHING
#define MOD_TIME(num, denom)
#else
#define MOD_TIME(num, denom)                                                                                      \
  do {                                                                                                            \
    if (gba_clock_swi(0x080997E8, 6, (u32)(num), (u32)(denom), 0, NULL) == 0) TIME(0x080997EA, 0x080997EC, BACK); \
  } while (0)
#endif

#ifndef MATCHING
static void time_camera_clamp_x(s32 start, s32 minJump, s32 checkStart, s32 storeJump, s32 skipStart, s32 after, s32 v,
                                s32 lo, s32 hi, s32 firstIwCount) {
  if (firstIwCount == 3) {
    TIME(start, minJump, v < lo ? skipStart | 1 : checkStart | 1, IW, IW, IW);
  } else {
    TIME(start, minJump, v < lo ? skipStart | 1 : checkStart | 1, IW);
  }
  if (v >= lo) {
    TIME(checkStart, storeJump - 2, v <= hi ? skipStart | 1 : storeJump | 1, IW);
    if (v > hi) TIME(storeJump, storeJump, skipStart | 1);
  }
  TIME(skipStart, skipStart, after | 1);
}

static void time_camera_clamp_y(s32 start, s32 minJump, s32 checkStart, s32 maxJump, s32 assignStart, s32 after, s32 v,
                                s32 lo, s32 hi) {
  TIME(start, minJump, v < lo ? assignStart | 1 : checkStart | 1, IW);
  if (v < lo) {
    TIME(assignStart, assignStart, after | 1);
  } else {
    TIME(checkStart, maxJump, v <= hi ? after | 1 : assignStart | 1, IW);
    if (v > hi) TIME(assignStart, assignStart, after | 1);
  }
}
#endif

s32 Mod(s32 num, s32 denom);
void UpdateBgAnimationTiles(struct Background *bg);
void UpdateCamera(void);
void RenderMetatileLayers(s32 x, s32 y);
void StageBgUpdate_Zone1Acts12(s32 x, s32 y);

extern u8 gOamMatrixIndex;

/** A player of another console on the link cable, as this one keeps it: where they are, and how far their sprite
 *  sits above their feet. */
struct CameraLinkPlayer {
  /* 0x00 */ u8 filler0[0x50];
  /* 0x50 */ s16 x;
  /* 0x52 */ s16 y;
  /* 0x54 */ u16 unk54;
  /* 0x56 */ u8 unk56;
  /* 0x57 */ u8 unk57;
  /* 0x58 */ s8 unk58[4];
};

#define CAMERA_CLAMP(value, min, max)                       \
  ({                                                        \
    s32 clamped;                                            \
    if ((value) < (min)) {                                  \
      clamped = (min);                                      \
    } else {                                                \
      clamped = (value) > (max) ? (max) : (value);          \
    }                                                       \
    clamped;                                                \
  })

/** Task_803F6CC, 0x0803F6CC: the camera's task, each frame of the stage: the camera's update, and the sprites'
 *  rotations counted from 4 again. */
void Task_803F6CC(void) {
  TIME(0x0803F6CC, 0x0803F6D0, 0x0803E3DD);
#ifndef MATCHING
  sa_rush_camera_tick();
#endif
  UpdateCamera();
  gOamMatrixIndex = 4;
  TIME(0x0803F6D2, 0x0803F6DA, BACK, IW);
}

/** UpdateCamera, 0x0803E3DC: the camera kept within the stage, then, unless it's held for some frames, the place it
 *  heads for: the player's, or on the link cable the player it watches, with the sprite's height eased in 5 pixels a
 *  frame (the other way up when the stage's gravity is). It moves there as fast as each way allows, past a margin
 *  that grows while the player is in the air, unless Knuckles glides, is kept within the stage, shaken, and draws the
 *  level's layers and the stage's background where it now looks. */
void UpdateCamera(void) {
  struct StagePlayer *player = &gStagePlayer;
  struct StageCamera *cam = &gStageCamera;
  s32 newX, newY;
#ifndef MATCHING
  s32 inX, inY, preUnk20, postUnk20, dX, dY;
#endif

  newX = cam->x;
  newY = cam->y;
#ifndef MATCHING
  inX = newX;
  inY = newY;
  time_camera_clamp_x(0x0803E3DC, 0x0803E3F6, 0x0803E3F8, 0x0803E406, 0x0803E408, 0x0803E40A, inX, cam->minX,
                      cam->maxX - 241, 3);
#endif

  newX = CAMERA_CLAMP(newX, cam->minX, cam->maxX - 241);
#ifndef MATCHING
  time_camera_clamp_y(0x0803E40A, 0x0803E410, 0x0803E412, 0x0803E41C, 0x0803E41E, 0x0803E420, inY, cam->minY,
                      cam->maxY - 161);
  TIME(0x0803E420, 0x0803E42A, cam->unk1C != 0 ? 0x0803E42D : 0x0803E43D, IW, IW);
#endif
  newY = CAMERA_CLAMP(newY, cam->minY, cam->maxY - 161);

  if (cam->unk1C != 0) {
    cam->unk1C--;
    TIME(0x0803E42C, 0x0803E430, 0x0803E54B, IW);
  } else {
    s32 unk38, temp;
#ifndef MATCHING
    sa_rush_lead(player);
#endif
    TIME(0x0803E43C, 0x0803E442, gGameMode > 1 ? 0x0803E445 : 0x0803E4DD, IW);
    if (gGameMode > 1) {
      struct CameraLinkPlayer *mpp = TASK_DATA(gMultiplayerPlayerTasks[cam->unk3A]);
      TIME(0x0803E444, 0x0803E466, !(cam->unk26 & 1) ? 0x0803E469 : 0x0803E477, IW, IW, IW, IW);

      if (!(cam->unk26 & 1)) {
        cam->unk8 = (mpp->x + cam->unkC) - 120;
        TIME(0x0803E468, 0x0803E474, 0x0803E477, IW, IW, IW);
      }

      TIME(0x0803E476, 0x0803E47C, !(cam->unk26 & 2) ? 0x0803E47F : 0x0803E54B);
      if (!(cam->unk26 & 2)) {
        unk38 = cam->unk38;
        temp = mpp->unk58[0] - 4;
        TIME(0x0803E47E, 0x0803E498, (gStageFlags & 0x80) ? 0x0803E49B : 0x0803E49D, IW, IW, IW);
        if (gStageFlags & 0x80) {
          temp = -temp;
          TIME(0x0803E49A, 0x0803E49A, 0x0803E49D);
        }

        TIME(0x0803E49C, 0x0803E49E, unk38 == temp ? 0x0803E4CB : 0x0803E4A1);
        if (unk38 != temp) {
          TIME(0x0803E4A0, 0x0803E4A2, unk38 < temp ? 0x0803E4A5 : 0x0803E4C1);
          if (unk38 < temp) {
            unk38 += 5;
            TIME(0x0803E4A4, 0x0803E4A8, unk38 > temp ? 0x0803E4AB : 0x0803E4C9);
            if (unk38 > temp) {
              unk38 = temp;
              TIME(0x0803E4AA, 0x0803E4AA, 0x0803E4C7);
              TIME(0x0803E4C6, 0x0803E4C6, 0x0803E4C9);
            }
          } else {
            unk38 -= 5;
            TIME(0x0803E4C0, 0x0803E4C4, unk38 < temp ? 0x0803E4C7 : 0x0803E4C9);
            if (unk38 < temp) {
              unk38 = temp;
              TIME(0x0803E4C6, 0x0803E4C6, 0x0803E4C9);
            }
          }
          cam->unk38 = unk38;
          TIME(0x0803E4C8, 0x0803E4C8, 0x0803E4CB, IW);
        }

        cam->unkA = (mpp->y + cam->unkE) - 80 + cam->unk22 + unk38;
        TIME(0x0803E4CA, 0x0803E4DA, 0x0803E547, IW, IW, IW);
        TIME(0x0803E546, 0x0803E548, 0x0803E54B, IW);
      }
    } else {
      TIME(0x0803E4DC, 0x0803E4E6, !(cam->unk26 & 1) ? 0x0803E4E9 : 0x0803E4F7, IW);
      if (!(cam->unk26 & 1)) {
        cam->unk8 = (player->x >> 8) + cam->unkC - 120;
#ifndef MATCHING
        cam->unk8 -= sa_rush_lead_x();
#endif
        TIME(0x0803E4E8, 0x0803E4F4, 0x0803E4F7, IW, IW, IW);
      }
      TIME(0x0803E4F6, 0x0803E4FC, !(cam->unk26 & 2) ? 0x0803E4FF : 0x0803E54B);
      if (!(cam->unk26 & 2)) {
        unk38 = cam->unk38;
        temp = player->unkF - 4;
        TIME(0x0803E4FE, 0x0803E514, (gStageFlags & 0x80) ? 0x0803E517 : 0x0803E519, IW, IW, IW);
        if (gStageFlags & 0x80) {
          temp = -temp;
          TIME(0x0803E516, 0x0803E516, 0x0803E519);
        }

        TIME(0x0803E518, 0x0803E51A, unk38 == temp ? 0x0803E537 : 0x0803E51D);
        if (unk38 != temp) {
          TIME(0x0803E51C, 0x0803E51E, unk38 < temp ? 0x0803E521 : 0x0803E52D);
          if (unk38 < temp) {
            unk38 += 5;
            TIME(0x0803E520, 0x0803E524, unk38 > temp ? 0x0803E527 : 0x0803E535);
            if (unk38 > temp) {
              unk38 = temp;
              TIME(0x0803E526, 0x0803E526, 0x0803E533);
              TIME(0x0803E532, 0x0803E532, 0x0803E535);
            }
          } else {
            unk38 -= 5;
            TIME(0x0803E52C, 0x0803E530, unk38 < temp ? 0x0803E533 : 0x0803E535);
            if (unk38 < temp) {
              unk38 = temp;
              TIME(0x0803E532, 0x0803E532, 0x0803E535);
            }
          }
          cam->unk38 = unk38;
          TIME(0x0803E534, 0x0803E534, 0x0803E537, IW);
        }

        cam->unkA = (player->y >> 8) + cam->unkE - 80 + cam->unk22 + unk38;
#ifndef MATCHING
        cam->unkA -= sa_rush_lead_y();
#endif
        TIME(0x0803E536, 0x0803E548, 0x0803E54B, IW, IW, IW, IW);
      }
    }
  }

#ifndef MATCHING
  dX = cam->unk8 - newX;
  TIME(0x0803E54A, 0x0803E556, dX > cam->unk1E ? 0x0803E559 : 0x0803E569, IW, IW);
  // with the Rush boost's lead it keeps to its target sideways, without a dead zone or a speed limit (camera.js)
  if (sa_rush_follows() && gGameMode <= 1) newX = cam->unk8;
  else
#endif
  if ((cam->unk8 - newX) > cam->unk1E) {
    s32 temp = cam->unk8 - newX - cam->unk1E;
    s32 temp2 = cam->shiftX;
#ifndef MATCHING
    temp2 = sa_boost_camera(temp2);
#endif
    TIME(0x0803E558, 0x0803E560, temp2 > temp ? 0x0803E563 : 0x0803E565, IW);
    if (temp2 > temp) {
      temp2 = temp;
      TIME(0x0803E562, 0x0803E562, 0x0803E565);
    }
    newX += temp2;
    TIME(0x0803E564, 0x0803E566, 0x0803E57D);
  } else {
    TIME(0x0803E568, 0x0803E56A, dX < -cam->unk1E ? 0x0803E56D : 0x0803E57D);
    if ((cam->unk8 - newX) < -cam->unk1E) {
      s32 temp = (cam->unk8 - newX) + cam->unk1E;
      s32 temp2 = -cam->shiftX;
#ifndef MATCHING
      temp2 = -sa_boost_camera(-temp2);
#endif
      TIME(0x0803E56C, 0x0803E576, temp2 < temp ? 0x0803E579 : 0x0803E57B, IW);
      if (temp2 < temp) {
        temp2 = temp;
        TIME(0x0803E578, 0x0803E578, 0x0803E57B);
      }

      newX += temp2;
      TIME(0x0803E57A, 0x0803E57A, 0x0803E57D);
    }
  }

#ifndef MATCHING
  inX = newX;
  time_camera_clamp_x(0x0803E57C, 0x0803E582, 0x0803E584, 0x0803E592, 0x0803E594, 0x0803E596, inX, cam->minX,
                      cam->maxX - 240, 1);
#endif
  newX = CAMERA_CLAMP(newX, cam->minX, cam->maxX - 240);

#ifndef MATCHING
  TIME(0x0803E596, 0x0803E5A0, (player->moveState & 2) ? 0x0803E5A3 : 0x0803E5D3, IW);
  if (player->moveState & 2) {
    TIME(0x0803E5A2, 0x0803E5AE, player->character == 2 ? 0x0803E5B1 : 0x0803E5BF, IW);
    if (player->character == 2) TIME(0x0803E5B0, 0x0803E5BC, (s8)player->unk3D == 9 ? 0x0803E5D3 : 0x0803E5BF, IW);
  }
#endif
  if ((player->moveState & 2) && (player->character != 2 || (s8)player->unk3D != 9)) {
    cam->unk20 += 4;
#ifndef MATCHING
    preUnk20 = (s16)cam->unk20;
    TIME(0x0803E5BE, 0x0803E5CC, preUnk20 > 24 ? 0x0803E5CF : 0x0803E5E3, IW, IW);
    if (preUnk20 > 24) TIME(0x0803E5CE, 0x0803E5D0, 0x0803E5E3);
#endif
    cam->unk20 = cam->unk20 < 24 ? cam->unk20 : 24;
  } else {
    cam->unk20 -= 4;
#ifndef MATCHING
    preUnk20 = (s16)cam->unk20;
    TIME(0x0803E5D2, 0x0803E5DE, preUnk20 < 0 ? 0x0803E5E1 : 0x0803E5E3, IW, IW);
    if (preUnk20 < 0) TIME(0x0803E5E0, 0x0803E5E0, 0x0803E5E3);
#endif
    cam->unk20 = cam->unk20 > 0 ? cam->unk20 : 0;
  }
  TIME(0x0803E5E2, 0x0803E5E2, 0x0803E5E5, IW);

#ifndef MATCHING
  dY = cam->unkA - newY;
  postUnk20 = cam->unk20;
  TIME(0x0803E5E4, 0x0803E5F0, dY > postUnk20 ? 0x0803E5F3 : 0x0803E603, IW, IW);
#endif
  if ((cam->unkA - newY) > cam->unk20) {
#ifndef MATCHING
    s32 remY = (cam->unkA - newY) - cam->unk20;
    s32 sy = cam->shiftY;
    TIME(0x0803E5F2, 0x0803E5FA, sy > remY ? 0x0803E5FD : 0x0803E5FF, IW);
    if (sy > remY) TIME(0x0803E5FC, 0x0803E5FC, 0x0803E5FF);
    TIME(0x0803E5FE, 0x0803E600, 0x0803E617);
#endif
    newY += (cam->shiftY > ((cam->unkA - newY) - cam->unk20)) ? ((cam->unkA - newY) - cam->unk20) : cam->shiftY;
  } else {
    TIME(0x0803E602, 0x0803E604, dY < -postUnk20 ? 0x0803E607 : 0x0803E617);
    if ((cam->unkA - newY) < -(cam->unk20)) {
#ifndef MATCHING
      s32 remY = (cam->unkA - newY) + cam->unk20;
      s32 sy = -cam->shiftY;
      TIME(0x0803E606, 0x0803E610, sy < remY ? 0x0803E613 : 0x0803E615, IW);
      if (sy < remY) TIME(0x0803E612, 0x0803E612, 0x0803E615);
      TIME(0x0803E614, 0x0803E614, 0x0803E617);
#endif
      newY += (-cam->shiftY < (cam->unkA - newY) + cam->unk20) ? (cam->unkA - newY) + cam->unk20 : -cam->shiftY;
    }
  }

#ifndef MATCHING
  inY = newY;
  time_camera_clamp_y(0x0803E616, 0x0803E61C, 0x0803E61E, 0x0803E628, 0x0803E62A, 0x0803E62C, inY, cam->minY,
                      cam->maxY - 160);
  TIME(0x0803E62C, 0x0803E62C, 0x0803E62F);
#endif
  newY = CAMERA_CLAMP(newY, cam->minY, cam->maxY - 160);

#ifndef MATCHING
  inX = newX;
  time_camera_clamp_x(0x0803E62E, 0x0803E634, 0x0803E636, 0x0803E644, 0x0803E646, 0x0803E648, inX, cam->minX,
                      cam->maxX - 240, 1);
#endif
  newX = CAMERA_CLAMP(newX, cam->minX, cam->maxX - 240);
#ifndef MATCHING
  inY = newY;
  time_camera_clamp_y(0x0803E648, 0x0803E64E, 0x0803E650, 0x0803E65A, 0x0803E65C, 0x0803E65E, inY, cam->minY,
                      cam->maxY - 160);
#endif
  newY = CAMERA_CLAMP(newY, cam->minY, cam->maxY - 160);
  newX = newX + cam->unk34;
  newY = newY + cam->unk36;

  cam->x = newX;
  cam->y = newY;

  TIME(0x0803E65E, 0x0803E674, 0x0803E691, IW, IW, IW, IW);
  RenderMetatileLayers(newX, newY);

  TIME(0x0803E676, 0x0803E67A, cam->fn2C != NULL ? 0x0803E67D : 0x0803E685, IW);
  if (cam->fn2C != NULL) {
    TIME(0x0803E67C, 0x0803E682, 0x0809984D);
    TIME(0x0809984C, 0x0809984C, (u32)cam->fn2C);
#ifndef MATCHING
    sa_wide_bg_camera(cam->fn2C, &newX, &newY);
#endif
    CALL(cam->fn2C)(newX, newY);
  }
  TIME(0x0803E684, 0x0803E68C, BACK);
}

/** RenderMetatileLayers, 0x0803E690: the level's two map layers, backgrounds 1 and 2, scrolled to where the camera
 *  looks and drawn, the first's tiles animated. In the Moon Zone (level 13), its one layer, background 2, scrolled
 *  on by the stage's clock and wrapped within the zone's width, past its first 72 pixels. */
void RenderMetatileLayers(s32 x, s32 y) {
  struct Background *layer;

  TIME(0x0803E690, 0x0803E6A4, gCurrentLevel == 13 ? 0x0803E6A7 : 0x0803E709, IW);
  if (gCurrentLevel == 13) {
    s32 scrollX = (x + gUnknown_03005120 * 8);
    const s32 scrollMaxX = (28 * 96);

    TIME(0x0803E6A6, 0x0803E6B6, scrollX - 72 > 2687 ? 0x0803E6B9 : 0x0803E6C9, IW);
    if (scrollX - 72 >= scrollMaxX) {
      scrollX -= 72;
      TIME(0x0803E6B8, 0x0803E6C2, 0x080997E9);
      MOD_TIME(scrollX, scrollMaxX);
      scrollX = Mod(scrollX, scrollMaxX) + 72;
      TIME(0x0803E6C4, 0x0803E6C6, 0x0803E6C9);
    }

    x = scrollX;
    TIME(0x0803E6C8, 0x0803E6D0, gCurrentLevel == 13 ? 0x0803E6D3 : 0x0803E709, IW);
    if (gCurrentLevel == 13) {
      layer = &gStageBackgrounds[2];
      gBgScrollRegs[0][0] = x % 8u;
      gBgScrollRegs[0][1] = y % 8u;
      layer->scrollX = x;
      layer->scrollY = y;
      TIME(0x0803E6D2, 0x0803E6EE, 0x080019C1, IW, IW, IW, IW);
      DrawBackground(layer);
      TIME(0x0803E6F0, 0x0803E6F0, 0x0803E743);
      TIME(0x0803E742, 0x0803E74C, BACK);
      return;
    }
  }

  if (gCurrentLevel != 13) {
    layer = &gStageBackgrounds[1];
    gBgScrollRegs[1][0] = x % 8u;
    gBgScrollRegs[1][1] = y % 8u;
    layer->scrollX = x;
    layer->scrollY = y;
    TIME(0x0803E708, 0x0803E726, 0x080019C1, IW, IW, IW, IW);
    DrawBackground(layer);
    TIME(0x0803E728, 0x0803E72C, 0x080025B1);
    UpdateBgAnimationTiles(layer);

    layer = &gStageBackgrounds[2];
    gBgScrollRegs[2][0] = x % 8u;
    gBgScrollRegs[2][1] = y % 8u;
    layer->scrollX = x;
    layer->scrollY = y;
    TIME(0x0803E72E, 0x0803E740, 0x080019C1, IW, IW, IW, IW);
    DrawBackground(layer);
  }
  TIME(0x0803E742, 0x0803E74C, BACK);
}

/** StageBgUpdate_Zone1Acts12, 0x0803E758: Neo Green Hill's background, background 3, drawn unscrolled, and each of
 *  its lines moved by the H-blank's copy: its three bands of clouds by the stage's clock, slower the lower they are,
 *  its big clouds and islands not at all, and its water by the camera, faster the lower the line. */
void StageBgUpdate_Zone1Acts12(s32 x, s32 y) {
  struct StageCamera *cam = &gStageCamera;
  struct Background *bg;
  u16 *offsets;
  s32 i;

  x -= cam->unk10;

  bg = &gStageBackgrounds[3];

  gBgScrollRegs[3][0] = cam->unk28 = 0;
  gBgScrollRegs[3][1] = cam->unk2A = 0;

  bg->scrollX = 0;
  bg->scrollY = 0;
  TIME(0x0803E758, 0x0803E778, 0x080019C1, IW, IW, IW, IW, IW, IW, IW);
  DrawBackground(bg);

  gFlags |= FLAGS_EXECUTE_HBLANK_COPY;
  gHBlankCopyTarget = (void *)0x0400001C;
  gHBlankCopySize = 4;

  offsets = gBgOffsetsHBlankPrimary;

  for (i = 0; i < 8; i++) {
    *offsets++ = (gUnknown_03005120 >> 4) & 0xFF;
    *offsets++ = 0;
#ifndef MATCHING
    if (i == 0) TIME(0x0803E77A, 0x0803E7AC, 0x0803E79B, IW, IW, IW, IW, IW, IW, IW, IW);
    else TIME(0x0803E79A, 0x0803E7AC, i < 7 ? 0x0803E79B : 0x0803E7AF, IW, IW, IW);
#endif
  }

  for (i = 0; i < 16; i++) {
    *offsets++ = (gUnknown_03005120 >> 5) & 0xFF;
    *offsets++ = 0;
#ifndef MATCHING
    if (i == 0) TIME(0x0803E7AE, 0x0803E7C8, 0x0803E7B7, IW, IW, IW);
    else TIME(0x0803E7B6, 0x0803E7C8, i < 15 ? 0x0803E7B7 : 0x0803E7CB, IW, IW, IW);
#endif
  }

  for (i = 24; i < 40; i++) {
    *offsets++ = (gUnknown_03005120 >> 6) & 0xFF;
    *offsets++ = 0;
#ifdef MATCHING
    asm("" ::"r"(i));
#else
    if (i == 24) TIME(0x0803E7CA, 0x0803E7E4, 0x0803E7D3, IW, IW, IW);
    else TIME(0x0803E7D2, 0x0803E7E4, i < 39 ? 0x0803E7D3 : 0x0803E7E7, IW, IW, IW);
#endif
  }

  TIME(0x0803E7E6, 0x0803E7E8, i <= 87 ? 0x0803E7EB : 0x0803E7FB);
#ifndef MATCHING
  if (i <= 87) TIME(0x0803E7EA, 0x0803E7EA, 0x0803E7ED);
#endif
  for (; i < 88; i++) {
    *offsets++ = 0;
    *offsets++ = 0;
    TIME(0x0803E7EC, 0x0803E7F8, i < 87 ? 0x0803E7ED : 0x0803E7FB, IW, IW);
  }

  TIME(0x0803E7FA, 0x0803E7FC, i <= 159 ? 0x0803E7FF : 0x0803E81B);
#ifndef MATCHING
  if (i <= 159) TIME(0x0803E7FE, 0x0803E806, 0x0803E809, (u32)(i - 86));
#endif
  for (; i < 160; i++) {
    *offsets++ = ((i - 86) * x) >> 8;
    *offsets++ = 0;
    TIME(0x0803E808, 0x0803E818, i < 159 ? 0x0803E809 : 0x0803E81B, IW, IW);
  }
  TIME(0x0803E81A, 0x0803E81E, BACK);
}
