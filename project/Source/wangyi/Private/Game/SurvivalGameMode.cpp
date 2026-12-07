#include "Game/SurvivalGameMode.h"
#include "Quests/RuinsQuests.h"
#include "Characters/RuinsMapCharacter.h"
#include "Engine/GameInstance.h"
#include "MyCharacter.h"
#include "AI/EnemyCharacter.h"
#include "AI/RuinsPatrolGuard.h"
#include "Characters/MJEnemyBase.h"   // 移速统一入口（ApplyWalkSpeed，含上限夹紧）
#include "AIController.h"
#include "BrainComponent.h"
#include "Gameplay/ExtractionActors.h"
#include "Inventory/InventoryComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/TargetPoint.h"
#include "EngineUtils.h"
#include "Weapons/Weapon_Base.h"

#include "Gameplay/MJPatrolRoute.h"
#include "Systems/MJPatrolSquadSpawner.h"

// 演示/自测实现已拆到 Game/SurvivalGameMode_Demo.cpp（§4.10：宿主超过 400 行，且演示部分与正式流程零耦合）。
// MJDemoShowcase 与它运行时造武器/AI 数据的三个辅助都在那边，要改演示请去那个文件。

ASurvivalGameMode::ASurvivalGameMode()
{
	PrimaryActorTick.bCanEverTick = true;
	DefaultPawnClass = AMyCharacter::StaticClass();
}

void ASurvivalGameMode::BeginPlay()
{
	Super::BeginPlay();
	// 自证日志：一眼看清这张图有哪几套刷怪在跑。
	// 2026-12-02 加——秘境图曾经同时跑着三套刷怪（编队调度器 / 波次 / 样条过境队），
	// 表现就是"巡逻队互相卡位"，但静态看代码看不出来，只有把开关打出来才确认得了。
	UE_LOG(LogTemp, Display, TEXT("[Spawn] 刷怪源：波次刷怪=%s，过境队补刷器=%s"),
		bEnableWaveSpawning ? TEXT("开") : TEXT("关"),
		bEnsurePatrolSquadSpawner ? TEXT("开") : TEXT("关"));
	EnsurePatrolSquadSpawner();
}

void ASurvivalGameMode::EnsurePatrolSquadSpawner()
{
	UWorld* World = GetWorld();
	if (!World || !bEnsurePatrolSquadSpawner) return;

	// 地图里已经手放了一个就不重复建
	for (TActorIterator<AMJPatrolSquadSpawner> It(World); It; ++It) return;

	// 没有巡逻路线就没什么可刷的，不建
	bool bHasRoute = false;
	for (TActorIterator<AMJPatrolRoute> It(World); It; ++It) { bHasRoute = true; break; }
	if (!bHasRoute) return;

	UClass* SpawnerClass = PatrolSpawnerClass ? PatrolSpawnerClass.Get() : AMJPatrolSquadSpawner::StaticClass();

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (AMJPatrolSquadSpawner* Spawner = World->SpawnActor<AMJPatrolSquadSpawner>(SpawnerClass, FTransform::Identity, Params))
	{
		// 沿用模式上配的敌人类，省得刷队器还得单独配一遍
		if (!Spawner->EnemyClass) Spawner->EnemyClass = AIPawnClass;
	}
}

bool ASurvivalGameMode::StartRun(ACombatCharacter* Player)
{
	if (!HasAuthority() || Result != EExtractionResult::Waiting || !IsValid(Player) || Player->Health <= 0.f) return false;
	// main：进局前先把委托系统唤醒并绑上本局背包（营地/委托那条线的入口）
	// 判空是 2026-11-24 合并时加的：main 原样直接解引用 GetSubsystem<>()，子系统缺失时空指针崩，
	// 而"开一局"这条路崩了等于整个模式不可用。
	// BeginRun 返回 false 时仍照 main 语义不开局——Result 停在 Waiting，Tick 每帧会再试，不会永久卡住。
	if (auto* GI = GetGameInstance())
	{
		if (URuinsQuests* Quest = GI->GetSubsystem<URuinsQuests>())
		{
			if (!Quest->BeginRun(Player->FindComponentByClass<UInventoryComponent>())) return false;
		}
	}
	if (!GetConfigData()) return false;
	RunPlayer = Player; Result = EExtractionResult::Playing;
	Remaining = FMath::Max(1.f, GetRoundDuration()); Elapsed = 0.f; Gold = Kills = ExtractedValue = Score = 0;
	ExitProgress = 0.f; bExitOpen = false; TideStage = 0; SpawnCountdown = 0.f;
	OnUpdated.Broadcast(); return true;

}

