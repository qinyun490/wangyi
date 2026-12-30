// Fill out your copyright notice in the Description page of Project Settings.


#include "AI/EnemyCharacter.h"
#include "Components/WidgetComponent.h"
#include "UI/EnemyHealthWidget.h"
#include "Gameplay/RaidLoot.h"
#include "Gameplay/RuinsPuzzleSubsystem.h"
#include "Perception/AIPerceptionComponent.h"
#include "Perception/AIPerceptionSystem.h"
#include "Perception/AISenseConfig_Sight.h"
#include "AI/AIDataAsset.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/Controller.h"
#include "AI/EnemyAIController.h"
#include "BrainComponent.h"
#include "Systems/MJGameConfigData.h"
#include "Game/SurvivalGameMode.h"
#include "Gameplay/MJPatrolRoute.h"
#include "AI/RuinsPatrolPoint.h"
#include "AIController.h"
#include "Animation/AnimSequence.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Weapons/Weapon_Base.h"
#include "Net/UnrealNetwork.h"
#include "Systems/RuinsPerfStats.h"
#include "TimerManager.h"
#include "AI/RuinsSquadDiag.h"

TArray<TWeakObjectPtr<AEnemyCharacter>> AEnemyCharacter::Registry;
uint64 AEnemyCharacter::RegistryVersion = 0;

AEnemyCharacter::AEnemyCharacter()
{
    GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	PrimaryActorTick.bCanEverTick = true;

	// ==== AI 控制器（2026-11-16 修：此前漏了这两行，敌人根本没有 AI）====
	// 引擎源码 APawn::SpawnDefaultController() 里就是 `if (AIControllerClass != nullptr)`：
	// 为空时它**什么都不做**，所以 MJPatrolSquadSpawner / MJTideSystem / MJResourcePoint
	// 里那几处 SpawnDefaultController() 一直是空转，MJDemoShowcase 更是连调都没调。
	// 结果：怪会刷出来、会播行走动画，但永远不动也不攻击 —— 看起来就是"原地踏步"。
	// AutoPossessAI 必须是 PlacedInWorldOrSpawned：默认的 PlacedInWorld 只管关卡里预先摆的，
	// 不管运行时刷出来的。
	// （ARuinsPatrolGuard 在自己的构造函数里把 AIControllerClass 覆盖成 AAIController，
	//   它是手动跑 BT_RuinsPatrol 的巡逻兵，走另一套，不受这里影响。）
	AIControllerClass = AEnemyAIController::StaticClass();
	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;

	AIPerceptionComponent = CreateDefaultSubobject<UAIPerceptionComponent>(FName("AIPerceptionComponent"));
	SightConfig = CreateDefaultSubobject<UAISenseConfig_Sight>(FName("SightConfig"));

	// 构造函数阶段 GetWorld() 还拿不到有效世界，查不到 GameMode，
	// 所以这里只落一份安全默认值，真正的数值在 BeginPlay 里从配置资产覆盖。
	SightConfig->SightRadius = 800.0f;
	SightConfig->LoseSightRadius = 1500.0f;
	SightConfig->PeripheralVisionAngleDegrees = 45.0f;
	SightConfig->DetectionByAffiliation.bDetectEnemies = true;    // 检测敌人
	SightConfig->DetectionByAffiliation.bDetectNeutrals = true;   // 检测中立（玩家没有阵营，属中立，必须留着）
	// 2026-12-08 修"3 FPS"：**关掉友军检测**。
	// 全工程没有设置过阵营（所有 Pawn 都是 NoTeam），而这一项原来开着 —— 配合下面的
	// "怪退出感知源列表"，怪之间不会再互查视线（原先 43 只怪每次更新上百次 LOS 检测，
	// 打在这张 25~31 万三角面的碰撞体上，实测 0.8ms/帧 → 300ms/帧）。
	SightConfig->DetectionByAffiliation.bDetectFriendlies = false;

	AIPerceptionComponent->ConfigureSense(*SightConfig);
	AIPerceptionComponent->SetDominantSense(UAISenseConfig_Sight::StaticClass());

	// 朝向与台阶（2026-12-10）：移动时面朝速度方向、战斗中面朝目标、65cm 台阶容错。
	// 细节与"为什么两个旋转开关原来都是 false"见 EnemyFacing.cpp。
	ApplyMovementFacingDefaults();

}

