// 系统：刷怪 / 职责：边缘过境队的"调度器直驱行进"——非战斗时沿 Squad.Points 折线按累计弧长推进队头并排好队形（不寻路/不 MoveTo/不走 CharacterMovement）；位置写入一律走候选方向胶囊扫掠（不穿墙、候选点贴地、忽略同类怪），弧长按实际前向投影与落点最近弧长取大提交，被挡原地不动 / 信号：无 / 方法：TickMarchEdgeSquads / 依赖：ARuinsSquadDirector, AEnemyCharacter, ARuinsPatrolPoint, UCharacterMovementComponent

#include "AI/RuinsSquadDirector.h"
#include "AI/EnemyCharacter.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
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
    TEXT("边缘队直驱行进碰撞（1=多方向绕行，默认；0=只试正前方单次扫掠，性能基线——仍做扫掠+写前复核，绝不关碰撞）"),
    ECVF_Default);

namespace
{
    // 行进限频日志间隔（秒，需求口径 5~10 秒）
    constexpr double MarchLogIntervalSeconds = 5.0;
    // 朝向平滑速度（需求口径 4~8/s）
    constexpr float MarchTurnInterpSpeed = 8.f;
    // 胶囊中心相对路径点（脚底/导航面）的抬高余量：与生成时 HalfHeight + 2 一致
    constexpr float MarchGroundClearanceCm = 2.f;
    constexpr float MarchStuckRecycleSeconds = 3.f;   // 连续全方向被挡超过此时长（秒）→ 回收本队
    // 路径弧长/退化段判定
    constexpr float MarchEpsilon = 0.01f;
    // 跟随者每拍最多补位 1m（同样走胶囊扫掠验证，不瞬移）
    constexpr float MarchFollowerMaxStepCm = 100.f;

    float SegmentLength2D(const FVector& A, const FVector& B)
    {
        return FVector::Dist2D(A, B);
    }

