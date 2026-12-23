// Special stage objects: spawner, collision, 3D projection, affine transform, messages, and helper tasks.
#include "special_stage.h"

#define AFFINE_PARAM(set, which) (*(s16 *)&gOamBuffer[(set) * 4 + (which)].fractional)

extern const u16 gUnknown_084A6F04[];
extern const s16 gUnknown_08480104[4];
extern const s16 gUnknown_0848010C[4];
extern const s16 gUnknown_084801E0[12][2];
extern const s16 gUnknown_08480210[8][2];
extern const s16 gUnknown_08480230[][2];

void Task_SpStageObjectUnk_802C09C(void);
void Task_SpStageObjectUnk_802C1F4(void);
s32 Div(s32 num, s32 denom);

/** SpStageCreateFallEffect, 0x0802B1E4: spawns the falling board particle when the player fails a quota. */
void SpStageCreateFallEffect(void) {
  struct SpStagePlayer *p = &gUnknown_03005690;
  struct Task *t = TaskCreate(CODE(Task_SpStageFallEffect), sizeof(struct SpStageObject), 0x10FF, 0, NULL);
  struct SpStageObject *obj = TASK_DATA(t);
  struct Sprite *s = &obj->s;
  struct SpSpriteTransform *tf = &obj->tf;

  obj->x = p->x;
  obj->y = p->y;
  obj->z = p->depth - 0x100;
  obj->depth = p->lift;
  obj->vx = 0;
  obj->vy = 0;
  obj->vz = 0;

  gPseudoRandom = gPseudoRandom * 0x00196225 + 0x3C6EF35F;
  obj->ax = gPseudoRandom & 0xF;
  obj->ay = -((s32)(gPseudoRandom & 0x70) >> 4);
  obj->az = -0x10;
  if (gPseudoRandom & 0x80) {
    obj->ax = -obj->ax;
  }

  obj->unk6E = 0;
  obj->kind = 14;
  obj->anim = gUnknown_084A6F04[p->character] + 34;
  obj->variant = 1;
  obj->flags = 0;

  s->graphics.dest = (void *)(OBJ_VRAM0 + 0x1400);
  s->graphics.size = 0;
  s->graphics.anim = obj->anim;
  s->variant = obj->variant;
  s->prevVariant = -1;
  s->qAnimDelay = 0;
  s->animSpeed = SPRITE_ANIM_SPEED_1;

  obj->matrix = SpStageAllocDepthMatrix((p->depth >> 8) - (obj->z >> 8));
  s->x = (obj->x >> 8) + 120;
  s->y = 80 - (obj->y >> 8);
  s->oamFlags = 0x100;
  s->qAnimDelay = 0;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->frameFlags = 0x2020 | obj->matrix;

  tf->rotation = 0;
  tf->scaleX = 0x40;
  tf->scaleY = 0x40;
  tf->x = s->x;
  tf->y = s->y;
}

/** Task_SpStageSpawner, 0x0802B3B4: spawns layout objects and checkpoint/finish markers ahead of the player. */
void Task_SpStageSpawner(void) {
  struct SpStageSpawner *sp = TASK_DATA(gCurTask);
  struct SpStagePlayer *p = &gUnknown_03005690;
  struct SpStageCheckpoint *cp = &gUnknown_030055E0;
  const struct SpLayoutEntry *layout = gUnknown_087B97F8[gUnknown_08480034[gCurrentLevel]];
  struct Task *t;
  struct SpStageObject *obj;

  if (sp->done != 0) return;
  if (cp->kind == 1) return;

  while (layout[sp->index].z < (p->depth >> 8) + 768) {
    if (layout[sp->index].kind == 0xFFFF) {
      t = TaskCreate(CODE(Task_SpStageEndMarker), sizeof(struct SpStageObject), 0x1F00, 0, NULL);
      obj = TASK_DATA(t);
      obj->kind = 1;
      obj->z = layout[sp->index].z << 8;
      sp->lastZ = layout[sp->index].z;
      sp->index++;
      sp->done = 1;
      break;
    } else if (layout[sp->index].kind == 0x7FFF) {
      t = TaskCreate(CODE(Task_SpStageEndMarker), sizeof(struct SpStageObject), 0x1F00, 0, NULL);
      obj = TASK_DATA(t);
      obj->kind = 2;
      obj->z = layout[sp->index].z << 8;
    } else if (layout[sp->index].kind == 0) {
      sp->index++;
      continue;
    } else {
      t = TaskCreate(CODE(Task_SpStageObjectInit), sizeof(struct SpStageObject), 0x1500, 0, NULL);
      obj = TASK_DATA(t);
      obj->kind = layout[sp->index].kind;
      obj->x = layout[sp->index].x << 8;
      obj->y = layout[sp->index].y << 8;
      obj->z = layout[sp->index].z << 8;
      obj->layoutId = sp->index;
      obj->timer = 11;
      obj->unk70 = 0;
    }
    sp->lastZ = layout[sp->index].z;
    sp->index++;
  }
}