void AEnemyCharacter::BeginPlay()
{
	Super::BeginPlay();
	Registry.Add(this);
	++RegistryVersion;

	// 卡顿分诊开关落到组件上（2026-12-10 从 BeginPlay 拆出）：原块把 7 个 if 嵌套成了
	// 「只有 Ruins.NoRVO 打开才会执行其余分诊」的形态，等于其余开关全没生效；实现见 EnemyTriage.cpp。
	ApplyTriageFlags();

	// 2026-12-08 修"3 FPS"（本轮卡顿的真凶）：
	// 把怪**从感知源列表里摘掉** —— 这样别的怪不会把它当视线目标。
	// 为什么必须这么做：工程里没有任何阵营设置（全部 NoTeam/中立），而 SightConfig 检测"中立"，
	// 于是每一只怪都会去感知**同一小队的队友**（队伍扎堆，视线检测量 × 队伍人数）；
	// 43 只怪 × 每次更新上百次 LOS，打在这张 25~31 万三角面的碰撞体上。
	// 实测对照：把队伍全关（0 只怪）→ 均值 0.8 ms/帧、掉帧 0；43 只怪在场 → 均值 250~450 ms、每 5 秒掉帧 15~20。
	// **玩家仍然是感知源**，所以"怪看见玩家"完全不受影响。
	if (UWorld* World = GetWorld())
	{
		if (UAIPerceptionSystem* PerceptionSystem = UAIPerceptionSystem::GetCurrent(World))
		{
			PerceptionSystem->UnregisterSource(*this);
		}
	}

	// 感知参数从配置数据读取；取不到配置就保留构造函数里的默认值
	if (UWorld* World = GetWorld())
	{
		if (const ASurvivalGameMode* Mode = World->GetAuthGameMode<ASurvivalGameMode>())
		{
			if (const UMJGameConfigData* Config = Mode->GetConfigData())
			{
				SightConfig->SightRadius = Config->SightRadius;
				SightConfig->LoseSightRadius = Config->LoseSightRadius;
				SightConfig->PeripheralVisionAngleDegrees = Config->PeripheralVisionAngleDegrees;
				AIPerceptionComponent->ConfigureSense(*SightConfig);
			}
		}
	}

	if (AIPerceptionComponent)
	{
		AIPerceptionComponent->OnTargetPerceptionUpdated.AddDynamic(this, &AEnemyCharacter::OnPerceptionUpdated);
		if (GRuinsNoPerception > 0)
		{
			AIPerceptionComponent->Deactivate();   // 卡顿分诊：关掉感知
		}
	}

	if (WidgetComponent && HealthBarWidgetClass)
	{
		if (GRuinsNoWidget > 0)
		{
			// 卡顿分诊：不建血条 Widget（43 个 UWidgetComponent + Slate 布局是「世界 tick 占 93%」的重点嫌疑）
			WidgetComponent->SetVisibility(false);
			WidgetComponent->SetComponentTickEnabled(false);
		}
		else
		{
			WidgetComponent->SetWidgetClass(HealthBarWidgetClass);
		}
	}
}

void AEnemyCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	Registry.RemoveAll([this](const TWeakObjectPtr<AEnemyCharacter>& Weak)
	{
		return !Weak.IsValid() || Weak.Get() == this;
	});
	++RegistryVersion;
	Super::EndPlay(EndPlayReason);
}

void AEnemyCharacter::Tick(float DeltaTime)
{
	// 每只怪自己的 tick 耗时（2026-12-08 仪表）：用来回答"42 只怪的 tick 是不是卡顿主因"。
	// 用 RAII 是因为下面有 early return；每帧每怪两次 QPC 读取，42 只 ≈ 0.003ms/帧，可忽略。
	const FRuinsScopeTimer EnemyTickScope(GRuinsPerf.EnemyTickSeconds);

	Super::Tick(DeltaTime);

	// 领队被销毁、但弱引用这一帧还"有效"：立刻清掉，跟随者当帧就退回沿路点巡逻。
	// 不清的话跟随者会一直朝"已经不在的领队"要位置（原地发呆）。
	if (SquadLeader.IsValid() && !IsValid(SquadLeader.Get()))
	{
		SquadLeader.Reset();
	}

	// 朝向（2026-12-10）：战斗中面朝目标，脱战交回"面朝速度方向"（见 EnemyFacing.cpp）
	UpdateCombatFacing(DeltaTime);

	if (!AICharacterAsset) return;

	AimoffsetTimer += DeltaTime;
	if (AimoffsetTimer >= AICharacterAsset->AimOffsetRefreshInterval)
	{
		CurrentPitchOffset = FMath::FRandRange(-AICharacterAsset->AimErrorDegrees, AICharacterAsset->AimErrorDegrees);
		CurrentYawOffset = FMath::FRandRange(-AICharacterAsset->AimErrorDegrees, AICharacterAsset->AimErrorDegrees);
		AimoffsetTimer = 0;
	}
}

