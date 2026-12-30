// A boss's sprite meeting a character: one the character's attack can hit, and one that only hurts.
#include "core.h"
#include "sprite.h"
#include "stage_init.h"
#include "boss_collision.h"
#include "time.h"

// the player's state: dead
#define MOVESTATE_DEAD 0x80
// Amy, among the characters
#define CHARACTER_AMY 3
// what came of a meeting: nothing, the character's attack hit the boss, or the boss hurt the character
#define HIT_NONE 0
#define HIT_ENEMY 1
#define HIT_PLAYER 2

// a box's sides from where its sprite is
#define BOX_LEFT(x, box) ((x) + (box).left)
#define BOX_RIGHT(x, box) (BOX_LEFT(x, box) + ((box).right - (box).left))
#define BOX_TOP(y, box) ((y) + (box).top)
#define BOX_BOTTOM(y, box) (BOX_TOP(y, box) + ((box).bottom - (box).top))
// whether two boxes touch: across, then down, each with either one first
#define BOXES_TOUCH(x0, y0, b0, x1, y1, b1)                                                          \
  (((BOX_LEFT(x0, b0) <= BOX_LEFT(x1, b1) && BOX_RIGHT(x0, b0) >= BOX_LEFT(x1, b1))                  \
    || (BOX_LEFT(x0, b0) >= BOX_LEFT(x1, b1) && BOX_RIGHT(x1, b1) >= BOX_LEFT(x0, b0)))              \
   && ((BOX_TOP(y0, b0) <= BOX_TOP(y1, b1) && BOX_BOTTOM(y0, b0) >= BOX_TOP(y1, b1))                 \
       || (BOX_TOP(y0, b0) >= BOX_TOP(y1, b1) && BOX_BOTTOM(y1, b1) >= BOX_TOP(y0, b0))))

u32 Coll_DamagePlayer(struct StagePlayer *p);
u32 Coll_DamagePlayer_Moon(struct StagePlayer *p);

#ifndef MATCHING
// (for the console's time: the original's test of two boxes, across and then down, each its first side against the
// other's: `x` the run that reads the two left sides, up to its branch, `x2` the one that reads the first box's right
// side, `x3` the second test of the same, `x4` the one that reads the second box's right side, and the same down
// from `y`; `fail` where a miss goes and `pass` where a meeting does. It says whether they meet.)
static int BoxTestTime(s32 l0, s32 r0, s32 l1, s32 r1, s32 t0, s32 b0, s32 t1, s32 b1, u32 x, u32 xEnd, u32 x2,
                       u32 x2End, u32 x4, u32 x4End, u32 y, u32 yEnd, u32 y2, u32 y2End, u32 y4, u32 y4End,
                       u32 fail) {
  int meet;
  TIME(x, xEnd, l0 > l1 ? x4 + 1 : x2 + 1, IW, IW, IW);
  if (l0 <= l1) {
    TIME(x2, x2End, r0 >= l1 ? y + 1 : x2End + 3, IW);
    meet = r0 >= l1 ? 1 : l0 < l1 ? 0 : 2;
    if (r0 < l1) TIME(x2End + 2, x2End + 4, l0 < l1 ? fail + 1 : x4 + 1);
  } else {
    meet = 2;
  }
  if (meet == 2) {
    TIME(x4, x4End, r1 < l0 ? fail + 1 : y + 1, IW);
    meet = r1 >= l0;
  }
  if (!meet) return 0;
  TIME(y, yEnd, t0 > t1 ? y4 + 1 : y2 + 1, IW, IW, IW);
  if (t0 <= t1) {
    TIME(y2, y2End, b0 >= t1 ? y4End + 3 : y2End + 3, IW);
    meet = b0 >= t1 ? 1 : t0 < t1 ? 0 : 2;
    if (b0 < t1) TIME(y2End + 2, y2End + 4, t0 < t1 ? fail + 1 : y4 + 1);
  } else {
    meet = 2;
  }
  if (meet == 2) {
    TIME(y4, y4End, b1 < t0 ? fail + 1 : y4End + 3, IW);
    meet = b1 >= t0;
  }
  return meet;
}
#endif

/** Coll_Player_Boss, 0x0800B8B4: a boss's sprite at a place meeting one character alive, and what came of it: 1 when
 *  the character's attack box hit its box, which sends them back the way they came, Amy at half her speed across, 2
 *  when its box hurt the character's body, and 0 for nothing. */
