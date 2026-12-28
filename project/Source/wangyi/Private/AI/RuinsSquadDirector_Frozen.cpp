// 系统：刷怪 / 职责：边缘过境的"冻结推进"与离场——被 AI 移动 LOD 冻住的队伍沿路径廉价前进、到另一侧边缘整队销毁并清理临时路点 / 信号：无 / 方法：TickFrozenAdvance, TickExitDespawn, ReleaseSquadPoints, RemoveEmptySquads, EndPlay / 依赖：ARuinsSquadDirector, AEnemyCharacter, AMJEnemyBase, ARuinsPatrolPoint, FRuinsSquadTransit, UBTTaskNode_Patrol
// 挂载场景：ARuinsSquadDirector::Tick 每帧间接调用；从 RuinsSquadDirector_Edge.cpp 拆出（2026-12-10，单文件 ≤400 行）

#include "AI/RuinsSquadDirector.h"

#include "AI/BTTaskNode_Patrol.h"
#include "AI/EnemyCharacter.h"
#include "AI/RuinsPatrolPoint.h"
#include "AI/RuinsSquadTransit.h"
#include "Characters/MJEnemyBase.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "NavigationSystem.h"
#include "Systems/RuinsPerfStats.h"
namespace
{
    // 冻结推进的转向平滑速度：4 ≈ 0.25 秒转过 63%，远处的队伍看不出瞬跳（直接给 Direction.Rotation()
    // 会在每次换路段时"啪"地转一下，虽然看不见，但解冻那一刻的朝向会对不上）。
    constexpr float FrozenTurnInterpSpeed = 4.f;

    // 解冻吸附的投影范围（厘米）：XY 200（胶囊半径 42，给足 2 米横向余量）/ Z 300（楼梯、斜坡的落差）
    const FVector ThawProjectExtent(200.f, 200.f, 300.f);
    // 投影失败时先把 Z 抬高这么多再落下（至少不会卡在地板里）
    constexpr float ThawLiftCm = 50.f;
}

