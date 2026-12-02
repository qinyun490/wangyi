// 系统：AI / 职责：巡逻行为树任务的实现——选点并把 PatrolTarget 写进黑板、移动到该点的移动任务默认参数 / 信号：无 / 方法：见头文件 / 依赖：见头文件
// 挂载场景：见头文件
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
    // 2026-12-02：巡逻点逻辑已上提到 AEnemyCharacter，所以这里不再只认守卫，
    // 5 种怪（AMJEnemy_*）也能用 BT_RuinsPatrol 沿同一条路点路线巡逻。
    auto* Guard = AI ? Cast<AEnemyCharacter>(AI->GetPawn()) : nullptr;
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
