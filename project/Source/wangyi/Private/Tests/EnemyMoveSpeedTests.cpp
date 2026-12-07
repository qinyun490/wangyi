// 系统：测试 / 职责：验证"怪物移速统一入口 + 上限夹紧 + 突进幂等"（2026-12-07 治"怪物移动速度太快"）/ 信号：无 / 方法：RunTest / 依赖：AMJEnemyBase, AMJEnemy_Scout, AMJEnemy_Basic/Ranged/Support/Heavy
// 挂载场景：自动化测试，无场景

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Characters/MJEnemyBase.h"
#include "Characters/MJEnemy_Basic.h"
#include "Characters/MJEnemy_Heavy.h"
#include "Characters/MJEnemy_Ranged.h"
#include "Characters/MJEnemy_Scout.h"
#include "Characters/MJEnemy_Support.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMJEnemyMoveSpeedTest, "Wangyi.AI.EnemyMoveSpeed",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMJEnemyMoveSpeedTest::RunTest(const FString& Parameters)
{
	// ==== 1) 纯函数：夹紧 ====
	TestEqual(TEXT("上限之下原样通过"), AMJEnemyBase::ClampWalkSpeed(420.f, 500.f), 420.f);
	TestEqual(TEXT("超过上限被夹到上限"), AMJEnemyBase::ClampWalkSpeed(900.f, 500.f), 500.f);
	TestEqual(TEXT("负速度夹到 0"), AMJEnemyBase::ClampWalkSpeed(-10.f, 500.f), 0.f);
	TestEqual(TEXT("上限配成负数视作上限 0"), AMJEnemyBase::ClampWalkSpeed(300.f, -5.f), 0.f);
	TestEqual(TEXT("上限为 0 时谁都动不了（合法意图：定身）"), AMJEnemyBase::ClampWalkSpeed(300.f, 0.f), 0.f);

	// ==== 2) 纯函数：突进目标速度（乘完仍要过上限）====
	TestEqual(TEXT("有余量时按倍率算"), AMJEnemy_Scout::ComputeChargeSpeed(300.f, 1.5f, 500.f), 450.f);
	TestEqual(TEXT("倍率结果超过上限时夹到上限"), AMJEnemy_Scout::ComputeChargeSpeed(600.f, 1.5f, 500.f), 500.f);
	TestEqual(TEXT("上限比倍率结果高时取倍率结果"), AMJEnemy_Scout::ComputeChargeSpeed(300.f, 1.5f, 1000.f), 450.f);
	TestEqual(TEXT("倍率为 0 时回到 0"), AMJEnemy_Scout::ComputeChargeSpeed(300.f, 0.f, 500.f), 0.f);

	// ==== 3) 五种怪的默认（CDO）移速都不越过各自的默认上限 ====
	// 侦察型构造里写的是 600，而默认上限是 500 —— 这条就是"按需求方口径收紧"的机器可检形式。
	struct FTypeEntry
	{
		const TCHAR* Label;
		UClass* Class;
	};
	const FTypeEntry Types[] =
	{
		{ TEXT("基础型"), AMJEnemy_Basic::StaticClass() },
		{ TEXT("远程型"), AMJEnemy_Ranged::StaticClass() },
		{ TEXT("支援型"), AMJEnemy_Support::StaticClass() },
		{ TEXT("侦察型"), AMJEnemy_Scout::StaticClass() },
		{ TEXT("强力型"), AMJEnemy_Heavy::StaticClass() },
	};
	for (const FTypeEntry& Entry : Types)
	{
		const AMJEnemyBase* CDO = Entry.Class ? Entry.Class->GetDefaultObject<AMJEnemyBase>() : nullptr;
		if (!TestNotNull(*FString::Printf(TEXT("%s 的 CDO"), Entry.Label), CDO))
		{
			continue;
		}
		const UCharacterMovementComponent* Movement = CDO->GetCharacterMovement();
		if (!TestNotNull(*FString::Printf(TEXT("%s 有 CharacterMovement"), Entry.Label), Movement))
		{
			continue;
		}

		TestEqual(*FString::Printf(TEXT("%s 的默认上限是 500"), Entry.Label), CDO->MaxWalkSpeedCap, 500.f);
		TestTrue(*FString::Printf(TEXT("%s 的默认移速（%.0f）不越过上限（%.0f）"), Entry.Label, Movement->MaxWalkSpeed, CDO->MaxWalkSpeedCap),
			Movement->MaxWalkSpeed <= CDO->MaxWalkSpeedCap + 0.01f);
	}

	// ==== 4) 世界内：统一入口 + 幂等 ====
	const UWorld::InitializationValues Init = UWorld::InitializationValues()
		.AllowAudioPlayback(false).CreateNavigation(false).CreateAISystem(false)
		.ShouldSimulatePhysics(false).SetTransactional(false);
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Init);
	if (!TestNotNull(TEXT("World"), World)) return false;

	AMJEnemy_Scout* Scout = World->SpawnActor<AMJEnemy_Scout>(FVector::ZeroVector, FRotator::ZeroRotator);
	if (!TestNotNull(TEXT("Scout"), Scout))
	{
		World->DestroyWorld(false);
		return false;
	}
	UCharacterMovementComponent* Movement = Scout->GetCharacterMovement();
	if (!TestNotNull(TEXT("Scout movement"), Movement))
	{
		World->DestroyWorld(false);
		return false;
	}

	// 刷出来就该已经被上限收住（构造里的 600 → 500）
	TestEqual(TEXT("刷出来的侦察型移速已被上限收住"), Movement->MaxWalkSpeed, Scout->MaxWalkSpeedCap);
	TestFalse(TEXT("新刷出的侦察型还没突进"), Scout->bCharged);

	// 统一入口：上限之上被夹住
	Scout->ApplyWalkSpeed(1200.f);
	TestEqual(TEXT("1200 被夹到上限"), Movement->MaxWalkSpeed, Scout->MaxWalkSpeedCap);

	// 幂等：同一个目标值反复套用，结果不变
	Scout->ApplyWalkSpeed(450.f);
	TestEqual(TEXT("套用 450 生效"), Movement->MaxWalkSpeed, 450.f);
	Scout->ApplyWalkSpeed(450.f);
	TestEqual(TEXT("同一个目标值反复套用结果不变"), Movement->MaxWalkSpeed, 450.f);

	// 反复按倍率套用也不会越乘越大（这正是"任何一处 *= 都能把移速推飞"的兜底）
	for (int32 Step = 0; Step < 5; ++Step)
	{
		Scout->ApplyWalkSpeed(AMJEnemy_Scout::ComputeChargeSpeed(
			Movement->MaxWalkSpeed, Scout->ChargeSpeedMultiplier, Scout->MaxWalkSpeedCap));
	}
	TestTrue(TEXT("反复套用倍率后稳定在上限，不会越乘越大"),
		Movement->MaxWalkSpeed <= Scout->MaxWalkSpeedCap + 0.01f);

	// ==== 5) 真正触发"发现玩家"两次：突进只做一次（幂等锁存）====
	AStaticMeshActor* Player = World->SpawnActor<AStaticMeshActor>(FVector(1000.f, 0.f, 0.f), FRotator::ZeroRotator);
	if (!TestNotNull(TEXT("Player stand-in"), Player))
	{
		World->DestroyWorld(false);
		return false;
	}

	Scout->ApplyWalkSpeed(300.f);            // 把速度压到上限之下，"突进生效"才有观察价值
	Scout->CurrentEnemy = Player;
	Scout->TickEnemyBehavior(0.1f, /*bJustSpotted*/ true);
	const float AfterFirst = Movement->MaxWalkSpeed;
	TestTrue(TEXT("第一次发现玩家就锁存了 bCharged"), Scout->bCharged);
	TestTrue(TEXT("第一次突进确实提高了移速"), AfterFirst > 300.f);
	TestTrue(TEXT("突进后的速度不超过上限"), AfterFirst <= Scout->MaxWalkSpeedCap + 0.01f);

	Scout->TickEnemyBehavior(0.1f, /*bJustSpotted*/ true);   // 反复触发
	const float AfterSecond = Movement->MaxWalkSpeed;
	TestEqual(TEXT("反复触发不会再次改移速（不是累乘）"), AfterSecond, AfterFirst);

	// ==== 6) 数据资产套用也走统一入口（上限之上的 MoveSpeed 会被夹住）====
	Scout->ApplyWalkSpeed(900.f);
	TestEqual(TEXT("900 一样被夹到上限"), Movement->MaxWalkSpeed, Scout->MaxWalkSpeedCap);

	// ==== 7) 突进有独立上限：常规上限不该把"射完突进"抹平（2026-12-07 二次修）====
	// 背景：突进倍率 1.5 而基础 500，只用一个常规上限 500 时 min(500×1.5,500)=500 → 突进完全看不见，
	// 等于把"射完朝玩家突进"这条设计悄悄废掉。这里锁住"突进上限 > 常规上限"，且仍低于玩家冲刺。
	TestTrue(TEXT("突进上限高于常规移速上限（突进才有余量）"),
		Scout->ChargeSpeedCap > Scout->MaxWalkSpeedCap);
	TestTrue(TEXT("突进上限低于玩家冲刺速度 950（不会冲出玩家）"), Scout->ChargeSpeedCap < 950.f);
	TestEqual(TEXT("突进纯函数：500 乘 1.5 在突进上限 650 下取 650"),
		AMJEnemy_Scout::ComputeChargeSpeed(Scout->MaxWalkSpeedCap, Scout->ChargeSpeedMultiplier, Scout->ChargeSpeedCap),
		Scout->ChargeSpeedCap);
	Scout->ApplyWalkSpeed(Scout->ChargeSpeedCap, Scout->ChargeSpeedCap);
	TestEqual(TEXT("带「本次上限」时突进目标值能落地"), Movement->MaxWalkSpeed, Scout->ChargeSpeedCap);
	Scout->ApplyWalkSpeed(Scout->ChargeSpeedCap);
	TestEqual(TEXT("不带覆盖时同一个值仍被常规上限夹回"),
		Movement->MaxWalkSpeed, Scout->MaxWalkSpeedCap);

	World->DestroyWorld(false);
	return true;
}

#endif
