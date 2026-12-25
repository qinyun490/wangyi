// 系统：测试 / 职责：验证怪物攻击链路——近战真的打到玩家、远程型拿到弩且弹药充足、非远程型只走近战 / 信号：无 / 方法：RunTest / 依赖：AMJEnemy_*, AWeapon_Crossbow, ACombatCharacter, ASurvivalGameMode
// 挂载场景：Automation RunTests Wangyi.AI.*（裸世界，不依赖真编辑器 PIE）

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AI/EnemyCharacter.h"
#include "Characters/CombatCharacter.h"
#include "Characters/MJEnemyBase.h"
#include "Characters/MJEnemy_Basic.h"
#include "Characters/MJEnemy_Heavy.h"
#include "Characters/MJEnemy_Ranged.h"
#include "Characters/MJEnemy_Scout.h"
#include "Characters/MJEnemy_Support.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Game/SurvivalGameMode.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/WorldSettings.h"
#include "Weapons/Weapon_Crossbow.h"
#include "Weapons/Weapon_DataAsset.h"
#include "Weapons/Weapon_Melee.h"
#include "Weapons/Weapon_Shooting.h"

namespace
{
	UWorld* MakeAttackTestWorld(bool bAISystem)
	{
		const UWorld::InitializationValues Init = UWorld::InitializationValues()
			.AllowAudioPlayback(false).CreateNavigation(false).CreateAISystem(bAISystem)
			.ShouldSimulatePhysics(false).SetTransactional(false);
		return UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Init);
	}
}

// ===== ① 近战真的能打到玩家（不只看 CanMelee 布尔值）=====
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMJMeleeAttackHitsPlayerTest, "Wangyi.AI.MeleeAttackHitsPlayer",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMJMeleeAttackHitsPlayerTest::RunTest(const FString& Parameters)
{
	UWorld* World = MakeAttackTestWorld(false);
	if (!TestNotNull(TEXT("World"), World)) return false;

	// 伤害要真正结算需要 authority GameMode 处于 Running（同 RoleB 夹具的写法）
	World->SetGameInstance(NewObject<UGameInstance>());
	FURL URL;
	URL.AddOption(TEXT("game=/Script/wangyi.SurvivalGameMode"));
	World->SetGameMode(URL);
	World->SetGameInstance(nullptr);
	ASurvivalGameMode* Mode = World->GetAuthGameMode<ASurvivalGameMode>();
	if (!TestNotNull(TEXT("SurvivalGameMode"), Mode)) { World->DestroyWorld(false); return false; }

	APawn* Player = World->SpawnActor<ACombatCharacter>(FVector::ZeroVector, FRotator::ZeroRotator);
	if (!TestNotNull(TEXT("Player"), Player)) { World->DestroyWorld(false); return false; }
	if (!TestTrue(TEXT("Run started"), Mode->StartRun(Cast<ACombatCharacter>(Player)))) { World->DestroyWorld(false); return false; }

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AMJEnemy_Basic* Enemy = World->SpawnActor<AMJEnemy_Basic>(FVector(100.f, 0.f, 0.f), FRotator::ZeroRotator, Params);
	if (!TestNotNull(TEXT("Basic enemy"), Enemy)) { World->DestroyWorld(false); return false; }

	Enemy->CurrentEnemy = Player;
	Enemy->MeleeWindup = 0.f;   // 跳过前摇定时器，直接结算这一刀
	const float Before = Cast<ACombatCharacter>(Player)->Health;
	TestTrue(TEXT("玩家在近战范围内可出手"), Enemy->CanMelee(Player));
	Enemy->PerformMelee(Player);
	const float After = Cast<ACombatCharacter>(Player)->Health;
	TestTrue(TEXT("近战命中后玩家生命下降"), After < Before);

	World->DestroyWorld(false);
	return true;
}

