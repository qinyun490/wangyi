// 系统：AI / 职责：巡逻行为树任务的实现——选点并把 PatrolTarget 写进黑板、移动到该点的移动任务默认参数 / 信号：无 / 方法：见头文件 / 依赖：见头文件
// 挂载场景：见头文件
#include "AI/RuinsPatrolTasks.h"
#include "AI/RuinsPatrolGuard.h"
#include "AI/RuinsPatrolPoint.h"
#include "AIController.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "NavigationSystem.h"

namespace
{
struct FPatrolMoveMemory : FBTMoveToTaskMemory
{
    FVector ProgressLocation;
    double LastProgressTime = 0.;
};
}

UBTTask_RuinsPatrolPoint::UBTTask_RuinsPatrolPoint()
{
    NodeName = TEXT("选择巡逻目标点");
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
    NodeName = TEXT("移向巡逻目标点");
    BlackboardKey.SelectedKeyName = TEXT("PatrolTarget");
    bAllowPartialPath = false;
    AcceptableRadius = 45.f;
    bObserveBlackboardValue = true;
    bNotifyTaskFinished = true;
    bNotifyTick = true;
    bTickIntervals = true;
}

uint16 UBTTask_RuinsMoveToPoint::GetInstanceMemorySize() const { return sizeof(FPatrolMoveMemory); }
void UBTTask_RuinsMoveToPoint::InitializeMemory(UBehaviorTreeComponent& Owner, uint8* Memory, EBTMemoryInit::Type Init) const
{
    InitializeNodeMemory<FPatrolMoveMemory>(Memory, Init);
}
void UBTTask_RuinsMoveToPoint::CleanupMemory(UBehaviorTreeComponent& Owner, uint8* Memory, EBTMemoryClear::Type Clear) const
{
    CleanupNodeMemory<FPatrolMoveMemory>(Memory, Clear);
}
EBTNodeResult::Type UBTTask_RuinsMoveToPoint::ExecuteTask(UBehaviorTreeComponent& Owner, uint8* Memory)
{
    const APawn* Pawn = Owner.GetAIOwner() ? Owner.GetAIOwner()->GetPawn() : nullptr;
    // A projected Move To without a navigation system can treat the world origin as its goal.
    if (!Pawn || !FNavigationSystem::GetCurrent<UNavigationSystemV1>(Pawn->GetWorld()))
        return EBTNodeResult::Failed;
    auto* Move = CastInstanceNodeMemory<FPatrolMoveMemory>(Memory);
    Move->ProgressLocation = Pawn->GetActorLocation();
    Move->LastProgressTime = Pawn->GetWorld()->GetTimeSeconds();
    SetNextTickTime(Memory, .25f);
    return Super::ExecuteTask(Owner, Memory);
}
void UBTTask_RuinsMoveToPoint::TickTask(UBehaviorTreeComponent& Owner, uint8* Memory, float DeltaSeconds)
{
    auto* Guard = Owner.GetAIOwner() ? Cast<ARuinsPatrolGuard>(Owner.GetAIOwner()->GetPawn()) : nullptr;
    auto* Move = CastInstanceNodeMemory<FPatrolMoveMemory>(Memory);
    if (Guard)
    {
        const double Now = Guard->GetWorld()->GetTimeSeconds();
        if (FVector::DistSquared(Guard->GetActorLocation(), Move->ProgressLocation) > FMath::Square(20.f))
        {
            Move->ProgressLocation = Guard->GetActorLocation();
            Move->LastProgressTime = Now;
        }
        if (Now - Move->LastProgressTime < FMath::Max(.5f, Guard->StuckSeconds))
        {
            SetNextTickTime(Memory, .25f);
            return;
        }
    }
    // Cancel this task's outstanding nav request before the selector retries another goal.
    Super::AbortTask(Owner, Memory);
    FinishLatentTask(Owner, EBTNodeResult::Failed);
}

void UBTTask_RuinsMoveToPoint::OnTaskFinished(UBehaviorTreeComponent& Owner, uint8* Memory, EBTNodeResult::Type Result)
{
    Super::OnTaskFinished(Owner, Memory, Result);
    auto* AI = Owner.GetAIOwner();
    auto* Guard = AI ? Cast<ARuinsPatrolGuard>(AI->GetPawn()) : nullptr;
    if (Guard && Result == EBTNodeResult::Failed && Owner.GetBlackboardComponent())
        Guard->RecordMoveFailure(GetSelectedBlackboardKey(), *Owner.GetBlackboardComponent());
    if (Guard && Result == EBTNodeResult::Succeeded) Guard->ClearMoveFailures();
}