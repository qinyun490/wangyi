// 系统：刷怪 / 职责：边缘过境队的"调度器直驱行进"——非战斗时沿 Squad.Points 折线按累计弧长推进队头并排好队形（不寻路/不 MoveTo/不走 CharacterMovement）；位置写入一律走胶囊扫掠 + 法线切平面滑动（不穿墙），被挡停滞时左右 45°/90° 扫掠绕行、绕不开就跳过路点；战斗时交回真实移动，脱战后重新锚到最近路径段 / 信号：无 / 方法：TickMarchEdgeSquads / 依赖：ARuinsSquadDirector, AEnemyCharacter, ARuinsPatrolPoint, UCharacterMovementComponent

#include "AI/RuinsSquadDirector.h"

#include "AI/EnemyCharacter.h"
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

float GRuinsSquadMarchSweep = 1.f;
static FAutoConsoleVariableRef GRuinsSquadMarchSweepRef(
    TEXT("Ruins.SquadMarchSweep"),
    GRuinsSquadMarchSweep,
    TEXT("边缘队直驱行进扫掠碰撞（1=开，默认；0=关，仅 A/B 性能基线/回退用）"),
    ECVF_Default);

namespace
{
    // 行进限频日志间隔（秒，需求口径 5~10 秒）
    constexpr double MarchLogIntervalSeconds = 5.0;
    // 碰撞事件（绕行/跳过）限频，避免顶墙时刷屏
    constexpr double MarchCollisionLogIntervalSeconds = 2.0;
    // 朝向平滑速度（需求口径 4~8/s）
    constexpr float MarchTurnInterpSpeed = 8.f;
    // 胶囊中心相对路径点（脚底/导航面）的抬高余量：与生成时 HalfHeight + 2 一致
    constexpr float MarchGroundClearanceCm = 2.f;
    // 路径弧长/退化段判定
    constexpr float MarchEpsilon = 0.01f;
    // 连续"被挡且几乎没挪动"满 1 秒 → 尝试绕行/跳过（需求口径：>1 秒）
    constexpr float MarchStallThresholdSeconds = 1.0f;
    // 实际位移不足本次应走位移的这个比例 → 算"几乎没挪动"（正面顶墙时滑动量为 0）
    constexpr float MarchStallMoveFraction = 0.3f;
    // 一次绕行持续时长（秒）：绕一小段后回路径重新试探
    constexpr float MarchDetourSeconds = 0.9f;
    // 绕行探测长度：一个半身位多一点（cm）
    constexpr float MarchDetourProbeCm = 220.f;

    float SegmentLength2D(const FVector& A, const FVector& B)
    {
        return FVector::Dist2D(A, B);
    }