// ===== ② 远程型拿到弩 + 数据资产 + 弹药 =====
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMJRangedWeaponAssignedTest, "Wangyi.AI.RangedWeaponAssigned",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMJRangedWeaponAssignedTest::RunTest(const FString& Parameters)
{
	UWorld* World = MakeAttackTestWorld(true);
	if (!TestNotNull(TEXT("World"), World)) return false;
	World->SetGameInstance(NewObject<UGameInstance>());
	World->GetWorldSettings()->DefaultGameMode = AGameModeBase::StaticClass();
	if (!TestTrue(TEXT("Authority GameMode installed"), World->SetGameMode(FURL())))
	{
		World->DestroyWorld(false);
		return false;
	}

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AMJEnemy_Ranged* Ranged = World->SpawnActor<AMJEnemy_Ranged>(FVector::ZeroVector, FRotator::ZeroRotator, Params);
	if (!TestNotNull(TEXT("Ranged enemy"), Ranged)) { World->DestroyWorld(false); return false; }

	// 走一遍真实 BeginPlay：ApplyEnemyData → ApplyTypeLoadout → ACombatCharacter::BeginPlay 刷武器
	Ranged->DispatchBeginPlay();

	TestFalse(TEXT("远程型不是纯近战"), Ranged->IsMeleeOnly());
	TestTrue(TEXT("远程型 WeaponClass 是弩"), Ranged->WeaponClass.Get() == AWeapon_Crossbow::StaticClass());

	AWeapon_Base* Weapon = Ranged->CurrentWeapon;
	if (!TestNotNull(TEXT("远程型 CurrentWeapon 非空"), Weapon)) { World->DestroyWorld(false); return false; }
	if (!Weapon->HasActorBegunPlay())
	{
		// 裸测试世界里 SpawnActor 不会自动跑 BeginPlay；手动补一次以验证运行时数据/弹药
		Weapon->DispatchBeginPlay();
	}
	TestTrue(TEXT("武器是 AWeapon_Crossbow"), Weapon->IsA<AWeapon_Crossbow>());

	AWeapon_Shooting* Shooting = Cast<AWeapon_Shooting>(Weapon);
	if (!TestNotNull(TEXT("弩是远程武器"), Shooting)) { World->DestroyWorld(false); return false; }
	TestNotNull(TEXT("弩带 WeaponData（否则 Ammo 恒 0 永远不开火）"), Shooting->WeaponData);
	if (Shooting->WeaponData)
	{
		TestTrue(TEXT("弩射程足够远"), Shooting->WeaponData->MaxRange >= 1000.f);
		TestTrue(TEXT("弩伤害为正"), Shooting->WeaponData->Damage > 0.f);
	}
	TestTrue(TEXT("弩初始弹药充足（>5 发）"), Shooting->GetCurrentAmmo() > 5);

	World->DestroyWorld(false);
	return true;
}

// ===== ③ 非远程型四型只走近战 =====
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMJMeleeOnlyTypesTest, "Wangyi.AI.MeleeOnlyTypes",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMJMeleeOnlyTypesTest::RunTest(const FString& Parameters)
{
	UWorld* World = MakeAttackTestWorld(false);
	if (!TestNotNull(TEXT("World"), World)) return false;

	struct FTypeCase { UClass* Class; const TCHAR* Label; ERuinsCombatStyle Style; bool bMeleeClose; };
	const FTypeCase Cases[] =
	{
		{ AMJEnemy_Basic::StaticClass(), TEXT("基础型"), ERuinsCombatStyle::Stone, true },
		{ AMJEnemy_Scout::StaticClass(), TEXT("侦察型"), ERuinsCombatStyle::Caster, false },
		{ AMJEnemy_Support::StaticClass(), TEXT("支援型"), ERuinsCombatStyle::King, false },
		{ AMJEnemy_Heavy::StaticClass(), TEXT("强力型"), ERuinsCombatStyle::Warden, true },
	};

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	float X = 0.f;
	for (const FTypeCase& Case : Cases)
	{
		AMJEnemyBase* Enemy = Cast<AMJEnemyBase>(World->SpawnActor<AEnemyCharacter>(Case.Class, FVector(X, 0.f, 0.f), FRotator::ZeroRotator, Params));
		X += 400.f;
		if (!TestNotNull(*FString::Printf(TEXT("%s 实例"), Case.Label), Enemy)) continue;

		// 走与 BeginPlay 相同的两步（裸世界不跑 BeginPlay）
		Enemy->ApplyEnemyData();
		Enemy->ApplyTypeLoadout();

		TestTrue(*FString::Printf(TEXT("%s 是纯近战型（非弩开火）"), Case.Label), Enemy->IsMeleeOnly());
		TestTrue(*FString::Printf(TEXT("%s WeaponClass 是近战武器"), Case.Label), Enemy->WeaponClass.Get() == AWeapon_Melee::StaticClass());
		TestTrue(*FString::Printf(TEXT("%s 近战范围 > 0"), Case.Label), Enemy->MeleeRange > 0.f);
		TestTrue(*FString::Printf(TEXT("%s 近战伤害 > 0"), Case.Label), Enemy->MeleeDamage > 0.f);
		TestTrue(*FString::Printf(TEXT("%s 近战冷却 > 0"), Case.Label), Enemy->MeleeInterval > 0.f);
		TestTrue(*FString::Printf(TEXT("%s 战斗风格对齐守卫"), Case.Label), Enemy->CombatStyle == Case.Style);
		// 2026-12-26 守卫同款风格：交战停步距离 = 守卫行为树 ApproachRadius（StrikeRange * 0.85）。
		// Stone/Warden 是近战档（停步 <= 近战范围）；Caster/King 以施法为主（停步拉远到施法距离内）。
		if (Case.bMeleeClose)
		{
			TestTrue(*FString::Printf(TEXT("%s 交战距离不超过近战范围（会贴上来）"), Case.Label), Enemy->AttackRange <= Enemy->MeleeRange);
		}
		else
		{
			TestTrue(*FString::Printf(TEXT("%s 交战距离贴近施法档（StrikeRange*0.85）"), Case.Label),
				FMath::IsNearlyEqual(Enemy->AttackRange, Enemy->GetStrikeRange() * .85f, 1.f) && Enemy->AttackRange > Enemy->MeleeRange);
		}
		TestTrue(*FString::Printf(TEXT("%s 伤害倍率 > 0（支援型以前是 0 会打不动）"), Case.Label), Enemy->GetVariantDamageMultiplier() > 0.f);
	}

	World->DestroyWorld(false);
	return true;
}

#endif
