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
#include "Systems/RuinsPerfStats.h"
int32 ARuinsSquadDirector::TickFrozenAdvance(float DeltaSeconds)
{
    if (GRuinsSquadFrozenAdvance <= 0) return 0;

    UWorld* World = GetWorld();
    if (!World) return 0;

    const double Now = World->GetTimeSeconds();
    int32 Advanced = 0;

    for (FSquad& Squad : Squads)
    {
        if (!Squad.bEdgeTransit || Squad.bInCombat) continue;
        if (Squad.Members.Num() == 0 || Squad.Points.Num() < 2) continue;

        AEnemyCharacter* Head = Squad.Members[0].Get();
        AMJEnemyBase* HeadBase = Cast<AMJEnemyBase>(Head);
        if (!IsValid(Head) || !HeadBase || Head->Health <= 0.f || Head->IsDying()) continue;

        // 解冻：把队头锚点作废，让看门狗从"现在的位置"重新计时（避免解冻瞬间弹回旧位置）
        if (!HeadBase->IsLODFrozen())
        {
            if (Squad.bWasFrozen)
            {
                Squad.bHeadAnchorValid = false;
                Squad.HeadNoProgressSeconds = 0.f;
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

        Head->SetActorLocationAndRotation(NewHeadLocation, Direction.Rotation(),
            /*bSweep*/ false, nullptr, ETeleportType::None);
        Squad.FrozenAdvanceCm += Step;
        ++Advanced;

        // 跟随者按队形贴在领队身后（同样不扫掠）；没被冻结的交给真实移动，避免两套逻辑打架
        for (int32 i = 1; i < Squad.Members.Num(); ++i)
        {
            AEnemyCharacter* Follower = Squad.Members[i].Get();
            if (!IsValid(Follower)) continue;
            const AMJEnemyBase* FollowerBase = Cast<AMJEnemyBase>(Follower);
            if (FollowerBase && !FollowerBase->IsLODFrozen()) continue;

            FVector SlotLocation = UBTTaskNode_Patrol::ComputeFollowTarget(NewHeadLocation, Direction, Follower->SquadSlot);
            SlotLocation.Z = NewHeadLocation.Z;
            Follower->SetActorLocation(SlotLocation, /*bSweep*/ false, nullptr, ETeleportType::None);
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

        AEnemyCharacter* Head = Squad.Members[0].Get();
        ARuinsPatrolPoint* ExitPoint = Squad.Points.Last();
        if (!IsValid(Head) || !IsValid(ExitPoint)) continue;

        // 冻结中的队伍也走这条路：只要队头到了最后一个点（AcceptanceRadius 被 ExitRadius 覆盖）就离场
        if (FVector::DistSquared2D(Head->GetActorLocation(), ExitPoint->GetActorLocation()) > FMath::Square(ExitRadius))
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

        if (Squad.bEdgeTransit)
        {
            const double Elapsed = Now - Squad.SpawnTimeSeconds;
            UE_LOG(LogTemp, Display, TEXT("[Squad] %s 抵达 %s 边缘 → 离场（%d 只，用时 %.1fs）"),
                *Squad.RouteName.ToString(), FRuinsSquadTransit::EdgeName(Squad.DestEdge), Removed, Elapsed);
            PushSquadEvent(FString::Printf(TEXT("离场 %s（%d 只，%.0fs）"),
                *Squad.RouteName.ToString(), Removed, Elapsed));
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
        if (IsValid(Point)) Point->Destroy();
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

void ARuinsSquadDirector::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    // 结束对局/换图：把本局生成的所有临时路点清掉，避免 Actor 泄漏到下一次 PIE
    for (FSquad& Squad : Squads)
    {
        ReleaseSquadPoints(Squad);
    }
    Squads.Reset();
    Super::EndPlay(EndPlayReason);
}
