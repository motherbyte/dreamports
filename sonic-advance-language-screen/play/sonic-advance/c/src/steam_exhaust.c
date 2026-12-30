// Secret Base's steam exhausts: a vent with a lid on it, solid to stand on, that every 160 frames blows steam, throwing
// its lid up and letting it bounce back down three times, and hurting whoever is in the steam while it blows.
#include "core.h"
#include "sprite.h"
#include "stage_init.h"
#include "stage_objects.h"
#include "task.h"
#include "steam_exhaust.h"

// the vent's sprite and its lid's: their tiles, and the animations of the vent blowing and of the lid
#define TILES_STEAM_EXHAUST 24
#define TILES_STEAM_EXHAUST_LID 8
#define ANIM_STEAM_EXHAUST 0x237
#define ANIM_STEAM_EXHAUST_LID 0x1F5
// the sound of the steam
#define SE_STEAM_EXHAUST 182
// the frames between one blow and the next
#define STEAM_EVERY 160
// how fast the lid is thrown up, in 256ths of a pixel a frame, how much it slows each frame, and how many times it
// lands before it stays down
#define LID_THROW 0x500
#define LID_GRAVITY 37
#define LID_LANDINGS 3
// the frames a blow lasts, counted down: the steam hurts while the count was from 50 up to under 97, fades at 48,
// and ends with its animation
#define STEAM_FRAMES 102
#define STEAM_FADES 48
#define STEAM_HURTS_FROM 50
#define STEAM_HURTS_TO 97
// what the solid check says of a character standing on a sprite
#define SOLID_ON_TOP 0x8
#define MOVESTATE_IN_AIR 0x2
#define MOVESTATE_STOOD_ON_OBJ 0x8
#define MOVESTATE_DEAD 0x80
// a hitbox that isn't there
#define HITBOX_INACTIVE -1
// the button the player chose to jump
#define BUTTON_JUMP gUnknown_030060E0[0]
// the frames in the stage so far
#define gStageTime gUnknown_03005120

/** The exhaust's task: its entity, the vent's sprite with the second box it hurts with, the lid's sprite, which
 *  characters stand on the lid as it flies, the lid's speed and how high it is, the landings it has left, and the
 *  frames left of the blow. */
struct SteamExhaust {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct Sprite s;
  /* 0x3C */ struct Hitbox reserved;   // the vent's second box, s.hitboxes[1]
  /* 0x44 */ struct Sprite s2;
  /* 0x74 */ u8 unk74;
  /* 0x78 */ s32 qLidAcceleration;
  /* 0x7C */ s32 qLidOffsetY;
  /* 0x80 */ s32 unk80;
  /* 0x84 */ s32 unk84;
};

// the player's body sprite and the partner's
extern struct PlayerSpriteInfo gUnknown_03005BE0;
extern struct PlayerSpriteInfo gUnknown_03005C30;

// the player's body sprite or the partner's, picked at each use as the original does, never through a pointer
#ifdef MATCHING
#define BODY_AT(i) ((i) != 0 ? gUnknown_03005C30 : gUnknown_03005BE0)
#else
#define BODY_AT(i) (*((i) != 0 ? &gUnknown_03005C30 : &gUnknown_03005BE0))
#endif

// whether a character is on the lid, each a bit of its number
#define GET_BIT(x, n) (((x) >> (n)) & 1)
#define SET_BIT(x, n) ((x) |= (1 << (n)))
#define CLEAR_BIT(x, n) ((x) &= ~(1 << (n)))

