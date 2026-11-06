#include "Game/SurvivalGameMode.h"
#include "MyCharacter.h"
#include "AI/EnemyCharacter.h"
#include "AIController.h"
#include "BrainComponent.h"
#include "Gameplay/ExtractionActors.h"
#include "Inventory/InventoryComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/TargetPoint.h"
#include "EngineUtils.h"
#include "Weapons/Weapon_Base.h"
#include "Weapons/Weapon_DataAsset.h"
#include "Weapons/Weapon_Melee.h"
#include "Weapons/Weapon_Shooting.h"
#include "AI/AIDataAsset.h"
#include "Characters/MJEnemy_Basic.h"
#include "Characters/MJEnemy_Ranged.h"
#include "Characters/MJEnemy_Support.h"
#include "Characters/MJEnemy_Scout.h"
#include "Characters/MJEnemy_Heavy.h"
#include "Gameplay/MJResourcePoint.h"

namespace
{
	/** 运行时造一份武器数据（演示用，不入库） */
	UWeapon_DataAsset* MakeDemoWeaponData(UObject* Outer, float Damage, float RateOfFire, int32 Magazine, float Range, EArmorLevel Pen, bool bMelee)
	{
		UWeapon_DataAsset* Data = NewObject<UWeapon_DataAsset>(Outer);
		Data->Damage = Damage;
		Data->RateOfFire = RateOfFire;
		Data->MagazineSize = Magazine;
		Data->MaxRange = Range;
		Data->PenetrationLevel = Pen;
		if (bMelee)
		{
			Data->MeleeWindupTime = 0.35f;
			Data->MeleeArcHalfAngle = 60.f;
			Data->MeleeRecoveryTime = 0.5f;
		}
		return Data;
	}

	/** 运行时造一份 AI 数据：行为树的 Fire 任务没有它会直接返回，怪就不会开火 */
	UAIDataAsset* MakeDemoAIData(UObject* Outer, int32 BurstShots, float BurstInterval)
	{
		UAIDataAsset* Data = NewObject<UAIDataAsset>(Outer);
		Data->BurstShots = BurstShots;
		Data->BurstInterval = BurstInterval;
		Data->ReactionTime = 0.2f;
		return Data;
	}

	/** 给一只怪配好武器与 AI 数据并起 AI */
	void EquipDemoMonster(AEnemyCharacter* Enemy, UObject* Outer, bool bMelee, float Damage, float RateOfFire, float Range, EArmorLevel Pen)
	{
		if (!Enemy || !Enemy->GetWorld()) return;

		const TSubclassOf<AWeapon_Base> WeaponClass = bMelee ? AWeapon_Melee::StaticClass() : AWeapon_Shooting::StaticClass();

		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (AWeapon_Base* Weapon = Enemy->GetWorld()->SpawnActor<AWeapon_Base>(WeaponClass, Enemy->GetActorLocation(), Enemy->GetActorRotation(), Params))
		{
			Weapon->WeaponData = MakeDemoWeaponData(Outer, Damage, RateOfFire, 30, Range, Pen, bMelee);
			Weapon->SetOwner(Enemy);
			Enemy->CurrentWeapon = Weapon;
		}

		Enemy->AICharacterAsset = MakeDemoAIData(Outer, bMelee ? 2 : 3, bMelee ? 0.8f : 1.0f);

		if (!Enemy->GetController()) Enemy->SpawnDefaultController();
	}
}

#include "Gameplay/MJPatrolRoute.h"
#include "Systems/MJPatrolSquadSpawner.h"

ASurvivalGameMode::ASurvivalGameMode()
{
	PrimaryActorTick.bCanEverTick = true;
	DefaultPawnClass = AMyCharacter::StaticClass();
}

void ASurvivalGameMode::BeginPlay()
{
	Super::BeginPlay();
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
	RunPlayer = Player; Result = EExtractionResult::Playing;
	if (!GetConfigData()) return false;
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
	if (SpawnCountdown <= 0.f) { SpawnWave(); SpawnCountdown = FMath::Max(1.f, GetSpawnInterval()) / (TideStage + 1); }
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
	else { bHealthPurchased = true; Player->MaxHealth *= 1.f + ConfigData->HealthUpgradePercent; Player->Health = FMath::Min(Player->Health + Player->MaxHealth * ConfigData->HealthUpgradePercent, Player->MaxHealth); Player->RefreshHUD(); }
	OnUpdated.Broadcast(); return true;
}

