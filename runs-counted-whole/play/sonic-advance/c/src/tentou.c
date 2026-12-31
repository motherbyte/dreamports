// The Tentou, Secret Base's ladybird: it walks along its stretch and, near the player, throws two shots that arc down.
#include "core.h"
#include "stage_objects.h"
#include "task.h"
#include "extra_hooks.h"

u32 Coll_Player_Projectile(struct Sprite *s, s16 x, s16 y);
u32 Coll_Player_Enemy_Attack(struct Sprite *s, s16 x, s16 y);
s32 Mod(s32 num, s32 denom);
extern const s16 gSineTable[1280];

#define SIN(angle) (gSineTable[(angle)])
#define COS(angle) (gSineTable[(angle) + 256])
// how near the player has to come for it to throw, in pixels
#define TENTOU_THROW_DISTANCE 80
// the sprite drawn mirrored
#define TENTOU_X_FLIP 0x400
void TaskDestructor_EntityShared(struct Task *t);

// its sprite and its shots', and the tiles each takes
#define ANIM_TENTOU 412
#define ANIM_TENTOU_SHOT 410
#define TILES_TENTOU 6
#define TILES_TENTOU_SHOT 4

/** A shot: its sprite, where it is across, in quarter pixels, how fast it goes, and how fast it falls. */
struct TentouShot {
  /* 0x00 */ struct Sprite s;
  /* 0x30 */ s32 x;
  /* 0x34 */ s32 speedX;
  /* 0x38 */ s16 speedY;
};

/** The Tentou's task: its entity and sprite, how fast it walks and how far it has, and how it turns and throws. */
struct Tentou {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct Sprite s;
  /* 0x3C */ s32 qSpeed;
  /* 0x40 */ s32 qWalked;
  /* 0x44 */ s16 unk44;
  /* 0x46 */ s16 unk46;
  /* 0x48 */ s32 flags;
  /* 0x4C */ u8 unk4C;
  /* 0x4E */ u16 unk4E;
  /* 0x50 */ s32 unk50;
  /* 0x54 */ s32 unk54;
  /* 0x58 */ s16 unk58;
  /* 0x5A */ s16 unk5A;
};

void Task_TentouMain(void);
void Task_807473C(void);
void sub_8074928(void);
void CreateTentouProjectiles(s16 screenX, s16 screenY);
void sub_8074C50(void);
void sub_8074CE8(struct Task *t);   // TaskDestructor_TentouProjectiles, in secret_base_objects.c

/** CreateEntity_Tentou, 0x0807406C: the Tentou's task for its entity, walking left at five eighths of a pixel a
 *  frame, or right when the player is already past it, and its sprite where it is in the stage. */
void CreateEntity_Tentou(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t = TaskCreate(CODE(Task_TentouMain), sizeof(struct Tentou), 0x2000, 0, CODE(TaskDestructor_EntityShared));
  struct Tentou *tentou = TASK_DATA(t);
  struct Sprite *s = &tentou->s;

  tentou->base.regionX = regionX;
  tentou->base.regionY = regionY;
  tentou->base.me = me;
  tentou->base.meX = me->x;
  tentou->base.id = id;

  tentou->qSpeed = -0xA0;
  tentou->qWalked = 0;
  tentou->unk44 = 0;
  tentou->unk46 = 0;
  tentou->flags = 0;
  tentou->unk4C = (s8)me->d[1];
  tentou->unk50 = 0;
  tentou->unk54 = 0;

  s->x = TO_WORLD_POS(me->x, regionX);
  s->y = TO_WORLD_POS(me->y, regionY);

  SET_MAP_ENTITY_INITIALIZED(me);

  s->graphics.dest = VramMalloc(TILES_TENTOU);
  s->graphics.anim = ANIM_TENTOU;
  s->variant = 0;
  s->oamFlags = SPRITE_OAM_ORDER(18);
  s->graphics.size = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = SPRITE_PRIORITY(2);

  if ((gStagePlayer.x >> 8) >= TO_WORLD_POS(tentou->base.meX, tentou->base.regionX)) {
    tentou->qSpeed = 0xA0;
    tentou->flags |= 0x400;
  }

  if ((s8)me->d[0] >= 0) {
    tentou->unk58 = 8;
    tentou->unk4E = 0;
    tentou->unk5A = 0;
  } else {
    tentou->unk58 = 8;
    tentou->unk4E = 0x40;
    tentou->unk5A = 0;
  }

  // the original sets these again whichever way it went
  tentou->unk5A = 8;
  tentou->unk4E = 0;

  UpdateSpriteAnimation(s);
}

