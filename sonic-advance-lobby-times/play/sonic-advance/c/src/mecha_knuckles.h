// The twins of Mecha Knuckles, declared for the table that calls them by their addresses (main.c).
#ifndef MECHA_KNUCKLES_H
#define MECHA_KNUCKLES_H
#include "console.h"
#include "task.h"

struct MapEntity;
struct StagePlayer;
struct MechaKnuckles;

void CreateEntity_MechaKnuckles(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_MechaKnucklesMain(void);
void MKEnterState(struct MechaKnuckles *boss, s32 state);
void MKUpdatePhysics(struct MechaKnuckles *boss);
void MKCollideStage(struct MechaKnuckles *boss);
void MKInit(struct MechaKnuckles *boss, struct MapEntity *me);
s32 MKChooseAttack(struct MechaKnuckles *boss, struct StagePlayer *p);
bool32 MKExplode(struct MechaKnuckles *boss);
bool32 MKState0Update(struct MechaKnuckles *boss, struct StagePlayer *p);
bool32 MKState1Update(struct MechaKnuckles *boss, struct StagePlayer *p);
bool32 MKGlideUpdate(struct MechaKnuckles *boss, struct StagePlayer *p);
bool32 MKState22Update(struct MechaKnuckles *boss, struct StagePlayer *p);
void MKSpawnRocket(struct MechaKnuckles *boss);
void Task_MKRocket(void);
struct Task *MKSpawnPiece(struct MechaKnuckles *boss, s32 pieceId);
void Task_MKPiece(void);
void MKState0Init(struct MechaKnuckles *boss, struct StagePlayer *p);
void MKState1Init(struct MechaKnuckles *boss, struct StagePlayer *p);
void MKStub01(struct MechaKnuckles *boss, struct StagePlayer *p);
void MKStub02(struct MechaKnuckles *boss, struct StagePlayer *p);
void MKState2Init(struct MechaKnuckles *boss, struct StagePlayer *p);
void MKStub03(struct MechaKnuckles *boss, struct StagePlayer *p);
void MKPlayJumpSfx(struct MechaKnuckles *boss, struct StagePlayer *p);
void MKStub04(struct MechaKnuckles *boss, struct StagePlayer *p);
void MKStub05(struct MechaKnuckles *boss, struct StagePlayer *p);
void MKStub06(struct MechaKnuckles *boss, struct StagePlayer *p);
void MKStub06b(struct MechaKnuckles *boss, struct StagePlayer *p);
void MKPlaySpinChargeSfx(struct MechaKnuckles *boss, struct StagePlayer *p);
void MKPlaySpinReleaseSfx(struct MechaKnuckles *boss, struct StagePlayer *p);
void MKStub07(struct MechaKnuckles *boss, struct StagePlayer *p);
void MKStub08(struct MechaKnuckles *boss, struct StagePlayer *p);
void MKStub09(struct MechaKnuckles *boss, struct StagePlayer *p);
void MKRocketFireInit(struct MechaKnuckles *boss, struct StagePlayer *p);
void MKState17Init(struct MechaKnuckles *boss, struct StagePlayer *p);
void MKState18Init(struct MechaKnuckles *boss, struct StagePlayer *p);
void MKState19Init(struct MechaKnuckles *boss, struct StagePlayer *p);
void MKStub10(struct MechaKnuckles *boss, struct StagePlayer *p);
void MKStub11(struct MechaKnuckles *boss, struct StagePlayer *p);
void MKState21Init(struct MechaKnuckles *boss, struct StagePlayer *p);
void MKState23Init(struct MechaKnuckles *boss, struct StagePlayer *p);
void MKState24Init(struct MechaKnuckles *boss, struct StagePlayer *p);
bool32 MKState2Update(struct MechaKnuckles *boss, struct StagePlayer *p);
bool32 MKState3Update(struct MechaKnuckles *boss, struct StagePlayer *p);
bool32 MKState4Update(struct MechaKnuckles *boss, struct StagePlayer *p);
bool32 MKTimerAttackUpdate(struct MechaKnuckles *boss, struct StagePlayer *p);
bool32 MKJumpApexUpdate(struct MechaKnuckles *boss, struct StagePlayer *p);
bool32 MKLandUpdate(struct MechaKnuckles *boss, struct StagePlayer *p);
bool32 MKAnimOverAttackUpdate(struct MechaKnuckles *boss, struct StagePlayer *p);
bool32 MKState10Update(struct MechaKnuckles *boss, struct StagePlayer *p);
bool32 MKSpinChargeUpdate(struct MechaKnuckles *boss, struct StagePlayer *p);
bool32 MKSpinDashUpdate(struct MechaKnuckles *boss, struct StagePlayer *p);
bool32 MKPunchWindupUpdate(struct MechaKnuckles *boss, struct StagePlayer *p);
bool32 MKPunchUpdate(struct MechaKnuckles *boss, struct StagePlayer *p);
bool32 MKRocketWindupUpdate(struct MechaKnuckles *boss, struct StagePlayer *p);
bool32 MKRocketRecoverUpdate(struct MechaKnuckles *boss, struct StagePlayer *p);
bool32 MKHitAirUpdate(struct MechaKnuckles *boss, struct StagePlayer *p);
bool32 MKPhase2StartUpdate(struct MechaKnuckles *boss, struct StagePlayer *p);
bool32 MKDefeatFallUpdate(struct MechaKnuckles *boss, struct StagePlayer *p);
bool32 MKDefeatLieUpdate(struct MechaKnuckles *boss, struct StagePlayer *p);
bool32 MKDefeatBreakUpdate(struct MechaKnuckles *boss, struct StagePlayer *p);
bool32 MKEggMobileArriveUpdate(struct MechaKnuckles *boss, struct StagePlayer *p);
bool32 MKEggMobileLeaveUpdate(struct MechaKnuckles *boss, struct StagePlayer *p);
void TaskDestructor_MechaKnuckles(struct Task *t);
void MKClampArenaX(struct MechaKnuckles *boss);
void TaskDestructor_MKRocket(struct Task *t);
void TaskDestructor_MKPiece(struct Task *t);

#endif