    /** 清掉"连续被挡"的瞬时状态（进出战斗、重新进入直驱时调用；累计计数保留给日志） */
    void ResetMarchCollision(ARuinsSquadDirector::FSquad& Squad)
    {
        Squad.MarchStallSeconds = 0.f;
        Squad.MarchSteerAngleDeg = 0.f;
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
    if (GRuinsSquadMarchSweep <= 0.f)
    {
        static bool bSweepZeroWarned = false;
        if (!bSweepZeroWarned)
        {
            bSweepZeroWarned = true;
            UE_LOG(LogTemp, Warning, TEXT("[Squad] Ruins.SquadMarchSweep=0：只试正前方单次扫掠（仍做扫掠+写前复核，不会关碰撞）"));
        }
    }
    // 2026-12-24：怪物部位碰撞体是 WorldDynamic，同伴会互相算成"被挡"（0° 被挡按打点 ~25%）→ 统一忽略同类，只把地图几何当墙
    // 2026-12-30 性能：名单按 AEnemyCharacter 注册表版本号缓存（GetMarchIgnoredEnemies），不再每帧 TActorIterator 全场景。
    const TArray<AActor*>& IgnoredEnemies = GetMarchIgnoredEnemies(World);

    for (FSquad& Squad : Squads)
    {
        if (!Squad.bEdgeTransit || Squad.Members.Num() == 0 || Squad.Points.Num() < 2)
        {
            continue;
        }

        // ---- 逐成员独立（2026-12-24 需求）：谁自己感知到玩家（CurrentEnemy 有效）谁交回真实移动去战斗，
        //      没发现的成员继续由调度器沿编队行进；不再"一怪发现 → 全队解除直驱按跟随领队走过来"。----
        bool bAnyToggle = false;
        for (const TWeakObjectPtr<AEnemyCharacter>& Member : Squad.Members)
        {
            AEnemyCharacter* Enemy = Member.Get();
            if (!IsValid(Enemy) || Enemy->Health <= 0.f || Enemy->IsDying())
            {
                continue;
            }
            const bool bMemberCombat = Enemy->CurrentEnemy.IsValid();
            if (bMemberCombat == Enemy->IsSchedulerDriven())
            {
                Enemy->SetSchedulerDriven(!bMemberCombat);   // 战斗→交给 BT；脱战→交回调度器行进
                bAnyToggle = true;
            }
        }
        if (bAnyToggle)
        {
            Squad.bMarchReanchor = true;   // 成员切换归属（尤其队头进/脱战）→ 按当前队头位置重锚弧长
            Squad.MarchAccum = 0.f;
            Squad.bHeadAnchorValid = false;
            Squad.HeadNoProgressSeconds = 0.f;
            Squad.StallWhileMovingSeconds = 0.f;
            ResetMarchCollision(Squad);
        }

        // ---- 挑行军队头：Members[0] 优先；若已死/濒死/已发现目标（在打）则顺延到第一个存活且未交战的成员 ----
        int32 HeadIndex = INDEX_NONE;
        for (int32 i = 0; i < Squad.Members.Num(); ++i)
        {
            const AEnemyCharacter* Candidate = Squad.Members[i].Get();
            if (IsValid(Candidate) && Candidate->Health > 0.f && !Candidate->IsDying()
                && !Candidate->CurrentEnemy.IsValid())
            {
                HeadIndex = i;
                break;
            }
        }
        if (HeadIndex == INDEX_NONE)
        {
            Squad.bMarchDriving = false;   // 全队都在各自交战：暂无编队行进（脱战者下一拍自会重新加入）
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

        // ---- 进入直驱：成员驱动归属已在上面逐成员切换；这里只重置队头锚点/节流状态 ----
        if (!Squad.bMarchDriving)
        {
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

        // 先算"本拍最多走多远"的候选弧长/路径点（提交与否由实际移动决定）
        float TentativeDistance = Squad.MarchDistanceCm;
        FVector PathLocation = FVector::ZeroVector;
        FVector PathDirection = FVector::ZeroVector;
        int32 PathSegment = 0;
        AdvanceAlongPath(Squad.MarchPath, Speed * StepDelta, TentativeDistance,
            PathLocation, PathDirection, PathSegment);

        // ---- 队头：沿路径位置 + 面朝当前段方向（平滑插值，只改 Yaw）----
        const float HeadZ = PathLocation.Z + CapsuleHalfHeight(Head) + MarchGroundClearanceCm;
        const FVector HeadTarget(PathLocation.X, PathLocation.Y, HeadZ);
        const float HeadYaw = DirectionYaw(PathDirection, Head->GetActorRotation().Yaw);
        const FRotator HeadRotation = FMath::RInterpTo(Head->GetActorRotation(),
            FRotator(0.f, HeadYaw, 0.f), StepDelta, MarchTurnInterpSpeed);

        auto Absorb = [&Squad](const FMarchSteerResult& SteerResult)
        {
            Squad.MarchRejectedWriteCount += SteerResult.RejectedWrites;
            if (SteerResult.bDirectBlocked)
            {
                ++Squad.MarchBlockedCount;
            }
            if (SteerResult.bMoved && !FMath::IsNearlyZero(SteerResult.AngleDeg, 0.01f))
            {
                ++Squad.MarchSteerCount;
            }
            if (SteerResult.bEscaped)
            {
                ++Squad.MarchEscapeCount;
            }
            if (SteerResult.bBlocked)
            {
                ++Squad.MarchStuckCount;
            }
        };

        {
            // 2026-12-30：即使 Ruins.SquadMarchSweep=0（性能基线）也只写经过扫掠+写前复核的位置，不再有无校验写入。
            const bool bStraightOnly = GRuinsSquadMarchSweep <= 0.f;
            const FVector HeadBefore = Head->GetActorLocation();
            const FMarchSteerResult HeadSteer = SteerMarchActor(Head, HeadTarget, Speed * StepDelta,
                HeadRotation, Squad.MarchSteerAngleDeg, &IgnoredEnemies, bStraightOnly);
            Absorb(HeadSteer);
            if (HeadSteer.bMoved)
            {
                Squad.MarchSteerAngleDeg = HeadSteer.AngleDeg;   // 记住本次偏角，下一拍优先沿用
            }
            if (HeadSteer.bBlocked)
            {
                Squad.MarchStallSeconds += StepDelta;
            }
            else if (HeadSteer.bMoved)
            {
                Squad.MarchStallSeconds = 0.f;
            }
            // 弧长提交：投影与「落点最近弧长」取大（受 Speed×Δt 限速）；只按投影会把队头卡在"到达目标但弧长不动"的死点
            const FVector HeadAfter = Head->GetActorLocation();
            const float ForwardCommit = CommitMarchAdvance(HeadAfter - HeadBefore, PathDirection, Speed * StepDelta);
            const float NearestArc = ClosestDistanceAlongPath(Squad.MarchPath, HeadAfter);
            const float PositionalCommit = FMath::Clamp(NearestArc - Squad.MarchDistanceCm, 0.f, Speed * StepDelta);
            Squad.MarchDistanceCm = FMath::Min(Squad.MarchTotalLengthCm, Squad.MarchDistanceCm + FMath::Max(ForwardCommit, PositionalCommit));
        }

        // 卡死兜底（2026-12-24）：连续所有候选方向被挡 ≥ 3 秒（被卡在死角，绕不出去）→ 回收整队，
        // 不穿墙、也不永久占住名额/临时点位（RemoveEmptySquads 随后移除 FSquad 条目）。
        if (Squad.MarchStallSeconds >= MarchStuckRecycleSeconds)
        {
            int32 Removed = 0;
            for (TWeakObjectPtr<AEnemyCharacter>& Member : Squad.Members)
            {
                if (AEnemyCharacter* Enemy = Member.Get())
                {
                    Enemy->Destroy();
                    ++Removed;
                }
            }
            Squad.Members.Reset();
            ReleaseSquadPoints(Squad);
            UE_LOG(LogTemp, Display, TEXT("[Squad] %s 连续被挡 %.1fs 走不出去 → 卡死回收（%d 只）"),
                *Squad.RouteName.ToString(), Squad.MarchStallSeconds, Removed);
            PushSquadEvent(FString::Printf(TEXT("卡死回收 %s（%d 只）"), *Squad.RouteName.ToString(), Removed));
            continue;
        }

        // 同步路点进度（日志/脱战后回退用）：当前段 i 的目标就是下一点 i+1
        const int32 NextPointIndex = FMath::Min(PathSegment + 1, Squad.MarchPath.Num() - 1);
        if (Head->GetPatrolTargetIndex() != NextPointIndex)
        {
            Head->SetPatrolTargetIndex(NextPointIndex);
        }

        // ---- 跟随者：沿路径弧长回退 + 左右交错成两列（2026-12-23 放宽队形：纵向 2.6m、横向 1.1m）----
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
            if (Follower->CurrentEnemy.IsValid())
            {
                continue;   // 已自己发现玩家 → 由 BT 作战，不参与编队摆位
            }
            const int32 Slot = FMath::Max(1, Follower->SquadSlot);
            // 个体化：每只按自身唯一 ID 取稳定的纵距/横偏/摆动相位/转向速率
            const uint32 Seed = static_cast<uint32>(Follower->GetUniqueID());
            const float GapJitter = static_cast<float>((Seed * 2654435761u >> 8) % 160u);
            const float LatJitter = 90.f + static_cast<float>((Seed * 40503u >> 5) % 120u);
            const float Phase = static_cast<float>(Seed % 6283u) * 0.001f;
            const float SlowT = static_cast<float>(Now);
            const float FollowerDistance = Squad.MarchDistanceCm - static_cast<float>(Slot) * 300.f
                - GapJitter + FMath::Sin(SlowT * 1.1f + Phase) * 18.f;
            FVector FollowerDirection = FVector::ZeroVector;
            int32 FollowerSegment = 0;
            const FVector PathLineLocation = SamplePathAtDistance(Squad.MarchPath, FollowerDistance,
                FollowerDirection, FollowerSegment);
            const FVector FacingDir = FollowerDirection.IsNearlyZero() ? PathDirection : FollowerDirection;
            const FVector FlatFace(FacingDir.X, FacingDir.Y, 0.f);
            FVector LateralOffset = FVector::ZeroVector;
            if (!FlatFace.IsNearlyZero())
            {
                const float Side = (Slot & 1) ? 1.f : -1.f;
                const float Sway = FMath::Sin(SlowT * 1.7f + Phase * 1.3f) * 22.f;
                LateralOffset = FVector(-FlatFace.Y, FlatFace.X, 0.f).GetSafeNormal() * (Side * LatJitter + Sway);
            }
            const float FollowerZ = PathLineLocation.Z + CapsuleHalfHeight(Follower) + MarchGroundClearanceCm;
            const FVector PathLineTarget(PathLineLocation.X, PathLineLocation.Y, FollowerZ);
            const FVector FormationTarget = PathLineTarget + LateralOffset;
            const float OwnYawOffset = (static_cast<float>(Seed % 11u) - 5.f) * 1.6f;
            const float FollowerYaw = DirectionYaw(FacingDir, HeadYaw) + OwnYawOffset;
            const FRotator FollowerRotation = FMath::RInterpTo(Follower->GetActorRotation(),
                FRotator(0.f, FollowerYaw, 0.f), StepDelta, 6.f + static_cast<float>(Seed % 5u));

            {
                // 落点必须先在自由空间：被占就把横偏逐步缩到 0（退回路径线）；路径线也被挡就只朝路径线方向 steer 小步
                FVector ChosenTarget = FormationTarget;
                bool bTargetFree = IsMarchCapsuleFree(World, ChosenTarget, Follower, &IgnoredEnemies);
                if (!bTargetFree)
                {
                    ChosenTarget = PathLineTarget;   // 组形落点被占 → 退回路径线（最多 2 次 overlap，别每拍试 5 次）
                    bTargetFree = IsMarchCapsuleFree(World, ChosenTarget, Follower, &IgnoredEnemies);
                }
                const FVector SteerTarget = bTargetFree ? ChosenTarget : PathLineTarget;
                const float FollowerMaxStep = FMath::Max(MarchFollowerMaxStepCm, Speed * StepDelta);
                const FMarchSteerResult FollowerSteer = SteerMarchActor(Follower, SteerTarget,
                    FollowerMaxStep, FollowerRotation, 0.f, &IgnoredEnemies, GRuinsSquadMarchSweep <= 0.f);
                Absorb(FollowerSteer);
            }
        }
        // ---- 限频日志（每队每 5 秒一条；到终点也补一条便于验收）----
        const bool bAtEnd = Squad.MarchDistanceCm >= Squad.MarchTotalLengthCm - 0.5f;
        if (bAtEnd || (Now - Squad.LastMarchLogTime) >= MarchLogIntervalSeconds)
        {
            const float FacingDelta = FMath::Abs(FRotator::NormalizeAxis(HeadRotation.Yaw - HeadYaw));
            UE_LOG(LogTemp, Display, TEXT("[Squad] %s 行进：段 %d/%d，弧长 %.0f/%.0fcm，速度 %.0f，朝向差 %.0f°，停滞 %.1fs，碰撞[被挡 %d/绕行 %d/弹开 %d/卡死 %d/拒绝写入 %d/预检修 %d/预检未修 %d]"),
                *Squad.RouteName.ToString(), PathSegment + 1, FMath::Max(1, Squad.MarchPath.Num() - 1),
                Squad.MarchDistanceCm, Squad.MarchTotalLengthCm, Speed, FacingDelta, Squad.MarchStallSeconds,
                Squad.MarchBlockedCount, Squad.MarchSteerCount, Squad.MarchEscapeCount, Squad.MarchStuckCount,
                Squad.MarchRejectedWriteCount, Squad.MarchPathRepairCount, Squad.MarchPathUnrepairedCount);
            Squad.LastMarchLogTime = Now;
        }
    }
}