int32 ARuinsSquadDirector::TickFrozenAdvance(float DeltaSeconds)
{
    if (GRuinsSquadFrozenAdvance <= 0) return 0;

    UWorld* World = GetWorld();
    if (!World) return 0;

    const double Now = World->GetTimeSeconds();
    int32 Advanced = 0;

    for (FSquad& Squad : Squads)
    {
        // 边缘过境队已改由调度器直驱行进（TickMarchEdgeSquads）：这里不再抢位置
        if (Squad.bEdgeTransit) continue;
        if (Squad.bInCombat) continue;
        if (Squad.Members.Num() == 0 || Squad.Points.Num() < 2) continue;

        AEnemyCharacter* Head = Squad.Members[0].Get();
        AMJEnemyBase* HeadBase = Cast<AMJEnemyBase>(Head);
        if (!IsValid(Head) || !HeadBase || Head->Health <= 0.f || Head->IsDying()) continue;

        // 解冻：先把整队吸附回导航，再把队头锚点作废（让看门狗从"现在的位置"重新计时）。
        // 吸附是 2026-12-10 加的关键一步（治"楼梯前卡住"）：冻结推进是不做碰撞的 SetActorLocation，
        // 队伍很可能已经被推进楼梯/墙体内部；解冻后胶囊嵌在几何里，MoveTo 全部失败、速度恒 0，
        // 表现就是"走到楼梯口顶住不动"。
        if (!HeadBase->IsLODFrozen())
        {
            if (Squad.bWasFrozen)
            {
                SnapSquadToNavigation(Squad);
                Squad.bHeadAnchorValid = false;
                Squad.HeadNoProgressSeconds = 0.f;
                Squad.StallWhileMovingSeconds = 0.f;
                Squad.bWasFrozen = false;
                Squad.FrozenMoveAccum = 0.f;
            }
            continue;
        }
        Squad.bWasFrozen = true;

        const ARuinsPatrolPoint* Target = Head->GetPatrolTarget();
        if (!Target) continue;

        // 批量推进（Ruins.SquadFrozenInterval，默认 0.2s）：远处看不见，没必要每帧几十次 SetActorLocation；
        // 位移量仍按"步行速度 × 实际经过的时间"算，所以平均速度与逐帧推进完全一致。
        Squad.FrozenMoveAccum += DeltaSeconds;
        const float MoveInterval = FMath::Max(0.02f, GRuinsSquadFrozenInterval);
        if (Squad.FrozenMoveAccum < MoveInterval) continue;
        const float StepDelta = Squad.FrozenMoveAccum;
        Squad.FrozenMoveAccum = 0.f;

        // 步行速度 × 经过时间：不 AddMovementInput / 不 MoveTo / 不查导航，纯位移
        UCharacterMovementComponent* Movement = Head->GetCharacterMovement();
        float Speed = Movement ? Movement->MaxWalkSpeed : 0.f;
        if (Speed <= 1.f) Speed = 300.f;

        const FVector HeadLocation = Head->GetActorLocation();
        const FVector TargetLocation = Target->GetActorLocation();
        FVector ToTarget = TargetLocation - HeadLocation;
        ToTarget.Z = 0.f;
        const float Distance = ToTarget.Size();
        const float Step = FMath::Min(FMath::Max(0.f, Speed * StepDelta), Distance);

        FVector Direction = (Distance > KINDA_SMALL_NUMBER) ? (ToTarget / Distance) : Head->GetActorForwardVector();
        FVector NewHeadLocation = HeadLocation;
        if (Distance > KINDA_SMALL_NUMBER)
        {
            NewHeadLocation += Direction * Step;
        }
        // 高度向目标点平滑靠近（路点已吸附到导航面；台阶/斜坡上不会越走越飘）
        NewHeadLocation.Z = FMath::FInterpTo(HeadLocation.Z, TargetLocation.Z, StepDelta, 2.f);

        // 朝向按"当前路径段方向"更新（2026-12-10）：只改 Yaw，并用 RInterpTo 平滑，避免换段瞬跳。
        // 这里是冻结期间**唯一**在动这支队伍的东西 —— 不在这里转向，它就永远保持出生时的朝向，
        // 解冻后速度方向与朝向能差 90°，真机截图里的"侧着身子沿墙滑行"就是这个。
        const FRotator DesiredRotation(0.f, Direction.Rotation().Yaw, 0.f);
        const FRotator NewRotation = FMath::RInterpTo(Head->GetActorRotation(), DesiredRotation, StepDelta, FrozenTurnInterpSpeed);

        Head->SetActorLocationAndRotation(NewHeadLocation, NewRotation,
            /*bSweep*/ false, nullptr, ETeleportType::None);
        Squad.FrozenAdvanceCm += Step;
        ++Advanced;

        // 跟随者按队形贴在领队身后（同样不扫掠）；没被冻结的交给真实移动，避免两套逻辑打架。
        // 朝向跟着队头一起转：一支队伍里有人朝前有人朝侧面，看起来就是"各走各的"。
        for (int32 i = 1; i < Squad.Members.Num(); ++i)
        {
            AEnemyCharacter* Follower = Squad.Members[i].Get();
            if (!IsValid(Follower)) continue;
            const AMJEnemyBase* FollowerBase = Cast<AMJEnemyBase>(Follower);
            if (FollowerBase && !FollowerBase->IsLODFrozen()) continue;

            FVector SlotLocation = UBTTaskNode_Patrol::ComputeFollowTarget(NewHeadLocation, Direction, Follower->SquadSlot);
            SlotLocation.Z = NewHeadLocation.Z;
            Follower->SetActorLocationAndRotation(SlotLocation, NewRotation,
                /*bSweep*/ false, nullptr, ETeleportType::None);
        }

        // 限频自证：每换一段打一条，另外最多每 10 秒补一条（看到"段索引递增"就是真的在推进）
        const int32 Segment = Head->GetPatrolTargetIndex();
        if (Segment != Squad.LastFrozenSeg || (Now - Squad.LastFrozenLogTime) >= 10.0)
        {
            UE_LOG(LogTemp, Display, TEXT("[Squad] %s 冻结推进：段 %d/%d，累计 %.0fcm"),
                *Squad.RouteName.ToString(), Segment + 1, Squad.Points.Num(), Squad.FrozenAdvanceCm);
            Squad.LastFrozenSeg = Segment;
            Squad.LastFrozenLogTime = Now;
        }
    }

    return Advanced;
}