// a box's sides from where its sprite is, and whether two boxes touch: across, then down, each with either one first
#define BOX_LEFT(x, box) ((x) + (box).left)
#define BOX_RIGHT(x, box) (BOX_LEFT(x, box) + ((box).right - (box).left))
#define BOX_TOP(y, box) ((y) + (box).top)
#define BOX_BOTTOM(y, box) (BOX_TOP(y, box) + ((box).bottom - (box).top))
#define BOXES_TOUCH(x0, y0, b0, x1, y1, b1)                                                          \
  (((BOX_LEFT(x0, b0) <= BOX_LEFT(x1, b1) && BOX_RIGHT(x0, b0) >= BOX_LEFT(x1, b1))                  \
    || (BOX_LEFT(x0, b0) >= BOX_LEFT(x1, b1) && BOX_RIGHT(x1, b1) >= BOX_LEFT(x0, b0)))              \
   && ((BOX_TOP(y0, b0) <= BOX_TOP(y1, b1) && BOX_BOTTOM(y0, b0) >= BOX_TOP(y1, b1))                 \
       || (BOX_TOP(y0, b0) >= BOX_TOP(y1, b1) && BOX_BOTTOM(y1, b1) >= BOX_TOP(y0, b0))))

typedef s32 (*SensorFunc)(s32 pos, s32 other, u32 layer, u8 *outRotation);

s32 Div(s32 num, s32 denom);
s32 Mod(s32 num, s32 denom);
void VramFree(void *addr);
u32 sub_80096B0(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p);
u32 Coll_Player_PlatformCrumbling(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p);
u32 Coll_Player_Entity_Intersection(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p);
u32 Coll_DamagePlayer(struct StagePlayer *p);
s32 PlayerSensorCast(s32 pos, s32 other, s32 layer, s32 step, u8 *outRotation, SensorFunc func);
s32 GetTileHeightAndRotation(s32 y, s32 x, u32 layerAndFlags, u8 *outRotation);

/** CreateEntity_SteamExhaust, 0x08088D70: the exhaust's task for its entity on the map, its lid down and still, and
 *  its two sprites: the vent, showing the lid's animation, and the lid. */
void CreateEntity_SteamExhaust(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t = TaskCreate(CODE(Task_SteamExhaust), sizeof(struct SteamExhaust), 0x2000, 0,
                              CODE(TaskDestructor_SteamExhaust));
  struct SteamExhaust *exhaust = TASK_DATA(t);
  struct Sprite *s = &exhaust->s;
  struct Sprite *s2 = &exhaust->s2;

  exhaust->base.regionX = regionX;
  exhaust->base.regionY = regionY;
  exhaust->base.me = me;
  exhaust->base.meX = me->x;
  exhaust->base.id = id;

  exhaust->qLidAcceleration = 0;
  exhaust->qLidOffsetY = 0;
  exhaust->unk74 = 0;
  exhaust->unk80 = 0;
  exhaust->unk84 = 0;

  SET_MAP_ENTITY_INITIALIZED(me);

  s->graphics.dest = VramMalloc(TILES_STEAM_EXHAUST);
  s->graphics.anim = ANIM_STEAM_EXHAUST_LID;
  s->variant = 0;
  s->oamFlags = SPRITE_OAM_ORDER(18);
  s->graphics.size = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = HITBOX_INACTIVE;
  s->frameFlags = SPRITE_PRIORITY(2);

  s2->graphics.dest = VramMalloc(TILES_STEAM_EXHAUST_LID);
  s2->graphics.anim = ANIM_STEAM_EXHAUST_LID;
  s2->variant = 2;
  s2->oamFlags = SPRITE_OAM_ORDER(17);
  s2->graphics.size = 0;
  s2->animCursor = 0;
  s2->qAnimDelay = 0;
  s2->prevVariant = 0xFF;
  s2->animSpeed = SPRITE_ANIM_SPEED_1;
  s2->palId = 0;
  s2->hitboxes[0].index = HITBOX_INACTIVE;
  s2->frameFlags = SPRITE_PRIORITY(2);
}

/** Task_SteamExhaust, 0x08088ED0: the exhaust at rest. Each character is solid against the lid, and pushed a pixel
 *  down when standing on it. One standing on the vent leaves it with a jump (the original asks whether they stand on
 *  it twice), and one on it or touching it is pushed down out of the ceiling above them. It goes once far off, and
 *  every 160 frames of the stage it blows: the lid thrown up, the vent's animation of the steam, and its sound. */