void ASurvivalGameMode::HandleDeath(AController* DeadController, AController* AttackController)
{
	if (!IsRunning() || !DeadController) return;
	ACombatCharacter* Player = RunPlayer.Get();
	if (Player && DeadController == Player->GetController()) { FinishRun(EExtractionResult::Dead); return; }
	if (AEnemyCharacter* Enemy = Cast<AEnemyCharacter>(DeadController->GetPawn()))
	{
		if (Player && AttackController && AttackController == Player->GetController()) { ++Kills; AddGold(Enemy->GoldReward); OnUpdated.Broadcast(); }
	}
}

void ASurvivalGameMode::FinishRun(EExtractionResult Outcome)
{
	if (!IsRunning() || (Outcome != EExtractionResult::Extracted && Outcome != EExtractionResult::Dead && Outcome != EExtractionResult::TimedOut)) return;
	Result = Outcome; CarriedValue = 0;
	if (ACombatCharacter* Player = RunPlayer.Get())
	{
		if (UInventoryComponent* Inventory = Player->FindComponentByClass<UInventoryComponent>())
		{
			CarriedValue = Inventory->GetRelicValue();
			if (Outcome != EExtractionResult::Extracted) Inventory->ClearInventory();
		}
		Player->GetCharacterMovement()->StopMovementImmediately();
		if (IsValid(Player->CurrentWeapon)) Player->CurrentWeapon->StopFire();
		Player->GetCharacterMovement()->DisableMovement();
		if (APlayerController* PC = Cast<APlayerController>(Player->GetController())) Player->DisableInput(PC);
	}
	const bool bSuccess = Outcome == EExtractionResult::Extracted;
	ExtractedValue = bSuccess ? CarriedValue : 0;
	Score = bSuccess ? FMath::RoundToInt(Elapsed) + Gold + Kills * 10 + ExtractedValue : 0;
	if (!bSuccess) Gold = 0;
	for (TActorIterator<AAIController> It(GetWorld()); It; ++It) { It->StopMovement(); if (It->GetBrainComponent()) It->GetBrainComponent()->StopLogic(TEXT("Run ended")); }
	OnUpdated.Broadcast();
}

