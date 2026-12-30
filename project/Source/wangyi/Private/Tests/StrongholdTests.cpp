// 系统：测试 / 职责：验证怪物据点纯逻辑——容器密集簇选址、巡逻环点、守卫编制/相位、丰厚掉落池、金币合计 / 信号：无 / 方法：RunTest / 依赖：ARuinsStrongholdDirector 静态函数
// 挂载场景：Automation RunTests Wangyi.Stronghold.Plan（纯函数，不起世界）

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Gameplay/RuinsStrongholdDirector.h"
#include "Characters/MJEnemy_Basic.h"
#include "Characters/MJEnemy_Scout.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStrongholdPlanTest, "Wangyi.Stronghold.Plan",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FStrongholdPlanTest::RunTest(const FString& Parameters)
{
    // ① 建筑区近似：6m 内 >=3 个同层容器的簇；5 个贴在一起的容器只保留 1 个代表
    TArray<FVector> Containers;
    for (int32 i = 0; i < 5; ++i) Containers.Add(FVector(i * 100.f, 0.f, 0.f));
    Containers.Add(FVector(10000.f, 0.f, 0.f));
    TArray<FRuinsStrongholdCluster> Clusters;
    ARuinsStrongholdDirector::RankContainerClusters(Containers, 600.f, 3, 300.f, Clusters);
    TestEqual(TEXT("一个密集簇（5 个容器）只出一个候选"), Clusters.Num(), 1);
    if (Clusters.Num() > 0)
    {
        TestEqual(TEXT("簇计数=半径内同层容器数 5"), Clusters[0].ContainerCount, 5);
    }

    // ② 上下两层同 XY：MaxZDiff 300 时互不合并
    TArray<FVector> Stacked;
    for (int32 i = 0; i < 3; ++i) Stacked.Add(FVector(i * 50.f, 0.f, 0.f));
    for (int32 i = 0; i < 3; ++i) Stacked.Add(FVector(i * 50.f, 0.f, 1000.f));
    ARuinsStrongholdDirector::RankContainerClusters(Stacked, 600.f, 3, 300.f, Clusters);
    TestEqual(TEXT("上下两层各自成簇"), Clusters.Num(), 2);
    ARuinsStrongholdDirector::RankContainerClusters(Stacked, 600.f, 4, 300.f, Clusters);
    TestEqual(TEXT("少于 4 个容器不算簇"), Clusters.Num(), 0);

    // ③ 巡逻环点：10 点、半径 500、Z 沿用圆心
    TArray<FVector> Loop;
    ARuinsStrongholdDirector::BuildLoopPoints(FVector(100.f, 200.f, 300.f), 500.f, 10, 0.f, Loop);
    TestEqual(TEXT("环点数量 10"), Loop.Num(), 10);
    bool bRadiusOk = true;
    for (const FVector& Point : Loop)
    {
        if (!FMath::IsNearlyEqual(FVector::Dist2D(Point, FVector(100.f, 200.f, 300.f)), 500.f, 0.5f)
            || !FMath::IsNearlyEqual(Point.Z, 300.f, 0.01f))
        {
            bRadiusOk = false;
        }
    }
    TestTrue(TEXT("每个环点都在半径 500 上且 Z 不变"), bRadiusOk);
    ARuinsStrongholdDirector::BuildLoopPoints(FVector::ZeroVector, 500.f, 1, 0.f, Loop);
    TestEqual(TEXT("少于 2 点不生成环"), Loop.Num(), 0);

    // ④ 守卫编制：只用 Basic/Scout，默认 5 只时两种都在场（2026-12-30 每据点守卫 10→5）
    TestEqual(TEXT("默认守卫数 5"), ARuinsStrongholdDirector::DefaultGuardCount, 5);
    FRandomStream Stream(20261230);
    TArray<TSubclassOf<AEnemyCharacter>> Roster;
    ARuinsStrongholdDirector::ComposeGuardRoster(5, Stream, Roster);
    int32 Basic = 0;
    int32 Scout = 0;
    for (const TSubclassOf<AEnemyCharacter>& Class : Roster)
    {
        if (Class == AMJEnemy_Basic::StaticClass()) ++Basic;
        else if (Class == AMJEnemy_Scout::StaticClass()) ++Scout;
    }
    TestEqual(TEXT("编制 5 只"), Roster.Num(), 5);
    TestTrue(TEXT("两种小怪都在场"), Basic > 0 && Scout > 0);
    TestTrue(TEXT("前两只固定 Basic + Scout"),
        Roster.Num() >= 2 && Roster[0] == AMJEnemy_Basic::StaticClass() && Roster[1] == AMJEnemy_Scout::StaticClass());
    ARuinsStrongholdDirector::ComposeGuardRoster(0, Stream, Roster);
    TestEqual(TEXT("0 只编制为空"), Roster.Num(), 0);

    // ⑤ 守卫相位：均匀铺开、交替方向
    TArray<float> Distances;
    TArray<int32> Directions;
    ARuinsStrongholdDirector::DistributeGuardPhases(1000.f, 5, Stream, Distances, Directions);
    TestEqual(TEXT("相位数量=守卫数"), Distances.Num(), 5);
    bool bInRange = Distances.Num() == 5;
    for (const float Distance : Distances)
    {
        if (Distance < 0.f || Distance >= 1000.f) bInRange = false;
    }
    TestTrue(TEXT("相位都在 [0, 环长) 内"), bInRange);
    TestTrue(TEXT("方向按 +/- 交替"), Directions.Num() >= 2 && Directions[0] == 1 && Directions[1] == -1);
    ARuinsStrongholdDirector::DistributeGuardPhases(0.f, 5, Stream, Distances, Directions);
    TestEqual(TEXT("环长 0 不出相位"), Distances.Num(), 0);

    // ⑥ 丰厚掉落池 + 金币合计
    const TArray<FName> Pools = ARuinsStrongholdDirector::LootPools();
    TestEqual(TEXT("四个丰厚池"), Pools.Num(), 4);
    TestTrue(TEXT("包含 Armory"), Pools.Contains(FName(TEXT("Armory"))));
    TestTrue(TEXT("包含 Altar"), Pools.Contains(FName(TEXT("Altar"))));
    TestTrue(TEXT("包含 TradeCache"), Pools.Contains(FName(TEXT("TradeCache"))));
    TestTrue(TEXT("包含 ChapelReliquary"), Pools.Contains(FName(TEXT("ChapelReliquary"))));
    TArray<int32> Gold; Gold.Add(30); Gold.Add(45); Gold.Add(0); Gold.Add(-5);
    TestEqual(TEXT("金币合计=30+45"), ARuinsStrongholdDirector::SumGold(Gold), 75);
    return true;
}

#endif
