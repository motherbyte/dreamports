// The functions of VS that the link, the menus, the round and its results are made of, file by file: what the table of
// the original's addresses and the Dreamport's functions is made with (main.c).
#ifndef SA_MULTIPLAYER_TWINS_H
#define SA_MULTIPLAYER_TWINS_H
#include "core.h"
#include "animation.h"
#include "multiplayer.h"

// background_vs.c
u16 Base10DigitsToHexNibbles(u16 num);

// chao_hunt_course_select.c
void sub_8062EDC(void);
void sub_8062F90(void);
void Task_80631E8(void);
void Task_80632B4(void);
void Task_80634EC(void);
void Task_8063638(void);
void Task_8063824(void);
void Task_80638B0(void);
void TaskDestructor_8063910(struct Task *t);
void Task_8063914(void);

// chao_hunt_hud.c
void CreateChaoHuntHUD(void);
void Task_ChaoHuntHUD(void);
void TaskDestructor_ChaoHuntHUD(struct Task *t);

// chao_message.c
void CreateMultiplayerResultsScreen(u8 mode);
struct ChaoMessage;
void sub_803AB60(struct ChaoMessage *message);
void Task_ChaoMessageInit(void);
void Task_803B7AC(void);
void sub_803B944(void);
void sub_803BAD4(void);
void sub_803BC64(void);
void sub_803BE0C(void);
void sub_803BEB8(void);
void sub_803BFE8(void);
void Task_803C130(void);
void TaskDestructor_803C184(struct Task *t);
void TaskDestructor_803C198(struct Task *t);

// character_select_vs.c
void Task_805A54C(void);
void Task_805A798(void);

// communication_outcome.c
void CreateMultipackOutcomeScreen(u8 outcome);
void Task_MultipackOutcomeScreen(void);

// libc_vs.c
u32 UDiv(u32 numerator, u32 denominator);

// mp_chao.c
struct Task *CreateMultiplayerChao(u8 place, u8 id);
void Task_802816C(void);
void TaskDestructor_Chao(struct Task *t);

// mp_indicators.c
void CreateOpponentPositionIndicator(u8 id);
void sa2__Task_801951C(void);
void TaskDestructor_OpponentPositionIndicator(struct Task *t);

// mp_player.c
void CreateMultiplayerPlayer(u8 id);
void Task_CreateMultiplayerPlayer(void);
void sa2__sub_8016D20(void);
void sa2__sub_8017C28(void);
bool32 sa2__sub_8018300(void);
void TaskDestructor_MultiplayerPlayer(struct Task *t);

// multi_sio_main.c
void MultiSioSendDataSet(void *send, u32 loadRequest);
u32 MultiSioRecvDataCheck(void *recv);
void MultiSioStart(void);
void MultiSioStop(void);

// multiplayer_collision.c
u32 sa2__sub_800D0A0(struct Sprite *s, s16 x, s16 y, s16 qSpeedX, s16 qSpeedY, u8 layer, u8 throws);
u32 sa2__sub_800DA4C(struct Sprite *s, s16 x, s16 y, s32 speedX, s32 speedY, u8 layer);

// multiplayer_finish.c
void CreateMultiplayerFinishHandler(void);
void Task_RoundOver(void);
void Task_TransitionToResultsScreen(void);

// multiplayer_lobby.c
void sub_801C9D8(void);
void Task_801CB80(void);
void Task_801CD80(void);
void sub_801CF08(void);
void sub_801D0CC(void);
void Task_801D200(void);
void Task_801D34C(void);
void TaskDestructor_801D3C8(struct Task *t);

// multiplayer_mode_select.c
void CreateMultiplayerModeSelectScreen(void);
void Task_800E648(void);
void sub_800E798(void);
void Task_800E868(void);
void ModeSelect_InitMultiPak(void);
void Task_MultiPak(void);
void Task_800F058(void);

// multiplayer_mode_select_2.c
void sub_800FD9C(struct SioIdPacket *packet);
void Task_MultiplayerModeSelectScreenInit(void);

// multiplayer_results.c
void sub_8018538(void);
void Task_801874C(void);

// multiplayer_results_b.c
void CreateMultiplayerFinishResult(u8 sioId, u8 count);
void Task_FinishResult(void);
void TaskDestructor_FinishResult(struct Task *t);

// multiplayer_rings.c
void StageInit_MPCollectRings(void);
void RingsScatterMultipak_NormalGravity(void);
void Task_RingsScatter_MP_Multipak(void);

// multiplayer_ui_draw.c
void sub_8052D64(const u8 *text, struct UiTurnedText *box);

// mystery_itembox.c
void CreateEntity_MysteryItemBox(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_MysteryItemBox_Hidden(void);
void Task_MysteryItemBox_Open(void);
void Task_801C420(void);
void Task_801C4EC(void);
void sub_801C5C4(void);
void sub_801C69C(void);
void TaskDestructor_MysteryItemBox(struct Task *t);

// player_name_input.c
void CreatePlayerNameInputMenu(void);
void sub_8058830(void);
void Task_80595DC(void);

// room_event_send.c
void Task_MultiplayerEventMgr_Send(void);
void Task_MultiplayerEventMgr_Receive(void);
struct Task *CreateMultiplayerSendEventMgr(void);
struct Task *CreateMultiplayerReceiveEventMgr(void);

// vs_continue.c
void CreateMultiplayerContinueScreen(void);
void Task_MultiplayerContinueScreen(void);
void sub_806B534(void);
void sub_806B5A4(void);
void TaskDestructor_MultiplayerContinueScreen(struct Task *t);

#endif