/** SpStageShareGraphics, 0x0802B5AC: marks a sprite to skip tile upload if another object already queued the same
 *  animation and variant this frame. */
void SpStageShareGraphics(struct Sprite *s) {
  s32 i;

  if (s->graphics.anim == 0x31D && s->variant == 0) return;

  for (i = 0; i < 16; i++) {
    if (gUnknown_030056F0[i][0] == s->graphics.anim && gUnknown_030056F0[i][1] == s->variant) {
      s->frameFlags |= 0xC0000;
      return;
    }
  }

  for (i = 0; i < 16; i++) {
    if (gUnknown_030056F0[i][0] == 0 && gUnknown_030056F0[i][1] == 0) {
      gUnknown_030056F0[i][0] = s->graphics.anim;
      gUnknown_030056F0[i][1] = s->variant;
      return;
    }
  }
}

/** SpStageObjectCheckHit, 0x0802B63C: checks depth range and 2D hitbox overlap between a special stage object and the
 *  player. */
s32 SpStageObjectCheckHit(struct SpStageObject *obj, struct Sprite *s, s16 x, s16 y) {
  struct Sprite *ps = &gUnknown_030055F0.s;

  if (s->hitboxes[0].index == -1) return 0;

  if (gUnknown_03005690.depth < obj->z - 0x4000 || gUnknown_03005690.depth > obj->z) return 0;

  switch (obj->kind) {
    case 4:
    case 5:
    case 6:
    case 7:
    case 8:
    case 9:
    case 11:
      if (gUnknown_03005690.flags & 2) {
        s32 x0 = x + s->hitboxes[0].left;
        s32 px0 = (gUnknown_03005690.x >> 8) + gUnknown_0848010C[0];
        if ((x0 <= px0 && x0 + (s->hitboxes[0].right - s->hitboxes[0].left) >= px0)
            || (x0 >= px0 && px0 + (gUnknown_0848010C[2] - gUnknown_0848010C[0]) >= x0)) {
          s32 y0 = y + s->hitboxes[0].top;
          s32 py0 = (gUnknown_03005690.y >> 8) + gUnknown_0848010C[1];
          if ((y0 <= py0 && y0 + (s->hitboxes[0].bottom - s->hitboxes[0].top) >= py0)
              || (y0 >= py0 && py0 + (gUnknown_0848010C[3] - gUnknown_0848010C[1]) >= y0)) {
            return 1;
          }
        }
      } else {
        s32 x0 = x + s->hitboxes[0].left;
        s32 px0 = (gUnknown_03005690.x >> 8) + gUnknown_08480104[0];
        if ((x0 <= px0 && x0 + (s->hitboxes[0].right - s->hitboxes[0].left) >= px0)
            || (x0 >= px0 && px0 + (gUnknown_08480104[2] - gUnknown_08480104[0]) >= x0)) {
          s32 y0 = y + s->hitboxes[0].top;
          s32 py0 = (gUnknown_03005690.y >> 8) + gUnknown_08480104[1];
          if ((y0 <= py0 && y0 + (s->hitboxes[0].bottom - s->hitboxes[0].top) >= py0)
              || (y0 >= py0 && py0 + (gUnknown_08480104[3] - gUnknown_08480104[1]) >= y0)) {
            return 1;
          }
        }
      }
      break;
    default: {
      s32 x0 = x + s->hitboxes[0].left;
      s32 px0 = (gUnknown_03005690.x >> 8) + ps->hitboxes[0].left;
      if ((x0 <= px0 && x0 + (s->hitboxes[0].right - s->hitboxes[0].left) >= px0)
          || (x0 >= px0 && px0 + (ps->hitboxes[0].right - ps->hitboxes[0].left) >= x0)) {
        s32 y0 = y + s->hitboxes[0].top;
        s32 py0 = (gUnknown_03005690.y >> 8) + ps->hitboxes[0].top;
        if ((y0 <= py0 && y0 + (s->hitboxes[0].bottom - s->hitboxes[0].top) >= py0)
            || (y0 >= py0 && py0 + (ps->hitboxes[0].bottom - ps->hitboxes[0].top) >= y0)) {
          return 1;
        }
      }
      break;
    }
  }

  return 0;
}

