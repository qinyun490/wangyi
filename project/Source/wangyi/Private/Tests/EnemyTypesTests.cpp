// 系统：测试 / 职责：验证部位受伤倍率与伤害解析——头2.0/躯干1.0/四肢0.7、伤害=基础×倍率、非正伤害为0 / 信号：无 / 方法：RunTest / 依赖：MJEnemyTypes, UEnemyData
// 挂载场景：自动化测试，无场景

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Data/UEnemyData.h"

// 测试名从 Wangyi.AI.ArmorDamageRules 改成 PartDamageRules（2026-12-02）：护甲机制已删除，
// 现在测的是"部位倍率结算"，名字得对得上内容。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMJPartDamageRulesTest, "Wangyi.AI.PartDamageRules",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMJPartDamageRulesTest::RunTest(const FString& Parameters)
{
	// ==== 部位倍率：头 2.0 / 躯干 1.0 / 其他 0.7 ====
	TestEqual(TEXT("Head multiplier is 2.0"), GetHitPartMultiplier(EHitPart::Head), 2.0f, 0.001f);
	TestEqual(TEXT("Torso multiplier is 1.0"), GetHitPartMultiplier(EHitPart::Torso), 1.0f, 0.001f);
	TestEqual(TEXT("Limb multiplier is 0.7"), GetHitPartMultiplier(EHitPart::Limb), 0.7f, 0.001f);

	// ==== 伤害解析：基础伤害 × 部位倍率（没有护甲/穿甲这一层）====
	TestEqual(TEXT("Torso takes base damage"),
		ResolvePartDamage(100.f, EHitPart::Torso), 100.f, 0.001f);
	TestEqual(TEXT("Head takes double damage"),
		ResolvePartDamage(100.f, EHitPart::Head), 200.f, 0.001f);
	TestEqual(TEXT("Limb takes 70% damage"),
		ResolvePartDamage(100.f, EHitPart::Limb), 70.f, 0.001f);

	// ==== 非正伤害一律为 0（保留的保护）====
	TestEqual(TEXT("Zero damage resolves to zero"),
		ResolvePartDamage(0.f, EHitPart::Head), 0.f, 0.001f);
	TestEqual(TEXT("Negative damage resolves to zero"),
		ResolvePartDamage(-50.f, EHitPart::Torso), 0.f, 0.001f);

	// ==== 数据资产：默认倍率 2/1/0.7，可按部位读取 ====
	UEnemyData* Data = NewObject<UEnemyData>();
	TestEqual(TEXT("Data defaults head multiplier to 2.0"),
		Data->GetDamageMultiplierForPart(EHitPart::Head), 2.0f, 0.001f);
	TestEqual(TEXT("Data defaults torso multiplier to 1.0"),
		Data->GetDamageMultiplierForPart(EHitPart::Torso), 1.0f, 0.001f);
	TestEqual(TEXT("Data defaults limb multiplier to 0.7"),
		Data->GetDamageMultiplierForPart(EHitPart::Limb), 0.7f, 0.001f);

	// 策划可在资产里覆写；这里确认写入后能按部位读回
	Data->HeadDamageMultiplier = 2.5f;
	Data->TorsoDamageMultiplier = 0.8f;
	Data->LimbDamageMultiplier = 0.5f;
	TestEqual(TEXT("Data returns the overridden head multiplier"),
		Data->GetDamageMultiplierForPart(EHitPart::Head), 2.5f, 0.001f);
	TestEqual(TEXT("Data returns the overridden torso multiplier"),
		Data->GetDamageMultiplierForPart(EHitPart::Torso), 0.8f, 0.001f);
	TestEqual(TEXT("Data returns the overridden limb multiplier"),
		Data->GetDamageMultiplierForPart(EHitPart::Limb), 0.5f, 0.001f);

	// 感知拆成两个字段：视力与听力互不影响
	Data->SightRadius = 1200.f;
	Data->HearingRadius = 300.f;
	TestNotEqual(TEXT("Sight and hearing are independent"), Data->SightRadius, Data->HearingRadius);

	return true;
}

#endif