void Task_SteamExhaust(void) {
  struct SteamExhaust *exhaust = TASK_DATA(gCurTask);
  struct MapEntity *me = exhaust->base.me;
  struct Sprite *s = &exhaust->s;
  struct Sprite *s2 = &exhaust->s2;
  s16 worldX, worldY;
  s32 i;

  worldX = TO_WORLD_POS(exhaust->base.meX, exhaust->base.regionX);
  worldY = TO_WORLD_POS(me->y, exhaust->base.regionY);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;
  s2->x = worldX - gStageCamera.x;
  s2->y = worldY - gStageCamera.y;

  i = 0;
  do {
    if (sub_80096B0(s2, worldX, worldY, &PLAYER_AT(i)) & SOLID_ON_TOP) {
      PLAYER_AT(i).y += 0x100;
      continue;
    } else {
      if (((PLAYER_AT(i).unk28 == (u32)s) || (PLAYER_AT(i).unk28 == (u32)s))
          && (PLAYER_AT(i).moveState & MOVESTATE_STOOD_ON_OBJ)) {
        if (PLAYER_AT(i).unk3A & BUTTON_JUMP) {
          PLAYER_AT(i).moveState &= ~MOVESTATE_STOOD_ON_OBJ;
          PLAYER_AT(i).unk28 = 0;
        }

        {
          s32 res = PlayerSensorCast((PLAYER_AT(i).y >> 8) - 19, PLAYER_AT(i).x >> 8, PLAYER_AT(i).unk27, -8, NULL,
                                     CODE(GetTileHeightAndRotation));

          if (res < 0) {
            PLAYER_AT(i).y += res << 8;
          }
        }
      } else {
        if (sub_80096B0(s, worldX, worldY, &PLAYER_AT(i))) {
          s32 res = PlayerSensorCast((PLAYER_AT(i).y >> 8) - 19, PLAYER_AT(i).x >> 8, PLAYER_AT(i).unk27, -8, NULL,
                                     CODE(GetTileHeightAndRotation));

          if (res < 0) {
            PLAYER_AT(i).y += res << 8;
          }
        }
      }
    }
  } while (++i < (s8)gUnknown_03005088);

  if (IS_OUT_OF_DISPLAY_RANGE(worldX, worldY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, exhaust->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  if (Mod(gStageTime, STEAM_EVERY) == 0) {
    exhaust->unk84 = STEAM_FRAMES;
    exhaust->unk74 = 0;
    exhaust->qLidAcceleration = -LID_THROW;
    exhaust->qLidOffsetY = 0;
    exhaust->unk80 = LID_LANDINGS;

    s->graphics.anim = ANIM_STEAM_EXHAUST;
    s->variant = 0;
    s->prevVariant = 0xFF;

    m4aSongNumStart(SE_STEAM_EXHAUST);

    gCurTask->main = CODE(Task_SteamExhaust2);
  }

  UpdateSpriteAnimation(s);
  DisplaySprite(s);
  UpdateSpriteAnimation(s2);
  DisplaySprite(s2);
}

/** Task_SteamExhaust2, 0x0808920C: the exhaust blowing. The lid flies and falls, carrying whoever stands on it until
 *  they're in the air or off it, and each time it's back down it bounces again at two fifths of its speed, until its
 *  third landing puts the exhaust back at rest. Each character is solid against the vent. For most of the blow the
 *  steam hurts each character alive whose body touches the vent's second box; then it fades, and once its animation
 *  ends the vent shows the lid's again. */
void Task_SteamExhaust2(void) {
  struct SteamExhaust *exhaust = TASK_DATA(gCurTask);
  struct MapEntity *me = exhaust->base.me;
  s16 worldX, worldY;
  struct Sprite *s = &exhaust->s;
  struct Sprite *s2 = &exhaust->s2;
  s32 i;

  worldX = TO_WORLD_POS(exhaust->base.meX, exhaust->base.regionX);
  worldY = TO_WORLD_POS(me->y, exhaust->base.regionY);

  exhaust->qLidAcceleration += LID_GRAVITY;
  exhaust->qLidOffsetY += exhaust->qLidAcceleration;

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;
  s2->x = worldX - gStageCamera.x;
  s2->y = worldY - gStageCamera.y + (exhaust->qLidOffsetY >> 8);

  i = 0;
  do {
    if (GET_BIT(exhaust->unk74, i)) {
      PLAYER_AT(i).y += exhaust->qLidAcceleration;

      if (PLAYER_AT(i).moveState & MOVESTATE_IN_AIR) {
        CLEAR_BIT(exhaust->unk74, i);
      }

      if (!Coll_Player_Entity_Intersection(s2, worldX, worldY + (exhaust->qLidOffsetY >> 8), &PLAYER_AT(i))) {
        CLEAR_BIT(exhaust->unk74, i);
      }
    }

    if (Coll_Player_PlatformCrumbling(s2, worldX, worldY + (exhaust->qLidOffsetY >> 8), &PLAYER_AT(i))) {
      SET_BIT(exhaust->unk74, i);

      PLAYER_AT(i).y += 0x100;
    }

    sub_80096B0(s, worldX, worldY, &PLAYER_AT(i));
  } while (++i < (s8)gUnknown_03005088);

  if (exhaust->qLidOffsetY >= 0) {
    if (--exhaust->unk80 != 0) {
      exhaust->qLidAcceleration = -Div(exhaust->qLidAcceleration * 2, 5);
      exhaust->unk74 = 0;
      exhaust->qLidOffsetY = 0;
    } else {
      s->prevVariant = 0xFF;
      s->graphics.anim = ANIM_STEAM_EXHAUST_LID;
      s->variant = 0;
      gCurTask->main = CODE(Task_SteamExhaust);
    }
  }

  if (--exhaust->unk84 == STEAM_FADES) {
    s->prevVariant = 0xFF;
    s->graphics.anim = ANIM_STEAM_EXHAUST;
    s->variant = 1;

    UpdateSpriteAnimation(s);
  } else if (((exhaust->unk84 + 1) >= STEAM_HURTS_FROM) && ((exhaust->unk84 + 1) < STEAM_HURTS_TO)) {
    s32 i = 0;
    do {
      struct Hitbox *hb = &BODY_AT(i).s.hitboxes[0];
      if (hb->index != HITBOX_INACTIVE
          && BOXES_TOUCH(worldX, worldY, s->hitboxes[1], PLAYER_AT(i).x >> 8, PLAYER_AT(i).y >> 8,
                         BODY_AT(i).s.hitboxes[0])) {
        if (!(PLAYER_AT(i).moveState & MOVESTATE_DEAD)) {
          Coll_DamagePlayer(&PLAYER_AT(i));
        }
      }
    } while (++i < (s8)gUnknown_03005088);

    UpdateSpriteAnimation(s);
  } else if (exhaust->unk84 < STEAM_FADES) {
    if (UpdateSpriteAnimation(s) == 0) {
      s->prevVariant = 0xFF;
      s->graphics.anim = ANIM_STEAM_EXHAUST_LID;
      s->variant = 0;
    }

    UpdateSpriteAnimation(s);
  }

  DisplaySprite(s);
  UpdateSpriteAnimation(s2);
  DisplaySprite(s2);
}

/** TaskDestructor_SteamExhaust, 0x0808971C: the exhaust gone, the tiles of its two sprites given back. */
void TaskDestructor_SteamExhaust(struct Task *t) {
  struct SteamExhaust *exhaust = TASK_DATA(t);
  VramFree(exhaust->s.graphics.dest);
  VramFree(exhaust->s2.graphics.dest);
}