void ASurvivalGameMode::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!HasAuthority()) return;
	if (Result == EExtractionResult::Waiting)
	{
		if (ACombatCharacter* Player = Cast<ACombatCharacter>(UGameplayStatics::GetPlayerPawn(this, 0))) StartRun(Player);
	}
	AdvanceRun(DeltaSeconds);
}

void ASurvivalGameMode::AdvanceRun(float DeltaSeconds)
{
	if (!IsRunning() || DeltaSeconds <= 0.f) return;
	ACombatCharacter* Player = RunPlayer.Get();
	if (!Player || Player->Health <= 0.f) { FinishRun(EExtractionResult::Dead); return; }
	Elapsed = FMath::Min(Elapsed + DeltaSeconds, FMath::Max(1.f, GetRoundDuration()));
	Remaining = FMath::Max(0.f, GetRoundDuration() - Elapsed);
	// Timeout always wins over extraction on the deadline.
	if (Remaining <= 0.f) { FinishRun(EExtractionResult::TimedOut); return; }
	bExitOpen = Elapsed >= FMath::Max(0.f, GetExitOpenTime());
	TideStage = Elapsed >= ConfigData->TideStage2Time ? 2 : (Elapsed >= ConfigData->TideStage1Time ? 1 : 0);
	bool bInsideExit = false;
	if (bExitOpen)
	{
		for (TActorIterator<AExtractionZone> It(GetWorld()); It; ++It)
			if (!It->IsA<AExtractionFogZone>() && It->ContainsPlayer(Player)) { bInsideExit = true; break; }
	}
	// Only the portion of this frame after opening counts.
	const float OpenDelta = FMath::Min(DeltaSeconds, FMath::Max(0.f, Elapsed - GetExitOpenTime()));
	ExitProgress = bInsideExit ? ExitProgress + OpenDelta : 0.f;
	if (bInsideExit && ExitProgress >= FMath::Max(0.1f, GetExtractionDuration())) { FinishRun(EExtractionResult::Extracted); return; }
	SpawnCountdown -= DeltaSeconds;
	// bEnableWaveSpawning=false 的地图（秘境图）不在这里刷：那边由编队调度器负责。
	// 保留 SpawnWave 本身——团队/比赛模式仍然用它。
	if (bEnableWaveSpawning && SpawnCountdown <= 0.f) { SpawnWave(); SpawnCountdown = FMath::Max(1.f, GetSpawnInterval()) / (TideStage + 1); }
	OnUpdated.Broadcast();
}

bool ASurvivalGameMode::AddGold(int32 Amount)
{
	if (!HasAuthority() || !IsRunning() || Amount <= 0 || Gold >= FMath::Max(0, GetGoldLimit())) return false;
	Gold += FMath::Min(Amount, FMath::Max(0, GetGoldLimit()) - Gold); OnUpdated.Broadcast(); return true;
}

