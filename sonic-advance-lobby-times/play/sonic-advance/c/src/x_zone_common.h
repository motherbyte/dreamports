// Shared helpers used by X Zone: background animation hitbox command, boss touch check, background setup and scroll,
// music starter, and BIOS square root.
#ifndef X_ZONE_COMMON_H
#define X_ZONE_COMMON_H
#include "core.h"
#include "sprite.h"
#include "stage_init.h"

s32 animCmd_AddHitbox_BG(void *cursor, struct Sprite *s);
u32 sub_800C2B8(struct Sprite *s, s16 sx, s16 sy, struct StagePlayer *p);
void sub_803DF30(void);
void StageBgUpdate_Zone7(s32 x, s32 y);
void CreateStageBg_Zone7(void);
u16 Sqrt(u32 n);

#endif
