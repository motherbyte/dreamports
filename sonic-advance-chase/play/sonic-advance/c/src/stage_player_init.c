// Stage collision cache, braking dust stub, and player sprite initialization in C.
#include "stage_init.h"
#include "time.h"

int Div(int num, int denom);
void TaskDestructor_BrakingDust(struct Task *t);
void PlayerCollisionHelperA(void);
void PlayerCollisionHelperB(void);
void Task_SuperSonicMain(void);
void Task_PlayerMain(void);
void Task_PartnerMain(void);
void TaskDestructor_Player(struct Task *t);
void PlayerResetSpriteBuffers(struct StagePlayer *player);
void CreateRingsScatterTask(void);
void InputRecorderReset(void);
void VramFree(void *addr);

#define CHARACTER_TAILS 1
void SuperSonicInit(struct StagePlayer *player);

void Task_BrakingDustEffect(void);

struct PlayerSpriteTaskData {
  /* 0x00 */ u8 id;
  /* 0x04 */ u32 unk4;
};

/** A puff of the dust a player kicks up braking: where it is in the stage, how far it moves each frame, and its
 *  sprite. */
struct BrakingDustPuff {
  /* 0x00 */ u16 x;
  /* 0x02 */ u16 y;
  /* 0x04 */ u16 moveX;
  /* 0x06 */ u16 moveY;
  /* 0x08 */ struct Sprite s;
};

// the puff's sprite, and where its tiles always are
#define ANIM_BRAKING_DUST 748
#define BRAKING_DUST_TILES ((void *)0x06012100)
// a sprite drawn flipped across, and down
#define SPRITE_FLIPS 0xC00

/** StageInitCounters, 0x0804012C: clears the X and Y metatile division caches. */
void StageInitCounters(void) {
  DMA3_FILL32(0, &gStageColCacheX, sizeof(struct StageColCache));
  DMA3_FILL32(0, &gStageColCacheY, sizeof(struct StageColCache));
  TIME(0x0804012C, 0x08040152, BACK, DMA3, DMA3);
}

/** CreateBrakingDustEffect, 0x0804046C: a puff of braking dust at a place, flipped at random, while the braking dust's
 *  task is there and puffs are left of the twenty it allows at a time. It gives the puff's task, or none. */
struct Task *CreateBrakingDustEffect(s32 x, s32 y) {
#ifndef MATCHING
  TIME(0x0804046C, 0x0804047A, gStageBrakingDust.t == NULL ? 0x08040487u : 0x0804047Du, IW);
  if (gStageBrakingDust.t != NULL) TIME(0x0804047C, 0x08040484, (s8)gStageBrakingDust.unk0 != 0 ? 0x08040491u :
                                        0x08040487u, IW, IW);
  if (gStageBrakingDust.t == NULL || (s8)gStageBrakingDust.unk0 == 0) {
    TIME(0x08040486, 0x08040488, 0x08040509u);
    TIME(0x08040508, 0x0804050E, BACK);
  }
#endif
  if (gStageBrakingDust.t == NULL || (s8)gStageBrakingDust.unk0 == 0) {
    return NULL;
  } else {
    struct Task *t;
    struct BrakingDustPuff *puff;
    struct Sprite *s;

    gStageBrakingDust.unk0--;

    TIME(0x08040490, 0x080404A2, 0x08001589u, IW);
    t = TaskCreate(CODE(Task_BrakingDustEffect), sizeof(struct BrakingDustPuff), 0x4001, 0, NULL);

    puff = TASK_DATA(t);
    puff->x = x;
    puff->y = y;
    puff->moveX = 0;
    puff->moveY = 0;

    s = &puff->s;
    s->graphics.dest = BRAKING_DUST_TILES;
    s->graphics.size = 0;
    s->graphics.anim = ANIM_BRAKING_DUST;
    s->variant = 0;
    s->prevVariant = 0xFF;
    s->oamFlags = SPRITE_OAM_ORDER(8);
    s->qAnimDelay = 0;
    s->animSpeed = SPRITE_ANIM_SPEED_1;
    s->palId = 0;
    s->frameFlags = SPRITE_PRIORITY(2);
    s->frameFlags |= (gPseudoRandom = gPseudoRandom * 0x196225 + 0x3C6EF35F) & SPRITE_FLIPS;
    TIME(0x080404A4, 0x08040506, 0x08040509u, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW,
         0x00196225u, IW, IW);
    TIME(0x08040508, 0x0804050E, BACK);
    return t;
  }
}

