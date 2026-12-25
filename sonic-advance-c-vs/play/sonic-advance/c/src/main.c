// Sonic Advance Dreamport in C, made the stricter way (docs/STANDARD.md, Twins and their proof): a function at a
// time, as #1455 tried it and #1790 made it the game's version in C. Every function here but the few lines below is the
// twin of one of the original's, with every value where the console keeps it, and has its proof in
// proof/proofs.json. src/main.js runs it on the page, built to WebAssembly as src/game.wasm (kit/gba/c/README.md).
//
// It plays as far as its twins go: from power-on through its logos, the story's opening, the title screen, the main
// menu, and the character select screen, until confirming a character launches Neo Green Hill Act 1 (proof/progress.json).
// The twins are made in the order the game runs them.
//
// Its twins follow SAT-R's decompilation of Sonic Advance (https://github.com/SAT-R/sa1 at fdd8956).

#ifndef MATCHING
#include "console.h"
#include "animation.h"
#include "background.h"
#include "bg_anim.h"
#include "bg_triangles.h"
#include "core.h"
#include "language.h"
#include "multi_sio.h"
#include "screen.h"
#include "stage.h"
#include "stage_init.h"
#include "ui.h"
#include "ui_draw.h"
#include "logos.h"
#include "malloc.h"
#include "flash.h"
#include "save.h"
#include "spotlight.h"
#include "sprite.h"
#include "task.h"
#include "stage_player_extras.h"
#include "stage_goal.h"
#include "spring.h"
#include "platforms.h"
#include "bouncers.h"
#include "bosses.h"
#include "secret_base.h"
#include "secret_base_act_2.h"
#include "bosses_shared.h"
#include "egg_press.h"
#include "special_spring.h"
#include "curler.h"
#include "fireball_sparks.h"
#include "party_balloon.h"
#include "steam_exhaust.h"
#include "marble_track_pipe.h"
#include "conveyor_belt.h"
#include "casino_paradise_bg.h"
#include "ice_mountain_bg.h"
#include "hanabii.h"
#include "yukimaru.h"
#include "yukimaru_wall.h"
#include "pen.h"
#include "drisame.h"
#include "skating_stone.h"
#include "air_bubbles.h"
#include "ice_block.h"
#include "pierrot.h"
#include "slot.h"
#include "red_flag.h"
#include "bumpers_a.h"
#include "bumpers_b.h"
#include "flippers.h"
#include "platform_square.h"
#include "sega_sonic_letters.h"
#include "party_balloon_popped.h"
#include "ship_swing.h"
#include "platform_spiked.h"
#include "bowl.h"
#include "marble_track.h"
#include "carousel.h"
#include "breakable_wall.h"
#include "boss_collision.h"
#include "egg_ball.h"
#include "stage_life_lost.h"
#include "stage_player_death.h"
#include "stage_player_amy.h"
#include "stage_player_tails.h"
#include "stage_player_knuckles.h"
#include "special_stage_intro.h"
#include "true_ending.h"
#include "special_stage_hud.h"
#include "special_stage_card.h"
#include "special_stage_results.h"
#include "special_stage.h"
#include "item_tasks.h"
#include "magnetic_ring.h"
#include "kiki.h"
#include "pause_menu.h"
#include "game_over.h"
#include "red_flag_left.h"
#include "bumpers_c.h"
#include "panel_gate.h"
#include "wall_bumper.h"
#include "teleport_orb.h"
#include "ferris_wheel.h"
#include "interactable_107.h"
#include "angel_island_bg.h"
#include "torch.h"
#include "leon.h"
#include "multiplayer_twins.h"
#include "wamu.h"
#include "lift.h"
#include "moving_spring.h"
#include "iron_ball.h"
#include "run_wheel.h"
#include "toggle_player_float.h"
#include "extras.h"
#include "boulder_spawner.h"
#include "debris.h"
#include "propeller.h"
#include "egg_rocket_transitions.h"
#include "egg_rocket_bg.h"
#include "mirror.h"
#include "oct.h"
#include "spiked_barrel.h"
#include "conveyor_belt_object.h"
#include "toggle_gravity.h"
#include "platforms_slow.h"
#include "spring_hiding.h"
#include "hang_bar.h"
#include "mecha_knuckles.h"
#include "moon_zone_bg.h"
#include "super_egg_robo_extra.h"
#include "moon_zone_actors.h"
#include "x_zone_common.h"
#include "boss_transform.h"
#include "platform_falling.h"
#include "super_sonic.h"
#include "egg_wrecker.h"
#include "egg_drillster.h"
#include "egg_x.h"
#include "super_egg_robo.h"
#include "cosmic_angel_bg.h"
#include "egg_spider.h"
#include "kuraa.h"
#include "underwater_lava_platform.h"
#include "congratulations.h"
#include "staff_credits.h"
#include "egg_x_clear.h"
// the shared sound engine the game takes from the kit (kit/gba/c/lib/m4a/, proof/libraries.json)
#include "m4a_internal.h"

