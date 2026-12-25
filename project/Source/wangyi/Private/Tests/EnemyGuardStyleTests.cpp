// 系统：测试 / 职责：验证巡逻队五型怪的守卫同款攻击（风格映射/守卫 BP 数值/动画、ImpactTimes 与特殊技公式、前摇-命中-冷却-法术弹-激光的真实流程） / 信号：无 / 方法：RunTest / 依赖：AMJEnemy_Basic/Scout/Ranged/Heavy/Support, ARuinsPatrolGuard(ERuinsCombatStyle), ARuinsSpellBolt, ARuinsBossBeam, ASurvivalGameMode
// 挂载场景：自动化测试（裸世界，不依赖编辑器 PIE）；L0 2026-12-26「巡逻队怪物攻击方式与已有的怪物一致」方案 B

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AI/RuinsPatrolGuard.h"
#include "Characters/CombatCharacter.h"
#include "Characters/MJEnemyBase.h"
#include "Characters/MJEnemy_Basic.h"
#include "Characters/MJEnemy_Heavy.h"
#include "Characters/MJEnemy_Ranged.h"
#include "Characters/MJEnemy_Scout.h"
#include "Characters/MJEnemy_Support.h"
#include "Components/PointLightComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/SurvivalGameMode.h"
#include "Gameplay/RuinsBossBeam.h"
#include "Gameplay/RuinsRitual.h"
#include "Weapons/Weapon_Crossbow.h"

namespace
{
	UWorld* MakeGuardStyleFlowWorld()
	{
		const UWorld::InitializationValues Init = UWorld::InitializationValues()
			.AllowAudioPlayback(false).CreateNavigation(false).CreateAISystem(false)
			.ShouldSimulatePhysics(false).SetTransactional(false);
		UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Init);
		if (World)
		{
			World->SetGameInstance(NewObject<UGameInstance>());
			FURL URL;
			URL.AddOption(TEXT("game=/Script/wangyi.SurvivalGameMode"));
			World->SetGameMode(URL);
			World->SetGameInstance(nullptr);
		}
		return World;
	}

	bool Nearly(float A, float B)
	{
		return FMath::IsNearlyEqual(A, B, 0.001f);
	}

	template <typename T>
	int32 CountActors(UWorld* World)
	{
		int32 Count = 0;
		for (TActorIterator<T> It(World); It; ++It)
		{
			++Count;
		}
		return Count;
	}
}

