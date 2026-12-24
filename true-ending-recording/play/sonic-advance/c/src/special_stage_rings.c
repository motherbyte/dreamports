// Special stage rings: section index, collection bitset, 3D ring drawing, and pickup spawning.
#include "special_stage.h"
#include "save.h"

#define AFFINE_PARAM(set, which) (*(s16 *)&gOamBuffer[(set) * 4 + (which)].fractional)

extern struct OamData *iwram_end;
struct OamData *OamMalloc(u8 order);
s32 Div(s32 num, s32 denom);

/** CreateSpStageRings, 0x0802C904: indexes layout ring sections, allocates the collected-ring bitset, and spawns the
 *  ring drawer task. */
void CreateSpStageRings(void) {
  const struct SpLayoutEntry *layout = gUnknown_087B97F8[gUnknown_08480034[gCurrentLevel]];
  u16 idx = 0;
  u8 sec;
  u16 size;
  u8 *bits;
  struct Task *t;
  struct SpRingsTask *rt;
  struct Sprite *s;

  for (sec = 0; sec < 16; sec++) {
    while ((u32)(sec << 12) > (u32)(layout[idx].z + 768) && layout[idx].kind != 0xFFFF) {
      idx++;
    }
    gUnknown_03005840[sec] = idx;
  }

  size = ((idx >> 3) + 4) & 0xFFFC;
  bits = EwramMalloc(size);
  DMA3_FILL32(0, bits, size);

  t = TaskCreate(CODE(Task_SpStageRings), sizeof(struct SpRingsTask), 0x1300, 0, CODE(TaskDestructor_SpStageRings));
  rt = TASK_DATA(t);
  rt->collectedBits = bits;
  s = &rt->s;
  s->x = 0;
  s->y = 0;
  s->graphics.dest = (void *)(OBJ_VRAM0 + 0x800);
  s->oamFlags = 0x500;
  s->graphics.size = 0;
  s->graphics.anim = 0x31B;
  s->variant = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = -1;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->frameFlags = 0x2030;
}

/** Task_SpStageRings, 0x0802CA60: resets depth matrices each frame, checks ring pickups, and projects and stamps all
 *  visible rings from the layout. */