/** SpStageObjectCollide, 0x0802B854: resolves player collision with an active special stage object by kind. */
void SpStageObjectCollide(void) {
  struct SpStageObject *obj = TASK_DATA(gCurTask);
  struct Sprite *s = &obj->s;
  struct SpStagePlayer *p = &gUnknown_03005690;

  if (obj->flags & 1) return;
  if (p->flags & 1) return;
  if (p->state == 2) return;
  if (!SpStageObjectCheckHit(obj, s, obj->projX, obj->projY)) return;

  switch (obj->kind) {
    case 0:
      obj->kind = 1;
      obj->anim = gUnknown_0848018C[1][0];
      obj->variant = gUnknown_0848018C[obj->kind][1];
      obj->flags |= 1;
      obj->vx = 0;
      obj->vy = 0;
      obj->vz = 0;
      obj->ax = 0;
      obj->ay = 0;
      obj->az = 0;
      s->graphics.dest = (void *)(OBJ_VRAM0 + (gUnknown_084801C4[obj->kind] << 5));
      s->graphics.size = 0;
      s->graphics.anim = obj->anim;
      s->variant = obj->variant;
      s->prevVariant = -1;
      s->qAnimDelay = 0;
      s->animSpeed = SPRITE_ANIM_SPEED_1;
      gUnknown_03005078++;
      SpStagePlayRingSound();
      gCurTask->main = CODE(Task_SpStageObjectBurst);
      break;

    case 3:
      obj->kind = 1;
      obj->anim = gUnknown_0848018C[1][0];
      obj->variant = gUnknown_0848018C[obj->kind][1];
      obj->flags |= 1;
      obj->vx = 0;
      obj->vy = 0;
      obj->ax = 0;
      obj->ay = 0;
      s->graphics.dest = (void *)(OBJ_VRAM0 + (gUnknown_084801C4[obj->kind] << 5));
      s->graphics.size = 0;
      s->graphics.anim = obj->anim;
      s->variant = obj->variant;
      s->prevVariant = -1;
      s->qAnimDelay = 0;
      s->animSpeed = SPRITE_ANIM_SPEED_1;
      gUnknown_03005078++;
      SpStagePlayRingSound();
      gCurTask->main = CODE(Task_SpStageObjectUnk_802C1F4);
      break;

    case 2:
      obj->flags |= 1;
      if (!gUnknown_03005730) m4aSongNumStart(150);
      SpStageCreateBumperSparks(obj);
      SpStageCreateBumperRings(obj);
      gCurTask->main = CODE(Task_SpStageBumperMessage);
      p->window = 10;
      obj->timer = 11;
      break;

    case 4:
    case 5:
    case 6:
    case 7:
    case 8:
    case 9:
      p->flags |= 4;
      p->pad = obj->layoutId;
      p->padKind = obj->kind;
      break;

    case 10:
      TaskDestroy(gCurTask);
      if (!gUnknown_03005730) m4aSongNumStart(151);
      gUnknown_0300507C++;
      break;

    case 11:
      obj->kind = 12;
      obj->anim = gUnknown_0848018C[12][0];
      obj->variant = gUnknown_0848018C[obj->kind][1];
      obj->flags |= 1;
      obj->vx = 0;
      obj->vy = 0;
      obj->vz = 0;
      obj->ax = 0;
      obj->ay = 0;
      obj->az = 0;
      s->graphics.dest = (void *)(OBJ_VRAM0 + (gUnknown_084801C4[obj->kind] << 5));
      s->graphics.size = 0;
      s->graphics.anim = obj->anim;
      s->variant = obj->variant;
      s->prevVariant = -1;
      s->qAnimDelay = 0;
      s->animSpeed = SPRITE_ANIM_SPEED_1;
      p->flags |= 8;
      if (!gUnknown_03005730) m4aSongNumStart(144);
      gCurTask->main = CODE(Task_SpStageObjectBurst);
      break;
  }
}