bool ASurvivalGameMode::PlayerCanRestart_Implementation(APlayerController* Player) { return Result == EExtractionResult::Waiting && Super::PlayerCanRestart_Implementation(Player); }
void ASurvivalGameMode::RestartRun()
{
	if (HasAuthority() && Result != EExtractionResult::Waiting && !IsRunning()) UGameplayStatics::OpenLevel(this, FName(*UGameplayStatics::GetCurrentLevelName(this, true)));
}
void ASurvivalGameMode::SpawnWave()
{
	if (!AIPawnClass || !IsRunning()) return;
	int32 Alive = 0;
	for (TActorIterator<AEnemyCharacter> It(GetWorld()); It; ++It) if (It->Health > 0.f) ++Alive;
	if (Alive >= FMath::Max(0, GetMaxAliveEnemies())) return;
	TArray<ATargetPoint*> Points;
	for (TActorIterator<ATargetPoint> It(GetWorld()); It; ++It) if (It->ActorHasTag(TEXT("AIPoint"))) Points.Add(*It);
	if (Points.IsEmpty()) return;
	ATargetPoint* Point = Points[FMath::RandHelper(Points.Num())];
	FActorSpawnParameters Params; Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButDontSpawnIfColliding;
	if (AEnemyCharacter* Enemy = GetWorld()->SpawnActor<AEnemyCharacter>(AIPawnClass, Point->GetActorTransform(), Params))
	{
		if (!Enemy->GetController()) Enemy->SpawnDefaultController();
		Enemy->GetCharacterMovement()->MaxWalkSpeed *= ConfigData->StrongMonsterSpeedMultiplier;
	}
}
void ASurvivalGameMode::MJDemoShowcase()
{
	UWorld* World = GetWorld();
	if (!World) return;

	// 找玩家：优先本局玩家，退回 0 号本地玩家
	ACombatCharacter* Player = GetRunPlayer();
	if (!Player)
	{
		if (APlayerController* PC = World->GetFirstPlayerController())
		{
			Player = Cast<ACombatCharacter>(PC->GetPawn());
		}
	}
	if (!Player)
	{
		UE_LOG(LogTemp, Warning, TEXT("[MJDemo] 找不到玩家角色：先按 Play 进入游戏，再按 ~ 敲这条命令"));
		return;
	}

	const FVector Base = Player->GetActorLocation();
	const FRotator Rot = Player->GetActorRotation();
	const FVector Right = Player->GetActorRightVector();

	// 1) 给玩家一把步枪：穿甲 = 中甲(2)。
	//    这个数值是有意的——打强力型的躯干(重甲3)会被弹开，打头(轻甲1)才有伤害。
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (AWeapon_Base* Weapon = World->SpawnActor<AWeapon_Base>(AWeapon_Shooting::StaticClass(), Base, Rot, Params))
		{
			Weapon->WeaponData = MakeDemoWeaponData(this, 25.f, 8.f, 30, 12000.f, EArmorLevel::Medium, false);
			Weapon->SetOwner(Player);
			Player->CurrentWeapon = Weapon;
		}
	}

	// 2) 在玩家前方一字排开刷 5 种怪，各配各的武器
	struct FDemoSpawn
	{
		UClass* Class;
		bool bMelee;
		float Damage;
		float RateOfFire;
		float Range;
		EArmorLevel Penetration;
		const TCHAR* Label;
	};

	const FDemoSpawn Spawns[] =
	{
		{ AMJEnemy_Basic::StaticClass(),   true,  12.f, 1.2f,  250.f,  EArmorLevel::Medium, TEXT("基础型 · 剑(穿甲2) · 视近听强") },
		{ AMJEnemy_Ranged::StaticClass(),  false, 15.f, 0.8f,  3000.f, EArmorLevel::Medium, TEXT("远程型 · 弩(穿甲2) · 视远听差") },
		{ AMJEnemy_Support::StaticClass(), false,  0.f, 0.5f,  100.f,  EArmorLevel::None,   TEXT("支援型 · 无攻击 · 减员/发现玩家会吹号") },
		{ AMJEnemy_Scout::StaticClass(),   false, 14.f, 1.0f,  2000.f, EArmorLevel::Light,  TEXT("侦察型 · 弓(穿甲1) · 发现玩家射信号箭再突进") },
		{ AMJEnemy_Heavy::StaticClass(),   true,  40.f, 0.6f,  300.f,  EArmorLevel::Heavy,  TEXT("强力型 · 重甲(躯干3/头1/四肢2) · 长剑穿甲3") },
	};

	const int32 Count = UE_ARRAY_COUNT(Spawns);
	const float Spacing = 400.f;
	const float Distance = 900.f;

	for (int32 Index = 0; Index < Count; ++Index)
	{
		const float Offset = (Index - (Count - 1) * 0.5f) * Spacing;
		const FVector Location = Base + Rot.Vector() * Distance + Right * Offset;

		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

		AEnemyCharacter* Enemy = World->SpawnActor<AEnemyCharacter>(Spawns[Index].Class, Location, (Base - Location).Rotation(), Params);
		if (!Enemy) continue;

		EquipDemoMonster(Enemy, this, Spawns[Index].bMelee, Spawns[Index].Damage, Spawns[Index].RateOfFire, Spawns[Index].Range, Spawns[Index].Penetration);

		UE_LOG(LogTemp, Display, TEXT("[MJDemo] 刷出 %s"), Spawns[Index].Label);
	}

	// 3) 刷一个资源点：带驻军、金币 200，演示"打光后会补刷、奖励只能领一次"
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		const FVector PointLocation = Base + Right * 1500.f;
		if (AMJResourcePoint* Point = World->SpawnActor<AMJResourcePoint>(AMJResourcePoint::StaticClass(), PointLocation, FRotator::ZeroRotator, Params))
		{
			FMJGarrisonEntry Entry;
			Entry.EnemyClass = AMJEnemy_Basic::StaticClass();
			Entry.Count = 3;
			Point->Garrison.Add(Entry);
			Point->GoldReward = 200;
			UE_LOG(LogTemp, Display, TEXT("[MJDemo] 刷出资源点（3 只基础型驻军，金币 200）"));
		}
	}

	UE_LOG(LogTemp, Display, TEXT("[MJDemo] ==== 演示就绪 ===="));
	UE_LOG(LogTemp, Display, TEXT("[MJDemo] 左键开火 / R 换弹 / E 交互 / Tab 背包 / 1、2 买强化"));
	UE_LOG(LogTemp, Display, TEXT("[MJDemo] 试着用穿甲2的步枪打强力型：打躯干(重甲)会被弹开、打头(轻甲)才有伤害"));
	UE_LOG(LogTemp, Display, TEXT("[MJDemo] 打死巡逻队里的一只怪，队尾的支援型会延迟 1 秒吹号，附近怪会一起冲过来"));
}

