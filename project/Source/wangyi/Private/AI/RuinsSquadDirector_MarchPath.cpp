// 系统：刷怪 / 职责：边缘过境队直驱行进的"路径折线"纯函数——按累计弧长取点/推进、缓存 Points→折线、取路径点的累计弧长；以及生成时逐段胶囊预检/绕行修正 / 信号：无 / 方法：SamplePathAtDistance, AdvanceAlongPath, RefreshMarchPath, DistanceToPoint, RepairMarchPath / 依赖：ARuinsSquadDirector, ARuinsPatrolPoint, UWorld
// 挂载场景：ARuinsSquadDirector::TickMarchEdgeSquads / TrySpawnEdgeSquad 调用（2026-12-23 从 March.cpp 拆出，守住单文件 ≤400 行）

#include "AI/RuinsSquadDirector.h"

#include "AI/EnemyCharacter.h"
#include "AI/RuinsPatrolPoint.h"
#include "Engine/World.h"
#include "EngineUtils.h"

namespace
{
    // 路径弧长 / 退化段判定
    constexpr float MarchPathEpsilon = 0.01f;
    // 脚底点到胶囊中心的抬高余量（与运行时落点 Z = 路径点 Z + 半高 + 2 一致）
    constexpr float MarchPathGroundClearanceCm = 2.f;
    // 路径预检绕行：中点 V 形按 1/2、1/3、2/3 试，再试整段横向平移；偏移由小到大
    const float MarchRepairOffsets[] = { 100.f, -100.f, 200.f, -200.f, 300.f, -300.f, 450.f, -450.f, 600.f, -600.f, 800.f, -800.f, 1000.f, -1000.f, 1200.f, -1200.f };
    const float MarchRepairSplitT[] = { 0.5f, 0.3333f, 0.6667f };

    float MarchSegmentLength2D(const FVector& A, const FVector& B)
    {
        return FVector::Dist2D(A, B);
    }

    FCollisionObjectQueryParams MarchPathBlockingObjects()
    {
        FCollisionObjectQueryParams Objects;
        Objects.AddObjectTypesToQuery(ECC_WorldStatic);
        Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
        return Objects;
    }

    bool MarchPathInFreeSpace(UWorld* World, const FVector& CapsuleCenter, const FCollisionObjectQueryParams& Objects,
        const FCollisionShape& Shape, const FCollisionQueryParams& Params)
    {
        return World && !World->OverlapAnyTestByObjectType(CapsuleCenter, FQuat::Identity, Objects, Shape, Params);
    }
}

FVector ARuinsSquadDirector::SamplePathAtDistance(const TArray<FVector>& Path, float DistanceCm,
    FVector& OutDirection, int32& OutSegment)
{
    OutDirection = FVector::ZeroVector;
    OutSegment = 0;
    if (Path.Num() == 0)
    {
        return FVector::ZeroVector;
    }
    if (Path.Num() == 1)
    {
        return Path[0];
    }

    // 路径起点之前（队形退位）：沿第一段的正方向向后延伸，不把队员全叠在起点
    if (DistanceCm <= 0.f)
    {
        for (int32 i = 0; i + 1 < Path.Num(); ++i)
        {
            const float Len = MarchSegmentLength2D(Path[i], Path[i + 1]);
            if (Len > MarchPathEpsilon)
            {
                OutSegment = i;
                OutDirection = (Path[i + 1] - Path[i]).GetSafeNormal2D();
                return FVector(Path[i].X + OutDirection.X * DistanceCm,
                    Path[i].Y + OutDirection.Y * DistanceCm, Path[i].Z);
            }
        }
        OutDirection = (Path.Last() - Path[0]).GetSafeNormal2D();
        return Path[0];
    }

    float Accum = 0.f;
    for (int32 i = 0; i + 1 < Path.Num(); ++i)
    {
        const FVector& A = Path[i];
        const FVector& B = Path[i + 1];
        const float Len = MarchSegmentLength2D(A, B);
        if (Len <= MarchPathEpsilon)
        {
            continue;
        }
        if (DistanceCm <= Accum + Len + MarchPathEpsilon)
        {
            const float T = FMath::Clamp((DistanceCm - Accum) / Len, 0.f, 1.f);
            OutSegment = i;
            OutDirection = (B - A).GetSafeNormal2D();
            return A + (B - A) * T;
        }
        Accum += Len;
    }

    // 到达/越过终点：取最后一个有效段的方向，位置夹到末点
    for (int32 i = Path.Num() - 2; i >= 0; --i)
    {
        const FVector Delta = Path[i + 1] - Path[i];
        if (Delta.SizeSquared2D() > MarchPathEpsilon * MarchPathEpsilon)
        {
            OutSegment = i;
            OutDirection = Delta.GetSafeNormal2D();
            break;
        }
    }
    return Path.Last();
}