/** SpStageObjectMove, 0x0802BBC0: integrates acceleration into velocity and position for the current object task. */
void SpStageObjectMove(void) {
  struct SpStageObject *obj = TASK_DATA(gCurTask);

  obj->vx += obj->ax;
  obj->vy += obj->ay;
  obj->vz += obj->az;
  obj->x += obj->vx;
  obj->y += obj->vy;
  obj->z += obj->vz;
}

/** SpStageObjectProject, 0x0802BC3C: projects an object's 3D tunnel coordinates to screen space, scale, and OAM order,
 *  destroying it once it passes behind the camera. */
s32 SpStageObjectProject(void) {
  struct SpStagePlayer *p = &gUnknown_03005690;
  struct SpStageObject *obj = TASK_DATA(gCurTask);
  struct Sprite *s = &obj->s;
  struct SpSpriteTransform *tf = &obj->tf;
  s32 d;
  s32 scale;

  obj->depth = (p->depth - obj->z) >> 8;

  if (obj->kind != 3 && obj->depth > 576) {
    TaskDestroy(gCurTask);
    return 0;
  }

  if (obj->depth > 192) {
    return 0;
  }
  if (obj->depth < -768) {
    return 0;
  }

  obj->matrix = SpStageAllocDepthMatrix(obj->depth);

  d = obj->depth + 768;
  d >>= 3;
  if (d == 0) d = 1;
  d *= d * d * d;
  d /= 408;

  scale = (d / 512) + 56;
  obj->projX = ((obj->x * scale) / 640) >> 8;
  obj->projY = ((obj->y * scale) / 640) >> 8;
  obj->screenX = obj->projX + 120;
  obj->screenY = 80 - obj->projY;
  {
#ifdef MATCHING
    register struct SpStageBg *bg asm("r4") = &gUnknown_03005780;
#else
    struct SpStageBg *bg = &gUnknown_03005780;
#endif
    obj->screenX += bg->x;
    obj->screenY -= bg->y;
  }

  s->x = obj->screenX;
  s->y = obj->screenY;
  tf->x = s->x;
  tf->y = s->y;
  tf->scaleX = (d / 1024) + 64;
  tf->scaleY = (d / 1024) + 64;

  s->frameFlags = 0x2020 | obj->matrix;
  if (tf->scaleX > 0x100) {
    s->frameFlags |= 0x40;
  }

  s->oamFlags = (-((obj->depth - 192) / 32)) << 6;
  return 1;
}

/** SpStageTransformSprite, 0x0802BDDC: writes the affine scale matrix once per depth slot and positions the sprite
 *  about its frame offset. */
void SpStageTransformSprite(struct Sprite *s, struct SpSpriteTransform *tf) {
  const struct SpriteDimensions *dims = s->dimensions;
  s16 scale[2];
  s32 posX, posY;
  vu16 matrix;

  if (dims == (const struct SpriteDimensions *)-1) return;

  scale[0] = tf->scaleX;
  scale[1] = tf->scaleY;

  matrix = s->frameFlags & 0x1F;
  if (gUnknown_030057E0[matrix] == 0) {
    s16 *oam;
    gUnknown_030057E0[matrix] = -1;
    oam = (s16 *)&gOamBuffer[matrix * 4].fractional;
    oam[0] = Div(0x10000, tf->scaleX);
    oam[4] = 0;
    oam[8] = 0;
    oam[12] = Div(0x10000, tf->scaleY);
  }

  posX = tf->x - (((dims->offsetX - (dims->width >> 1)) * tf->scaleX + ((dims->width >> 1) << 8)) >> 8);
  posY = tf->y - (((dims->offsetY - (dims->height >> 1)) * tf->scaleY + ((dims->height >> 1) << 8)) >> 8);
  s->x = posX;
  s->y = posY;
}

/** Task_SpStageObjectInit, 0x0802BEAC: initializes a newly spawned special stage object's sprite and switches to its
 *  main update task. */