/** Task_BrakingDustEffect, 0x0804053C: a frame of a puff of braking dust, drawn against the camera and moved on;
 *  when its animation is over, or the braking dust's task is gone, it goes, one more puff allowed. */
void Task_BrakingDustEffect(void) {
  struct StageBrakingDust *dust = &gStageBrakingDust;
  struct BrakingDustPuff *puff = TASK_DATA(gCurTask);
  struct Sprite *s = &puff->s;

#ifndef MATCHING
  TIME(0x0804053C, 0x08040554, dust->t == NULL ? 0x08040563u : 0x08040557u, IW, IW, IW);
  if (dust->t != NULL) TIME(0x08040556, 0x08040560, !(s->frameFlags & SPRITE_FLAG_ANIM_OVER) ? 0x08040579u :
                            0x08040563u, IW);
#endif
  if (dust->t == NULL || (s->frameFlags & SPRITE_FLAG_ANIM_OVER)) {
    dust->unk0++;
    TIME(0x08040562, 0x0804056C, 0x08001621u, IW, IW);
    TaskDestroy(gCurTask);
    TIME(0x0804056E, 0x0804056E, 0x080405A7u);
    TIME(0x080405A6, 0x080405AA, BACK);
    return;
  } else {
    s->x = puff->x - gStageCamera.x;
    s->y = puff->y - gStageCamera.y;
    TIME(0x08040578, 0x0804058E, 0x080034CDu, IW, IW, IW, IW, IW, IW);
    UpdateSpriteAnimation(s);
    TIME(0x08040590, 0x08040594, 0x08004159u);
    DisplaySprite(s);

    puff->x += puff->moveX;
    puff->y += puff->moveY;
    TIME(0x08040596, 0x080405A4, 0x080405A7u, IW, IW, IW, IW, IW, IW);
  }
  TIME(0x080405A6, 0x080405AA, BACK);
}

/** CreateBrakingDustTask, 0x080405B0: spawns the braking-dust placeholder task if not already present. */
void CreateBrakingDustTask(void) {
  if (gStageBrakingDust.t == NULL) {
    TIME(0x080405B0, 0x080405CC, 0x08001589, IW);
    gStageBrakingDust.t = TaskCreate(CODE(Task_BrakingDustDummy), 0, 0x4000, 0, CODE(TaskDestructor_BrakingDust));
    gStageBrakingDust.unk0 = 20;
    TIME(0x080405CE, 0x080405DA, BACK, IW, IW);
  }
#ifndef MATCHING
  else {
    TIME(0x080405B0, 0x080405BA, 0x080405D5, IW);
    TIME(0x080405D4, 0x080405DA, BACK);
  }
#endif
}

/** TaskDestructor_BrakingDust, 0x08040604: the braking dust's task gone, none is kept. */
void TaskDestructor_BrakingDust(struct Task *t) {
  gStageBrakingDust.t = NULL;
  TIME(0x08040604, 0x0804060A, BACK, IW);
}

/** Task_BrakingDustDummy, 0x08040610: idle task body for braking dust. */
void Task_BrakingDustDummy(void) {
  TIME(0x08040610, 0x08040610, BACK);
}

/** PlayerCollisionDispatch, 0x08041FAC: dispatches stage player collision update based on stage flag bit 7. */
void PlayerCollisionDispatch(void) {
  TIME(0x08041FAC, 0x08041FB8, (gStageFlags & 0x80) ? 0x08041FBB : 0x08041FC5, IW);
  if (gStageFlags & 0x80) {
    TIME(0x08041FBA, 0x08041FBC, 0x08040D29);
    PlayerCollisionHelperA();
    TIME(0x08041FBE, 0x08041FBE, 0x08041FC9);
  } else {
    TIME(0x08041FC4, 0x08041FC6, 0x08041155);
    PlayerCollisionHelperB();
  }
  TIME(0x08041FC8, 0x08041FCA, BACK);
}