// the twins no header of theirs declares
struct OamData *OamMalloc(u8 order);
s32 animCmd_AddHitbox(void *cursor, struct Sprite *s);
s32 animCmd_SetSpritePriority(void *cursor, struct Sprite *s);
s32 animCmd_SetOamOrder(void *cursor, struct Sprite *s);
s32 animCmd_ChangeAnim(void *cursor, struct Sprite *s);
void Task_SpotlightsManagerMain(void);
void Task_801796C(void);
void TaskDestructor_SpotlightsManager(struct Task *t);
void Timer1Intr(void);
void PlayerBalanceOnPlatform(struct StagePlayer *p);
void PlayerGroundCollisionWall(struct StagePlayer *p);
void PlayerSpecialMove1(struct StagePlayer *p);
void PlayerSpecialMove2(struct StagePlayer *p);
void PlayerSpecialState(struct StagePlayer *p);
s32 PlayerCheckRailJump(struct StagePlayer *p);
void PlayerRailSpeed(struct StagePlayer *p);
void sub_802D748(s16 worldX, s16 worldY);
void sub_802D870(void);
void sub_802D908(void);
void sub_802E868(void);
// and those of the compiler's helpers and the BIOS's stubs the game takes from the kit (kit/gba/c/lib/libgcc/ and
// bios/), which only the twins' table names
unsigned int _call_via_r0(void), _call_via_r1(void), _call_via_r2(void), _call_via_r3(void), _call_via_r4(void);
unsigned int _call_via_r5(void), _call_via_r6(void), _call_via_r7(void), _call_via_r8(void), _call_via_r9(void);
unsigned int _call_via_sl(void), _call_via_fp(void), _call_via_ip(void), _call_via_sp(void), _call_via_lr(void);
int __divsi3(int numerator, int denominator);
void __div0(void);
int __modsi3(int numerator, int denominator);
unsigned int __umodsi3(unsigned int numerator, unsigned int denominator);
struct kit_double_parts;
struct kit_float_parts;
unsigned long long __pack_d(const struct kit_double_parts *parts);
void __unpack_d(const unsigned int *words, struct kit_double_parts *parts);
unsigned long long __muldf3(unsigned int aHigh, unsigned int aLow, unsigned int bHigh, unsigned int bLow);
int __fpcmp_parts_d(const struct kit_double_parts *a, const struct kit_double_parts *b);
int __gtdf2(unsigned int aHigh, unsigned int aLow, unsigned int bHigh, unsigned int bLow);
unsigned long long __floatsidf(int value);
int __fixdfsi(unsigned int high, unsigned int low);
unsigned int __pack_f(const struct kit_float_parts *parts);
void __unpack_f(const unsigned int *word, struct kit_float_parts *parts);
struct kit_float_parts *_fpadd_parts_f(struct kit_float_parts *a, struct kit_float_parts *b,
                                       struct kit_float_parts *sum);
unsigned int __subsf3(unsigned int a, unsigned int b);
unsigned int __floatsisf(int value);
int __fixsfsi(unsigned int value);
unsigned long long __lshrdi3(unsigned int low, unsigned int high, int shift);
unsigned long long __muldi3(unsigned int aLow, unsigned int aHigh, unsigned int bLow, unsigned int bHigh);
int Div(int num, int denom), Mod(int num, int denom);
unsigned short ArcTan2(int x, int y);
// and the cartridge's own start, in ARM code, which does nothing here (crt0.c)
void CartridgeStart(void), CartridgeInit(void), IntrMainArm(void);
// and the C library's, whose twins are the console's build's alone (kit/gba/c/lib/newlib/): here the kit's own
void *memcpy(void *dest, const void *src, unsigned long n);
void *memset(void *dest, int c, unsigned long n);

