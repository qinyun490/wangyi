// 系统：刷怪 / 职责：边缘过境队的"调度器直驱行进"——非战斗时沿 Squad.Points 折线按累计弧长推进队头并排好队形（纯运动学摆位，不寻路/不 MoveTo/不走 CharacterMovement），战斗时交回真实移动，脱战后从当前位置重新锚到最近路径段 / 信号：无 / 方法：TickMarchEdgeSquads, AdvanceAlongPath, SamplePathAtDistance, RefreshMarchPath / 依赖：ARuinsSquadDirector, AEnemyCharacter, ARuinsPatrolPoint, UBTTaskNode_Patrol, UCharacterMovementComponent

#include "AI/RuinsSquadDirector.h"

#include "AI/BTTaskNode_Patrol.h"
#include "AI/EnemyCharacter.h"
#include "AI/RuinsPatrolPoint.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"

// ==== 可配参数（2026-12-21）====
float GRuinsSquadMarchSpeedScale = 1.0f;
static FAutoConsoleVariableRef GRuinsSquadMarchSpeedScaleRef(
    TEXT("Ruins.SquadMarchSpeedScale"),
    GRuinsSquadMarchSpeedScale,
    TEXT("边缘队直驱行进速度 = 队头 MaxWalkSpeed × 该系数（默认 1.0）"),
    ECVF_Default);

float GRuinsSquadMarchMinSpeed = 350.f;
static FAutoConsoleVariableRef GRuinsSquadMarchMinSpeedRef(
    TEXT("Ruins.SquadMarchMinSpeed"),
    GRuinsSquadMarchMinSpeed,
    TEXT("边缘队直驱行进速度下限（cm/s，默认 350；强力型当队头 220 太慢）"),
    ECVF_Default);

float GRuinsSquadMarchInterval = 0.05f;
static FAutoConsoleVariableRef GRuinsSquadMarchIntervalRef(
    TEXT("Ruins.SquadMarchInterval"),
    GRuinsSquadMarchInterval,
    TEXT("边缘队直驱行进批量间隔（秒，默认 0.05 = 20Hz；位移按累计的真实时间算，平均速度不变）"),
    ECVF_Default);

namespace
{
    // 行进限频日志间隔（秒，需求口径 5~10 秒）
    constexpr double MarchLogIntervalSeconds = 5.0;
    // 朝向平滑速度（需求口径 4~8/s）
    constexpr float MarchTurnInterpSpeed = 8.f;
    // 胶囊中心相对路径点（脚底/导航面）的抬高余量：与生成时 HalfHeight + 2 一致
    constexpr float MarchGroundClearanceCm = 2.f;
    // 路径弧长/退化段判定
    constexpr float MarchEpsilon = 0.01f;

    float SegmentLength2D(const FVector& A, const FVector& B)
    {
        return FVector::Dist2D(A, B);
    }

    float CapsuleHalfHeight(const AEnemyCharacter* Enemy)
    {
        const UCapsuleComponent* Capsule = Enemy ? Enemy->GetCapsuleComponent() : nullptr;
        return Capsule ? Capsule->GetScaledCapsuleHalfHeight() : 90.f;
    }

    float DirectionYaw(const FVector& Direction, float FallbackYaw)
    {
        const FVector Flat(Direction.X, Direction.Y, 0.f);
        return Flat.SizeSquared() > KINDA_SMALL_NUMBER ? Flat.Rotation().Yaw : FallbackYaw;
    }

    /** 当前位置在折线上的最近点对应的累计弧长（XY）：脱战后重新锚定，不弹回开战前的位置 */
    float ClosestDistanceAlongPath(const TArray<FVector>& Path, const FVector& Location)
    {
        if (Path.Num() < 2)
        {
            return 0.f;
        }
        float BestDistSq = FLT_MAX;
        float BestDistance = 0.f;
        float Accum = 0.f;
        for (int32 i = 0; i + 1 < Path.Num(); ++i)
        {
            const FVector A = Path[i];
            const FVector B = Path[i + 1];
            const float Len = SegmentLength2D(A, B);
            if (Len <= MarchEpsilon)
            {
                continue;
            }
            const FVector AB(B.X - A.X, B.Y - A.Y, 0.f);
            const FVector ToP(Location.X - A.X, Location.Y - A.Y, 0.f);
            const float T = FMath::Clamp(FVector::DotProduct(ToP, AB) / (Len * Len), 0.f, 1.f);
            const FVector Proj = A + AB * T;
            const float DistSq = FVector::DistSquared2D(Proj, Location);
            if (DistSq < BestDistSq)
            {
                BestDistSq = DistSq;
                BestDistance = Accum + Len * T;
            }
            Accum += Len;
        }
        return BestDistance;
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
            const float Len = SegmentLength2D(Path[i], Path[i + 1]);
            if (Len > MarchEpsilon)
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
        const float Len = SegmentLength2D(A, B);
        if (Len <= MarchEpsilon)
        {
            continue;
        }
        if (DistanceCm <= Accum + Len + MarchEpsilon)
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
        if (Delta.SizeSquared2D() > MarchEpsilon * MarchEpsilon)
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
        TotalLength += SegmentLength2D(Path[i], Path[i + 1]);
    }
    if (TotalLength <= MarchEpsilon)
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
    return Next >= TotalLength - MarchEpsilon;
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
        Squad.MarchTotalLengthCm += SegmentLength2D(Squad.MarchPath[i], Squad.MarchPath[i + 1]);
    }
    return Squad.MarchTotalLengthCm > MarchEpsilon;
}