/** Task_TentouMain, 0x08074218: the Tentou a frame along its swing, across by a sine and up and down by a cosine of
 *  how far its entity says, hit by the player or not, gone when too far, and drawn twice, once mirrored. At each end
 *  of the swing it stops to look for the player. */
void Task_TentouMain(void) {
  struct Tentou *tentou;
  struct Sprite *s;
  struct MapEntity *me;
  s32 worldX;
  s32 worldY;
  s32 worldX2, worldY2;
  s32 dtUnk50;
  s32 dtUnk54;
  s32 dtUnk50Shift;
  s32 dtUnk54Shift;

  tentou = TASK_DATA(gCurTask);
  s = &tentou->s;
  me = tentou->base.me;

  worldX = TO_WORLD_POS(tentou->base.meX, tentou->base.regionX);
  worldY = TO_WORLD_POS(me->y, tentou->base.regionY);

  worldX2 = worldX;
  worldY2 = worldY;

  dtUnk50 = tentou->unk50;
  tentou->unk50 = ((me->d[2] * 8) << 8) * SIN((tentou->unk58 * (tentou->unk4E & 0x7F)) & 0x3FF) >> 14;
  dtUnk50Shift = tentou->unk50 - dtUnk50;

  dtUnk54 = tentou->unk54;
  tentou->unk54 = ((me->d[3] * 8) << 8) * COS((tentou->unk5A * (tentou->unk4E & 0x3F)) & 0x3FF) >> 14;
  dtUnk54Shift = tentou->unk54 - dtUnk54;
#ifndef MATCHING
  // The Bug fixes extra: the whole loop up and down, where the original only reads its first half twice over
  // (tentou.js offY).
  if (sa_fixes_on()) tentou->unk54 = ((me->d[3] * 8) << 8) * COS((tentou->unk5A * (tentou->unk4E & 0x7F)) & 0x3FF) >> 14;
#endif

  tentou->unk4E++;
  if (tentou->unk4E == 0x40 || tentou->unk4E == 0x80) {
    tentou->unk46 = 0;
    tentou->s.variant = 0;
    gCurTask->main = CODE(sub_8074928);
  }
  tentou->unk4E = tentou->unk4E & 0x7F;

#ifndef MATCHING
  // The Bug fixes extra: it flies the loop itself, its sprite and its box where the offsets are, where the original
  // puts them by how far the offsets moved this frame (tentou.js).
  if (sa_fixes_on()) {
    s->x = worldX2 - gStageCamera.x + (tentou->unk50 >> 8);
    s->y = worldY2 - gStageCamera.y - (tentou->unk54 >> 8);
    if (Coll_Player_Enemy_Attack(s, worldX + (tentou->unk50 >> 8), worldY - (tentou->unk54 >> 8))) {
      TaskDestroy(gCurTask);
      return;
    }
  } else {
#endif
  s->x = worldX2 - gStageCamera.x + (dtUnk50 = (dtUnk50Shift >> 5));

  if ((s->y = Mod(dtUnk54Shift >> 4, 0x40)) != 0x3F) {
    s->y = worldY2 - gStageCamera.y - Mod(dtUnk54Shift >> 4, 0x40);

    if (Coll_Player_Enemy_Attack(s, worldX + dtUnk50, worldY - (dtUnk54Shift >> 4))) {
      TaskDestroy(gCurTask);
      return;
    }
  } else {
    if (Coll_Player_Enemy_Attack(s, worldX + dtUnk50, worldY)) {
      TaskDestroy(gCurTask);
      return;
    }
    s->y = worldY2 - gStageCamera.y;
  }
#ifndef MATCHING
  }
#endif

  if (IS_OUT_OF_DISPLAY_RANGE(worldX2, worldY2) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, tentou->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  UpdateSpriteAnimation(s);

  DisplaySprite(s);
  s->frameFlags |= TENTOU_X_FLIP;
  DisplaySprite(s);
  s->frameFlags &= ~TENTOU_X_FLIP;
}

/** Task_807473C, 0x08074444: the Tentou throwing: still where it stopped, its two shots out on its fifteenth frame,
 *  and swinging again after its thirty-second. */
void Task_807473C(void) {
  struct Tentou *tentou = TASK_DATA(gCurTask);
  struct Sprite *s = &tentou->s;
  struct MapEntity *me = tentou->base.me;
  s32 worldX, worldY;
  s32 invUnk50, prevUnk54;
  s32 r6;

  worldX = TO_WORLD_POS(tentou->base.meX, tentou->base.regionX);
  worldY = TO_WORLD_POS(me->y, tentou->base.regionY);

  invUnk50 = -tentou->unk50;

  tentou->unk50 = ((me->d[2] * 8) << 8) * SIN((tentou->unk58 * ((tentou->unk4E - 1) & 0x7F)) & 0x3FF) >> 14;
  prevUnk54 = tentou->unk54;
  tentou->unk54 = ((me->d[3] * 8) << 8) * COS((tentou->unk5A * ((tentou->unk4E - 1) & 0x3F)) & 0x3FF) >> 14;

  r6 = tentou->unk54 - prevUnk54;
#ifndef MATCHING
  // The Bug fixes extra: stopped where the loop's offsets are, the whole loop up and down, where the original puts
  // it by how far the offsets moved (tentou.js). The two numbers below are those offsets, in pixels, made so the
  // lines after this place it there.
  if (sa_fixes_on()) {
    tentou->unk54 = ((me->d[3] * 8) << 8) * COS((tentou->unk5A * ((tentou->unk4E - 1) & 0x7F)) & 0x3FF) >> 14;
    invUnk50 = (tentou->unk50 >> 8) << 5;
    r6 = (tentou->unk54 >> 8) << 4;
  }
#endif

  s->x = worldX - gStageCamera.x + (invUnk50 >> 5);
  s->y = worldY - gStageCamera.y - (r6 >> 4);

  if (++tentou->unk46 == 15) {
    CreateTentouProjectiles(worldX + (invUnk50 >> 5), worldY - (r6 >> 4) - 5);
  }

  if (IS_OUT_OF_DISPLAY_RANGE(worldX, worldY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, tentou->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  if (Coll_Player_Enemy_Attack(s, worldX + (invUnk50 >> 5), worldY - (r6 >> 4))) {
    TaskDestroy(gCurTask);
    return;
  }

  if (tentou->unk46 > 32) {
    s->variant = 1;
    gCurTask->main = CODE(Task_TentouMain);
  }

  UpdateSpriteAnimation(s);
  DisplaySprite(s);
  s->frameFlags |= TENTOU_X_FLIP;
  DisplaySprite(s);
  s->frameFlags &= ~TENTOU_X_FLIP;
}

/** sub_8074928, 0x08074630: the Tentou stopped at an end of its swing: it throws when the player is within 80
 *  pixels, and swings again after a second if not. */
void sub_8074928(void) {
  struct Tentou *tentou = TASK_DATA(gCurTask);
  struct Sprite *s = &tentou->s;
  struct MapEntity *me = tentou->base.me;
  s32 worldX, worldY;
  s32 worldX2, worldY2;
  s32 invUnk50, prevUnk54;
  s32 r6;
  s32 dtPlayerEnX, dtPlayerEnY;

  worldX = TO_WORLD_POS(tentou->base.meX, tentou->base.regionX);
  worldY = TO_WORLD_POS(me->y, tentou->base.regionY);

  worldX2 = worldX;
  worldY2 = worldY;

  invUnk50 = -tentou->unk50;

  tentou->unk50 = ((me->d[2] * 8) << 8) * SIN((tentou->unk58 * ((tentou->unk4E - 1) & 0x7F)) & 0x3FF) >> 14;
  prevUnk54 = tentou->unk54;
  tentou->unk54 = ((me->d[3] * 8) << 8) * COS((tentou->unk5A * ((tentou->unk4E - 1) & 0x3F)) & 0x3FF) >> 14;

  r6 = tentou->unk54 - prevUnk54;
#ifndef MATCHING
  // The Bug fixes extra: stopped where the loop's offsets are, the whole loop up and down, where the original puts
  // it by how far the offsets moved (tentou.js). The two numbers below are those offsets, in pixels, made so the
  // lines after this place it there.
  if (sa_fixes_on()) {
    tentou->unk54 = ((me->d[3] * 8) << 8) * COS((tentou->unk5A * ((tentou->unk4E - 1) & 0x7F)) & 0x3FF) >> 14;
    invUnk50 = (tentou->unk50 >> 8) << 5;
    r6 = (tentou->unk54 >> 8) << 4;
  }
#endif

  s->x = worldX - gStageCamera.x + (invUnk50 >> 5);
  s->y = worldY - gStageCamera.y - (r6 >> 4);

  ++tentou->unk46;

  if (IS_OUT_OF_DISPLAY_RANGE(worldX2, worldY2) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, tentou->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  if (Coll_Player_Enemy_Attack(s, worldX2 + (invUnk50 >> 5), worldY2 - (r6 >> 4))) {
    TaskDestroy(gCurTask);
    return;
  }

  dtPlayerEnX = ((gStagePlayer.x >> 8) - gStageCamera.x) - s->x;
  dtPlayerEnX = dtPlayerEnX * dtPlayerEnX;

  dtPlayerEnY = ((gStagePlayer.y >> 8) - gStageCamera.y) - s->y;
  dtPlayerEnY = dtPlayerEnY * dtPlayerEnY;

  if (dtPlayerEnX + dtPlayerEnY < TENTOU_THROW_DISTANCE * TENTOU_THROW_DISTANCE) {
    tentou->unk46 = 0;
    s->variant = 2;
    gCurTask->main = CODE(Task_807473C);
  } else if (tentou->unk46 >= 60) {
    tentou->unk46 = 0;
    s->variant = 1;
    gCurTask->main = CODE(Task_TentouMain);
  }

  UpdateSpriteAnimation(s);
  DisplaySprite(s);
  s->frameFlags |= TENTOU_X_FLIP;
  DisplaySprite(s);
  s->frameFlags &= ~TENTOU_X_FLIP;
}

/** CreateTentouProjectiles, 0x08074888: the Tentou's two shots at a place, 8 pixels to each side, going out at six
 *  quarters of a pixel a frame. */
void CreateTentouProjectiles(s16 screenX, s16 screenY) {
  struct TentouShot *shot;
  struct Task *t;
  struct Sprite *s;
  s32 i;

  for (i = 0; i < 2; i++) {
    t = TaskCreate(CODE(sub_8074C50), sizeof(struct TentouShot), 0x3000, 0, CODE(sub_8074CE8));
    shot = TASK_DATA(t);
    s = &shot->s;

    shot->x = screenX * 4;
    shot->speedY = 0;
    shot->speedX = 6;

    if (i != 0) {
      s32 back = -shot->speedX;
      shot->speedX = back;
      shot->x = (screenX - 6) * 4;
      s->x = screenX - 8;
    } else {
      shot->x = (screenX + 6) * 4;
      s->x = screenX + 8;
    }

    s->y = screenY;

    s->graphics.dest = VramMalloc(TILES_TENTOU_SHOT);
    s->oamFlags = SPRITE_OAM_ORDER(9);
    s->graphics.size = 0;
    s->graphics.anim = ANIM_TENTOU_SHOT;
    s->variant = 0;
    s->animCursor = 0;
    s->qAnimDelay = 0;
    s->prevVariant = 0xFF;
    s->animSpeed = SPRITE_ANIM_SPEED_1;
    s->palId = 0;
    s->hitboxes[0].index = -1;
    s->frameFlags = SPRITE_PRIORITY(2);

    UpdateSpriteAnimation(s);
  }
}

/** sub_8074C50, 0x08074958: a shot a frame on, across by its speed and falling faster by 40 256ths of a pixel each
 *  frame, hitting the player, drawn where the camera sees it, and gone once it's off the screen. */
void sub_8074C50(void) {
  struct TentouShot *shot = TASK_DATA(gCurTask);
  struct Sprite *s = &shot->s;
  s32 worldX, worldY;
  s32 x;

  shot->x += shot->speedX;
  x = shot->x;
  s->x = x >> 2;

  shot->speedY += 40;
  s->y += shot->speedY >> 8;
  worldX = s->x;
  worldY = s->y;

  Coll_Player_Projectile(s, worldX, worldY);

  shot->s.x -= gStageCamera.x;
  shot->s.y -= gStageCamera.y;

  if ((u16)(s->x + 20) > 240 + 36 || s->y + 20 < 0 || s->y > 160 + 80) {
    TaskDestroy(gCurTask);
    return;
  }

  UpdateSpriteAnimation(s);
  DisplaySprite(s);

  s->x = worldX;
  s->y = worldY;
}