void Task_SpStageObjectInit(void) {
  struct SpStageObject *obj = TASK_DATA(gCurTask);
  struct Sprite *s = &obj->s;
  struct SpSpriteTransform *tf = &obj->tf;

  obj->depth = 0;
  obj->vx = 0;
  obj->vy = 0;
  obj->vz = 0;
  obj->ax = 0;
  obj->ay = 0;
  obj->az = 0;

  obj->anim = gUnknown_0848018C[obj->kind][0];
  obj->variant = gUnknown_0848018C[obj->kind][1];
  obj->flags = 0;

  s->graphics.dest = (void *)(OBJ_VRAM0 + (gUnknown_084801C4[obj->kind] << 5));
  s->graphics.size = 0;
  s->graphics.anim = obj->anim;
  s->variant = obj->variant;
  s->prevVariant = -1;
  s->qAnimDelay = 0;
  s->animSpeed = SPRITE_ANIM_SPEED_1;

  obj->matrix = SpStageAllocDepthMatrix((gUnknown_03005690.depth >> 8) - (obj->z >> 8));
  s->x = (obj->x >> 8) + 120;
  s->y = 80 - (obj->y >> 8);
  s->oamFlags = 0x7C0;
  s->palId = 0;
  s->frameFlags = 0x2020 | obj->matrix;

  tf->rotation = 0;
  tf->scaleX = 0x40;
  tf->scaleY = 0x40;
  tf->x = s->x;
  tf->y = s->y;

  gCurTask->main = CODE(Task_SpStageObjectMain);

  SpStageShareGraphics(s);
  UpdateSpriteAnimation(s);
  SpStageTransformSprite(s, tf);
}

/** SpStageCreateBumperRings, 0x0802C01C: puts twelve rings around a bumper the player touched, which can't be taken for
 *  their first 15 frames. */
void SpStageCreateBumperRings(struct SpStageObject *bumper) {
  s32 i;

  for (i = 0; i < 12; i++) {
    struct Task *t = TaskCreate(CODE(Task_SpStageObjectInit), sizeof(struct SpStageObject), 0x1510, 0, NULL);
    struct SpStageObject *obj = TASK_DATA(t);

    obj->kind = 3;
    obj->x = bumper->x + (gUnknown_084801E0[i][0] << 6);
    obj->y = bumper->y + (gUnknown_084801E0[i][1] << 6);
    obj->z = bumper->z;
    obj->layoutId = bumper->layoutId;
    obj->unk70 = 15;
  }
}

/** SpStageCreateBumperSparks, 0x0802C2AC: throws eight sparks out of a bumper the player touched, each slowing down on
 *  its own way. */
void SpStageCreateBumperSparks(struct SpStageObject *bumper) {
  s32 i;

  for (i = 0; i < 8; i++) {
    struct Task *t = TaskCreate(CODE(Task_SpStageObjectBurst), sizeof(struct SpStageObject), 0x1510, 0, NULL);
    struct SpStageObject *obj = TASK_DATA(t);
    struct Sprite *s;

    obj->kind = 13;
    obj->x = bumper->x + (gUnknown_08480210[i][0] << 8);
    obj->y = bumper->y + (gUnknown_08480210[i][1] << 8);
    obj->z = bumper->z;
    obj->depth = 0;
    obj->vx = (u16)gUnknown_08480210[i][0] << 3;
    obj->vy = (u16)gUnknown_08480210[i][1] << 3;
    obj->vz = 0;
    obj->ax = -(obj->vx / 32);
    obj->ay = -(obj->vy / 32);
    obj->az = 0;
    obj->anim = gUnknown_0848018C[obj->kind][0];
    obj->variant = gUnknown_0848018C[obj->kind][1];
    obj->matrix = bumper->matrix;
    obj->flags = 1;

    s = &obj->s;
    s->graphics.dest = (void *)(OBJ_VRAM0 + (gUnknown_084801C4[obj->kind] << 5));
    s->graphics.size = 0;
    s->graphics.anim = obj->anim;
    s->variant = obj->variant;
    s->prevVariant = -1;
    s->qAnimDelay = 0;
    s->animSpeed = SPRITE_ANIM_SPEED_1;
    s->palId = 0;
    s->frameFlags = 0x2020 | obj->matrix;
    s->oamFlags = 0x7C0;
  }
}

/** Task_SpStageBumperMessage, 0x0802C458: eleven frames after the touch, turns the bumper into its message for a
 *  second, one for the bumper trick done and another for it missed. */