void ARuinsSquadDirector::TickMarchEdgeSquads(float DeltaSeconds)
{
    UWorld* World = GetWorld();
    if (!World)
    {
        return;
    }
    const double Now = World->GetTimeSeconds();

    for (FSquad& Squad : Squads)
    {
        if (!Squad.bEdgeTransit || Squad.Members.Num() == 0 || Squad.Points.Num() < 2)
        {
            continue;
        }

        // ---- 战斗：交回真实移动（CharacterMovement + 行为树追击/近战/开火）----
        if (Squad.bInCombat)
        {
            if (Squad.bMarchDriving)
            {
                for (const TWeakObjectPtr<AEnemyCharacter>& Member : Squad.Members)
                {
                    AEnemyCharacter* Enemy = Member.Get();
                    if (IsValid(Enemy) && Enemy->Health > 0.f && !Enemy->IsDying())
                    {
                        Enemy->SetSchedulerDriven(false);
                    }
                }
                Squad.bMarchDriving = false;
                Squad.bMarchReanchor = true;   // 脱战后按当前位置重新锚定，不弹回开战前弧长
                Squad.MarchAccum = 0.f;
                Squad.bHeadAnchorValid = false;
                Squad.HeadNoProgressSeconds = 0.f;
                Squad.StallWhileMovingSeconds = 0.f;
            }
            continue;
        }

        // ---- 挑队头：优先 Members[0]，若它已死/濒死则顺延到第一个存活成员 ----
        int32 HeadIndex = INDEX_NONE;
        for (int32 i = 0; i < Squad.Members.Num(); ++i)
        {
            const AEnemyCharacter* Candidate = Squad.Members[i].Get();
            if (IsValid(Candidate) && Candidate->Health > 0.f && !Candidate->IsDying())
            {
                HeadIndex = i;
                break;
            }
        }
        if (HeadIndex == INDEX_NONE)
        {
            continue;
        }
        AEnemyCharacter* Head = Squad.Members[HeadIndex].Get();

        if (Squad.MarchPath.Num() != Squad.Points.Num() || Squad.MarchTotalLengthCm <= MarchEpsilon)
        {
            if (!RefreshMarchPath(Squad))
            {
                continue;
            }
        }

        // ---- 进入直驱：关 Movement、停寻路，并锚到最近路径段 ----
        if (!Squad.bMarchDriving)
        {
            for (const TWeakObjectPtr<AEnemyCharacter>& Member : Squad.Members)
            {
                AEnemyCharacter* Enemy = Member.Get();
                if (IsValid(Enemy) && Enemy->Health > 0.f && !Enemy->IsDying())
                {
                    Enemy->SetSchedulerDriven(true);
                }
            }
            Squad.bMarchDriving = true;
            Squad.bMarchReanchor = true;
            Squad.MarchAccum = 0.f;
            Squad.bHeadAnchorValid = false;
            Squad.HeadNoProgressSeconds = 0.f;
            Squad.StallWhileMovingSeconds = 0.f;
        }

        if (Squad.bMarchReanchor)
        {
            Squad.MarchDistanceCm = ClosestDistanceAlongPath(Squad.MarchPath, Head->GetActorLocation());
            Squad.bMarchReanchor = false;
        }

        // 20Hz 批量推进（位移量按累计真实时间算，平均速度与逐帧一致）
        Squad.MarchAccum += DeltaSeconds;
        const float Interval = FMath::Max(0.01f, GRuinsSquadMarchInterval);
        if (Squad.MarchAccum < Interval)
        {
            continue;
        }
        const float StepDelta = Squad.MarchAccum;
        Squad.MarchAccum = 0.f;

        // 速度：队头 MaxWalkSpeed × 系数，并有下限兜底（强力型当队头时不至于慢到拖垮整队）
        const UCharacterMovementComponent* HeadMove = Head->GetCharacterMovement();
        float Speed = (HeadMove ? HeadMove->MaxWalkSpeed : 0.f) * FMath::Max(0.05f, GRuinsSquadMarchSpeedScale);
        if (Speed <= 1.f)
        {
            Speed = 350.f;
        }
        Speed = FMath::Max(Speed, GRuinsSquadMarchMinSpeed);

        FVector PathLocation = FVector::ZeroVector;
        FVector PathDirection = FVector::ZeroVector;
        int32 PathSegment = 0;
        const bool bReachedEnd = AdvanceAlongPath(Squad.MarchPath, Speed * StepDelta,
            Squad.MarchDistanceCm, PathLocation, PathDirection, PathSegment);

        // ---- 队头：沿路径位置 + 面朝当前段方向（平滑插值，只改 Yaw）----
        const FVector HeadLocation(PathLocation.X, PathLocation.Y,
            PathLocation.Z + CapsuleHalfHeight(Head) + MarchGroundClearanceCm);
        const float HeadYaw = DirectionYaw(PathDirection, Head->GetActorRotation().Yaw);
        const FRotator HeadRotation = FMath::RInterpTo(Head->GetActorRotation(),
            FRotator(0.f, HeadYaw, 0.f), StepDelta, MarchTurnInterpSpeed);
        Head->SetActorLocationAndRotation(HeadLocation, HeadRotation,
            /*bSweep*/ false, nullptr, ETeleportType::None);

        // 同步路点进度（日志/脱战后回退用）：当前段 i 的目标就是下一点 i+1
        const int32 NextPointIndex = FMath::Min(PathSegment + 1, Squad.MarchPath.Num() - 1);
        if (Head->GetPatrolTargetIndex() != NextPointIndex)
        {
            Head->SetPatrolTargetIndex(NextPointIndex);
        }
        // ---- 跟随者：沿路径弧长回退 + 左右交错成两列（2026-12-23 放宽队形：纵向 2.6m、横向 1.1m，别挤成一串）----
        for (int32 i = 0; i < Squad.Members.Num(); ++i)
        {
            if (i == HeadIndex)
            {
                continue;
            }
            AEnemyCharacter* Follower = Squad.Members[i].Get();
            if (!IsValid(Follower) || Follower->Health <= 0.f || Follower->IsDying())
            {
                continue;
            }
            const int32 Slot = FMath::Max(1, Follower->SquadSlot);
            // 2026-12-23 个体化：每只按自身唯一 ID 取稳定的纵距/横偏/摆动相位/转向速率，不再是等距齐步的一条龙
            const uint32 Seed = static_cast<uint32>(Follower->GetUniqueID());
            const float GapJitter = static_cast<float>((Seed * 2654435761u >> 8) % 160u);
            const float LatJitter = 90.f + static_cast<float>((Seed * 40503u >> 5) % 120u);
            const float Phase = static_cast<float>(Seed % 6283u) * 0.001f;
            const float SlowT = static_cast<float>(Now);
            const float FollowerDistance = Squad.MarchDistanceCm - static_cast<float>(Slot) * 300.f
                - GapJitter + FMath::Sin(SlowT * 1.1f + Phase) * 18.f;
            FVector FollowerDirection = FVector::ZeroVector;
            int32 FollowerSegment = 0;
            FVector FollowerLocation = SamplePathAtDistance(Squad.MarchPath, FollowerDistance,
                FollowerDirection, FollowerSegment);
            const FVector FacingDir = FollowerDirection.IsNearlyZero() ? PathDirection : FollowerDirection;
            const FVector FlatFace(FacingDir.X, FacingDir.Y, 0.f);
            if (!FlatFace.IsNearlyZero())
            {
                const float Side = (Slot & 1) ? 1.f : -1.f;
                const float Sway = FMath::Sin(SlowT * 1.7f + Phase * 1.3f) * 22.f;
                FollowerLocation += FVector(-FlatFace.Y, FlatFace.X, 0.f).GetSafeNormal() * (Side * LatJitter + Sway);
            }
            FollowerLocation.Z += CapsuleHalfHeight(Follower) + MarchGroundClearanceCm;
            const float OwnYawOffset = (static_cast<float>(Seed % 11u) - 5.f) * 1.6f;
            const float FollowerYaw = DirectionYaw(FacingDir, HeadYaw) + OwnYawOffset;
            const FRotator FollowerRotation = FMath::RInterpTo(Follower->GetActorRotation(),
                FRotator(0.f, FollowerYaw, 0.f), StepDelta, 6.f + static_cast<float>(Seed % 5u));
            Follower->SetActorLocationAndRotation(FollowerLocation, FollowerRotation,
                /*bSweep*/ false, nullptr, ETeleportType::None);
        }
        // ---- 限频日志（每队每 5 秒一条；到终点也补一条便于验收）----
        if (bReachedEnd || (Now - Squad.LastMarchLogTime) >= MarchLogIntervalSeconds)
        {
            const float FacingDelta = FMath::Abs(FRotator::NormalizeAxis(HeadRotation.Yaw - HeadYaw));
            UE_LOG(LogTemp, Display, TEXT("[Squad] %s 行进：段 %d/%d，弧长 %.0f/%.0fcm，速度 %.0f，朝向差 %.0f°"),
                *Squad.RouteName.ToString(), PathSegment + 1, FMath::Max(1, Squad.MarchPath.Num() - 1),
                Squad.MarchDistanceCm, Squad.MarchTotalLengthCm, Speed, FacingDelta);
            Squad.LastMarchLogTime = Now;
        }
    }
}