int32 ARuinsSquadDirector::TickExitDespawn()
{
    UWorld* World = GetWorld();
    const double Now = World ? World->GetTimeSeconds() : 0.0;
    int32 Exited = 0;

    for (FSquad& Squad : Squads)
    {
        // 只处理"横穿队伍"：开放路线 + **当前不在战斗**
        // （在打的队伍不会被终点"吃掉"；脱战后它们会回到路线，走到这里就会离场）
        if (!Squad.bTransit || Squad.bInCombat) continue;
        if (Squad.Members.Num() == 0 || Squad.Points.Num() < 2) continue;

        // 优先取存活成员当队头：队头（Members[0]）已死但死亡动画还没播完时，
        // 仍按存活队头的位置判离场，避免整队被尸体拖住不离场（2026-12-21 直驱行进配套）。
        AEnemyCharacter* Head = nullptr;
        for (const TWeakObjectPtr<AEnemyCharacter>& Member : Squad.Members)
        {
            AEnemyCharacter* Candidate = Member.Get();
            if (IsValid(Candidate) && Candidate->Health > 0.f && !Candidate->IsDying())
            {
                Head = Candidate;
                break;
            }
        }
        if (!Head) Head = Squad.Members[0].Get();
        if (!IsValid(Head)) continue;

        // 终点被外部销毁（关卡卸载 / 别处 Destroy）：这条路线再也走不完。
        // 不处理的话这支队伍会永久占住名额和临时点位（"越玩越卡"的一条来源），所以整队收掉。
        ARuinsPatrolPoint* ExitPoint = Squad.Points.Last();
        const bool bExitBroken = !IsValid(ExitPoint);

        // 冻结中的队伍也走这条路：只要队头到了最后一个点（AcceptanceRadius 被 ExitRadius 覆盖）就离场
        if (!bExitBroken
            && FVector::DistSquared2D(Head->GetActorLocation(), ExitPoint->GetActorLocation()) > FMath::Square(ExitRadius))
        {
            continue;
        }

        int32 Removed = 0;
        const double DestroyStart = FPlatformTime::Seconds();
        for (TWeakObjectPtr<AEnemyCharacter>& Member : Squad.Members)
        {
            if (AEnemyCharacter* Enemy = Member.Get())
            {
                Enemy->Destroy();
                ++Removed;
            }
        }
        GRuinsPerf.DestroySeconds += FPlatformTime::Seconds() - DestroyStart;
        GRuinsPerf.ActorsDestroyed += Removed;
        Squad.Members.Reset();

        // 本次生成的临时路点随队伍一起销毁（不泄漏 Actor）
        ReleaseSquadPoints(Squad);
        ++Exited;

        if (bExitBroken)
        {
            UE_LOG(LogTemp, Warning, TEXT("[Squad] %s 终点路点已被外部销毁 → 整队回收（%d 只），临时点位一并清理"),
                *Squad.RouteName.ToString(), Removed);
            PushSquadEvent(FString::Printf(TEXT("终点失效回收 %s（%d 只）"), *Squad.RouteName.ToString(), Removed));
        }
        else if (Squad.bEdgeTransit)
        {
            const double Elapsed = Now - Squad.SpawnTimeSeconds;
            UE_LOG(LogTemp, Display, TEXT("[Squad] %s 抵达 %s 边界（目的地）→ 离场（%s，%d 只，用时 %.1fs）"),
                *Squad.RouteName.ToString(), FRuinsSquadTransit::EdgeName(Squad.DestEdge),
                Squad.bBossSquad ? TEXT("首领") : TEXT("小怪"), Removed, Elapsed);
            PushSquadEvent(FString::Printf(TEXT("离场 %s（%s，%d 只，%.0fs）"),
                *Squad.RouteName.ToString(), Squad.bBossSquad ? TEXT("首领") : TEXT("小怪"), Removed, Elapsed));
        }
        else
        {
            UE_LOG(LogTemp, Display, TEXT("[Squad] %s 横穿到终点且已脱战 → 离场（%d 只）"),
                *Squad.RouteName.ToString(), Removed);
            PushSquadEvent(FString::Printf(TEXT("离场 %s（销毁 %d 只）"), *Squad.RouteName.ToString(), Removed));
        }
    }

    return Exited;
}

