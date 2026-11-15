#include "AI/RuinsPatrolTasks.h"
#include "AI/RuinsPatrolGuard.h"
#include "AI/RuinsPatrolPoint.h"
#include "AIController.h"
#include "BehaviorTree/BlackboardComponent.h"

UBTTask_RuinsPatrolPoint::UBTTask_RuinsPatrolPoint()
{
    NodeName = TEXT("Select Patrol TargetPoint");
}
EBTNodeResult::Type UBTTask_RuinsPatrolPoint::ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory)
{
    auto* AI = OwnerComp.GetAIOwner();
    auto* Guard = AI ? Cast<ARuinsPatrolGuard>(AI->GetPawn()) : nullptr;
    auto* BB = OwnerComp.GetBlackboardComponent();
    if (!Guard || !BB || !IsValid(Guard->GetPatrolTarget())) return EBTNodeResult::Failed;
    if (bAdvanceAfterArrival)
    {
        UE_LOG(LogTemp, VeryVerbose, TEXT("Patrol arrived: %s %s %d"), *Guard->GetName(),
            *Guard->GetPatrolTarget()->Route.ToString(), Guard->GetPatrolTarget()->Order);
        Guard->AdvancePatrolTarget();
    }
    BB->SetValueAsObject(TEXT("PatrolTarget"), Guard->GetPatrolTarget());
    return EBTNodeResult::Succeeded;
}
UBTTask_RuinsMoveToPoint::UBTTask_RuinsMoveToPoint()
{
    NodeName = TEXT("Move To PatrolTarget");
    BlackboardKey.SelectedKeyName = TEXT("PatrolTarget");
    bAllowPartialPath = false;
    AcceptableRadius = 45.f;
}
