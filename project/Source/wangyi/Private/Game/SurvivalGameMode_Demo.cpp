// 系统：玩法 / 职责：ASurvivalGameMode 的演示/自测模块——控制台命令 MJDemoShowcase 与它运行时造武器/AI 数据的辅助 / 信号：无 / 方法：MJDemoShowcase / 依赖：ASurvivalGameMode, UWeapon_DataAsset, UAIDataAsset, AEnemyCharacter, AMJResourcePoint
// 挂载场景：随 ASurvivalGameMode 一起编译；本文件是它的一个模块（宿主文件名 + 下划线 + 模块名，通用规范 §3.2）
//
// 为什么单独成文件（§4.10）：宿主 Game/SurvivalGameMode.cpp 因为这段演示代码超过 400 行上限；
// 演示部分只被控制台命令调用，与 StartRun/FinishRun/SpawnWave/AdvanceRun 那条正式流程零耦合，
// 整块挪出来两边互不影响：改演示不会碰到结算逻辑，改结算也不会牵动演示。

#include "Game/SurvivalGameMode.h"
#include "Quests/RuinsQuests.h"
#include "Characters/RuinsMapCharacter.h"
#include "Engine/GameInstance.h"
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

		UE_LOG(LogTemp, Display, TEXT("[MJDemo] 刷出 %s｜控制器=%s｜武器=%s｜AI参数=%s｜死亡动画=%s"),
			Spawns[Index].Label,
			Enemy->GetController() ? *Enemy->GetController()->GetName() : TEXT("<无>"),
			Enemy->CurrentWeapon ? *Enemy->CurrentWeapon->GetName() : TEXT("<无>"),
			Enemy->AICharacterAsset ? TEXT("有") : TEXT("<无>"),
			Enemy->DeathAnimation ? TEXT("有") : TEXT("<无>"));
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