/** InitPlayerSprite, 0x08041FF8: creates the player or partner task and initializes its body and tail sprites. */
void InitPlayerSprite(s32 character, s32 level, struct StagePlayer *player) {
  s32 id = player->playerId;
  struct PlayerSpriteTaskData *data;

  if (id == 0) {
    if (level == 13) {
      TIME(0x08041FF8, 0x0804201C, 0x08042035, IW);
      TIME(0x08042034, 0x08042038, 0x08001589);
      player->spriteTask = TaskCreate(CODE(Task_SuperSonicMain), 140, 0x3000, 0, CODE(TaskDestructor_Player));
    } else {
      TIME(0x08041FF8, 0x0804200E, 0x08042029, IW);
      TIME(0x08042028, 0x08042038, 0x08001589);
      player->spriteTask = TaskCreate(CODE(Task_PlayerMain), 8, 0x3000, 0, CODE(TaskDestructor_Player));
    }
    data = TASK_DATA(player->spriteTask);
    data->id = id;
    data->unk4 = 0;

    TIME(0x0804203A, 0x08042050, 0x080423F5, IW, IW, IW, IW, IW);
    PlayerResetSpriteBuffers(player);
    TIME(0x08042052, 0x08042054, 0x080405B1);
    CreateBrakingDustTask();
    TIME(0x08042056, 0x08042058, 0x080409C5);
    CreateRingsScatterTask();

    {
      s32 mode = gInputRecorder.mode;
      // the original tests for 1 and goes to the call, tests for 2 and goes on into it, or goes past it
      TIME(0x0804205A, mode == 1 ? 0x08042060 : mode == 2 ? 0x08042068 : 0x08042064,
           mode == 1 ? 0x08042067 : mode == 2 ? 0x0804CC79 : 0x080420A3, IW);
      if (mode == 1) {
        TIME(0x08042066, 0x08042068, 0x0804CC79);
        goto reset_recorder;
      }
      if (mode == 2) {
      reset_recorder:
        InputRecorderReset();
        gInputRecorder.mode = mode;
        TIME(0x0804206A, 0x0804206C, 0x080420A3, IW);
      }
    }
  } else {
#ifndef MATCHING
    TIME(0x08041FF8, 0x0804200A, 0x0804207D, IW);
    TIME(0x0804207C, 0x0804208A, 0x08001589);
#endif
    struct Task *t = TaskCreate(CODE(Task_PartnerMain), 8, 0x3001, 0, CODE(TaskDestructor_Player));
    player->spriteTask = t;
    data = TASK_DATA(t);
    data->id = id;
    data->unk4 = 0;
    TIME(0x0804208C, 0x080420A0, 0x080423F5, IW, IW, IW, IW);
    PlayerResetSpriteBuffers(player);
  }

  TIME(0x080420A2, 0x080420A8, 0x080420D1, IW);
  InitPlayerBodySprite(player, player->bodySprite);
  TIME(0x080420AA, 0x080420B0, 0x08042179, IW);
  InitPlayerTailSprite(player, player->tailSprite);
  TIME(0x080420B2, level == 13 ? 0x080420BA : 0x080420B4, level == 13 ? 0x0804A185 : 0x080420BD);
  if (level == 13) {
    SuperSonicInit(player);
  }
  TIME(0x080420BC, 0x080420C2, BACK);
}

/** TaskDestructor_Player, 0x08047320: a player's task gone, its player keeps none, and the partner's body and Tails's
 *  tails give back their tiles. */