void AEnemyCharacter::Died()
{
	if (!HasAuthority() || DeathStart >= 0.0) return;
    const AGameStateBase* State = GetWorld()->GetGameState();
    DeathStart = State ? State->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
    if(LastAttacker)if(auto* P=Cast<ARuinsMapCharacter>(LastAttacker->GetPawn()))++P->RaidKills.FindOrAdd(GetClass()->GetFName());
    GetDefault<URaidLootSettings>()->DropFor(this);
    // 关卡解密：怪物死亡处掉落怪源密码纸条（最多 4 张；守卫等所有 AEnemyCharacter 子类都经此处）。
    if (auto* Puzzle = GetWorld()->GetSubsystem<URuinsPuzzleSubsystem>()) Puzzle->NotifyEnemyDied(this);
    AAIController* AI = Cast<AAIController>(GetController());
    if (AI)
    {
        if (auto* Brain = AI->GetBrainComponent()) Brain->StopLogic(TEXT("Died"));
        AI->StopMovement();
        AI->ClearFocus(EAIFocusPriority::Gameplay);
    }
    if (IsValid(CurrentWeapon)) CurrentWeapon->StopFire();
    AIPerceptionComponent->SetComponentTickEnabled(false);
    OnRep_DeathStart();
    ForceNetUpdate();
    Super::Died();
    if (IsValid(AI)) AI->Destroy();
}

void AEnemyCharacter::OnRep_DeathStart()
{
    if (DeathStart < 0.0) return;
    SetActorTickEnabled(false);
    GetCharacterMovement()->StopMovementImmediately();
    GetCharacterMovement()->DisableMovement();
    SetActorEnableCollision(false);
    if (!DeathAnimation) return;
    auto* BodyMesh = GetMesh();
    BodyMesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
    BodyMesh->bPauseAnims = false;
    BodyMesh->GlobalAnimRateScale = 1.f;
    BodyMesh->PlayAnimation(DeathAnimation,false);
    BodyMesh->SetPlayRate(1.f);
    const AGameStateBase* State = GetWorld()->GetGameState();
    const double Elapsed = State ? State->GetServerWorldTimeSeconds()-DeathStart : 0.0;
    BodyMesh->SetPosition(FMath::Clamp(float(Elapsed)*DeathAnimation->RateScale,0.f,DeathAnimation->GetPlayLength()),false);
}

void AEnemyCharacter::FinishDeath()
{
    if (!DeathAnimation || DeathAnimation->RateScale <= 0.f)
    {
        Super::FinishDeath();
        return;
    }
    const float Duration = DeathAnimation->GetPlayLength()/DeathAnimation->RateScale;
    DeathCleanupDeadline = GetWorld()->GetTimeSeconds() + Duration + 2.f;
    GetWorldTimerManager().SetTimer(DeathFinishTimer, this, &AEnemyCharacter::CheckDeathPlayback, Duration + 1.f/30.f, false);
}

void AEnemyCharacter::CheckDeathPlayback()
{
    if (GetNetMode() == NM_DedicatedServer || GetWorld()->GetTimeSeconds() >= DeathCleanupDeadline
        || GetMesh()->GetPosition() >= DeathAnimation->GetPlayLength()-KINDA_SMALL_NUMBER)
    {
        Super::FinishDeath();
        return;
    }
    GetWorldTimerManager().SetTimer(DeathFinishTimer, this, &AEnemyCharacter::CheckDeathPlayback, 1.f/30.f, false);
}

void AEnemyCharacter::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(AEnemyCharacter,DeathStart);
}

void AEnemyCharacter::OnPerceptionUpdated(AActor* Actor, FAIStimulus Stimulus)
{
	if (!Actor || !Cast<APawn>(Actor) || !Cast<APawn>(Actor)->IsPlayerControlled()) return;
	const bool bSensed = Stimulus.WasSuccessfullySensed();
	// 2026-11-25：把"这只怪是否感知到玩家"报给玩家自己，供 HUD 显示战斗态（血条变红）。
	// 挂在感知回调而不是 UpdateCurrentEnemy：需求口径是"被怪物发现"，
	// 而 CurrentEnemy 是"最近的攻击目标"，两者不等价（支援型不攻击但会吹号报点）。
	if (ACombatCharacter* PlayerCharacter = Cast<ACombatCharacter>(Actor))
	{
		PlayerCharacter->NotifyDetectedBy(this, bSensed);
	}
	if (bSensed)
	{
		PerceivedEnemies.Add(Actor);
	}
	else
	{
		PerceivedEnemies.Remove(Actor);
		if (!PerceivedEnemies.Num())
		{
			LastLocation = Stimulus.StimulusLocation;
			bHasLastLocation = true;
		}
	}
	UpdateCurrentEnemy();
}

void AEnemyCharacter::AssignPatrolRoute(AMJPatrolRoute* InRoute)
{
	// 由 MJPatrolSquadSpawner 在起 AI 之前调用：挂上路线后，Patrol 任务会沿路线行进而不是随机游荡
	PatrolRoute = InRoute;
}