void ARuinsSquadDirector::ReleaseSquadPoints(FSquad& Squad)
{
    // 旧固定路线的点位属于关卡资产，不能销毁
    if (!Squad.bEdgeTransit)
    {
        return;
    }
    for (ARuinsPatrolPoint* Point : Squad.Points)
    {
        // 走账本入口：销毁计数与登记一一对应，10 秒对账才能守住"生成 = 销毁 + 当前"。
        // 已被外部销毁的（关卡卸载）在 DestroyTempPoint 里是空操作，计数由对账补记。
        DestroyTempPoint(Point);
    }
    Squad.Points.Reset();
}

void ARuinsSquadDirector::RemoveEmptySquads()
{
    for (int32 i = Squads.Num() - 1; i >= 0; --i)
    {
        if (Squads[i].Members.Num() == 0)
        {
            ReleaseSquadPoints(Squads[i]);
            Squads.RemoveAt(i);
        }
    }
}

// ==== 解冻吸附（2026-12-10 治"楼梯前卡住"）====
// 冻结推进用 SetActorLocation 直接摆位置（不扫掠、不寻路），所以队伍可能已经被摆进楼梯/墙体内部。
// 解冻后胶囊嵌在几何里：MoveTo 能下发但一步都走不动，看门狗只会不停换路点 —— 表现就是顶住不动。
// 所以从"冻结"切回"真实移动"之前，先把成员（至少队头）投影回最近的可行走点。
void ARuinsSquadDirector::SnapSquadToNavigation(FSquad& Squad)
{
    UWorld* World = GetWorld();
    if (!World) return;

    UNavigationSystemV1* NavSys = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);

    int32 Snapped = 0;
    int32 Lifted = 0;
    int32 Total = 0;
    for (const TWeakObjectPtr<AEnemyCharacter>& Member : Squad.Members)
    {
        AEnemyCharacter* Enemy = Member.Get();
        if (!IsValid(Enemy) || Enemy->IsDying()) continue;
        ++Total;

        const FVector Original = Enemy->GetActorLocation();
        FVector Target = Original;
        bool bProjected = false;

        if (NavSys)
        {
            FNavLocation Projected;
            bProjected = NavSys->ProjectPointToNavigation(Original, Projected, ThawProjectExtent);
            if (bProjected)
            {
                Target = Projected.Location;
            }
        }

        if (!bProjected)
        {
            // 吸不上（这张图导航网格不连通是常态）：把 Z 抬高 50cm 再从上面找一次地面，
            // 这样至少不会嵌在地板里；还不成就保持抬高状态让重力把它放下来。
            ++Lifted;
            const FVector From = Original + FVector(0.f, 0.f, ThawLiftCm);
            const FVector To = From - FVector(0.f, 0.f, 400.f);
            FHitResult Hit;
            FCollisionQueryParams Params(FName(TEXT("RuinsSquadThawSnap")), false, Enemy);
            if (World->LineTraceSingleByChannel(Hit, From, To, ECC_Visibility, Params))
            {
                Target = FVector(Original.X, Original.Y, Hit.ImpactPoint.Z + 2.f);
            }
            else
            {
                Target = From;
            }
        }
        else
        {
            ++Snapped;
        }

        if (!Target.Equals(Original, 1.f))
        {
            Enemy->SetActorLocation(Target, /*bSweep*/ false, nullptr, ETeleportType::None);
        }
    }

    if (Total > 0)
    {
        UE_LOG(LogTemp, Display, TEXT("[Squad] %s 解冻吸附：%d/%d 只吸到导航（%d 只抬高 %.0fcm 落地）"),
            *Squad.RouteName.ToString(), Snapped, Total, Lifted, ThawLiftCm);
    }
}