// the console's start and what the page gives it each frame (hardware.c)
void console_power_on(void);
void console_set_keys(u16 keys);
void console_start(void);
void Task_LoadGameLogo(void);
void TaskDestructor_TitleScreen(struct Task *t);
void Task_800D7EC(void);
void sub_800D878(void);
void CreateMainMenu(u32 param0);
void Task_MainMenuInit(void);
void Task_SwitchToMainMenu(void);
void Task_SwitchTo_Task_MainMenu_Select(void);
void Task_MainMenu_Select(void);
void Task_800DE44(void);
void Task_800DEE4(void);
void CreateCharacterSelectionScreen(u8 selectedCharacter);
void Task_8059F9C(void);
void Task_805A060(void);
void sub_805A9A4(void);
void Task_805AAF8(void);
void Task_805AC00(void);
void Task_805ACD8(void);
void sub_805ADF0(void);
void Task_805AE84(void);
void Task_805AF24(void);
void sub_805AFC4(void);
void Task_805B11C(void);
void Task_805B1E0(void);
void sub_805B324(void);
void Task_805B52C(void);
void sub_805B694(void);
void CheckCPUPartnerUnlock(void);
void sub_805B858(void);
void Task_805B880(void);
void Task_805B8C0(void);
void Task_805B930(void);
void Task_nullsub_805B980(void);
void Task_805B984(void);
void sub_8061894(void);
void CreateCourseSelect(u8 records);
void Task_CourseSelectInit(void);
void Task_8062140(void);
void Task_8062540(void);
void Task_8062A80(void);
void Task_8062B38(void);
void Task_8062C28(void);
void Task_8062CB4(void);
void Task_8062E18(void);
void TaskDestructor_CourseSelect(struct Task *t);
void StageMusicResume(void);
void StageInit_Zone4Act1(void);
void StageInit_Zone4Act2(void);
void StageInit_Zone5Act1(void);
void StageInit_Zone5Act2(void);
void StageInit_Zone6Act1(void);
void StageInit_Zone6Act2(void);
void StageInit_Zone7Act1(void);
void TaskDestructor_SmallAirBubble(struct Task *t);
void WaterVBlankCallback(void);
void TaskDestructor_Water(struct Task *t);
void StageWaterPaletteUpdate(void);
void StageWaterPaletteInit(void);
s32 UpdateSpriteAnimation_BG(struct Sprite *s);
s32 animCmd_GetTiles_BG(void *cursor, struct Sprite *s);
void DisplaySprite_BG(struct Sprite *s);
void sa2__sub_8003EE4(u16 angle, s16 scaleX, s16 scaleY, s16 pivotX, s16 pivotY, s16 screenX, s16 screenY, struct BgAffineReg *affine);
void IntroOpenTitlescreenSilent(void);
void TaskDestructor_8065810(struct Task *t);
void IntroOpenTitlescreenPlayMusic(void);
void sub_8063B8C(void);
void sub_8063C4C(void);
void sub_8063D0C(void);
void sub_8063DCC(void);
void sub_8063E8C(u16 arg0);
void Task_80640C8(void);
void sub_8064244(void);
void sub_80645E4(void);
void sub_80648D4(void);
void sub_8064BB4(void);
void sub_8064E84(void);
void Task_8065058(void);
void Task_806515C(void);
void Task_RenderSonic(void);
void Task_IntroRenderTails(void);
void Task_IntroRenderKnuckles(void);
void Task_IntroRenderAmy(void);
void Task_806562C(void);
void sub_80656A4(void);
void sub_806571C(void);
void sub_8065794(void);
void Task_IntroChaosEmeraldUpdate(void);
void Task_PlayerMain(void);
void PlayerHandleInputs(struct StagePlayer *p);
s32 PlayerSensorCast(s32 pos, s32 other, s32 layer, s32 step, u8 *outRotation,
                     s32 (*func)(s32 pos, s32 other, u32 layer, u8 *outRotation));