// ==== 巡逻点路线（2026-12-02 自 ARuinsPatrolGuard 上提，5 种怪共用）====

void AEnemyCharacter::AssignPatrolPoints(const TArray<ARuinsPatrolPoint*>& InPoints, int32 StartIndex)
{
	PatrolPoints.Reset();
	for (ARuinsPatrolPoint* Point : InPoints)
	{
		if (IsValid(Point)) PatrolPoints.Add(Point);
	}
	if (PatrolPoints.Num() < 2) return;

	// 闭环/折返口径由路线首点统一决定（与守卫原来的规则一致）
	bPatrolClosedLoop = PatrolPoints[0]->bClosedLoop;
	PatrolNextIndex = PatrolPoints.IsValidIndex(StartIndex) ? StartIndex : 0;
	PatrolDirection = 1;
}

ARuinsPatrolPoint* AEnemyCharacter::GetPatrolTarget() const
{
	return PatrolPoints.IsValidIndex(PatrolNextIndex) ? PatrolPoints[PatrolNextIndex].Get() : nullptr;
}

void AEnemyCharacter::AdvancePatrolTarget()
{
	if (PatrolPoints.Num() < 2) return;
	if (!bPatrolClosedLoop)
	{
		if (PatrolNextIndex == 0) PatrolDirection = 1;
		if (PatrolNextIndex == PatrolPoints.Num() - 1) PatrolDirection = -1;
	}
	PatrolNextIndex = (PatrolNextIndex + PatrolDirection + PatrolPoints.Num()) % PatrolPoints.Num();
}

void AEnemyCharacter::SetPatrolTargetIndex(int32 InIndex)
{
	PatrolNextIndex = FMath::Clamp(InIndex, 0, FMath::Max(0, PatrolPoints.Num() - 1));
	PatrolDirection = 1;
}

void AEnemyCharacter::SetSchedulerDriven(bool bInDriven)
{
	UCharacterMovementComponent* Move = GetCharacterMovement();
	if (bSchedulerDriven == bInDriven)
	{
		// 幂等：已经处于直驱时再保证一次 Movement 处于关闭（防止别的逻辑把它重新打开）
		if (bInDriven && Move && Move->MovementMode != MOVE_None)
		{
			Move->DisableMovement();
		}
		return;
	}
	bSchedulerDriven = bInDriven;
	if (!Move) return;

	if (bInDriven)
	{
		// 交出力：停掉 AI 寻路，并关闭 CharacterMovement（不再自己走/再发 MoveTo）
		if (AAIController* AI = Cast<AAIController>(GetController()))
		{
			AI->StopMovement();
		}
		Move->StopMovementImmediately();
		Move->DisableMovement();
	}
	else
	{
		// 交回真实移动（战斗/旧模式）：恢复 MOVE_Walking，后续由行为树追击/巡逻驱动
		if (Health > 0.f && !IsDying() && Move->MovementMode == MOVE_None)
		{
			Move->SetMovementMode(MOVE_Walking);
		}
	}
}

// ==== 编队领队（2026-12-02）====

void AEnemyCharacter::AssignSquadLeader(AEnemyCharacter* InLeader, int32 InSlot)
{
	if (!IsValid(InLeader) || InLeader == this) return;
	SquadLeader = InLeader;
	SquadSlot = FMath::Max(1, InSlot);   // 1 起算：1 = 紧跟在领队后面
}

void AEnemyCharacter::SetSightRadius(float NewRadius)
{
	if (!SightConfig) return;

	SightConfig->SightRadius = FMath::Max(0.f, NewRadius);

	// 失去目标的距离必须比发现距离大，否则怪会在边界上反复进出战斗
	SightConfig->LoseSightRadius = FMath::Max(SightConfig->LoseSightRadius, SightConfig->SightRadius + 400.f);

	// 改完要通知感知组件重建，否则新半径不生效
	if (AIPerceptionComponent)
	{
		AIPerceptionComponent->RequestStimuliListenerUpdate();
	}
}

void AEnemyCharacter::UpdateCurrentEnemy()
{
	if (CurrentEnemy.IsValid() && PerceivedEnemies.Contains(CurrentEnemy)) return;

	CurrentEnemy = nullptr;
	float ClosestDistance = FLT_MAX;
	for (TWeakObjectPtr<AActor> Enemy : PerceivedEnemies)
	{
		AActor* EnemyActor = Enemy.Get();
		if (!EnemyActor) continue;
		float Distance = FVector::DistSquared(GetActorLocation(), EnemyActor->GetActorLocation());
		if (Distance < ClosestDistance)
		{
			ClosestDistance = Distance;
			CurrentEnemy = Enemy;
		}
	}
}