// ===== ① 风格映射 + 守卫 BP 实测数值/动画 =====
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMJGuardStyleMappingTest, "Wangyi.AI.GuardStyleMapping",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMJGuardStyleMappingTest::RunTest(const FString& Parameters)
{
	struct FCase
	{
		UClass* Class; const TCHAR* Label; ERuinsCombatStyle Style;
		float Damage, Range, Windup, CastRange; bool bSpecial;
	};
	const FCase Cases[] =
	{
		// 数值来源：守卫 BP 覆盖值 + 守卫 C++ 默认值（见 MJEnemyBase_StrikeRules.cpp 顶部注释）
		{ AMJEnemy_Basic::StaticClass(),   TEXT("Basic(Stone)"),    ERuinsCombatStyle::Stone,    12.f, 170.f, .5f,        1000.f, false },
		{ AMJEnemy_Scout::StaticClass(),   TEXT("Scout(Caster)"),   ERuinsCombatStyle::Caster,   12.f, 150.f, 22.f / 30.f, 1000.f, false },
		{ AMJEnemy_Ranged::StaticClass(),  TEXT("Ranged(Sentinel)"),ERuinsCombatStyle::Sentinel, 21.f, 270.f, 22.f / 30.f, 1200.f, true },
		{ AMJEnemy_Heavy::StaticClass(),   TEXT("Heavy(Warden)"),   ERuinsCombatStyle::Warden,   27.f, 245.f, 34.f / 30.f, 1000.f, true },
		{ AMJEnemy_Support::StaticClass(), TEXT("Support(King)"),   ERuinsCombatStyle::King,     30.f, 240.f, 16.f / 30.f, 1200.f, true },
	};
	for (const FCase& C : Cases)
	{
		const AMJEnemyBase* CDO = C.Class->GetDefaultObject<AMJEnemyBase>();
		if (!TestNotNull(*FString::Printf(TEXT("%s CDO"), C.Label), CDO)) continue;
		TestTrue(*FString::Printf(TEXT("%s 风格 = %d"), C.Label, int32(C.Style)), CDO->CombatStyle == C.Style);
		TestTrue(*FString::Printf(TEXT("%s 近战伤害 = %.1f"), C.Label, C.Damage), Nearly(CDO->MeleeDamage, C.Damage));
		TestTrue(*FString::Printf(TEXT("%s 近战距离 = %.1f"), C.Label, C.Range), Nearly(CDO->MeleeRange, C.Range));
		TestTrue(*FString::Printf(TEXT("%s 前摇 = %.4f"), C.Label, C.Windup), Nearly(CDO->MeleeWindup, C.Windup));
		TestTrue(*FString::Printf(TEXT("%s 攻击间隔 = 1.5"), C.Label), Nearly(CDO->MeleeInterval, 1.5f));
		TestTrue(*FString::Printf(TEXT("%s 施法距离 = %.1f"), C.Label, C.CastRange), Nearly(CDO->CastRange, C.CastRange));
		TestTrue(*FString::Printf(TEXT("%s 远程保持距离 = 420"), C.Label), Nearly(CDO->KeepDistance, 420.f));
		TestTrue(*FString::Printf(TEXT("%s 光束半径/时长 = 13/0.32"), C.Label),
			Nearly(CDO->LaserRadius, 13.f) && Nearly(CDO->LaserDuration, .32f));
		TestNotNull(*FString::Printf(TEXT("%s 普通攻击动画已加载"), C.Label), CDO->AttackAnimation.Get());
		if (C.bSpecial)
		{
			TestNotNull(*FString::Printf(TEXT("%s 特殊技动画已加载"), C.Label), CDO->SpecialAnimation.Get());
		}
		else
		{
			TestNull(*FString::Printf(TEXT("%s 与守卫一致：无特殊技动画"), C.Label), CDO->SpecialAnimation.Get());
		}
	}
	// 动画资产按守卫 BP 同名规则：AttackA=普通攻击，AttackB=特殊技
	auto AnimName = [](UClass* Class, bool bSpecial) -> FString
	{
		const AMJEnemyBase* CDO = Class->GetDefaultObject<AMJEnemyBase>();
		const UAnimSequence* Anim = CDO ? (bSpecial ? CDO->SpecialAnimation.Get() : CDO->AttackAnimation.Get()) : nullptr;
		return Anim ? Anim->GetName() : FString();
	};
	TestTrue(TEXT("Stone 普通动画 = StonePunch"), AnimName(AMJEnemy_Basic::StaticClass(), false).Contains(TEXT("StonePunch")));
	TestTrue(TEXT("Caster 普通动画 = AzureBolt"), AnimName(AMJEnemy_Scout::StaticClass(), false).Contains(TEXT("AzureBolt")));
	TestTrue(TEXT("Sentinel 普通/特殊 = SunLance/SolarSweep"),
		AnimName(AMJEnemy_Ranged::StaticClass(), false).Contains(TEXT("SunLance"))
		&& AnimName(AMJEnemy_Ranged::StaticClass(), true).Contains(TEXT("SolarSweep")));
	TestTrue(TEXT("Warden 普通/特殊 = HammerFist/QuakeStomp"),
		AnimName(AMJEnemy_Heavy::StaticClass(), false).Contains(TEXT("HammerFist"))
		&& AnimName(AMJEnemy_Heavy::StaticClass(), true).Contains(TEXT("QuakeStomp")));
	TestTrue(TEXT("King 普通/特殊 = RoyalCleave/VaultSalvo"),
		AnimName(AMJEnemy_Support::StaticClass(), false).Contains(TEXT("RoyalCleave"))
		&& AnimName(AMJEnemy_Support::StaticClass(), true).Contains(TEXT("VaultSalvo")));

	// 角色→风格映射纯函数
	TestTrue(TEXT("Basic → Stone"), AMJEnemyBase::CombatStyleForRole(EEnemyRole::Basic) == ERuinsCombatStyle::Stone);
	TestTrue(TEXT("Scout → Caster"), AMJEnemyBase::CombatStyleForRole(EEnemyRole::Scout) == ERuinsCombatStyle::Caster);
	TestTrue(TEXT("Ranged → Sentinel"), AMJEnemyBase::CombatStyleForRole(EEnemyRole::Ranged) == ERuinsCombatStyle::Sentinel);
	TestTrue(TEXT("HeavyMelee → Warden"), AMJEnemyBase::CombatStyleForRole(EEnemyRole::HeavyMelee) == ERuinsCombatStyle::Warden);
	TestTrue(TEXT("HeavyRanged → Warden"), AMJEnemyBase::CombatStyleForRole(EEnemyRole::HeavyRanged) == ERuinsCombatStyle::Warden);
	TestTrue(TEXT("Support → King"), AMJEnemyBase::CombatStyleForRole(EEnemyRole::Support) == ERuinsCombatStyle::King);
	return true;
}

