// 系统：玩法 / 职责：怪物据点的纯逻辑——容器密集簇排序、巡逻环几何、守卫编制/相位、丰厚掉落池与金币合计（可脱离世界单测） / 信号：无 / 方法：RankContainerClusters, BuildLoopPoints, ComposeGuardRoster, DistributeGuardPhases, LootPools, SumGold / 依赖：ARuinsStrongholdDirector, AMJEnemy_Basic, AMJEnemy_Scout
// 挂载场景：ARuinsStrongholdDirector 的生成/巡逻调用；测试见 Private/Tests/StrongholdTests.cpp

#include "Gameplay/RuinsStrongholdDirector.h"

#include "Characters/MJEnemy_Basic.h"
#include "Characters/MJEnemy_Scout.h"

void ARuinsStrongholdDirector::RankContainerClusters(const TArray<FVector>& Containers, float Radius,
    int32 MinCount, float MaxZDiff, TArray<FRuinsStrongholdCluster>& Out)
{
    Out.Reset();
    if (Containers.Num() == 0 || Radius <= 0.f || MinCount <= 0)
    {
        return;
    }
    TArray<FRuinsStrongholdCluster> All;
    for (int32 i = 0; i < Containers.Num(); ++i)
    {
        int32 Count = 0;
        for (int32 j = 0; j < Containers.Num(); ++j)
        {
            if (FVector::Dist2D(Containers[i], Containers[j]) <= Radius
                && FMath::Abs(Containers[i].Z - Containers[j].Z) <= MaxZDiff)
            {
                ++Count;
            }
        }
        if (Count >= MinCount)
        {
            FRuinsStrongholdCluster Candidate;
            Candidate.Center = Containers[i];
            Candidate.ContainerCount = Count;
            All.Add(Candidate);
        }
    }
    All.Sort([](const FRuinsStrongholdCluster& A, const FRuinsStrongholdCluster& B)
    {
        if (A.ContainerCount != B.ContainerCount) return A.ContainerCount > B.ContainerCount;
        if (!FMath::IsNearlyEqual(A.Center.Y, B.Center.Y)) return A.Center.Y < B.Center.Y;
        return A.Center.X < B.Center.X;
    });
    // 同一片建筑往往有多个容器都满足阈值：只保留彼此至少 0.75 个簇半径的代表，避免据点扎堆。
    for (const FRuinsStrongholdCluster& Candidate : All)
    {
        bool bNearExisting = false;
        for (const FRuinsStrongholdCluster& Chosen : Out)
        {
            if (FVector::Dist2D(Candidate.Center, Chosen.Center) < Radius * 0.75f
                && FMath::Abs(Candidate.Center.Z - Chosen.Center.Z) <= MaxZDiff)
            {
                bNearExisting = true;
                break;
            }
        }
        if (!bNearExisting)
        {
            Out.Add(Candidate);
        }
    }
}

void ARuinsStrongholdDirector::BuildLoopPoints(const FVector& Center, float Radius, int32 PointCount,
    float StartAngleRad, TArray<FVector>& Out)
{
    Out.Reset();
    if (PointCount < 2 || Radius <= 0.f)
    {
        return;
    }
    Out.Reserve(PointCount);
    for (int32 i = 0; i < PointCount; ++i)
    {
        const float Angle = StartAngleRad + (2.f * PI * static_cast<float>(i)) / static_cast<float>(PointCount);
        Out.Add(FVector(Center.X + FMath::Cos(Angle) * Radius, Center.Y + FMath::Sin(Angle) * Radius, Center.Z));
    }
}

void ARuinsStrongholdDirector::ComposeGuardRoster(int32 Count, FRandomStream& Stream,
    TArray<TSubclassOf<AEnemyCharacter>>& Out)
{
    Out.Reset();
    const int32 Clamped = FMath::Clamp(Count, 0, 64);
    if (Clamped == 0)
    {
        return;
    }
    Out.Reserve(Clamped);
    for (int32 i = 0; i < Clamped; ++i)
    {
        Out.Add(Stream.FRand() < 0.5f ? AMJEnemy_Basic::StaticClass() : AMJEnemy_Scout::StaticClass());
    }
    // 两种小怪都要在场（前两只固定 Basic/Scout，其余随机）。
    if (Out.Num() >= 2)
    {
        Out[0] = AMJEnemy_Basic::StaticClass();
        Out[1] = AMJEnemy_Scout::StaticClass();
    }
}

void ARuinsStrongholdDirector::DistributeGuardPhases(float LoopLength, int32 GuardCount, FRandomStream& Stream,
    TArray<float>& OutDistances, TArray<int32>& OutDirections)
{
    OutDistances.Reset();
    OutDirections.Reset();
    if (LoopLength <= 1.f || GuardCount <= 0)
    {
        return;
    }
    const float Spacing = LoopLength / static_cast<float>(GuardCount);
    for (int32 i = 0; i < GuardCount; ++i)
    {
        float Distance = Spacing * static_cast<float>(i) + Stream.FRandRange(-0.15f, 0.15f) * Spacing;
        Distance = FMath::Fmod(Distance, LoopLength);
        if (Distance < 0.f) Distance += LoopLength;
        OutDistances.Add(Distance);
        OutDirections.Add((i & 1) ? -1 : 1);
    }
}

TArray<FName> ARuinsStrongholdDirector::LootPools()
{
    TArray<FName> Pools;
    Pools.Add(TEXT("Armory"));
    Pools.Add(TEXT("Altar"));
    Pools.Add(TEXT("TradeCache"));
    Pools.Add(TEXT("ChapelReliquary"));
    return Pools;
}

int32 ARuinsStrongholdDirector::SumGold(const TArray<int32>& Amounts)
{
    int32 Total = 0;
    for (const int32 Amount : Amounts)
    {
        Total += FMath::Max(0, Amount);
    }
    return Total;
}