void Task_SpStageBumperMessage(void) {
  struct SpStageObject *obj = TASK_DATA(gCurTask);
  struct Sprite *s = &obj->s;

  if (--obj->timer == 0) {
    obj->timer = 60;

    if (gUnknown_03005690.state == 4) {
      obj->anim = 0x32C;
      obj->variant = 1;
    } else {
      obj->anim = 0x32C;
      obj->variant = 2;
    }

    s->graphics.dest = (void *)(OBJ_VRAM0 + (gUnknown_084801C4[obj->kind] << 5));
    s->graphics.size = 0;
    s->graphics.anim = obj->anim;
    s->variant = obj->variant;
    s->prevVariant = -1;
    s->qAnimDelay = 0;
    s->animSpeed = SPRITE_ANIM_SPEED_1;
    s->x = 120;
    s->y = 40;
    s->oamFlags = 0x40;
    s->frameFlags = 0x2000;

    gCurTask->main = CODE(Task_SpStageMessage);
  }
}

/** CreateSpStageMessage, 0x0802C53C: spawns the quota clear, failed, or checkpoint banner sprite. */
void CreateSpStageMessage(u8 kind) {
  struct Task *t = TaskCreate(CODE(Task_SpStageMessage), sizeof(struct SpStageObject), 0x1500, 0, NULL);
  struct SpStageObject *obj = TASK_DATA(t);
  struct Sprite *s = &obj->s;

  switch (kind) {
    case 0:
      s->y = 40;
      obj->anim = 0x32D;
      obj->variant = 0;
      obj->kind = 5;
      obj->timer = 180;
      break;

    case 1:
      s->y = 40;
      obj->anim = 0x32D;
      obj->variant = 1;
      obj->kind = 5;
      obj->timer = 180;
      break;

    case 2:
      s->y = 136;
      obj->anim = 0x32C;
      obj->variant = 0;
      obj->kind = 2;
      obj->timer = 120;
      break;
  }

  s->graphics.dest = (void *)(OBJ_VRAM0 + (gUnknown_084801C4[obj->kind] << 5));
  s->graphics.size = 0;
  s->graphics.anim = obj->anim;
  s->variant = obj->variant;
  s->prevVariant = -1;
  s->qAnimDelay = 0;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->x = 120;
  s->oamFlags = 0x40;
  s->frameFlags = 0x2000;
  s->palId = 0;
  s->animCursor = 0;
  s->hitboxes[0].index = -1;
}

/** Task_SpStageLostRingInit, 0x0802C694: sends a lost ring out from the player on its own way, slowing, and sets up
 *  its sprite. */
void Task_SpStageLostRingInit(void) {
  struct SpStageObject *obj = TASK_DATA(gCurTask);
  struct Sprite *s;
  struct SpSpriteTransform *tf;

  obj->depth = 0;
  obj->vx = gUnknown_08480230[obj->index][0];
  obj->vy = gUnknown_08480230[obj->index][1];
  obj->vz = 0x800;
  obj->ax = -(obj->vx / 32);
  obj->ay = -(obj->vy / 32);
  obj->az = -(obj->vz / 64);

  obj->anim = gUnknown_0848018C[0][0];
  obj->variant = gUnknown_0848018C[0][1];
  obj->flags = 0;
  obj->matrix = SpStageAllocDepthMatrix((gUnknown_03005690.depth >> 8) - (obj->z >> 8));

  s = &obj->s;
  tf = &obj->tf;
  s->graphics.dest = (void *)(OBJ_VRAM0 + (gUnknown_084801C4[obj->kind] << 5));
  s->graphics.size = 0;
  s->graphics.anim = obj->anim;
  s->variant = obj->variant;
  s->prevVariant = -1;
  s->qAnimDelay = 0;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->x = (obj->x >> 8) + 120;
  s->y = 80 - (obj->y >> 8);
  s->oamFlags = 0x180;
  s->qAnimDelay = 0;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->frameFlags = 0x2020 | obj->matrix;

  tf->rotation = 0;
  tf->scaleX = 0x100;
  tf->scaleY = 0x100;
  tf->x = s->x;
  tf->y = s->y;

  gCurTask->main = CODE(Task_SpStageLostRing);

  SpStageShareGraphics(s);
  UpdateSpriteAnimation(s);
  SpStageTransformSprite(s, tf);
}

/** Task_SpStageLostRing, 0x0802C86C: a lost ring flying off and slowing, drawn every other frame. */
void Task_SpStageLostRing(void) {
  struct SpStageObject *obj = TASK_DATA(gCurTask);
  struct Sprite *s = &obj->s;
  struct SpSpriteTransform *tf = &obj->tf;

  obj->ax = -(obj->vx / 32);
  obj->ay = -(obj->vy / 32);

  SpStageObjectMove();

  if (SpStageObjectProject()) {
    SpStageShareGraphics(s);
    UpdateSpriteAnimation(s);
    SpStageTransformSprite(s, tf);
    if (obj->blink++ & 1) DisplaySprite(s);
  }
}