// ===== ② 守卫公式纯函数（逐行对齐 RuinsPatrolGuard.cpp BeginStrike/GetStrikeRange）=====
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMJGuardStrikeFormulaTest, "Wangyi.AI.GuardStrikeFormulas",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMJGuardStrikeFormulaTest::RunTest(const FString& Parameters)
{
	using S = ERuinsCombatStyle;
	// Hybrid = Sentinel / King
	TestFalse(TEXT("Stone 非 Hybrid"), AMJEnemyBase::IsHybridStyle(S::Stone));
	TestFalse(TEXT("Caster 非 Hybrid"), AMJEnemyBase::IsHybridStyle(S::Caster));
	TestTrue(TEXT("Sentinel 是 Hybrid"), AMJEnemyBase::IsHybridStyle(S::Sentinel));
	TestFalse(TEXT("Warden 非 Hybrid"), AMJEnemyBase::IsHybridStyle(S::Warden));
	TestTrue(TEXT("King 是 Hybrid"), AMJEnemyBase::IsHybridStyle(S::King));

	// bSpecial = SpecialAnimation && ((Hybrid && Dist > MeleeRange) || AttackNumber % 3 == 0)
	TestFalse(TEXT("Stone 无特殊动画 → 永不特殊"), AMJEnemyBase::ShouldUseSpecial(S::Stone, false, 999.f, 170.f, 3));
	TestFalse(TEXT("Caster 无特殊动画 → 永不特殊"), AMJEnemyBase::ShouldUseSpecial(S::Caster, false, 999.f, 150.f, 3));
	TestTrue(TEXT("Sentinel 远距（>270）→ 特殊"), AMJEnemyBase::ShouldUseSpecial(S::Sentinel, true, 271.f, 270.f, 1));
	TestFalse(TEXT("Sentinel 近距第1击 → 普通"), AMJEnemyBase::ShouldUseSpecial(S::Sentinel, true, 270.f, 270.f, 1));
	TestTrue(TEXT("Sentinel 近距第3击 → 特殊"), AMJEnemyBase::ShouldUseSpecial(S::Sentinel, true, 100.f, 270.f, 3));
	TestTrue(TEXT("King 远距（>240）→ 特殊"), AMJEnemyBase::ShouldUseSpecial(S::King, true, 500.f, 240.f, 1));
	TestTrue(TEXT("King 近距第3击 → 特殊"), AMJEnemyBase::ShouldUseSpecial(S::King, true, 100.f, 240.f, 3));
	TestFalse(TEXT("Warden 非 Hybrid：远距也普通"), AMJEnemyBase::ShouldUseSpecial(S::Warden, true, 1000.f, 245.f, 2));
	TestTrue(TEXT("Warden 第3击 → 特殊"), AMJEnemyBase::ShouldUseSpecial(S::Warden, true, 100.f, 245.f, 3));
	TestFalse(TEXT("无特殊动画：第3击也普通"), AMJEnemyBase::ShouldUseSpecial(S::Warden, false, 100.f, 245.f, 3));

	// bCasting = Caster || (Hybrid && bSpecial)
	TestTrue(TEXT("Caster 恒施法"), AMJEnemyBase::ShouldCastStrike(S::Caster, false));
	TestTrue(TEXT("Caster 特殊也施法"), AMJEnemyBase::ShouldCastStrike(S::Caster, true));
	TestTrue(TEXT("Sentinel 特殊 → 施法"), AMJEnemyBase::ShouldCastStrike(S::Sentinel, true));
	TestFalse(TEXT("Sentinel 普通 → 近战"), AMJEnemyBase::ShouldCastStrike(S::Sentinel, false));
	TestTrue(TEXT("King 特殊 → 施法"), AMJEnemyBase::ShouldCastStrike(S::King, true));
	TestFalse(TEXT("King 普通 → 近战"), AMJEnemyBase::ShouldCastStrike(S::King, false));
	TestFalse(TEXT("Warden 特殊仍不施法"), AMJEnemyBase::ShouldCastStrike(S::Warden, true));
	TestFalse(TEXT("Stone 不施法"), AMJEnemyBase::ShouldCastStrike(S::Stone, true));

	// GetStrikeRange = Caster || (Hybrid && SpecialAnimation) ? CastRange : MeleeRange
	TestTrue(TEXT("Caster 射程 = CastRange"), Nearly(AMJEnemyBase::GetStrikeRangeFor(S::Caster, false, 1000.f, 150.f), 1000.f));
	TestTrue(TEXT("Sentinel 有特殊动画 → 射程 = CastRange"), Nearly(AMJEnemyBase::GetStrikeRangeFor(S::Sentinel, true, 1200.f, 270.f), 1200.f));
	TestTrue(TEXT("Sentinel 无特殊动画 → 射程 = MeleeRange"), Nearly(AMJEnemyBase::GetStrikeRangeFor(S::Sentinel, false, 1200.f, 270.f), 270.f));
	TestTrue(TEXT("King 有特殊动画 → 射程 = CastRange"), Nearly(AMJEnemyBase::GetStrikeRangeFor(S::King, true, 1200.f, 240.f), 1200.f));
	TestTrue(TEXT("Warden 射程 = MeleeRange"), Nearly(AMJEnemyBase::GetStrikeRangeFor(S::Warden, true, 1000.f, 245.f), 245.f));
	TestTrue(TEXT("Stone 射程 = MeleeRange"), Nearly(AMJEnemyBase::GetStrikeRangeFor(S::Stone, false, 1000.f, 170.f), 170.f));
	TestTrue(TEXT("ImpactRange: Caster 施法 = CastRange"), Nearly(AMJEnemyBase::PickStrikeImpactRange(S::Caster, false, 1000.f, 150.f), 1000.f));
	TestTrue(TEXT("ImpactRange: Sentinel 普通 = MeleeRange"), Nearly(AMJEnemyBase::PickStrikeImpactRange(S::Sentinel, false, 1200.f, 270.f), 270.f));
	TestTrue(TEXT("ImpactRange: Sentinel 特殊 = CastRange"), Nearly(AMJEnemyBase::PickStrikeImpactRange(S::Sentinel, true, 1200.f, 270.f), 1200.f));

	// ImpactTimes：默认 {min(RecoveryEnd, max(.1, AttackWindup))}
	{
		TArray<float> T = AMJEnemyBase::BuildStrikeImpactTimes(S::Stone, false, false, .5f, .5f);
		TestEqual(TEXT("默认单段命中数 = 1"), T.Num(), 1);
		TestTrue(TEXT("默认命中时刻 = min(RecoveryEnd, Windup)"), T.Num() == 1 && Nearly(T[0], .5f));
		T = AMJEnemyBase::BuildStrikeImpactTimes(S::Stone, false, false, .2f, .5f);
		TestTrue(TEXT("RecoveryEnd < Windup 时取 RecoveryEnd"), T.Num() == 1 && Nearly(T[0], .2f));
		T = AMJEnemyBase::BuildStrikeImpactTimes(S::Stone, false, false, 2.f, .01f);
		TestTrue(TEXT("Windup 下限 0.1"), T.Num() == 1 && Nearly(T[0], .1f));
	}
	// King 普通：RecoveryEnd*16/72, 29/72, 47/72（需 Anim）
	{
		const float R = 2.f;
		TArray<float> T = AMJEnemyBase::BuildStrikeImpactTimes(S::King, false, true, R, .5333f);
		TestEqual(TEXT("King 普通 3 段"), T.Num(), 3);
		if (T.Num() == 3)
		{
			TestTrue(TEXT("King 普通 16/72"), Nearly(T[0], R * 16.f / 72.f));
			TestTrue(TEXT("King 普通 29/72"), Nearly(T[1], R * 29.f / 72.f));
			TestTrue(TEXT("King 普通 47/72"), Nearly(T[2], R * 47.f / 72.f));
		}
		TestEqual(TEXT("King 普通无 Anim 退回单段"), AMJEnemyBase::BuildStrikeImpactTimes(S::King, false, false, R, .5333f).Num(), 1);
	}
	// King 特殊：41/106, 57/106, 77/106（需 Anim）
	{
		const float R = 2.f;
		TArray<float> T = AMJEnemyBase::BuildStrikeImpactTimes(S::King, true, true, R, .5333f);
		TestEqual(TEXT("King 特殊 3 段"), T.Num(), 3);
		if (T.Num() == 3)
		{
			TestTrue(TEXT("King 特殊 41/106"), Nearly(T[0], R * 41.f / 106.f));
			TestTrue(TEXT("King 特殊 57/106"), Nearly(T[1], R * 57.f / 106.f));
			TestTrue(TEXT("King 特殊 77/106"), Nearly(T[2], R * 77.f / 106.f));
		}
	}
	// Warden 特殊：{min(RecoveryEnd, 44/30)}（不要求 Anim 标记）
	{
		TArray<float> T = AMJEnemyBase::BuildStrikeImpactTimes(S::Warden, true, true, 2.f, 34.f / 30.f);
		TestEqual(TEXT("Warden 特殊单段"), T.Num(), 1);
		TestTrue(TEXT("Warden 特殊 44/30"), T.Num() == 1 && Nearly(T[0], 44.f / 30.f));
		T = AMJEnemyBase::BuildStrikeImpactTimes(S::Warden, true, false, 1.f, 34.f / 30.f);
		TestTrue(TEXT("Warden 特殊被 RecoveryEnd 截断"), T.Num() == 1 && Nearly(T[0], 1.f));
		// Warden 普通：默认单段
		T = AMJEnemyBase::BuildStrikeImpactTimes(S::Warden, false, true, 2.f, 34.f / 30.f);
		TestTrue(TEXT("Warden 普通单段 = Windup"), T.Num() == 1 && Nearly(T[0], 34.f / 30.f));
	}
	// Sentinel 特殊：{RecoveryEnd*48/83}（需 Anim）
	{
		TArray<float> T = AMJEnemyBase::BuildStrikeImpactTimes(S::Sentinel, true, true, 2.f, 22.f / 30.f);
		TestTrue(TEXT("Sentinel 特殊 48/83"), T.Num() == 1 && Nearly(T[0], 2.f * 48.f / 83.f));
		T = AMJEnemyBase::BuildStrikeImpactTimes(S::Sentinel, true, false, 2.f, 22.f / 30.f);
		TestTrue(TEXT("Sentinel 特殊无 Anim 退回默认"), T.Num() == 1 && Nearly(T[0], 22.f / 30.f));
	}
	// 蓄力灯配色：Caster 蓝、King 紫、其余橙
	{
		const FLinearColor Caster = AMJEnemyBase::GetCastLightColor(S::Caster);
		const FLinearColor King = AMJEnemyBase::GetCastLightColor(S::King);
		const FLinearColor Other = AMJEnemyBase::GetCastLightColor(S::Sentinel);
		TestTrue(TEXT("Caster 蓄力灯 (.05,.65,1)"), Nearly(Caster.R, .05f) && Nearly(Caster.G, .65f) && Nearly(Caster.B, 1.f));
		TestTrue(TEXT("King 蓄力灯 (.65,.12,1)"), Nearly(King.R, .65f) && Nearly(King.G, .12f) && Nearly(King.B, 1.f));
		TestTrue(TEXT("Sentinel 蓄力灯 (1,.6,.05)"), Nearly(Other.R, 1.f) && Nearly(Other.G, .6f) && Nearly(Other.B, .05f));
	}
	return true;
}

