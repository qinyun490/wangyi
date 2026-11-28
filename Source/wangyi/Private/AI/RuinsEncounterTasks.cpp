#include "AI/RuinsEncounterTasks.h"
#include "AI/RuinsPatrolGuard.h"
#include "AIController.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "NavigationSystem.h"
#include "NavigationPath.h"

namespace
{
ARuinsPatrolGuard* GuardOf(const UBehaviorTreeComponent& Tree)
{
    const auto* AI = Tree.GetAIOwner();
    return AI ? Cast<ARuinsPatrolGuard>(AI->GetPawn()) : nullptr;
}

ACombatCharacter* TargetOf(const UBehaviorTreeComponent& Tree)
{
    const auto* Board = Tree.GetBlackboardComponent();
    return Board ? Cast<ACombatCharacter>(Board->GetValueAsObject(TEXT("CombatTarget"))) : nullptr;
}

EBTNodeResult::Type TurnToTarget(UBehaviorTreeComponent& Tree, float DeltaSeconds)
{
    auto* Guard = GuardOf(Tree);
    const auto* Player = TargetOf(Tree);
    if (!Guard || !Player) return EBTNodeResult::Failed;
    const FVector LastSeen = Tree.GetBlackboardComponent()->GetValueAsVector(TEXT("LastSeenLocation"));
    const float Desired = (LastSeen - Guard->GetActorLocation()).Rotation().Yaw;
    const float Yaw = FMath::FixedTurn(Guard->GetActorRotation().Yaw, Desired, 450.f * DeltaSeconds);
    Guard->SetActorRotation(FRotator(0, Yaw, 0));
    return FMath::Abs(FMath::FindDeltaAngleDegrees(Yaw, Desired)) <= 5.f ? EBTNodeResult::Succeeded : EBTNodeResult::InProgress;
}
}

UBTService_RuinsSense::UBTService_RuinsSense()
{
    NodeName = TEXT("更新感知与射程");
    Interval = .12f;
    RandomDeviation = .015f;
    bCallTickOnSearchStart = true;
}

void UBTService_RuinsSense::TickNode(UBehaviorTreeComponent& Owner, uint8* Memory, float DeltaSeconds)
{
    Super::TickNode(Owner, Memory, DeltaSeconds);
    if (auto* Guard = GuardOf(Owner); Guard && Owner.GetBlackboardComponent())
        Guard->SenseEncounter(*Owner.GetBlackboardComponent(), DeltaSeconds);
}

EBTNodeResult::Type UBTTask_RuinsFindRetreat::ExecuteTask(UBehaviorTreeComponent& Owner, uint8* Memory)
{
    auto* Guard = GuardOf(Owner);
    const auto* Player = TargetOf(Owner);
    if (!Guard || !Player) return EBTNodeResult::Failed;
    auto* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(Guard->GetWorld());
    if (!Nav) return EBTNodeResult::Failed;
    const FVector Start = Guard->GetNavAgentLocation();
    const FVector FromPlayer = Start - Player->GetActorLocation();
    const FVector Away = FromPlayer.GetSafeNormal2D(UE_SMALL_NUMBER, -Guard->GetActorForwardVector());
    for (const float Angle : {0.f, 45.f, -45.f, 75.f, -75.f})
    {
        const FVector Candidate = Start + Away.RotateAngleAxis(Angle, FVector::UpVector)
            * FMath::Max(120.f, Guard->KeepDistance + 50.f - FromPlayer.Size2D());
        FNavLocation Goal;
        if (!Nav->ProjectPointToNavigation(Candidate, Goal, FVector(85,85,110), &Guard->GetNavAgentPropertiesRef()) ||
            FVector::Dist2D(Goal.Location, Player->GetActorLocation()) <= FromPlayer.Size2D() + 40.f) continue;
        const auto* Path = Nav->FindPathToLocationSynchronously(Guard, Start, Goal.Location, Guard);
        if (Path && Path->IsValid() && !Path->IsPartial())
        {
            Owner.GetBlackboardComponent()->SetValueAsVector(TEXT("RetreatLocation"), Goal.Location);
            return EBTNodeResult::Succeeded;
        }
    }
    Guard->RecordMoveFailure(TEXT("RetreatLocation"), *Owner.GetBlackboardComponent());
    return EBTNodeResult::Failed;
}

UBTTask_RuinsFaceTarget::UBTTask_RuinsFaceTarget()
{
    NodeName = TEXT("面向目标");
    bNotifyTick = true;
}
EBTNodeResult::Type UBTTask_RuinsFaceTarget::ExecuteTask(UBehaviorTreeComponent& Owner, uint8* Memory)
{
    return TurnToTarget(Owner, 0.f);
}
void UBTTask_RuinsFaceTarget::TickTask(UBehaviorTreeComponent& Owner, uint8* Memory, float DeltaSeconds)
{
    const auto Result = TurnToTarget(Owner, DeltaSeconds);
    if (Result != EBTNodeResult::InProgress) FinishLatentTask(Owner, Result);
}

UBTTask_RuinsStrike::UBTTask_RuinsStrike()
{
    NodeName = TEXT("执行本次攻击");
    bNotifyTick = true;
}
EBTNodeResult::Type UBTTask_RuinsStrike::ExecuteTask(UBehaviorTreeComponent& Owner, uint8* Memory)
{
    auto* Guard = GuardOf(Owner);
    return Guard && Guard->TryBeginStrike(TargetOf(Owner)) ? EBTNodeResult::InProgress : EBTNodeResult::Failed;
}
void UBTTask_RuinsStrike::TickTask(UBehaviorTreeComponent& Owner, uint8* Memory, float DeltaSeconds)
{
    auto* Guard = GuardOf(Owner);
    if (!Guard) { FinishLatentTask(Owner, EBTNodeResult::Failed); return; }
    if (Guard->TickStrike(TargetOf(Owner), DeltaSeconds))
    {
        Guard->EndStrike();
        Owner.GetBlackboardComponent()->SetValueAsBool(TEXT("StrikeReady"), false);
        FinishLatentTask(Owner, EBTNodeResult::Succeeded);
    }
}
EBTNodeResult::Type UBTTask_RuinsStrike::AbortTask(UBehaviorTreeComponent& Owner, uint8* Memory)
{
    if (auto* Guard = GuardOf(Owner)) Guard->EndStrike();
    return EBTNodeResult::Aborted;
}

EBTNodeResult::Type UBTTask_RuinsFinishReturn::ExecuteTask(UBehaviorTreeComponent& Owner, uint8* Memory)
{
    if (auto* Guard = GuardOf(Owner))
    {
        Guard->FinishReturn(*Owner.GetBlackboardComponent());
        return EBTNodeResult::Succeeded;
    }
    return EBTNodeResult::Failed;
}
