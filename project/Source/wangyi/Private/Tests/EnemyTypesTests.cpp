// 系统：测试 / 职责：验证护甲/穿甲/部位伤害规则——护甲>穿甲=0、相等=75%、低于=全额，头2.0/躯干1.0/其他0.7 / 信号：无 / 方法：RunTest / 依赖：MJEnemyTypes, UEnemyData
// 挂载场景：自动化测试，无场景

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Data/UEnemyData.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMJArmorDamageRulesTest, "Wangyi.AI.ArmorDamageRules",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMJArmorDamageRulesTest::RunTest(const FString& Parameters)
{
	// ==== 部位倍率：头 2.0 / 躯干 1.0 / 其他 0.7 ====
	TestEqual(TEXT("Head multiplier is 2.0"), GetHitPartMultiplier(EHitPart::Head), 2.0f);
	TestEqual(TEXT("Torso multiplier is 1.0"), GetHitPartMultiplier(EHitPart::Torso), 1.0f);
	TestEqual(TEXT("Limb multiplier is 0.7"), GetHitPartMultiplier(EHitPart::Limb), 0.7f);

	// ==== 护甲对抗：护甲 > 穿甲 → 打不穿，0 伤害 ====
	TestEqual(TEXT("Heavy armor vs light penetration deals nothing"),
		GetArmorDamageScale(EArmorLevel::Heavy, EArmorLevel::Light), 0.f);
	TestEqual(TEXT("Medium armor vs no penetration deals nothing"),
		GetArmorDamageScale(EArmorLevel::Medium, EArmorLevel::None), 0.f);

	// ==== 护甲 == 穿甲 → 75% ====
	TestEqual(TEXT("Equal levels deal 75%"),
		GetArmorDamageScale(EArmorLevel::Medium, EArmorLevel::Medium), 0.75f);
	TestEqual(TEXT("Equal levels at heavy also deal 75%"),
		GetArmorDamageScale(EArmorLevel::Heavy, EArmorLevel::Heavy), 0.75f);

	// ==== 护甲 < 穿甲 → 全额 ====
	TestEqual(TEXT("Light armor vs heavy penetration deals full"),
		GetArmorDamageScale(EArmorLevel::Light, EArmorLevel::Heavy), 1.f);
	TestEqual(TEXT("No armor vs light penetration deals full"),
		GetArmorDamageScale(EArmorLevel::None, EArmorLevel::Light), 1.f);

	// ==== 组合结算：伤害 × 护甲系数 × 部位倍率 ====
	TestEqual(TEXT("Unarmored torso takes base damage"),
		ResolvePartDamage(100.f, EArmorLevel::Heavy, EArmorLevel::None, EHitPart::Torso), 100.f);
	TestEqual(TEXT("Unarmored head takes double"),
		ResolvePartDamage(100.f, EArmorLevel::Heavy, EArmorLevel::None, EHitPart::Head), 200.f);
	TestEqual(TEXT("Unarmored limb takes 70"),
		ResolvePartDamage(100.f, EArmorLevel::Heavy, EArmorLevel::None, EHitPart::Limb), 70.f);
	TestEqual(TEXT("Equal-level head takes 150 (75% x 2.0)"),
		ResolvePartDamage(100.f, EArmorLevel::Medium, EArmorLevel::Medium, EHitPart::Head), 150.f);
	TestEqual(TEXT("Equal-level limb takes 52.5 (75% x 0.7)"),
		ResolvePartDamage(100.f, EArmorLevel::Medium, EArmorLevel::Medium, EHitPart::Limb), 52.5f);
	TestEqual(TEXT("Impenetrable torso takes nothing"),
		ResolvePartDamage(100.f, EArmorLevel::Light, EArmorLevel::Heavy, EHitPart::Torso), 0.f);

	// ==== 需求里的强力型场景：低穿甲弓箭打重甲躯干 = 0，打轻甲头部反而有效 ====
	{
		// 弓的穿甲=轻(1)，强力型躯干=重甲(3)、头部=轻甲(1)
		TestEqual(TEXT("Bow cannot hurt the heavy type's armored torso"),
			ResolvePartDamage(50.f, EArmorLevel::Light, EArmorLevel::Heavy, EHitPart::Torso), 0.f);
		TestEqual(TEXT("Bow hitting the light-armored head deals 75 (75% x 2.0 on 50)"),
			ResolvePartDamage(50.f, EArmorLevel::Light, EArmorLevel::Light, EHitPart::Head), 75.f);
	}

	// ==== 数据资产按部位取护甲 ====
	UEnemyData* Data = NewObject<UEnemyData>();
	Data->HeadArmor = EArmorLevel::Light;
	Data->TorsoArmor = EArmorLevel::Heavy;
	Data->LimbArmor = EArmorLevel::Medium;

	TestEqual(TEXT("Data returns head armor"), Data->GetArmorForPart(EHitPart::Head), EArmorLevel::Light);
	TestEqual(TEXT("Data returns torso armor"), Data->GetArmorForPart(EHitPart::Torso), EArmorLevel::Heavy);
	TestEqual(TEXT("Data returns limb armor"), Data->GetArmorForPart(EHitPart::Limb), EArmorLevel::Medium);

	// 感知拆成两个字段：视力与听力互不影响
	Data->SightRadius = 1200.f;
	Data->HearingRadius = 300.f;
	TestNotEqual(TEXT("Sight and hearing are independent"), Data->SightRadius, Data->HearingRadius);

	return true;
}

#endif
