// 系统：测试 / 职责：验证怪物近战（AMJEnemyBase::CanMelee/PerformMelee）的距离与冷却口径——五种怪贴脸时必须有主动攻击手段 / 信号：无 / 方法：RunTest / 依赖：AMJEnemyBase, AMJEnemy_Basic, AMJEnemy_Ranged, AMJEnemy_Scout, AMJEnemy_Heavy, AMJEnemy_Support
// 挂载场景：Automation RunTests Wangyi
//
// 为什么要有这条（2026-12-02）：需求方反馈"怪物不会攻击"。工程里原先唯一能贴脸打的手段
// （ARuinsPatrolGuard::BeginStrike/TickStrike/ResolveStrike）绑死在守卫类上，五种怪一个都用不了；
// 近战补到 AMJEnemyBase 之后，这组断言守住三件事：
//   ① 距离/冷却的边界不能被改坏（否则要么挥空、要么每帧连击）；
//   ② 五种怪真的都拿到了近战（支援型按 L0 2026-12-16 改口径也能近战）；
//   ③ 目标已经死了 / 就是自己 时不许再挥。
//
// 冷却部分走纯函数 IsMeleeReady（CanMelee 内部就是调它）：
// 不起世界、不依赖计时器，跑得快，也不会因为 GM/TakeDamage 的附加条件而误报。

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Characters/MJEnemy_Basic.h"
#include "Characters/MJEnemy_Heavy.h"
#include "Characters/MJEnemy_Ranged.h"
#include "Characters/MJEnemy_Scout.h"
#include "Characters/MJEnemy_Support.h"
#include "Engine/World.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMJMeleeAttackTest, "Wangyi.AI.MeleeAttack",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMJMeleeAttackTest::RunTest(const FString& Parameters)
{
	// ==== ① 纯函数：距离 + 冷却的边界 ====
	// 参数顺序：IsMeleeReady(Distance, Range, NowSeconds, NextTimeSeconds)
	TestTrue(TEXT("距离远小于范围 + 冷却已好 → 可以近战"), AMJEnemyBase::IsMeleeReady(100.f, 200.f, 10.0, 5.0));
	TestTrue(TEXT("距离正好等于范围 → 仍算够得着（<= 而不是 <）"), AMJEnemyBase::IsMeleeReady(200.f, 200.f, 10.0, 5.0));
	TestFalse(TEXT("距离超出范围一点点 → 不许近战"), AMJEnemyBase::IsMeleeReady(200.1f, 200.f, 10.0, 5.0));
	TestFalse(TEXT("MeleeRange = 0 表示这一型不近战（支援型）"), AMJEnemyBase::IsMeleeReady(0.f, 0.f, 10.0, 0.0));
	TestFalse(TEXT("负范围同样不许近战"), AMJEnemyBase::IsMeleeReady(10.f, -5.f, 10.0, 0.0));

	TestFalse(TEXT("冷却没到 → 不许近战"), AMJEnemyBase::IsMeleeReady(100.f, 200.f, 10.0, 10.5));
	TestTrue(TEXT("冷却刚好走完 → 允许近战（>= 而不是 >）"), AMJEnemyBase::IsMeleeReady(100.f, 200.f, 10.5, 10.5));
	TestTrue(TEXT("冷却早就过了 → 允许近战"), AMJEnemyBase::IsMeleeReady(100.f, 200.f, 99.0, 10.5));

	// ==== ② CDO：五种怪的近战配置 ====
	// 用 CDO 读默认值：构造函数里配的就是这些数，任何一类被改成 0 或改错档位都会在这里现形。
	auto MeleeRangeOf = [this](UClass* Class, const TCHAR* Name) -> float
	{
		const AMJEnemyBase* CDO = Class ? Class->GetDefaultObject<AMJEnemyBase>() : nullptr;
		if (!TestNotNull(*FString::Printf(TEXT("%s CDO"), Name), CDO)) return -1.f;
		return CDO->MeleeRange;
	};

	const float BasicRange = MeleeRangeOf(AMJEnemy_Basic::StaticClass(), TEXT("基础型"));
	const float HeavyRange = MeleeRangeOf(AMJEnemy_Heavy::StaticClass(), TEXT("强力型"));
	const float RangedRange = MeleeRangeOf(AMJEnemy_Ranged::StaticClass(), TEXT("远程型"));
	const float ScoutRange = MeleeRangeOf(AMJEnemy_Scout::StaticClass(), TEXT("侦察型"));
	const float SupportRange = MeleeRangeOf(AMJEnemy_Support::StaticClass(), TEXT("支援型"));

	// 2026-12-26 守卫同款风格（方案 B）：五型的近战距离/伤害/前摇/间隔/施法距离都对齐关卡守卫 BP 实测值
	// （Stone=苔石守卫、Caster=幽蓝墓卫、Sentinel=日轮圣卫、Warden=深庭典狱长、King=无冕之王）。
	// 之前"远程型近战范围比基础型短 / 侦察型贴脸"的旧口径已被 L0 取代，这里改为钉死守卫档位。
	TestTrue(TEXT("基础型（Stone）近战范围 = 170"), FMath::IsNearlyEqual(BasicRange, 170.f));
	TestTrue(TEXT("强力型（Warden）近战范围 = 245"), FMath::IsNearlyEqual(HeavyRange, 245.f));
	TestTrue(TEXT("远程型（Sentinel）近战范围 = 270"), FMath::IsNearlyEqual(RangedRange, 270.f));
	TestTrue(TEXT("侦察型（Caster）近战范围 = 150"), FMath::IsNearlyEqual(ScoutRange, 150.f));
	TestTrue(TEXT("支援型（King）近战范围 = 240"), FMath::IsNearlyEqual(SupportRange, 240.f));

	auto StyleOf = [](UClass* Class) -> ERuinsCombatStyle { return Class->GetDefaultObject<AMJEnemyBase>()->CombatStyle; };
	TestTrue(TEXT("基础型 → Stone"), StyleOf(AMJEnemy_Basic::StaticClass()) == ERuinsCombatStyle::Stone);
	TestTrue(TEXT("侦察型 → Caster"), StyleOf(AMJEnemy_Scout::StaticClass()) == ERuinsCombatStyle::Caster);
	TestTrue(TEXT("远程型 → Sentinel"), StyleOf(AMJEnemy_Ranged::StaticClass()) == ERuinsCombatStyle::Sentinel);
	TestTrue(TEXT("强力型 → Warden"), StyleOf(AMJEnemy_Heavy::StaticClass()) == ERuinsCombatStyle::Warden);
	TestTrue(TEXT("支援型 → King"), StyleOf(AMJEnemy_Support::StaticClass()) == ERuinsCombatStyle::King);

	if (const AMJEnemyBase* BasicCDO = AMJEnemy_Basic::StaticClass()->GetDefaultObject<AMJEnemyBase>())
	{
		// 伤害/节奏的默认值：改了会直接影响手感，所以也钉住"必须为正"与守卫档位
		TestTrue(TEXT("近战伤害默认为正"), BasicCDO->MeleeDamage > 0.f);
		TestTrue(TEXT("近战间隔默认为正（否则每帧连击）"), BasicCDO->MeleeInterval > 0.f);
		TestTrue(TEXT("近战前摇非负"), BasicCDO->MeleeWindup >= 0.f);
		TestTrue(TEXT("Stone 近战伤害 = 守卫默认 12"), FMath::IsNearlyEqual(BasicCDO->MeleeDamage, 12.f));
		TestTrue(TEXT("Stone 前摇 = 守卫 BP 0.5"), FMath::IsNearlyEqual(BasicCDO->MeleeWindup, .5f));
		TestTrue(TEXT("Stone 攻击间隔 = 守卫默认 1.5"), FMath::IsNearlyEqual(BasicCDO->MeleeInterval, 1.5f));
	}
	if (const AMJEnemyBase* RangedCDO = AMJEnemy_Ranged::StaticClass()->GetDefaultObject<AMJEnemyBase>())
	{
		TestTrue(TEXT("Sentinel 施法距离 = 守卫 BP 1200"), FMath::IsNearlyEqual(RangedCDO->CastRange, 1200.f));
		TestTrue(TEXT("Sentinel 近战伤害 = 守卫 BP 21"), FMath::IsNearlyEqual(RangedCDO->MeleeDamage, 21.f));
	}
	if (const AMJEnemyBase* SupportCDO = AMJEnemy_Support::StaticClass()->GetDefaultObject<AMJEnemyBase>())
	{
		TestTrue(TEXT("King 施法距离 = 守卫 BP 1200"), FMath::IsNearlyEqual(SupportCDO->CastRange, 1200.f));
		TestTrue(TEXT("King 近战伤害 = 守卫 BP 30"), FMath::IsNearlyEqual(SupportCDO->MeleeDamage, 30.f));
	}

	// ==== ③ 真实实例：CanMelee 的距离判定与目标有效性 ====
	const UWorld::InitializationValues Init = UWorld::InitializationValues()
		.AllowAudioPlayback(false).CreateNavigation(false).CreateAISystem(false)
		.ShouldSimulatePhysics(false).SetTransactional(false);
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Init);
	if (!TestNotNull(TEXT("World"), World)) return false;

	AMJEnemy_Basic* Attacker = World->SpawnActor<AMJEnemy_Basic>(FVector::ZeroVector, FRotator::ZeroRotator);
	AMJEnemy_Basic* Victim = World->SpawnActor<AMJEnemy_Basic>(FVector(100.f, 0.f, 0.f), FRotator::ZeroRotator);
	AMJEnemy_Support* Support = World->SpawnActor<AMJEnemy_Support>(FVector(200.f, 0.f, 0.f), FRotator::ZeroRotator);
	if (!Attacker || !Victim || !Support)
	{
		World->DestroyWorld(false);
		return false;
	}

	// 贴脸（100cm ≤ 200cm）：有近战手段的型必须能打
	TestTrue(TEXT("实例：100cm 处的基础型可以近战"), Attacker->CanMelee(Victim));

	// 走远（400cm > 200cm）：够不着
	Victim->SetActorLocation(FVector(400.f, 0.f, 0.f));
	TestFalse(TEXT("实例：400cm 处够不着"), Attacker->CanMelee(Victim));

	// 目标已死：不许对着尸体挥
	Victim->SetActorLocation(FVector(100.f, 0.f, 0.f));
	Victim->Health = 0.f;
	TestFalse(TEXT("实例：目标已死 → 不许近战"), Attacker->CanMelee(Victim));
	Victim->Health = Victim->MaxHealth;

	// 目标就是自己：不许自残
	TestFalse(TEXT("实例：不许对自己近战"), Attacker->CanMelee(Attacker));
	// 空目标：不许近战
	TestFalse(TEXT("实例：空目标 → 不许近战"), Attacker->CanMelee(nullptr));

	// 支援型 MeleeRange > 0（L0 2026-12-16：其余四型都用近战）：贴脸也能打
	TestTrue(TEXT("实例：支援型贴脸也能近战"), Support->CanMelee(Victim));

	World->DestroyWorld(false);
	return true;
}

#endif
