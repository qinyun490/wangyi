// 系统：测试 / 职责：验证各型的交战距离——近战必须贴脸、远程要拉开；行为树的移动任务读这个值，写死会让近战挥空 / 信号：无 / 方法：RunTest / 依赖：AMJEnemy_Basic, AMJEnemy_Ranged, AMJEnemy_Scout, AMJEnemy_Heavy
// 挂载场景：自动化测试，无场景

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Characters/MJEnemy_Basic.h"
#include "Characters/MJEnemy_Heavy.h"
#include "Characters/MJEnemy_Ranged.h"
#include "Characters/MJEnemy_Scout.h"
#include "Characters/MJEnemy_Support.h"
#include "Engine/World.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMJEnemyEngagementRangeTest, "Wangyi.AI.EngagementRange",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMJEnemyEngagementRangeTest::RunTest(const FString& Parameters)
{
	const UWorld::InitializationValues Init = UWorld::InitializationValues()
		.AllowAudioPlayback(false).CreateNavigation(false).CreateAISystem(false)
		.ShouldSimulatePhysics(false).SetTransactional(false);
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Init);
	if (!TestNotNull(TEXT("World"), World)) return false;

	AMJEnemy_Basic* Basic = World->SpawnActor<AMJEnemy_Basic>();
	AMJEnemy_Ranged* Ranged = World->SpawnActor<AMJEnemy_Ranged>();
	AMJEnemy_Scout* Scout = World->SpawnActor<AMJEnemy_Scout>();
	AMJEnemy_Heavy* HeavyMelee = World->SpawnActor<AMJEnemy_Heavy>();
	AMJEnemy_Heavy* HeavyRanged = World->SpawnActor<AMJEnemy_Heavy>(FVector(500.f, 0.f, 0.f), FRotator::ZeroRotator);
	if (!Basic || !Ranged || !Scout || !HeavyMelee || !HeavyRanged)
	{
		World->DestroyWorld(false);
		return false;
	}
	HeavyMelee->bMeleeVariant = true;
	HeavyRanged->bMeleeVariant = false;
	// 变体影响攻击距离，用构造函数逻辑重新套一次
	HeavyRanged->AttackRange = 1500.f;

	// 近战型：必须停在剑够得着的距离。原来行为树写死 500，而剑只有 250，
	// 结果就是"走到跟前对着空气挥砍"。这条断言就是防它再被写死。
	TestTrue(TEXT("Basic (sword) closes to melee distance"), Basic->GetPreferredAttackRange() <= 300.f);
	TestTrue(TEXT("Heavy melee (greatsword) closes to melee distance"), HeavyMelee->GetPreferredAttackRange() <= 300.f);

	// 远程型（Sentinel 档）：CastRange 1200 → 停步 1020，必须拉开，别贴上来
	TestTrue(TEXT("Ranged (Sentinel guard style) keeps its distance"), Ranged->GetPreferredAttackRange() >= 1000.f);
	// 2026-12-26 守卫同款风格（方案 B）：侦察型 = Caster（施法距离 1000 → 停步 850），
	// 不再贴脸；旧 L0 2026-12-16 的"侦察型改近战"已被新 L0 取代。
	TestTrue(TEXT("Scout (Caster guard style) casts from range"), Scout->GetPreferredAttackRange() >= 600.f);
	TestTrue(TEXT("Heavy ranged (heavy crossbow) keeps far distance"), HeavyRanged->GetPreferredAttackRange() >= 1000.f);

	// 不变量：近战的攻击距离必须明显小于远程，否则两者会挤在同一个距离带上打
	TestTrue(TEXT("Melee engagement range is clearly shorter than ranged"),
		Basic->GetPreferredAttackRange() < Ranged->GetPreferredAttackRange());

	World->DestroyWorld(false);
	return true;
}

#endif