void ASurvivalGameMode::MJMeshTune()
{
	ACombatCharacter* Player = GetRunPlayer();
	if (!Player)
	{
		if (APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr)
		{
			Player = Cast<ACombatCharacter>(PC->GetPawn());
		}
	}
	if (!Player)
	{
		UE_LOG(LogTemp, Warning, TEXT("[MJMeshTune] 找不到玩家角色：先按 Play 再敲这条命令"));
		return;
	}

	const TCHAR* Cmd = FCommandLine::Get();

	// 主角 Mesh
	if (USkeletalMeshComponent* Mesh = Player->GetMesh())
	{
		FVector Loc = Mesh->GetRelativeLocation();
		FRotator Rot = Mesh->GetRelativeRotation();

		float Z = 0.f, Yaw = 0.f;
		if (FParse::Value(Cmd, TEXT("Z="), Z))     Loc.Z = Z;
		if (FParse::Value(Cmd, TEXT("Yaw="), Yaw)) Rot.Yaw = Yaw;
		Mesh->SetRelativeLocationAndRotation(Loc, Rot);

		UE_LOG(LogTemp, Display, TEXT("[MJMeshTune] 主角 Mesh：Z=%.1f  Yaw=%.1f  （另有 X=%.1f Y=%.1f Pitch=%.1f Roll=%.1f）"),
			Loc.Z, Rot.Yaw, Loc.X, Loc.Y, Rot.Pitch, Rot.Roll);
	}

	// 武器 Mesh
	if (AWeapon_Base* Weapon = Player->CurrentWeapon)
	{
		if (UStaticMeshComponent* WeaponMesh = Weapon->WeaponMesh)
		{
			FVector Loc = WeaponMesh->GetRelativeLocation();
			FRotator Rot = WeaponMesh->GetRelativeRotation();
			FVector Scale = WeaponMesh->GetRelativeScale3D();

			float WZ = 0.f, WYaw = 0.f, WScale = 0.f;
			if (FParse::Value(Cmd, TEXT("WZ="), WZ))         Loc.Z = WZ;
			if (FParse::Value(Cmd, TEXT("WYaw="), WYaw))     Rot.Yaw = WYaw;
			if (FParse::Value(Cmd, TEXT("WScale="), WScale) && WScale > 0.f)
			{
				Scale = FVector(WScale);
			}
			WeaponMesh->SetRelativeLocationAndRotation(Loc, Rot);
			WeaponMesh->SetRelativeScale3D(Scale);

			UE_LOG(LogTemp, Display, TEXT("[MJMeshTune] 武器 Mesh：Z=%.1f Yaw=%.1f Scale=%.2f"),
				Loc.Z, Rot.Yaw, Scale.X);
		}
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("[MJMeshTune] 玩家身上没有武器（先 MJDemoShowcase 或配 WeaponClass）"));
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