bool ARuinsSquadDirector::AdvanceAlongPath(const TArray<FVector>& Path, float StepCm, float& InOutDistanceCm,
    FVector& OutLocation, FVector& OutDirection, int32& OutSegment)
{
    OutLocation = Path.Num() > 0 ? Path[0] : FVector::ZeroVector;
    OutDirection = FVector::ZeroVector;
    OutSegment = 0;
    if (Path.Num() < 2)
    {
        InOutDistanceCm = 0.f;
        return true;
    }

    float TotalLength = 0.f;
    for (int32 i = 0; i + 1 < Path.Num(); ++i)
    {
        TotalLength += MarchSegmentLength2D(Path[i], Path[i + 1]);
    }
    if (TotalLength <= MarchPathEpsilon)
    {
        InOutDistanceCm = 0.f;
        SamplePathAtDistance(Path, 0.f, OutDirection, OutSegment);
        OutLocation = Path.Last();
        return true;
    }

    const float Start = FMath::Clamp(InOutDistanceCm, 0.f, TotalLength);
    const float Next = FMath::Clamp(Start + FMath::Max(0.f, StepCm), 0.f, TotalLength);
    InOutDistanceCm = Next;
    OutLocation = SamplePathAtDistance(Path, Next, OutDirection, OutSegment);
    return Next >= TotalLength - MarchPathEpsilon;
}

float ARuinsSquadDirector::DistanceToPoint(const TArray<FVector>& Path, int32 PointIndex)
{
    if (Path.Num() < 2)
    {
        return 0.f;
    }
    const int32 Target = FMath::Clamp(PointIndex, 0, Path.Num() - 1);
    float Accum = 0.f;
    for (int32 i = 0; i + 1 <= Target; ++i)
    {
        Accum += MarchSegmentLength2D(Path[i], Path[i + 1]);
    }
    return Accum;
}

bool ARuinsSquadDirector::RefreshMarchPath(FSquad& Squad) const
{
    Squad.MarchPath.Reset();
    Squad.MarchTotalLengthCm = 0.f;
    if (Squad.Points.Num() < 2)
    {
        return false;
    }
    Squad.MarchPath.Reserve(Squad.Points.Num());
    for (const ARuinsPatrolPoint* Point : Squad.Points)
    {
        if (!IsValid(Point))
        {
            Squad.MarchPath.Reset();
            return false;
        }
        Squad.MarchPath.Add(Point->GetActorLocation());
    }
    for (int32 i = 0; i + 1 < Squad.MarchPath.Num(); ++i)
    {
        Squad.MarchTotalLengthCm += MarchSegmentLength2D(Squad.MarchPath[i], Squad.MarchPath[i + 1]);
    }
    return Squad.MarchTotalLengthCm > MarchPathEpsilon;
}

