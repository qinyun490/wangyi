// 系统：刷怪 / 职责：边缘过境队直驱行进的"路径折线"纯函数——按累计弧长取点/推进、缓存 Points→折线、取路径点的累计弧长（不寻路/不碰碰撞世界，可单测） / 信号：无 / 方法：SamplePathAtDistance, AdvanceAlongPath, RefreshMarchPath, DistanceToPoint / 依赖：ARuinsSquadDirector, ARuinsPatrolPoint
// 挂载场景：ARuinsSquadDirector::TickMarchEdgeSquads 调用（2026-12-23 从 March.cpp 拆出，守住单文件 ≤400 行）

#include "AI/RuinsSquadDirector.h"

#include "AI/RuinsPatrolPoint.h"

namespace
{
    // 路径弧长 / 退化段判定
    constexpr float MarchPathEpsilon = 0.01f;

    float MarchSegmentLength2D(const FVector& A, const FVector& B)
    {
        return FVector::Dist2D(A, B);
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