u32 Coll_Player_Boss(struct Sprite *s, s16 sx, s16 sy, struct StagePlayer *p) {
  struct PlayerSpriteInfo *psi = p->bodySprite;
  struct PlayerSprite2 *sprPlayer = &psi->s;

#ifndef MATCHING
  {
    // (for the console's time: the boss's box, whether the character is alive, and the test of their attack box)
    const struct Hitbox *b0 = &s->hitboxes[0], *b1 = &sprPlayer->hitboxes[1];
    s32 l0 = sx + b0->left, t0 = sy + b0->top, l1 = (p->x >> 8) + b1->left, t1 = (p->y >> 8) + b1->top;

    TIME(0x0800B8B4, 0x0800B8DA, b0->index != -1 ? 0x0800B8DFu : 0x0800B8DDu, IW, IW);
    if (b0->index == -1) {
      TIME(0x0800B8DC, 0x0800B8DC, 0x0800BA4Fu);
    } else {
      TIME(0x0800B8DE, 0x0800B8E6, (p->moveState & MOVESTATE_DEAD) ? 0x0800B8E9u : 0x0800B8EBu, IW);
      if (p->moveState & MOVESTATE_DEAD) {
        TIME(0x0800B8E8, 0x0800B8E8, 0x0800BA4Fu);
      } else {
        TIME(0x0800B8EA, 0x0800B8EE, b1->index == -1 ? 0x0800B9ABu : 0x0800B8F1u, IW);
        if (b1->index != -1) {
          (void)BoxTestTime(l0, l0 + (b0->right - b0->left), l1, l1 + (b1->right - b1->left), t0,
                            t0 + (b0->bottom - b0->top), t1, t1 + (b1->bottom - b1->top), 0x0800B8F0, 0x0800B910,
                            0x0800B912, 0x0800B922, 0x0800B928, 0x0800B938, 0x0800B93A, 0x0800B95A, 0x0800B95C,
                            0x0800B96C, 0x0800B972, 0x0800B982, 0x0800B9AA);
        }
      }
    }
  }
#endif
  if (s->hitboxes[0].index != -1) {
    if (!(p->moveState & MOVESTATE_DEAD)) {
      if (sprPlayer->hitboxes[1].index != -1
          && BOXES_TOUCH(sx, sy, s->hitboxes[0], p->x >> 8, p->y >> 8, sprPlayer->hitboxes[1])) {
        TIME(0x0800B984, 0x0800B990, p->character != CHARACTER_AMY ? 0x0800B993u : 0x0800B999u, IW);
        if (p->character != CHARACTER_AMY) {
          p->speedAirX = -p->speedAirX;
          p->speedAirY = -p->speedAirY;
          TIME(0x0800B992, 0x0800B996, 0x0800B99Fu, IW);
        } else {
          p->speedAirX >>= 1;
          p->speedAirY = -p->speedAirY;
          TIME(0x0800B998, 0x0800B99C, 0x0800B99Fu, IW);
        }
        TIME(0x0800B99E, 0x0800B9A8, 0x0800BA51u, IW, IW, IW);
        TIME(0x0800BA50, 0x0800BA5A, BACK);

        return HIT_ENEMY;
      }

#ifndef MATCHING
      {
        // (for the console's time: the test of the character's body box)
        const struct Hitbox *b0 = &s->hitboxes[0], *b1 = &sprPlayer->hitboxes[0];
        s32 l0 = sx + b0->left, t0 = sy + b0->top, l1 = (p->x >> 8) + b1->left, t1 = (p->y >> 8) + b1->top;

        TIME(0x0800B9AA, 0x0800B9B2, b1->index == -1 ? 0x0800BA4Fu : 0x0800B9B5u, IW);
        if (b1->index != -1) {
          (void)BoxTestTime(l0, l0 + (b0->right - b0->left), l1, l1 + (b1->right - b1->left), t0,
                            t0 + (b0->bottom - b0->top), t1, t1 + (b1->bottom - b1->top), 0x0800B9B4, 0x0800B9D4,
                            0x0800B9D6, 0x0800B9E6, 0x0800B9EC, 0x0800B9FC, 0x0800B9FE, 0x0800BA1A, 0x0800BA1C,
                            0x0800BA2C, 0x0800BA32, 0x0800BA42, 0x0800BA4E);
        }
      }
#endif
      if (sprPlayer->hitboxes[0].index != -1) {
        if (BOXES_TOUCH(sx, sy, s->hitboxes[0], p->x >> 8, p->y >> 8, sprPlayer->hitboxes[0])) {
          TIME(0x0800BA44, 0x0800BA48, 0x0800C559u);
          Coll_DamagePlayer(p);
          TIME(0x0800BA4A, 0x0800BA4C, 0x0800BA51u);
          TIME(0x0800BA50, 0x0800BA5A, BACK);
          return HIT_PLAYER;
        }
      }
    }
  }

  TIME(0x0800BA4E, 0x0800BA5A, BACK);
  return HIT_NONE;
}

/** sub_800BF10, 0x0800BF10: a boss's sprite at a place meeting one character alive, which no attack can hit: 2 when
 *  its box hurt the character's body, and 0 for nothing. */