bool ASurvivalGameMode::BuyUpgrade(bool bSpeedUpgrade)
{
	ACombatCharacter* Player = RunPlayer.Get();
	if (!HasAuthority() || !IsRunning() || !Player || Gold < ConfigData->SpeedUpgradePrice || (bSpeedUpgrade ? bSpeedPurchased : bHealthPurchased)) return false;
	// Purchases are only available beside an open extraction point.
	bool bAtShop = false;
	for (TActorIterator<AExtractionZone> It(GetWorld()); It; ++It) if (!It->IsA<AExtractionFogZone>() && bExitOpen && It->ContainsPlayer(Player)) { bAtShop = true; break; }
	if (!bAtShop) return false;
	int32 Cost = bSpeedUpgrade ? ConfigData->SpeedUpgradePrice : ConfigData->HealthUpgradePrice;
	if (Gold < Cost) return false;
	Gold -= Cost;
	if (bSpeedUpgrade)
	{
		bSpeedPurchased = true;
		if (AMyCharacter* ThirdPerson = Cast<AMyCharacter>(Player)) { ThirdPerson->WalkSpeed *= ConfigData->SpeedUpgradeMultiplier; ThirdPerson->SprintSpeed *= ConfigData->SpeedUpgradeMultiplier; }
		Player->GetCharacterMovement()->MaxWalkSpeed *= ConfigData->SpeedUpgradeMultiplier;
	}
	// 自 main 并入：生命上限必须走 GAS（ChangeHealthCapacity），否则只改 float 会被属性集覆盖回去。
	// 数值仍用我们的配置口径（MaxHealth * HealthUpgradePercent），main 原来写死 25。
	else { bHealthPurchased = true; const float Gain = Player->MaxHealth * ConfigData->HealthUpgradePercent; Player->ChangeHealthCapacity(Gain, Gain); }
	OnUpdated.Broadcast(); return true;
}

void ASurvivalGameMode::HandleDeath(AController* DeadController, AController* AttackController)
{
	if (!IsRunning() || !DeadController) return;
	ACombatCharacter* Player = RunPlayer.Get();
	if (Player && DeadController == Player->GetController()) { FinishRun(EExtractionResult::Dead); return; }
	if (AEnemyCharacter* Enemy = Cast<AEnemyCharacter>(DeadController->GetPawn()))
	{
		if (Player && AttackController && AttackController == Player->GetController())
		{
			// main：击杀先报给委托系统（委托进度/击杀目标），再走 develop 的金币与击杀统计
			if (auto* GI = GetGameInstance())
			{
				if (URuinsQuests* Quest = GI->GetSubsystem<URuinsQuests>()) Quest->Kill(Enemy);
			}
			++Kills; AddGold(Enemy->GoldReward); OnUpdated.Broadcast();
		}
	}

}

void ASurvivalGameMode::FinishRun(EExtractionResult Outcome)
{
	if (!IsRunning() || (Outcome != EExtractionResult::Extracted && Outcome != EExtractionResult::Dead && Outcome != EExtractionResult::TimedOut)) return;
	// main：结算先过一遍委托系统（委托本局进度/奖励），再走 develop 的撤离收尾。
	// 2026-11-24 合并时改了两处：
	//   ① 给 GetSubsystem 判空——main 原样直接解引用，子系统缺失会空指针崩；
	//   ② **不再因为 Finish 返回 false 就 return**。develop 原本是无条件结算的，
	//      照 main 那样写的话，委托系统一旦不认这局，Result 会永远停在 Playing，
	//      玩家卡在局内——结算不了、也重开不了。委托是"附加进度"，不该有否决权。
	if (auto* GI = GetGameInstance())
	{
		if (URuinsQuests* Quest = GI->GetSubsystem<URuinsQuests>())
		{
			auto* Inventory = RunPlayer.IsValid() ? RunPlayer->FindComponentByClass<UInventoryComponent>() : nullptr;
			Quest->Finish(Outcome == EExtractionResult::Extracted, Inventory);
		}
	}
	Result = Outcome; CarriedValue = 0;
	if (ACombatCharacter* Player = RunPlayer.Get())
	{
		if (UInventoryComponent* Inventory = Player->FindComponentByClass<UInventoryComponent>())
		{
			CarriedValue = Inventory->GetRelicValue();
			if (Outcome != EExtractionResult::Extracted) Inventory->ClearInventory();
		}
		// main：结算瞬间把储物/背包面板关掉，免得定格在打开状态
		if (auto* Explorer = Cast<ARuinsMapCharacter>(Player)) Explorer->CloseStorage();
		Player->GetCharacterMovement()->StopMovementImmediately();
		if (IsValid(Player->CurrentWeapon)) Player->CurrentWeapon->StopFire();
		Player->GetCharacterMovement()->DisableMovement();
		if (APlayerController* PC = Cast<APlayerController>(Player->GetController())) Player->DisableInput(PC);
	}
	const bool bSuccess = Outcome == EExtractionResult::Extracted;
	ExtractedValue = bSuccess ? CarriedValue : 0;
	Score = bSuccess ? FMath::RoundToInt(Elapsed) + Gold + Kills * 10 + ExtractedValue : 0;
	if (!bSuccess) Gold = 0;
	for (TActorIterator<AAIController> It(GetWorld()); It; ++It)
	{
		It->StopMovement();
		if (It->GetBrainComponent()) It->GetBrainComponent()->StopLogic(TEXT("Run ended"));
		// 自 main 并入：本局结束时把遭遇状态机一并停掉（否则守卫停在 Attacking，HLOD/动画都不回位）
		if (auto* Guard = Cast<ARuinsPatrolGuard>(It->GetPawn())) Guard->StopEncounter();
	}
	OnUpdated.Broadcast();

}

