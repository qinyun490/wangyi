// 系统：测试 / 职责：验证各型怪物的独有行为——强力型变体伤害倍率、支援型延迟吹号、远程型首发开关 / 信号：无 / 方法：RunTest / 依赖：AMJEnemy_Heavy, AMJEnemy_Support, AMJEnemy_Ranged
// 挂载场景：自动化测试，无场景

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Characters/MJEnemyBase.h"
#include "Characters/MJEnemy_Basic.h"
#include "Characters/MJEnemy_Heavy.h"
#include "Characters/MJEnemy_Ranged.h"
#include "Characters/MJEnemy_Scout.h"
#include "Characters/MJEnemy_Support.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMJEnemyRoleBehaviorTest, "Wangyi.AI.RoleBehaviors",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMJEnemyRoleBehaviorTest::RunTest(const FString& Parameters)
{
	const UWorld::InitializationValues Init = UWorld::InitializationValues()
		.AllowAudioPlayback(false).CreateNavigation(false).CreateAISystem(false)
		.ShouldSimulatePhysics(false).SetTransactional(false);
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Init);
	if (!TestNotNull(TEXT("World"), World)) return false;

	// ==== 强力型：近战/远程两种变体给不同的巨量伤害倍率 ====
	AMJEnemy_Heavy* HeavyMelee = World->SpawnActor<AMJEnemy_Heavy>(FVector::ZeroVector, FRotator::ZeroRotator);
	AMJEnemy_Heavy* HeavyRanged = World->SpawnActor<AMJEnemy_Heavy>(FVector(300.f, 0.f, 0.f), FRotator::ZeroRotator);
	if (!TestNotNull(TEXT("HeavyMelee"), HeavyMelee) || !TestNotNull(TEXT("HeavyRanged"), HeavyRanged))
	{
		World->DestroyWorld(false);
		return false;
	}

	HeavyMelee->bMeleeVariant = true;
	HeavyMelee->MeleeDamageMultiplier = 3.0f;
	HeavyRanged->bMeleeVariant = false;
	HeavyRanged->RangedDamageMultiplier = 2.5f;

	TestEqual(TEXT("Melee heavy uses the melee multiplier"), HeavyMelee->GetVariantDamageMultiplier(), 3.0f);
	TestEqual(TEXT("Ranged heavy uses the ranged multiplier"), HeavyRanged->GetVariantDamageMultiplier(), 2.5f);
	TestTrue(TEXT("Heavy multipliers actually amplify damage"), HeavyMelee->GetVariantDamageMultiplier() > 1.f);

	// 不再有护甲分级：耐久只由生命上限决定，各型 MaxHealth 互不相同。
	// （部位倍率是全类型共用的一套规则，由 Wangyi.AI.ArmorDamageRules 覆盖）
	auto GetDefaultMaxHealth = [](UClass* Class)
	{
		const AMJEnemyBase* Defaults = Cast<AMJEnemyBase>(Class->GetDefaultObject());
		return Defaults ? Defaults->MaxHealth : -1.f;
	};
	TestEqual(TEXT("Basic max health is 60"), GetDefaultMaxHealth(AMJEnemy_Basic::StaticClass()), 60.f);
	TestEqual(TEXT("Ranged max health is 55"), GetDefaultMaxHealth(AMJEnemy_Ranged::StaticClass()), 55.f);
	TestEqual(TEXT("Support max health is 50"), GetDefaultMaxHealth(AMJEnemy_Support::StaticClass()), 50.f);
	TestEqual(TEXT("Scout max health is 65"), GetDefaultMaxHealth(AMJEnemy_Scout::StaticClass()), 65.f);
	TestEqual(TEXT("Heavy max health is 400"), GetDefaultMaxHealth(AMJEnemy_Heavy::StaticClass()), 400.f);
	TestTrue(TEXT("Heavy is slower than the basic type"), HeavyMelee->GetCharacterMovement()->MaxWalkSpeed < 300.f);

	// ==== 支援型：延迟吹号，不是立刻响 ====
	AMJEnemy_Support* Support = World->SpawnActor<AMJEnemy_Support>(FVector(600.f, 0.f, 0.f), FRotator::ZeroRotator);
	if (!TestNotNull(TEXT("Support"), Support)) { World->DestroyWorld(false); return false; }

	TestFalse(TEXT("Support has not sounded the horn yet"), Support->HasSoundedHorn());
	TestTrue(TEXT("Horn request is accepted"), Support->RequestHorn());
	TestFalse(TEXT("Horn is delayed, not instant"), Support->HasSoundedHorn());

	// 推进到延迟之后
	Support->Tick(Support->HornDelay + 0.1f);
	TestTrue(TEXT("Horn sounds after the delay"), Support->HasSoundedHorn());

	// ==== 远程型：首发即射开关默认开启 ====
	AMJEnemy_Ranged* Ranged = World->SpawnActor<AMJEnemy_Ranged>(FVector(900.f, 0.f, 0.f), FRotator::ZeroRotator);
	if (!TestNotNull(TEXT("Ranged"), Ranged)) { World->DestroyWorld(false); return false; }
	TestTrue(TEXT("Ranged fires its first shot immediately by default"), Ranged->bFireFirstShotImmediately);
	TestTrue(TEXT("Ranged sees farther than the basic type"), Ranged->SightRadius > 1000.f);
	TestTrue(TEXT("Ranged hears worse than the basic type"), Ranged->HearingRadius < 600.f);

	World->DestroyWorld(false);
	return true;
}

#endif