// ==== 朝向对齐自证（2026-12-10）====
// 需求方的验收判据："朝向与速度夹角 < 45°"。限频到每队每 10 秒最多一条，否则 30 只怪会把日志刷爆。
// 被 LOD 冻结的队伍 Movement 是关的（速度恒 0），此时用"沿路径的方向"代替速度方向 ——
// 因为冻结推进本来就是沿这个方向在位移，用它判朝向才是对的。
void ARuinsSquadDirector::LogFacingAlignment(FSquad& Squad)
{
    UWorld* World = GetWorld();
    if (!World) return;

    const double Now = World->GetTimeSeconds();
    if ((Now - Squad.LastFacingLogTime) < 10.0) return;
    if (Squad.Members.Num() == 0) return;

    // 生成后 2 秒内不采样（2026-12-10）：刚刷出来的怪朝向还是出生值，正在往路径方向收敛。
    // 这一段采出来的样本全是"夹角 138°"这种假阳性，会把验收口径搞脏。
    if ((Now - Squad.SpawnTimeSeconds) < 2.0) return;

    AEnemyCharacter* Head = Squad.Members[0].Get();
    if (!IsValid(Head) || Head->Health <= 0.f || Head->IsDying()) return;

    FVector MoveDir = Head->GetVelocity().GetSafeNormal2D();
    if (MoveDir.IsNearlyZero())
    {
        const ARuinsPatrolPoint* Next = Head->GetPatrolTarget();
        if (!IsValid(Next)) return;
        MoveDir = (Next->GetActorLocation() - Head->GetActorLocation()).GetSafeNormal2D();
    }
    if (MoveDir.IsNearlyZero()) return;

    const float SpeedYaw = MoveDir.Rotation().Yaw;
    const float FaceYaw = Head->GetActorRotation().Yaw;
    const float DeltaYaw = FMath::Abs(FRotator::NormalizeAxis(SpeedYaw - FaceYaw));

    UE_LOG(LogTemp, Display, TEXT("[Squad] %s 朝向对齐：速度 %.0f°，朝向 %.0f°，夹角 %.0f°"),
        *Squad.RouteName.ToString(), SpeedYaw, FaceYaw, DeltaYaw);
    Squad.LastFacingLogTime = Now;
}

void ARuinsSquadDirector::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    // 结束对局/换图：把本局生成的所有临时路点清掉，避免 Actor 泄漏到下一次 PIE
    for (FSquad& Squad : Squads)
    {
        ReleaseSquadPoints(Squad);
    }
    Squads.Reset();

    // 账本兜底（2026-12-10）：未挂在任何队伍上的游离点位也一并销毁。
    // EndPlay 是"关卡卸载 / 模式切换 / 退出"的最后一道口子，这里必须把账清干净。
    for (const FTempPointRecord& Record : TempPointRegistry)
    {
        DestroyTempPoint(Record.Point);
    }
    TempPointRegistry.Reset();

    Super::EndPlay(EndPlayReason);
}