/** Task_SpStageEndMarker, 0x0802D30C: triggers the checkpoint or stage end once the player reaches the marker depth. */
void Task_SpStageEndMarker(void) {
  struct SpStagePlayer *p = &gUnknown_03005690;
  struct SpStageCheckpoint *cp = &gUnknown_030055E0;
  struct SpStageObject *obj = TASK_DATA(gCurTask);

  if (p->depth >= obj->z) {
    cp->kind = obj->kind;
    TaskDestroy(gCurTask);
  }
}

/** Task_SpStageObjectMain, 0x0802D34C: updates, projects, collides, and draws a live special stage object. */
void Task_SpStageObjectMain(void) {
  struct SpStageObject *obj = TASK_DATA(gCurTask);
  struct Sprite *s = &obj->s;
  struct SpSpriteTransform *tf = &obj->tf;

  SpStageObjectCheckOrbit();
  SpStageObjectMove();

  if (SpStageObjectProject()) {
    if (obj->unk70 != 0) {
      obj->unk70--;
    } else {
      SpStageObjectCollide();
    }

    SpStageShareGraphics(s);
    UpdateSpriteAnimation(s);
    SpStageTransformSprite(s, tf);
    DisplaySprite(s);
  }
}

/** Task_SpStageObjectBurst, 0x0802D3B4: plays a collected ring or exploding bomb animation until it finishes. */
void Task_SpStageObjectBurst(void) {
  struct SpStageObject *obj = TASK_DATA(gCurTask);
  struct Sprite *s = &obj->s;
  struct SpSpriteTransform *tf = &obj->tf;

  SpStageObjectMove();

  if (SpStageObjectProject()) {
    if (s->frameFlags & SPRITE_FLAG_ANIM_OVER) {
      gCurTask->main = CODE(Task_SpStageObjectDestroy);
      return;
    }

    SpStageShareGraphics(s);
    if (UpdateSpriteAnimation(s) == 0) {
      gCurTask->main = CODE(Task_SpStageObjectDestroy);
    }
    SpStageTransformSprite(s, tf);
    DisplaySprite(s);
  }
}

/** Task_SpStageObjectDestroy, 0x0802D420: destroys the current object task one frame after its burst finishes. */
void Task_SpStageObjectDestroy(void) {
  TaskDestroy(gCurTask);
}

/** SpStageObjectCheckOrbit, 0x0802D434: detaches or launches orbiting rings when their parent bumper finishes or the
 *  player tricks. */
void SpStageObjectCheckOrbit(void) {
  struct Task *t = gCurTask;
  struct SpStageObject *obj = TASK_DATA(t);
  struct SpStageObject *parent = TASK_DATA(TASK_AT(t->parent));

  if (obj->kind == 3) {
    if (parent->timer == 0) {
      obj->kind = 0;
    } else if (gUnknown_03005690.state == 4) {
      t->main = CODE(Task_SpStageObjectUnk_802C09C);
      obj->vx = -0x300;
    }
  }
}

/** Task_SpStageMessage, 0x0802D494: animates and displays a special stage banner until its timer expires. */
void Task_SpStageMessage(void) {
  struct SpStageObject *obj = TASK_DATA(gCurTask);
  struct Sprite *s = &obj->s;

  UpdateSpriteAnimation(s);
  DisplaySprite(s);

  if (--obj->timer == 0) {
    gCurTask->main = CODE(Task_SpStageDestroySelf);
  }
}

/** Task_SpStageFallEffect, 0x0802D4D8: moves and draws the falling board effect after failing a quota. */
void Task_SpStageFallEffect(void) {
  struct SpStageObject *obj = TASK_DATA(gCurTask);
  struct Sprite *s = &obj->s;
  struct SpSpriteTransform *tf = &obj->tf;

  if (obj->unk6E > -160) {
    obj->unk6E--;
    SpStageObjectMove();
    if (SpStageObjectProject()) {
      s->oamFlags = 0x140;
      UpdateSpriteAnimation(s);
      SpStageTransformSprite(s, tf);
      DisplaySprite(s);
    }
  }
}