void Task_RingsManager(void);
void SpawnMapEntities(void);
void Task_EntitiesManager(void);
void sa2__sub_802486C(struct StagePlayer *p, struct PlayerSpriteInfo *psi);
void sa2__sub_8024B10(struct StagePlayer *p, struct PlayerSpriteInfo *psi);
void sa2__sub_8024F74(struct StagePlayer *p, struct PlayerSpriteInfo *psi);
struct Task *PlayerCreateSpindashDust(void);
void Task_SpindashDust(void);
void Task_SpindashDustRevved(void);
void TaskDestructor_SpindashDust(struct Task *t);
struct Task *PlayerCreateEffect(s16 x, s16 y, u8 flags, s8 playerId, void (*main)(void),
                                void (*destructor)(struct Task *));
void Task_PlayerEffect(void);
void TaskDestructor_PlayerEffect(struct Task *t);
struct Task *PlayerCreateInstaShield(struct StagePlayer *p);
struct Task *CreateWaterSplash(s16 x, s16 y);
void Task_DrowningCountdown(void);
struct Task *CreateDrowningCountdown(struct StagePlayer *p, s32 num);
void Task_SmallAirBubble(void);
void Task_DrownedBubbles(void);
struct Task *PlayerDrown(struct StagePlayer *p);
void Task_AnimalFlying(void);
struct Task *CreateAirBubble(s32 x, s32 y, s32 dx, s32 group);
void PlayerSonicAirAction(struct StagePlayer *p);
void PlayerUpdateAirInput(struct StagePlayer *p);
void PlayerUpdateAirTimer(struct StagePlayer *p);
void CreateStageHud(void);
void LoadStageHudGfx(void);
void Task_StageHudMain(void);
void StageHudDrawTimer(u32 courseTime);
void StageHudDrawCounters(void);
void UiDrawTextFade(const char *text, struct GameOverB *box);
void TaskDestructor_StageIntroPart(struct Task *t);
void TaskDestructor_StageIntroMain(struct Task *t);
void PlayerMoveLeft(struct StagePlayer *p);
void PlayerMoveRight(struct StagePlayer *p);
s32 GetTileWidthAndRotation(s32 x, s32 y, u32 layerAndFlags, u8 *outRotation);
s32 PlayerCastWallSensor(u8 angle, struct StagePlayer *p);
void TransformSprite(struct Sprite *s, struct PlayerSpriteInfo *transform);
void SetAffineParams(u16 angle, s16 scaleX, s16 scaleY, u16 set);
s32 PlayerCastCeilingSensor(u8 angle, struct StagePlayer *p);
s32 PlayerSensorPairDown(struct StagePlayer *p, u8 *rot, s32 *out);
s32 PlayerSensorPairLeft(struct StagePlayer *p, u8 *rot, s32 *out);
s32 PlayerSensorPairUp(struct StagePlayer *p, u8 *rot, s32 *out);
s32 PlayerSensorPairRight(struct StagePlayer *p, u8 *rot, s32 *out);
void PlayerAirSpecialAction(struct StagePlayer *p);
void Task_CollectRingEffect(void);
s32 animCmd_PlaySoundEffect(void *cursor, struct Sprite *s);
s32 PlayerDoubleTapDirection(s32 frames);
void PlayerAirGravity(struct StagePlayer *p);
void PlayerAirControl(struct StagePlayer *p);
void PlayerApplyGravity(struct StagePlayer *p);
void PlayerUpdateAirRotation(struct StagePlayer *p);
void PlayerAirCollision(struct StagePlayer *p);
void PlayerAirCollideDown(struct StagePlayer *p);
void PlayerAirCollideUp(struct StagePlayer *p);
void PlayerAirCollideLeft(struct StagePlayer *p);
void PlayerAirCollideRight(struct StagePlayer *p);
void PlayerLand(struct StagePlayer *p);
s32 PlayerSensorPairUpTurned(struct StagePlayer *p, u8 *rot, s32 *out);
s32 PlayerSensorPairDownTurned(struct StagePlayer *p, u8 *rot, s32 *out);
void CreateCollectRingEffect(s16 x, s16 y);
s32 sa2__sub_801F100(s32 y, s32 x, s32 layer, s32 step, s32 (*func)(s32, s32, s32));
s32 sa2__sub_801EC3C(s32 y, s32 x, s32 layer);
s32 sub_803FC64(s32 x, s32 y, s32 layer);
struct Box;
u32 Coll_Player_Gate(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p, u32 hit);
u32 Coll_Player_SkatingStone(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p);
bool32 sub_800CBBC(struct Sprite *s, s32 x, s32 y, struct Box *player, u32 unused, struct StagePlayer *p, u32 *result);
bool32 sub_800C934(struct Sprite *s, s32 x, s32 y, struct Box *player, u32 stoodOn, struct StagePlayer *p, u32 *result);
u32 sub_80096B0(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p);
bool32 RegisterTimeRecord(u32 newRecord);
void sub_8069994(u8 *vram);
void CreateTimeAttackResult(u32 courseTime);
void sub_806A02C(u32 record, struct Task *t);
void Task_8069E50(void);
void sub_8069EE4(u32 fading);
void sub_8069FDC(void);
void TaskDestructor_806A124(struct Task *t);
void CreateTimeAttackMenu(void);
void Task_TimeAttackMenu(void);
void Task_TimeAttackMenuInput(void);
void LeaveTimeAttackMenu(void);
void TimeAttack_CreateStartMenu(void);
void TimeAttack_CreateRecordsMenu(void);
void sub_806A150(void);
void CreateTimeAttackLobbyScreen(void);
void Task_TimeAttackLobbyInput(void);
void Task_806A508(void);
void sub_806A5BC(void);
void sub_806A66C(void);
void sub_806A680(void);
void sub_806A68C(void);
void TaskDestructor_806A698(struct Task *t);
void TimeAttackRecordsInitUI(u8 *vram);
void CreateTimeAttackRecords(void);
void Task_806BBC0(void);
void sub_806BD24(void);
void sub_806BDC4(u8 rank, struct Task *t);
void sub_806BF04(void);
void TaskDestructor_806BF38(struct Task *t);
void sub_8074CE8(struct Task *t);
void sub_8087678(struct Task *t);
void sub_8088368(struct Task *t);
struct MapEntity;
void CreateEntity_SecurityGate(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_SecurityGateMain(void);
void Task_SecurityGate1(void);
void Task_SecurityGate2(void);
void TaskDestructor_SecurityGateMain(struct Task *t);
void Task_Toggle_PlayerVisibility(void);
void CreateEntity_Toggle_PlayerVisibility(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_Lava(void);
void CreateEntity_Lava(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void CreateEntity_Track(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_Track(void);
void CreateEntity_Tentou(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_TentouMain(void);
void Task_807473C(void);
void sub_8074928(void);
u32 Coll_Player_Enemy_Attack(struct Sprite *s, s16 x, s16 y);
u32 Coll_Player_Boss_1(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p);
void CreateDustCloud(s16 x, s16 y);
void CreateTrappedAnimal(s16 x, s16 y);
void CreateEnemyDefeatScoreAndManageLives(s16 x, s16 y);
void *CreateRoomEvent(void);
void CreateTentouProjectiles(s16 screenX, s16 screenY);
void sub_8074C50(void);
void CreateEntity_CraneClaw(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_CraneClawMain(void);
void Task_CraneClaw2(void);
void Task_CraneClaw3(void);
void Task_CraneClaw4(void);
void Task_CraneClaw5(void);
void Task_CraneClaw6(void);
void CreateEntity_Mole(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void CreateEntity_GamiGami(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void CreateEntity_Buzzer(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_BuzzerInit(void);
void Task_Buzzer_801E190(void);
void Task_801E034(void);
void CreateBuzzerProjectile(s16 worldX, s16 worldY);
void Task_BuzzerProjectileMain(void);
s16 sa2__sub_8004418(s16 x, s16 y);
void CreateEntity_Kiki(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_KikiMain(void);
void CreateEntity_Decoration(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_DecorationMain(void);
void CreateDecorationDebris(s16 x, s16 y);
void Task_DecorationDebrisMain(void);
void TaskDestructor_DecorationDebris(struct Task *t);
void Task_GrindRailStart(void);
void Task_GrindRailEnd(void);
void CreateGrindingSoundLater(void);
void Task_GrindingSoundLater(void);
void CreateEntity_GrindRail_Start(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void CreateEntity_GrindRail_End(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
struct Task *CreateGrindEffect(void);
void Task_GrindEffect(void);
void TaskDestructor_GrindEffect(struct Task *t);
u32 sub_800C394(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p);
u32 sub_8091E88(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p);
void Task_WaterUpdate(void);
void WaterVCountIntr(void);
void sa2__sub_8004E14(struct Sprite *s, struct PlayerSpriteInfo *transform);
void UnusedTransform(struct Sprite *s, struct PlayerSpriteInfo *transform);
void CreateEntity_ItemBox(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_ItemBoxMain(void);
void Task_Itembox2(void);
void Task_Itembox3(void);
void Task_Itembox4(void);
void CreateEntity_WaterBridge(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_WaterBridge(void);
void TaskDestructor_WaterBridge(struct Task *t);
void CreateEntity_WaterBridgeSplash(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_WaterBridgeSplash(void);
void TaskDestructor_WaterBridgeSplash(struct Task *t);
void Task_ShrubberyMain(void);
void CreateShrubberyParticles(s16 worldX, s16 worldY);
void Task_ShrubberyParticles(void);
void CreateEntity_Shrubbery(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void TaskDestructor_ShrubberyParticles(struct Task *t);
void Task_Interactable034(void);
void CreateEntity_Interactable034(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_MiniLoop_Base(void);
void CreateEntity_MiniLoop_Base(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_MiniLoop_StartBoost(void);
void Task_MiniLoop_Exit(void);
void Task_MiniLoop_Entrance(void);
void CreateEntity_MiniLoop_StartBoost(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void CreateEntity_MiniLoop_Exit(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void CreateEntity_MiniLoop_Entrance(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void TaskDestructor_ItemBox(struct Task *t);
u32 Coll_Player_Itembox(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p);
void CreateEntity_Spikes_Up(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_Spikes_Up(void);
struct Spikes;
bool32 SpikesHurtFromAbove(struct Sprite *s, struct MapEntity *me, struct Spikes *spikes, struct StagePlayer *p);
bool32 SpikesHurtFromBelow(struct Sprite *s, struct MapEntity *me, struct Spikes *spikes, struct StagePlayer *p);
void Task_GamiGami(void);
void Task_GamiGamiThrow(void);
void CreateGamiGamiShots(s16 worldX, s16 worldY);
void Task_GamiGamiShot(void);
void CreateEntity_Rhinotank(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_Rhinotank(void);
void Task_RhinotankTurn(void);
void Task_RhinotankRev(void);
void CreateEntity_KeroKero(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_KeroKero(void);
void Task_KeroKeroPose(void);
void Task_KeroKeroJump(void);
s32 EntitySensorCast(s32 pos, s32 other, s32 layer, s32 step, u8 *outRotation,
                     s32 (*func)(s32 pos, s32 other, u32 layer, u8 *outRotation));
void Task_Mole(void);
void Task_Mole2(void);
void Task_Mole_8071640(void);
void Task_Fireball(void);
void Task_FireballUpdateRise(void);
void CreateEntity_Fireball(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void CreateEntity_HookRail(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_HookRail_Type1(void);
void Task_HookRail_Type0(void);
void Task_HookRail_Shared0(void);
void Task_HookRail_Shared1(void);
void CreateEntity_PipeEntrance(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_PipeEntrance(void);
void Task_8095D28(void);
void Task_8095E90(void);
void CreateEntity_PipeExit(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_809656C(void);
void Task_8096724(void);
void Task_PipeExit(void);
void Task_SwingRope(void);
void Task_SwingingHook(void);
void Task_HookRail_Type1_2(void);
void Task_HookRail_Type0_2(void);
void CreateEntity_SwingingHook(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void CreateEntity_SwingRope(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void CreateEntity_Senbon(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_SenbonInit(void);
void Task_8070CB4(void);
u32 Coll_Player_Entity_Intersection(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p);
void Player_TransitionCancelFlyingAndBoost(struct StagePlayer *p);
struct CollisionBox;
u32 Coll_Player_Entity_RectIntersection(struct Sprite *s, s16 sx, s16 sy, struct StagePlayer *p,
                                        struct CollisionBox *box);
u32 Coll_DamagePlayer(struct StagePlayer *p);
void InitScatteringRings(s32 x, s32 y, s32 rings);
void TaskDestructor_EntityShared(struct Task *t);
void CreateDefeatScore(s16 x, s16 y);
struct AnimalInit;
void CreateAnimalHopping(struct AnimalInit *init);
void CreateAnimalFlying(struct AnimalInit *init);
void CreateAnimalJumping(struct AnimalInit *init);
u32 Coll_Player_Projectile(struct Sprite *s, s16 x, s16 y);
void sub_808B230(struct Task *t);
void sub_8096104(struct Task *t);
void sub_8096890(struct Task *t);
void PlayerCollisionHelperA(void);
void PlayerCollisionHelperB(void);
void UpdateBgAnimationTiles(struct Background *bg);
void UpdateCamera(void);
void RenderMetatileLayers(s32 x, s32 y);
void StageBgUpdate_Zone1Acts12(s32 x, s32 y);
void StageBgUpdate_Zone2_Interior(s32 x, s32 y);
void StageBgUpdate_Zone2Act1(s32 x, s32 y);

// A start point's progress, for the proof's recordings that play the menus in both (tools/README.md, Start points):
// `?unlocked=N&given=F` gives the character `character` (Sonic unless said) the level after the last one cleared, N, as
// the recording's frame F starts, where its `sets` give the original the same value. The game's own code reads it
// from there, so the character select, the course select and the save go as the original's do from that frame on.
// `?put=F&put-x=X&put-y=Y&put-camera-x=CX&put-camera-y=CY` puts the player and camera there as frame F starts, matching
// the recording's `sets` (for example placing Amy above Neo Green Hill act 1's special spring).
// `&sonic=N`, `&tails=N`, `&knuckles=N` and `&amy=N` give the others their progress on that same frame, and
// `&emeralds=N` the save's Chaos Emeralds, a bit each, for the recordings that open the Moon Zone.
static int start_unlocked = -1, start_given = -1, start_character = 0;
static int start_others[NUM_CHARACTERS] = { -1, -1, -1, -1 }, start_emeralds = -1;
// the save's Chaos Emeralds, the byte at 0x0300517C, which the header still names for the buttons' setting (egg_x.c)
#define START_SAVE_CHAOS_EMERALDS (gLoadedSaveGame.btnConfig)
static int start_put = -1, start_put_x = 0, start_put_y = 0, start_put_cam_x = 0, start_put_cam_y = 0;
static int steps;

// once: the console's work memory at the console's addresses, and the player's copy where the console has the cartridge
void game_start(void) {
  gba_console_memory(1);
  start_unlocked = (int)gba_start_number("unlocked", -1);
  start_given = (int)gba_start_number("given", -1);
  start_character = (int)gba_start_number("character", 0) & 3;
  start_others[0] = (int)gba_start_number("sonic", -1);
  start_others[1] = (int)gba_start_number("tails", -1);
  start_others[2] = (int)gba_start_number("knuckles", -1);
  start_others[3] = (int)gba_start_number("amy", -1);
  start_emeralds = (int)gba_start_number("emeralds", -1);
  start_put = (int)gba_start_number("put", -1);
  start_put_x = (int)gba_start_number("put-x", 0);
  start_put_y = (int)gba_start_number("put-y", 0);
  start_put_cam_x = (int)gba_start_number("put-camera-x", 0);
  start_put_cam_y = (int)gba_start_number("put-camera-y", 0);
  console_power_on();
  sa_extras_init();
}

// every frame: the buttons held, then the game from where it last waited for the V-blank to its next wait
void game_step(uint16_t keys) {
  uint16_t raw_keys = keys;
  sa_extras_before_step(&keys);
  if (start_unlocked >= 0 && steps == start_given) {
    for (int c = 0; c < NUM_CHARACTERS; c++)
      if (start_others[c] >= 0) gLoadedSaveGame.unlockedLevels[c] = (u16)start_others[c];
    gLoadedSaveGame.unlockedLevels[start_character] = (u16)start_unlocked;
    if (start_emeralds >= 0) START_SAVE_CHAOS_EMERALDS = (u8)start_emeralds;
  }
  if (start_put >= 0 && steps == start_put) {
    gStagePlayer.x = start_put_x << 8;
    gStagePlayer.y = start_put_y << 8;
    gStageCamera.x = (s16)start_put_cam_x;
    gStageCamera.y = (s16)start_put_cam_y;
  }
  steps++;
  console_set_keys((u16)(keys & 0x3FFu));
  kit_run(console_start);
  sa_extras_after_step(raw_keys);
}

// from an address kept in memory to the twin to call
TWIN_TABLE
#endif