bool ASurvivalGameMode::PlayerCanRestart_Implementation(APlayerController* Player) { return Result == EExtractionResult::Waiting && Super::PlayerCanRestart_Implementation(Player); }
void ASurvivalGameMode::RestartRun()
{
	if (HasAuthority() && Result != EExtractionResult::Waiting && !IsRunning()) UGameplayStatics::OpenLevel(this, FName(*UGameplayStatics::GetCurrentLevelName(this, true)));
}
void ASurvivalGameMode::SpawnWave()
{
	// 优先用"类型池"随机取一型（5 种怪都能上场）；池为空则退回单个 AIPawnClass
	const TSubclassOf<AEnemyCharacter> SpawnClass = AIPawnClasses.Num() > 0
		? AIPawnClasses[FMath::RandHelper(AIPawnClasses.Num())]
		: AIPawnClass;
	if (!SpawnClass || !IsRunning()) return;
	int32 Alive = 0;
	for (TActorIterator<AEnemyCharacter> It(GetWorld()); It; ++It) if (It->Health > 0.f) ++Alive;
	if (Alive >= FMath::Max(0, GetMaxAliveEnemies())) return;
	TArray<ATargetPoint*> Points;
	for (TActorIterator<ATargetPoint> It(GetWorld()); It; ++It) if (It->ActorHasTag(TEXT("AIPoint"))) Points.Add(*It);
	if (Points.IsEmpty()) return;
	ATargetPoint* Point = Points[FMath::RandHelper(Points.Num())];
	FActorSpawnParameters Params; Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButDontSpawnIfColliding;
	if (AEnemyCharacter* Enemy = GetWorld()->SpawnActor<AEnemyCharacter>(SpawnClass, Point->GetActorTransform(), Params))
	{
		if (!Enemy->GetController()) Enemy->SpawnDefaultController();
		// 走 GetConfigData() 而不是直接解引用 ConfigData：没有配置资产时它会兜底建一份默认实例。
		// 直接 ConfigData-> 会在"配置资产为空"时空指针崩溃——本行以前就是这么写的，
		// 只是因为 AIPawnClass 一直为空、这条路径跑不到才没暴露。
		//
		// 2026-12-07：强化怪的移速倍率也走**统一入口**（内含上限夹紧），否则这一处 *= 就是
		// "怪物移动速度太快"的另一个来源。非 AMJEnemyBase 的敌人（如巡逻守卫）刻意不动它。
		if (AMJEnemyBase* MJEnemy = Cast<AMJEnemyBase>(Enemy))
		{
			MJEnemy->ApplyWalkSpeed(MJEnemy->GetCharacterMovement()->MaxWalkSpeed * GetConfigData()->StrongMonsterSpeedMultiplier);
		}
		else
		{
			Enemy->GetCharacterMovement()->MaxWalkSpeed *= GetConfigData()->StrongMonsterSpeedMultiplier;
		}
	}
}

UMJGameConfigData* ASurvivalGameMode::GetConfigData() const
{
	if (!ConfigData)
	{
		ConfigData = GameConfigData.LoadSynchronous();
	}
	if (!ConfigData)
	{
		// 没有配置资产时用一份默认实例兜底：
		// 后续所有 ConfigData-> 读取（TideStage 时间、商店价格、强化倍率等）就不会空指针解引用。
		ConfigData = NewObject<UMJGameConfigData>(const_cast<ASurvivalGameMode*>(this));
	}
	return ConfigData;
}