// ===== ③ 真实流程：前摇 → 命中 → 冷却；Caster 法术弹；Sentinel 激光 =====
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMJGuardStrikeFlowTest, "Wangyi.AI.GuardStrikeFlow",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMJGuardStrikeFlowTest::RunTest(const FString& Parameters)
{
	UWorld* World = MakeGuardStyleFlowWorld();
	if (!TestNotNull(TEXT("World"), World)) return false;
	ASurvivalGameMode* Mode = World->GetAuthGameMode<ASurvivalGameMode>();
	if (!TestNotNull(TEXT("SurvivalGameMode"), Mode)) { World->DestroyWorld(false); return false; }
	ACombatCharacter* Player = World->SpawnActor<ACombatCharacter>(FVector(130.f, 0.f, 100.f), FRotator::ZeroRotator);
	if (!TestNotNull(TEXT("Player"), Player)) { World->DestroyWorld(false); return false; }
	if (!TestTrue(TEXT("Run started"), Mode->StartRun(Player))) { World->DestroyWorld(false); return false; }

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	// ---- Stone（基础型）：近战单段，前摇内不扣血、命中扣 MeleeDamage，结束后进入冷却 ----
	AMJEnemy_Basic* Stone = World->SpawnActor<AMJEnemy_Basic>(FVector(0.f, 0.f, 100.f), FRotator::ZeroRotator, Params);
	if (!TestNotNull(TEXT("Stone enemy"), Stone)) { World->DestroyWorld(false); return false; }
	TestTrue(TEXT("Stone 在 170cm 内可开始攻击"), Stone->TryBeginStrike(Player));
	TestTrue(TEXT("Stone 普通攻击不施法"), !Stone->IsStrikeCasting());
	TestFalse(TEXT("Stone 第1击非特殊"), Stone->IsStrikeSpecial());
	TestEqual(TEXT("Stone ImpactRange = MeleeRange"), Stone->GetStrikeImpactRange(), 170.f);
	const TArray<float>& StoneTimes = Stone->GetStrikeImpactTimes();
	TestEqual(TEXT("Stone 单段命中"), StoneTimes.Num(), 1);
	const float StoneRecovery = Stone->GetStrikeRecoveryEnd();
	const float StoneImpact = StoneTimes.Num() > 0 ? StoneTimes[0] : 0.f;
	TestTrue(TEXT("Stone 命中时刻 <= 恢复结束"), StoneImpact <= StoneRecovery + .001f);
	const float HealthBeforeStone = Player->Health;
	TestFalse(TEXT("前摇未到不结束"), Stone->TickStrike(Player, FMath::Max(0.f, StoneImpact - .05f)));
	TestEqual(TEXT("前摇内不扣血"), Player->Health, HealthBeforeStone);
	Stone->TickStrike(Player, .1f);
	TestEqual(TEXT("Stone 命中扣 12（守卫 MeleeDamage）"), Player->Health, HealthBeforeStone - 12.f);
	TestTrue(TEXT("Stone 攻击到 RecoveryEnd 后结束"), Stone->TickStrike(Player, StoneRecovery + 1.f));
	Stone->EndStrike();
	TestFalse(TEXT("结束即进入冷却"), Stone->TryBeginStrike(Player));
	World->TimeSeconds += 2.0;
	TestTrue(TEXT("冷却后（守卫 AttackInterval=1.5）可再次出手"), Stone->TryBeginStrike(Player));
	Stone->EndStrike();

	// ---- Caster（侦察型）：800cm 施法，蓝灯，命中时刻放 ARuinsSpellBolt ----
	// 换到没有 Stone 挡在视线上的位置（守卫 CanSeeTarget 用 ECC_Visibility 线检测）
	Player->SetActorLocation(FVector(800.f, 500.f, 100.f));
	AMJEnemy_Scout* Caster = World->SpawnActor<AMJEnemy_Scout>(FVector(0.f, 500.f, 100.f), FRotator::ZeroRotator, Params);
	if (!TestNotNull(TEXT("Caster enemy"), Caster)) { World->DestroyWorld(false); return false; }
	TestTrue(TEXT("Caster 800cm 可开始施法"), Caster->TryBeginStrike(Player));
	TestTrue(TEXT("Caster 恒施法"), Caster->IsStrikeCasting());
	TestEqual(TEXT("Caster ImpactRange = CastRange 1000"), Caster->GetStrikeImpactRange(), 1000.f);
	TestTrue(TEXT("Caster 施法时蓄力灯点亮（4500）"), Caster->GetCastLight() && Caster->GetCastLight()->Intensity > 4000.f);
	if (Caster->GetCastLight())
	{
		const FLinearColor L = Caster->GetCastLight()->GetLightColor();
		// 灯组件的 LightColor 存的是 FColor（可能带 sRGB 编码），这里只验证"蓝主导"；精确三通道由上面纯函数断言钉住
		TestTrue(TEXT("Caster 蓄力灯蓝色（蓝 > 绿 > 红）"), L.B > L.G && L.G > L.R);
	}
	const float HealthBeforeBolt = Player->Health;
	const float CasterImpact = Caster->GetStrikeImpactTimes().Num() > 0 ? Caster->GetStrikeImpactTimes()[0] : 0.f;
	Caster->TickStrike(Player, FMath::Max(0.f, CasterImpact - .05f));
	TestEqual(TEXT("Caster 命中时刻前没有法术弹"), CountActors<ARuinsSpellBolt>(World), 0);
	Caster->TickStrike(Player, .1f);
	TestEqual(TEXT("Caster 命中时刻放出一颗 ARuinsSpellBolt"), CountActors<ARuinsSpellBolt>(World), 1);
	TestTrue(TEXT("Caster 命中后蓄力灯降为 500"), Caster->GetCastLight() && Nearly(Caster->GetCastLight()->Intensity, 500.f));
	for (TActorIterator<ARuinsSpellBolt> It(World); It; ++It)
	{
		It->Tick(.8f);
	}
	TestTrue(TEXT("法术弹飞行命中玩家扣血（12）"), Player->Health < HealthBeforeBolt);
	TestTrue(TEXT("法术弹命中后销毁"), CountActors<ARuinsSpellBolt>(World) == 0);
	Caster->TickStrike(Player, Caster->GetStrikeRecoveryEnd() + 1.f);
	Caster->EndStrike();
	TestTrue(TEXT("Caster 收招后蓄力灯熄灭"), Caster->GetCastLight() && Nearly(Caster->GetCastLight()->Intensity, 0.f));

	// ---- Sentinel（远程型）：800cm > MeleeRange 270 → 特殊技 + 激光光束 ----
	Player->SetActorLocation(FVector(800.f, -500.f, 100.f));
	AMJEnemy_Ranged* Sentinel = World->SpawnActor<AMJEnemy_Ranged>(FVector(0.f, -500.f, 100.f), FRotator::ZeroRotator, Params);
	if (!TestNotNull(TEXT("Sentinel enemy"), Sentinel)) { World->DestroyWorld(false); return false; }
	Sentinel->ApplyTypeLoadout();   // 裸世界不跑 BeginPlay：手动套型别装备以验证弩视觉保留
	TestTrue(TEXT("Sentinel 800cm 可开始攻击"), Sentinel->TryBeginStrike(Player));
	TestTrue(TEXT("Sentinel 远距 → 特殊技"), Sentinel->IsStrikeSpecial());
	TestTrue(TEXT("Sentinel 特殊技 → 施法"), Sentinel->IsStrikeCasting());
	TestEqual(TEXT("Sentinel ImpactRange = CastRange 1200"), Sentinel->GetStrikeImpactRange(), 1200.f);
	TestEqual(TEXT("Sentinel 特殊单段命中"), Sentinel->GetStrikeImpactTimes().Num(), 1);
	TestEqual(TEXT("Sentinel 特殊放出 ARuinsBossBeam"), CountActors<ARuinsBossBeam>(World), 1);
	const float HealthBeforeBeam = Player->Health;
	const float SentinelImpact = Sentinel->GetStrikeImpactTimes().Num() > 0 ? Sentinel->GetStrikeImpactTimes()[0] : 0.f;
	Sentinel->TickStrike(Player, FMath::Max(0.f, SentinelImpact - .05f));
	TestEqual(TEXT("光束命中时刻前不扣血"), Player->Health, HealthBeforeBeam);
	Sentinel->TickStrike(Player, .1f);
	TestEqual(TEXT("Sentinel 光束命中扣 21（守卫 MeleeDamage）"), Player->Health, HealthBeforeBeam - 21.f);
	TestTrue(TEXT("Sentinel 到 RecoveryEnd 后结束"), Sentinel->TickStrike(Player, Sentinel->GetStrikeRecoveryEnd() + 1.f));
	Sentinel->EndStrike();
	TestEqual(TEXT("收招后光束清掉"), CountActors<ARuinsBossBeam>(World), 0);

	// ---- 守卫原有链路未动：Ranged 仍挂弩视觉，但巡逻怪不再走弩开火 ----
	TestTrue(TEXT("Ranged 仍挂弩视觉（WeaponClass=Crossbow）"), Sentinel->WeaponClass.Get() == AWeapon_Crossbow::StaticClass());
	TestTrue(TEXT("Ranged 攻击走守卫风格（不是纯近战标记）"), !Sentinel->IsMeleeOnly());

	// ---- 目标死亡/对局结束：不出手 ----
	Player->Health = 0.f;
	TestFalse(TEXT("目标已死不允许开始攻击"), Sentinel->TryBeginStrike(Player));
	World->DestroyWorld(false);
	return true;
}

#endif