void TaskDestructor_Player(struct Task *t) {
  struct PlayerSpriteTaskData *data = TASK_DATA(t);
  struct StagePlayer *p;

  TIME(0x08047320, 0x08047334, (s8)data->id == 0 ? 0x08047339 : 0x08047337, IW, IW);
  if ((s8)data->id != 0) {
    p = &gStagePartner;
    TIME(0x08047336, 0x08047336, 0x08047339);
  } else {
    p = &gStagePlayer;
  }

  p->spriteTask = NULL;

  TIME(0x08047338, 0x08047348, p->playerId != 0 ? 0x0804734B : 0x08047353, IW, IW);
  if (p->playerId != 0) {
    TIME(0x0804734A, 0x08047350, 0x08006C35, IW, IW);
    VramFree(p->bodySprite->s.graphics.dest);
  }

  TIME(0x08047352, 0x0804735E, p->character == CHARACTER_TAILS ? 0x08047361 : 0x08047369, IW);
  if (p->character == CHARACTER_TAILS) {
    TIME(0x08047360, 0x08047366, 0x08006C35, IW, IW);
    VramFree(p->tailSprite->s.graphics.dest);
  }
  TIME(0x08047368, 0x0804736C, BACK);
}

/** InitPlayerBodySprite, 0x080420D0: initializes a player's main sprite and transform fields. */
void InitPlayerBodySprite(struct StagePlayer *p, struct PlayerSpriteInfo *info) {
  s32 id = p->playerId;
  struct PlayerSprite2 *s = &info->s;

  if (id == 0) {
    TIME(0x080420D0, 0x080420E6, 0x080420F3, IW);
    s->graphics.dest = (void *)OBJ_VRAM0;
  } else {
    TIME(0x080420D0, 0x080420E2, 0x080420ED, IW);
    TIME(0x080420EC, 0x080420F0, 0x08006B55);
    s->graphics.dest = VramMalloc(64);
  }

  s->graphics.size = 0;
  s->graphics.anim = p->anim;
  s->variant = p->variant;
  s->prevVariant = 0xFF;
  s->x = p->x >> 8;
  s->y = p->y >> 8;
  s->oamFlags = 0x400;
  s->qAnimDelay = 0;
  s->animSpeed = 0x10;
  s->palId = 0;
  s->frameFlags = 0x2000;
  if (gGameMode > 1) {
    s->frameFlags |= 0xC0000;
    // the original's run goes on, split here where the C's two ways meet again
    TIME(0x080420F2, 0x0804214A, 0x0804214D, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  }
#ifndef MATCHING
  else {
    TIME(0x080420F2, 0x08042142, 0x0804214D, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  }
#endif
  s->frameFlags |= 0x20;
  s->frameFlags |= id;
  s->hitboxes[0].index = -1;
  s->hitboxes[1].index = -1;

  info->rotation = 0;
  info->scaleX = 0x100;
  info->scaleY = 0x100;
  info->x = 0;
  info->y = 0;
  TIME(0x0804214C, 0x08042170, BACK, IW, IW, IW, IW, IW, IW, IW, IW, IW);
}

/** InitPlayerTailSprite, 0x08042178: initializes Tails' secondary tail sprite and transform fields. */
void InitPlayerTailSprite(struct StagePlayer *p, struct PlayerSpriteInfo *info) {
  struct PlayerSprite2 *s = &info->s;
  s32 character = p->character;

  if (character == 1) {
    TIME(0x08042178, 0x08042190, 0x08006B55, IW);
    s->graphics.dest = VramMalloc(16);
    s->graphics.size = 0;
    s->graphics.anim = 107;
    s->variant = character;
    s->prevVariant = 0xFF;
    s->x = p->x >> 8;
    s->y = p->y >> 8;
    s->oamFlags = 0x440;
    s->qAnimDelay = 0;
    s->animSpeed = 0x10;
    s->palId = 0;
    s->frameFlags = 0x2024;

    info->rotation = 0;
    info->scaleX = 0x100;
    info->scaleY = 0x100;
    info->x = 0;
    info->y = 0;
    TIME(0x08042192, 0x080421E2, BACK, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  }
#ifndef MATCHING
  else {
    TIME(0x08042178, 0x0804218A, 0x080421DF, IW);
    TIME(0x080421DE, 0x080421E2, BACK);
  }
#endif
}
