// 系统：测试 / 职责：验证武器的弹药契约——近战不需要弹药、枪械需要；行为树据此跳过弹药检查，否则近战型怪永远打不出攻击 / 信号：无 / 方法：RunTest / 依赖：AWeapon_Melee, AWeapon_Shooting, AWeapon_Base
// 挂载场景：自动化测试，无场景

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Engine/World.h"
#include "Weapons/Weapon_Melee.h"
#include "Weapons/Weapon_Shooting.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMJWeaponAmmoContractTest, "Wangyi.Weapons.AmmoContract",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMJWeaponAmmoContractTest::RunTest(const FString& Parameters)
{
	const UWorld::InitializationValues Init = UWorld::InitializationValues()
		.AllowAudioPlayback(false).CreateNavigation(false).CreateAISystem(false)
		.ShouldSimulatePhysics(false).SetTransactional(false);
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Init);
	if (!TestNotNull(TEXT("World"), World)) return false;

	AWeapon_Melee* Melee = World->SpawnActor<AWeapon_Melee>();
	AWeapon_Shooting* Shooting = World->SpawnActor<AWeapon_Shooting>();
	if (!TestNotNull(TEXT("Melee"), Melee) || !TestNotNull(TEXT("Shooting"), Shooting))
	{
		World->DestroyWorld(false);
		return false;
	}

	// 近战：没有弹药概念，GetCurrentAmmo() 是基类默认值 0
	TestFalse(TEXT("Melee does not use ammo"), Melee->UsesAmmo());
	TestEqual(TEXT("Melee reports zero ammo (base default)"), Melee->GetCurrentAmmo(), 0);

	// 枪械：需要弹药
	TestTrue(TEXT("Shooting uses ammo"), Shooting->UsesAmmo());

	// 这条是本测试真正要锁住的不变量：
	// 行为树的开火任务必须先问 UsesAmmo() 再决定要不要做弹药检查。
	// 如果近战被判定成"没子弹"，它会被卡在换弹分支里永远打不出攻击。
	TestTrue(TEXT("Melee must not be gated by the ammo check in BTTaskNode_Fire"),
		!Melee->UsesAmmo() || Melee->GetCurrentAmmo() > 0);

	// 伤害倍率默认 1.0（强力型/支援型靠覆写它来放大/清零伤害）
	TestEqual(TEXT("Default damage multiplier is 1.0"), Melee->DamageMultiplier, 1.0f);
	TestEqual(TEXT("Shooting default damage multiplier is 1.0"), Shooting->DamageMultiplier, 1.0f);

	World->DestroyWorld(false);
	return true;
}

#endif