void Task_SpStageRings(void) {
  struct SpRingsTask *rt = TASK_DATA(gCurTask);
  const struct SpLayoutEntry *layout = gUnknown_087B97F8[gUnknown_08480034[gCurrentLevel]];
  struct SpStagePlayer *p = &gUnknown_03005690;
  struct Sprite *ps = &gUnknown_030055F0.s;
  struct Sprite *s = &rt->s;
  struct SpSpriteTransform *tf = &rt->tf;
  const struct SpriteDimensions *dims;
  u8 *bits;
  u8 drawn = 0;
  u16 idx;
  s32 rx, ry, rz;
  s16 depth;
  s32 minZ, maxZ;
  vu16 mat;

  DMA3_FILL16(0x7FFF, gUnknown_03005670, sizeof(gUnknown_03005670));
  DMA3_FILL16(0, gUnknown_030057E0, sizeof(gUnknown_030057E0));

  bits = rt->collectedBits;
  UpdateSpriteAnimation(s);
  dims = s->dimensions;

  {
    s32 z = p->depth >> 8;
    s32 zMax = z + 768;
    idx = gUnknown_03005840[(u8)(zMax >> 12)];
    minZ = z - 192;
    maxZ = zMax;
  }

  while (layout[idx].z < maxZ) {
    s32 d, scale;
    s16 projX;
    s16 projY;

    if (layout[idx].kind == 0xFFFF) return;

    if (layout[idx].kind != 0 || layout[idx].z < minZ || ((bits[idx >> 3] >> (idx & 7)) & 1)) {
      idx++;
      continue;
    }

    rx = layout[idx].x << 8;
    ry = layout[idx].y << 8;
    rz = layout[idx].z << 8;

    depth = (p->depth >> 8) - layout[idx].z;
    d = depth + 768;
    d >>= 3;
    if (d == 0) d = 1;
    d *= d * d * d;
    d /= 408;

    scale = (d / 512) + 56;
    projX = ((rx * scale) / 640) >> 8;
    projY = ((ry * scale) / 640) >> 8;

    if (!(p->flags & 1) && p->state != 2 && (p->depth >> 8) >= (rz >> 8) - 32 && (p->depth >> 8) <= (rz >> 8)) {
      s32 x0 = projX + s->hitboxes[0].left;
      s32 px0 = (p->x >> 8) + ps->hitboxes[0].left;
      if ((x0 <= px0 && x0 + (s->hitboxes[0].right - s->hitboxes[0].left) >= px0)
          || (x0 >= px0 && px0 + (ps->hitboxes[0].right - ps->hitboxes[0].left) >= x0)) {
        s32 y0 = projY + s->hitboxes[0].top;
        s32 py0 = (p->y >> 8) + ps->hitboxes[0].top;
        if ((y0 <= py0 && y0 + (s->hitboxes[0].bottom - s->hitboxes[0].top) >= py0)
            || (y0 >= py0 && py0 + (ps->hitboxes[0].bottom - ps->hitboxes[0].top) >= y0)) {
          struct Task *bt = TaskCreate(CODE(Task_SpStageObjectBurst), sizeof(struct SpStageObject), 0x1500, 0, NULL);
          struct SpStageObject *bo = TASK_DATA(bt);
          u8 slot;

          bo->kind = 1;
          bo->x = rx;
          bo->y = ry;
          bo->z = rz;
          bo->depth = 0;
          bo->vx = 0;
          bo->vy = 0;
          bo->vz = 0;
          bo->ax = 0;
          bo->ay = 0;
          bo->az = 0;
          bo->anim = gUnknown_0848018C[bo->kind][0];
          bo->variant = gUnknown_0848018C[bo->kind][1];

          {
            s32 d0 = depth;
            for (slot = 0; slot < 16; slot++) {
              if (gUnknown_03005670[slot] == 0x7FFF) {
                gUnknown_03005670[slot] = d0;
                break;
              }
              if (gUnknown_03005670[slot] == d0) {
                break;
              }
            }
          }

          bo->matrix = slot + 1;
          bo->flags = 1;
          {
            struct Sprite *bs = &bo->s;
            bs->graphics.dest = (void *)(OBJ_VRAM0 + (gUnknown_084801C4[bo->kind] << 5));
            bs->graphics.size = 0;
            bs->graphics.anim = bo->anim;
            bs->variant = bo->variant;
            bs->prevVariant = -1;
            bs->qAnimDelay = 0;
            bs->animSpeed = SPRITE_ANIM_SPEED_1;
            bs->qAnimDelay = 0;
            bs->animSpeed = SPRITE_ANIM_SPEED_1;
            bs->palId = 0;
            bs->frameFlags = 0x2020 | bo->matrix;
            bs->oamFlags = 0x7C0;
          }

          gUnknown_03005078++;
          SpStagePlayRingSound();
          bits[idx >> 3] |= 1 << (idx & 7);
          idx++;
          continue;
        }
      }
    }

    {
      u8 slot;
      u8 matrix;

      {
        s32 d0 = depth;
        for (slot = 0; slot < 16; slot++) {
          if (gUnknown_03005670[slot] == 0x7FFF) {
            gUnknown_03005670[slot] = d0;
            break;
          }
          if (gUnknown_03005670[slot] == d0) {
            break;
          }
        }
      }

      matrix = slot + 1;
      tf->x = projX + gUnknown_03005780.x + 120;
      tf->y = (80 - gUnknown_03005780.y) - projY;
      tf->scaleX = (d / 1024) + 64;
      tf->scaleY = tf->scaleX;

      s->frameFlags = 0x2020 | matrix;
      if (tf->scaleX > 0x100) {
        s->frameFlags |= 0x40;
      }

      s->x = tf->x - ((tf->scaleX * (dims->offsetX - (dims->width >> 1)) + ((dims->width >> 1) << 8)) >> 8);
      s->y = tf->y - ((tf->scaleY * (dims->offsetY - (dims->height >> 1)) + ((dims->height >> 1) << 8)) >> 8);

      if (drawn == 0 || s->oamBaseIndex == 0xFF) {
        s->oamBaseIndex = 0xFF;
        mat = s->frameFlags & 0x1F;
        {
          s8 *matFlags = gUnknown_030057E0;
          if (matFlags[mat] == 0) {
            s16 *param;
            matFlags[mat] = -1;
            param = &AFFINE_PARAM(mat, 0);
            param[0 * 4] = Div(0x10000, tf->scaleX);
            param[1 * 4] = 0;
            param[2 * 4] = 0;
            param[3 * 4] = Div(0x10000, tf->scaleY);
          }
        }
        DisplaySprite(s);
      } else {
        struct OamData *first;
        struct OamData *copy;

        if (s->frameFlags & 0x40) {
          s->x -= dims->width >> 1;
          s->y -= dims->height >> 1;
        }
        mat = s->frameFlags & 0x1F;
        {
          s8 *matFlags = gUnknown_030057E0;
          if (matFlags[mat] == 0) {
            s16 *param;
            *(u8 *)&matFlags[mat] = 0xFF;
            param = &AFFINE_PARAM(mat, 0);
            param[0 * 4] = Div(0x10000, tf->scaleX);
            param[1 * 4] = 0;
            param[2 * 4] = 0;
            param[3 * 4] = Div(0x10000, tf->scaleY);
          }
        }

        first = &gOamMallocBuffer[s->oamBaseIndex];
        copy = OamMalloc((s->oamFlags & 0x7C0) >> 6);
        if (iwram_end == copy) return;

        DMA3_COPY16(first, copy, 6);
        copy->attr0 &= 0xFD00;
        copy->attr1 &= 0xC000;
        copy->attr0 |= ((u8)s->y) | ((s->frameFlags & 0x40) << 3);
        copy->attr1 |= (s->x & 0x1FF) | ((s->frameFlags & 0x1F) << 9);
      }
    }

    idx++;
    drawn++;
  }
}

/** TaskDestructor_SpStageRings, 0x0802D548: frees the ring collection bitset when the ring drawer task ends. */
void TaskDestructor_SpStageRings(struct Task *t) {
  struct SpRingsTask *rt = TASK_DATA(t);
  EwramFree(rt->collectedBits);
}
