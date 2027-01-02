#ifndef SA_ACHIEVEMENTS_H
#define SA_ACHIEVEMENTS_H

#include "core.h"

void sa_ach_init(int allow);
void sa_ach_from_debug_menu(void);
void sa_ach_act_start(void);
void sa_ach_after_step(void);
void sa_ach_arena_enter(void);
void sa_ach_arena_clear(void);
void sa_ach_player_hit(void);
void sa_ach_life_lost(int restarted);
void sa_ach_moon_hit(void);
void sa_ach_boss_beaten(const char *boss);
void sa_ach_capsule_boss_beaten(void);
void sa_ach_act_cleared(u32 raw_course_time);
void sa_ach_moon_cleared(void);
void sa_ach_emerald_won(u8 emeralds);
void sa_ach_chao_hunt_results(void);

#endif
