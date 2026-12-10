// 系统：诊断 / 职责：卡顿分诊开关落到怪身上（Ruins.NoMove / NoRVO / NoCapsule / FlatFloor / MoveInterval / NavWalking / NoSweepHits / NoNavAffect）/ 信号：无 / 方法：ApplyTriageFlags / 依赖：AEnemyCharacter, RuinsSquadDiag, UCharacterMovementComponent, UCapsuleComponent
// 挂载场景：AEnemyCharacter::BeginPlay 调用一次；从 EnemyCharacter.cpp 拆出（2026-12-10，那边要加朝向逻辑且已到 398 行）
//
// 为什么要拆（2026-12-10 说明）：这段代码原来嵌在 BeginPlay 里，但 7 个 if 的**花括号是嵌套的**
// （只在 GRuinsNoRVO 那条外层里），因此只有 `Ruins.NoRVO 1` 打开时其余分诊开关才会被执行 ——
// 单看代码像是全都能用，实测却"开什么开关都没反应"。拆出来的同时把每个开关改回各自独立的 if，
// 并且每个分支只在开关打开时碰组件，默认路径（全 0）与原来完全一致：一行都不做。

#include "AI/EnemyCharacter.h"

#include "AI/RuinsSquadDiag.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"

void AEnemyCharacter::ApplyTriageFlags()
{
	UCharacterMovementComponent* Move = GetCharacterMovement();

	// 分诊：完全停掉移动 —— 用来把"移动组件的扫掠开销"从帧时间里减出去
	if (GRuinsNoMove > 0 && Move)
	{
		Move->DisableMovement();
	}

	// 分诊：关掉 RVO 避让
	if (GRuinsNoRVO > 0 && Move)
	{
		Move->bUseRVOAvoidance = false;
	}

	// 分诊：关掉怪自身胶囊碰撞（保留对世界的扫掠），区分「重叠解算」与「世界扫掠」
	if (GRuinsNoCapsule > 0)
	{
		if (UCapsuleComponent* Capsule = GetCapsuleComponent())
		{
			Capsule->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		}
	}

	// 分诊：平地模式（降扫掠开销）
	if (GRuinsFlatFloor > 0 && Move)
	{
		Move->bAlwaysCheckFloor = false;
		Move->bUseFlatBaseForFloorChecks = true;
	}

	// 分诊：移动组件按间隔 tick（扫掠次数按比例下降）
	if (GRuinsMoveInterval > 0.f && Move)
	{
		Move->SetComponentTickInterval(GRuinsMoveInterval);
	}

	// 分诊：贴导航走，不做胶囊扫掠
	if (GRuinsNavWalking > 0 && Move)
	{
		Move->SetMovementMode(MOVE_NavWalking);
	}

	// 分诊：胶囊不响应任何通道 —— 移动扫掠打不到几何体，用来验证"扫掠是否真因"
	if (GRuinsNoSweepHits > 0)
	{
		if (UCapsuleComponent* Capsule = GetCapsuleComponent())
		{
			Capsule->SetCollisionResponseToAllChannels(ECR_Ignore);
		}
	}

	// 分诊：角色一移动就把 nav octree 弄脏（这张 25 万面的导航网格会增量重建）。
	// 怪只是 AI 单位，完全没必要影响导航。
	if (GRuinsNoNavAffect > 0)
	{
		TArray<UPrimitiveComponent*> Prims;
		GetComponents<UPrimitiveComponent>(Prims);
		for (UPrimitiveComponent* Prim : Prims)
		{
			if (Prim)
			{
				Prim->SetCanEverAffectNavigation(false);
			}
		}
	}
}