u32 sub_800BF10(struct Sprite *s, s16 sx, s16 sy, struct StagePlayer *p) {
  struct PlayerSpriteInfo *psi = p->bodySprite;
  struct PlayerSprite2 *sprPlayer = &psi->s;

  if (s->hitboxes[0].index != -1 && !(p->moveState & MOVESTATE_DEAD) && sprPlayer->hitboxes[0].index != -1) {
    if (BOXES_TOUCH(sx, sy, s->hitboxes[0], p->x >> 8, p->y >> 8, sprPlayer->hitboxes[0])) {
      Coll_DamagePlayer(p);

      return HIT_PLAYER;
    }
  }

  return HIT_NONE;
}

#define LEVEL_THE_MOON 13

/** Coll_Player_Boss_Hitbox1, 0x0800BFEC: a character sprite's second box at a place meeting one character alive's body,
 *  and whether it hurt them. */
u32 Coll_Player_Boss_Hitbox1(struct PlayerSprite2 *s, s16 sx, s16 sy, struct StagePlayer *p) {
  struct PlayerSpriteInfo *psi = p->bodySprite;
  struct PlayerSprite2 *sprPlayer = &psi->s;

#ifndef MATCHING
  {
    // (for the console's time: the two boxes, whether the character is alive, and the test of the boxes)
    const struct Hitbox *b0 = &s->hitboxes[1], *b1 = &sprPlayer->hitboxes[0];
    s32 l0 = sx + b0->left, t0 = sy + b0->top, l1 = (p->x >> 8) + b1->left, t1 = (p->y >> 8) + b1->top;

    TIME(0x0800BFEC, 0x0800C010, b0->index == -1 ? 0x0800C0D3u : 0x0800C013u, IW, IW);
    if (b0->index != -1) {
      TIME(0x0800C012, 0x0800C016, b1->index == -1 ? 0x0800C0D3u : 0x0800C019u, IW);
      if (b1->index != -1) {
        TIME(0x0800C018, 0x0800C020, (p->moveState & MOVESTATE_DEAD) ? 0x0800C0D3u : 0x0800C023u, IW);
        if (!(p->moveState & MOVESTATE_DEAD)) {
          (void)BoxTestTime(l0, l0 + (b0->right - b0->left), l1, l1 + (b1->right - b1->left), t0,
                            t0 + (b0->bottom - b0->top), t1, t1 + (b1->bottom - b1->top), 0x0800C022, 0x0800C040,
                            0x0800C042, 0x0800C052, 0x0800C058, 0x0800C068, 0x0800C06A, 0x0800C086, 0x0800C088,
                            0x0800C098, 0x0800C09E, 0x0800C0AE, 0x0800C0D2);
        }
      }
    }
  }
#endif
  if (s->hitboxes[1].index != -1 && sprPlayer->hitboxes[0].index != -1 && !(p->moveState & MOVESTATE_DEAD)) {
    if (BOXES_TOUCH(sx, sy, s->hitboxes[1], p->x >> 8, p->y >> 8, sprPlayer->hitboxes[0])) {
      TIME(0x0800C0B0, 0x0800C0BA, gCurrentLevel != LEVEL_THE_MOON ? 0x0800C0BDu : 0x0800C0C9u, IW);
      if (gCurrentLevel != LEVEL_THE_MOON) {
        TIME(0x0800C0BC, 0x0800C0C0, 0x0800C559u);
        Coll_DamagePlayer(p);
        TIME(0x0800C0C2, 0x0800C0C2, 0x0800C0CFu);
      } else {
        TIME(0x0800C0C8, 0x0800C0CC, 0x0800C715u);
        Coll_DamagePlayer_Moon(p);
      }
      TIME(0x0800C0CE, 0x0800C0D0, 0x0800C0D5u);
      TIME(0x0800C0D4, 0x0800C0DC, BACK);

      return HIT_PLAYER;
    }
  }

  TIME(0x0800C0D2, 0x0800C0DC, BACK);
  return HIT_NONE;
}

/** sub_800C0E0, 0x0800C0E0: a boss's sprite at a place meeting one character's attack box while alive, and whether it
 *  hit: sends them back the way they came outside the Moon Zone, Amy at half her speed across. */
u32 sub_800C0E0(struct Sprite *s, s16 sx, s16 sy, struct StagePlayer *p) {
  struct PlayerSpriteInfo *psi = p->bodySprite;
  struct PlayerSprite2 *sprPlayer = &psi->s;

  if (s->hitboxes[0].index != -1 && sprPlayer->hitboxes[1].index != -1 && !(p->moveState & MOVESTATE_DEAD)) {
    if (BOXES_TOUCH(sx, sy, s->hitboxes[0], p->x >> 8, p->y >> 8, sprPlayer->hitboxes[1])) {
      if (gCurrentLevel != LEVEL_THE_MOON) {
        if (p->character != CHARACTER_AMY) {
          p->speedAirX = -p->speedAirX;
        } else {
          p->speedAirX >>= 1;
        }
        p->speedAirY = -p->speedAirY;
      }
      return 1;
    }
  }

  return 0;
}
