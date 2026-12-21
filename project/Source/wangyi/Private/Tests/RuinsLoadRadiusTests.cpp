// 系统：测试 / 职责：验证玩家附近动态加载的几何契约（出生/目的地在 [SpawnMinDistance, LoadRadius] 内、夹角 ≥120°、中间 3~5 点）与默认 CVar / 信号：无 / 方法：RunTest / 依赖：FRuinsSquadTransit
// 挂载场景：Automation RunTests Wangyi.AI.LoadRadiusPath（纯几何，不起世界）

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AI/RuinsSquadTransit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMJLoadRadiusPathTest, "Wangyi.AI.LoadRadiusPath",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMJLoadRadiusPathTest::RunTest(const FString& Parameters)
{
	// 默认 CVar：LoadRadius 8000 / UnloadRadius 10000（必须大于 LoadRadius）/ SpawnMinDistance 3000
	TestEqual(TEXT("默认 LoadRadius=8000"), GRuinsLoadRadius, 8000.f);
	TestEqual(TEXT("默认 UnloadRadius=10000"), GRuinsUnloadRadius, 10000.f);
	TestEqual(TEXT("默认 SpawnMinDistance=3000"), GRuinsSpawnMinDistance, 3000.f);
	TestTrue(TEXT("卸载半径必须大于加载半径（滞回）"), GRuinsUnloadRadius > GRuinsLoadRadius);

	const FVector Player(1000.f, 2000.f, 300.f);
	const float MinR = 3000.f;
	const float MaxR = 8000.f;
	FRandomStream Stream(20261216);
	bool bAllValid = true;
	int32 BadIndex = -1;
	for (int32 i = 0; i < 200; ++i)
	{
		TArray<FVector> Path;
		if (!FRuinsSquadTransit::BuildPlayerCenteredPath(Player, MinR, MaxR, Stream, Path))
		{
			bAllValid = false;
			BadIndex = i;
			break;
		}
		const FVector A = Path[0] - Player;
		const FVector B = Path.Last() - Player;
		const float StartDist = A.Size2D();
		const float EndDist = B.Size2D();
		const float CosAngle = FVector::DotProduct(A.GetSafeNormal2D(), B.GetSafeNormal2D());
		const bool bInRange = StartDist >= MinR - 0.5f && StartDist <= MaxR + 0.5f
			&& EndDist >= MinR - 0.5f && EndDist <= MaxR + 0.5f;
		// 夹角 ≥ 120° ⇔ cos ≤ cos(120°) = -0.5
		const bool bOpposite = CosAngle <= -0.5f + 1.e-3f;
		const bool bMidCount = Path.Num() >= 5 && Path.Num() <= 7;
		const bool bSameZ = FMath::Abs(Path[0].Z - Player.Z) < 0.01f && FMath::Abs(Path.Last().Z - Player.Z) < 0.01f;
		if (!bInRange || !bOpposite || !bMidCount || !bSameZ)
		{
			bAllValid = false;
			BadIndex = i;
			break;
		}
	}
	TestTrue(*FString::Printf(TEXT("200 次取样全部满足半径/夹角/中间点数（失败于第 %d 次）"), BadIndex), bAllValid);

	// 退化参数保护
	TArray<FVector> Degenerate;
	TestFalse(TEXT("MaxRadius <= 0 返回 false"), FRuinsSquadTransit::BuildPlayerCenteredPath(Player, 0.f, 0.f, Stream, Degenerate));

	return true;
}

#endif