bool ARuinsSquadDirector::RepairMarchPath(UWorld* World, TArray<FVector>& Path, float Radius, float HalfHeight,
    int32& OutRepaired, int32& OutUnrepaired) const
{
    OutRepaired = 0;
    OutUnrepaired = 0;
    if (!World || Path.Num() < 2)
    {
        return false;
    }
    const FCollisionShape Shape = FCollisionShape::MakeCapsule(FMath::Max(1.f, Radius), FMath::Max(1.f, HalfHeight));
    const FCollisionObjectQueryParams Objects = MarchPathBlockingObjects();
    FCollisionQueryParams Params(SCENE_QUERY_STAT(RuinsSquadPathRepair), false);
    // 同类怪物不是墙：预检时忽略，否则已有队伍会把新路径"挡"成未修正段
    for (TActorIterator<AEnemyCharacter> It(World); It; ++It)
    {
        Params.AddIgnoredActor(*It);
    }
    const float Lift = HalfHeight + MarchPathGroundClearanceCm;
    // A→B 直线段是否整段都扫得过去（胶囊中心沿段移动，形状与怪物一致）
    auto IsClear = [&](const FVector& A, const FVector& B) -> bool
    {
        FHitResult Hit;
        return !World->SweepSingleByObjectType(Hit, A + FVector(0.f, 0.f, Lift), B + FVector(0.f, 0.f, Lift),
            FQuat::Identity, Objects, Shape, Params);
    };
    // 横向偏移点先贴地：落在空中/别的楼层就放弃这个偏移，避免把队伍引到屋顶
    auto SnapToGround = [&](const FVector& In, float RefZ, FVector& Out) -> bool
    {
        FHitResult Hit;
        const FVector Start(In.X, In.Y, RefZ + 120.f);
        const FVector End(In.X, In.Y, RefZ - 500.f);
        if (!World->LineTraceSingleByObjectType(Hit, Start, End, Objects, Params))
        {
            return false;
        }
        Out = FVector(In.X, In.Y, Hit.Location.Z);
        return true;
    };
    // 贴地点也必须在自由空间（胶囊中心 = 地面点 + 半高 + 2）
    auto IsFree = [&](const FVector& GroundPoint) -> bool
    {
        return MarchPathInFreeSpace(World, GroundPoint + FVector(0.f, 0.f, Lift), Objects, Shape, Params);
    };
    TArray<FVector> Out;
    Out.Reserve(Path.Num() * 2);
    Out.Add(Path[0]);
    int32 Index = 0;
    while (Index + 1 < Path.Num())
    {
        const FVector A = Out.Last();
        const FVector B = Path[Index + 1];
        if (IsClear(A, B))
        {
            Out.Add(B);
            ++Index;
            continue;
        }
        const FVector Dir = (B - A).GetSafeNormal2D();
        const FVector Side(-Dir.Y, Dir.X, 0.f);
        bool bRepaired = false;
        if (!Dir.IsNearlyZero())
        {
            // ① 中点 V 形绕行：沿段 1/2、1/3、2/3 处插折点，用「A→C→B」两段绕开局部墙体
            for (const float T : MarchRepairSplitT)
            {
                if (bRepaired)
                {
                    break;
                }
                const FVector Base = FMath::Lerp(A, B, T);
                const float RefZ = FMath::Lerp(A.Z, B.Z, T);
                for (const float Offset : MarchRepairOffsets)
                {
                    const FVector Raw(Base.X + Side.X * Offset, Base.Y + Side.Y * Offset, 0.f);
                    FVector Grounded;
                    if (!SnapToGround(Raw, RefZ, Grounded))
                    {
                        continue;
                    }
                    if (FMath::Abs(Grounded.Z - RefZ) > 200.f || !IsFree(Grounded))
                    {
                        continue;
                    }
                    if (!IsClear(A, Grounded) || !IsClear(Grounded, B))
                    {
                        continue;
                    }
                    Out.Add(Grounded);
                    Out.Add(B);
                    ++OutRepaired;
                    bRepaired = true;
                    break;
                }
            }
            // ② 整段横向平移：两端一起挪（原做法，偏移扩大到 ±1200cm），适配整段贴墙/斜穿的情况
            if (!bRepaired)
            {
                for (const float Offset : MarchRepairOffsets)
                {
                    const FVector RawA(A.X + Side.X * Offset, A.Y + Side.Y * Offset, 0.f);
                    const FVector RawB(B.X + Side.X * Offset, B.Y + Side.Y * Offset, 0.f);
                    FVector GroundedA;
                    FVector GroundedB;
                    if (!SnapToGround(RawA, A.Z, GroundedA) || !SnapToGround(RawB, B.Z, GroundedB))
                    {
                        continue;
                    }
                    if (FMath::Abs(GroundedA.Z - A.Z) > 200.f || FMath::Abs(GroundedB.Z - B.Z) > 200.f)
                    {
                        continue;
                    }
                    if (!IsFree(GroundedA) || !IsFree(GroundedB))
                    {
                        continue;
                    }
                    if (!IsClear(A, GroundedA) || !IsClear(GroundedA, GroundedB) || !IsClear(GroundedB, B))
                    {
                        continue;
                    }
                    Out.Add(GroundedA);
                    Out.Add(GroundedB);
                    Out.Add(B);
                    ++OutRepaired;
                    bRepaired = true;
                    break;
                }
            }
            // ③ 两点同侧绕行（2026-12-24）：长墙/建筑斜穿时单个 V 点不够，段 1/3、2/3 各插一个同侧点走"绕墙折线"
            if (!bRepaired)
            {
                for (const float Offset : MarchRepairOffsets)
                {
                    const FVector BaseC = FMath::Lerp(A, B, 0.3333f);
                    const FVector BaseD = FMath::Lerp(A, B, 0.6667f);
                    FVector GroundedC;
                    FVector GroundedD;
                    if (!SnapToGround(FVector(BaseC.X + Side.X * Offset, BaseC.Y + Side.Y * Offset, 0.f), BaseC.Z, GroundedC)
                        || !SnapToGround(FVector(BaseD.X + Side.X * Offset, BaseD.Y + Side.Y * Offset, 0.f), BaseD.Z, GroundedD))
                    {
                        continue;
                    }
                    if (FMath::Abs(GroundedC.Z - BaseC.Z) > 200.f || FMath::Abs(GroundedD.Z - BaseD.Z) > 200.f
                        || !IsFree(GroundedC) || !IsFree(GroundedD))
                    {
                        continue;
                    }
                    if (!IsClear(A, GroundedC) || !IsClear(GroundedC, GroundedD) || !IsClear(GroundedD, B))
                    {
                        continue;
                    }
                    Out.Add(GroundedC);
                    Out.Add(GroundedD);
                    Out.Add(B);
                    ++OutRepaired;
                    bRepaired = true;
                    break;
                }
            }
        }
        if (bRepaired)
        {
            ++Index;
            continue;
        }
        // 绕不开：保留该段并记一次"未修正"，由调用方决定是否丢弃；运行时只做已验证的候选方向移动
        ++OutUnrepaired;
        Out.Add(B);
        ++Index;
    }
    Path = MoveTemp(Out);
    return OutUnrepaired == 0;
}