    /** 清掉"连续被挡/绕行"的瞬时状态（进出战斗、重新进入直驱时调用；累计计数保留给日志） */
    void ResetMarchCollision(ARuinsSquadDirector::FSquad& Squad)
    {
        Squad.MarchStallSeconds = 0.f;
        Squad.MarchDetourRemaining = 0.f;
        Squad.MarchDetourDirection = FVector::ZeroVector;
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
                ResetMarchCollision(Squad);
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
            ResetMarchCollision(Squad);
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
        const float HeadZ = PathLocation.Z + CapsuleHalfHeight(Head) + MarchGroundClearanceCm;
        FVector HeadTarget(PathLocation.X, PathLocation.Y, HeadZ);
        const float HeadYaw = DirectionYaw(PathDirection, Head->GetActorRotation().Yaw);
        const FRotator HeadRotation = FMath::RInterpTo(Head->GetActorRotation(),
            FRotator(0.f, HeadYaw, 0.f), StepDelta, MarchTurnInterpSpeed);
        // 正在绕行：朝绕行方向走，不用路径段上的目标点（弧长仍照常推进，绕完再回路径）
        if (Squad.MarchDetourRemaining > 0.f)
        {
            const FVector Current = Head->GetActorLocation();
            HeadTarget = Current + Squad.MarchDetourDirection * (Speed * StepDelta);
            HeadTarget.Z = HeadZ;
            Squad.MarchDetourRemaining = FMath::Max(0.f, Squad.MarchDetourRemaining - StepDelta);
        }
        // ---- 胶囊扫掠写入：被挡沿表面滑（最多 3 次），绝不会直接摆进墙里 ----
        FHitResult HeadHit;
        int32 HeadSlides = 0;
        const FVector HeadBefore = Head->GetActorLocation();
        bool bHeadBlocked = false;
        if (GRuinsSquadMarchSweep > 0.f)
        {
            bHeadBlocked = SweepMarchActor(Head, HeadTarget, HeadRotation, HeadHit, HeadSlides);
        }
        else
        {
            Head->SetActorLocationAndRotation(HeadTarget, HeadRotation, false, nullptr, ETeleportType::None);
        }
        Squad.MarchSlideCount += HeadSlides;
        if (bHeadBlocked)
        {
            ++Squad.MarchBlockedCount;
        }
        // 停滞判定：被挡且实际位移不足本次应走位移的 30% → 累计；否则清零
        const float WantedMove = FVector::Dist2D(HeadBefore, HeadTarget);
        const float ActualMove = FVector::Dist2D(HeadBefore, Head->GetActorLocation());
        if (bHeadBlocked && WantedMove > 1.f && ActualMove < WantedMove * MarchStallMoveFraction)
        {
            Squad.MarchStallSeconds += StepDelta;
        }
        else
        {
            Squad.MarchStallSeconds = 0.f;
        }
        // 连续被挡满 1 秒：左右 45°/90° 胶囊扫掠试探；都没有路就跳过当前路点（弧长前进，位置仍扫掠）
        if (Squad.MarchDetourRemaining <= 0.f && Squad.MarchStallSeconds >= MarchStallThresholdSeconds)
        {
            const FVector Detour = FindMarchDetour(Head, PathDirection, MarchDetourProbeCm);
            if (!Detour.IsNearlyZero())
            {
                Squad.MarchDetourDirection = Detour;
                Squad.MarchDetourRemaining = MarchDetourSeconds;
                Squad.MarchStallSeconds = 0.f;
                ++Squad.MarchDetourCount;
                if (Now - Squad.LastMarchCollisionLogTime >= MarchCollisionLogIntervalSeconds)
                {
                    UE_LOG(LogTemp, Display, TEXT("[Squad] %s 被挡停滞 → 绕行（方向 %.0f°，累计被挡 %d 次/绕行 %d 次）"),
                        *Squad.RouteName.ToString(), Detour.Rotation().Yaw, Squad.MarchBlockedCount, Squad.MarchDetourCount);
                    Squad.LastMarchCollisionLogTime = Now;
                }
            }
            else if (PathSegment + 1 < Squad.MarchPath.Num() - 1)
            {
                // 绕不开：跳过当前段末端这个路点，弧长推进到下一个点；位置仍由扫掠决定，不瞬移
                Squad.MarchDistanceCm = FMath::Min(Squad.MarchTotalLengthCm,
                    DistanceToPoint(Squad.MarchPath, PathSegment + 1) + 1.f);
                Squad.MarchStallSeconds = 0.f;
                ++Squad.MarchSkipCount;
                if (Now - Squad.LastMarchCollisionLogTime >= MarchCollisionLogIntervalSeconds)
                {
                    UE_LOG(LogTemp, Display, TEXT("[Squad] %s 被挡且绕不开 → 跳过路点 %d/%d（累计跳过 %d 次）"),
                        *Squad.RouteName.ToString(), PathSegment + 1, Squad.MarchPath.Num() - 1, Squad.MarchSkipCount);
                    Squad.LastMarchCollisionLogTime = Now;
                }
            }
            else
            {
                // 最后一个段也绕不开：保留弧长继续走（位置扫掠不会穿模），1 秒后再试
                Squad.MarchStallSeconds = 0.f;
            }
        }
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
            const FVector PathLineLocation = FollowerLocation;
            const FVector FacingDir = FollowerDirection.IsNearlyZero() ? PathDirection : FollowerDirection;
            const FVector FlatFace(FacingDir.X, FacingDir.Y, 0.f);
            if (!FlatFace.IsNearlyZero())
            {
                const float Side = (Slot & 1) ? 1.f : -1.f;
                const float Sway = FMath::Sin(SlowT * 1.7f + Phase * 1.3f) * 22.f;
                FollowerLocation += FVector(-FlatFace.Y, FlatFace.X, 0.f).GetSafeNormal() * (Side * LatJitter + Sway);
            }
            const float FollowerZ = PathLineLocation.Z + CapsuleHalfHeight(Follower) + MarchGroundClearanceCm;
            FollowerLocation.Z = FollowerZ;
            const float OwnYawOffset = (static_cast<float>(Seed % 11u) - 5.f) * 1.6f;
            const float FollowerYaw = DirectionYaw(FacingDir, HeadYaw) + OwnYawOffset;
            const FRotator FollowerRotation = FMath::RInterpTo(Follower->GetActorRotation(),
                FRotator(0.f, FollowerYaw, 0.f), StepDelta, 6.f + static_cast<float>(Seed % 5u));
            // 跟随者同样扫掠；横偏落进墙里时先退回路径线再试一次，仍被挡就停在扫掠到的安全位置
            FHitResult FollowerHit;
            int32 FollowerSlides = 0;
            bool bFollowerBlocked = false;
            if (GRuinsSquadMarchSweep > 0.f)
            {
                bFollowerBlocked = SweepMarchActor(Follower, FollowerLocation, FollowerRotation, FollowerHit, FollowerSlides);
                if (bFollowerBlocked)
                {
                    FHitResult RetryHit;
                    int32 RetrySlides = 0;
                    const FVector Retry(PathLineLocation.X, PathLineLocation.Y, FollowerZ);
                    bFollowerBlocked = SweepMarchActor(Follower, Retry, FollowerRotation, RetryHit, RetrySlides);
                    FollowerSlides += RetrySlides;
                }
            }
            else
            {
                Follower->SetActorLocationAndRotation(FollowerLocation, FollowerRotation, false, nullptr, ETeleportType::None);
            }
            Squad.MarchSlideCount += FollowerSlides;
            if (bFollowerBlocked)
            {
                ++Squad.MarchBlockedCount;
            }
        }
        // ---- 限频日志（每队每 5 秒一条；到终点也补一条便于验收）----
        if (bReachedEnd || (Now - Squad.LastMarchLogTime) >= MarchLogIntervalSeconds)
        {
            const float FacingDelta = FMath::Abs(FRotator::NormalizeAxis(HeadRotation.Yaw - HeadYaw));
            UE_LOG(LogTemp, Display, TEXT("[Squad] %s 行进：段 %d/%d，弧长 %.0f/%.0fcm，速度 %.0f，朝向差 %.0f°，碰撞[被挡 %d/滑动 %d/绕行 %d/跳过 %d/预检修 %d/预检未修 %d]"),
                *Squad.RouteName.ToString(), PathSegment + 1, FMath::Max(1, Squad.MarchPath.Num() - 1),
                Squad.MarchDistanceCm, Squad.MarchTotalLengthCm, Speed, FacingDelta,
                Squad.MarchBlockedCount, Squad.MarchSlideCount, Squad.MarchDetourCount, Squad.MarchSkipCount,
                Squad.MarchPathRepairCount, Squad.MarchPathUnrepairedCount);
            Squad.LastMarchLogTime = Now;
        }
    }
}
