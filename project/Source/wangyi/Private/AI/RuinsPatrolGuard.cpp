// 系统：AI / 职责：遗迹巡逻守卫的实现——Populate 按路线批量刷守卫、守卫沿路点推进并让行走动画速率跟随移速 / 信号：无 / 方法：见头文件 / 依赖：见头文件
// 挂载场景：见头文件
#include "AI/RuinsPatrolGuard.h"
#include "AI/RuinsPatrolPoint.h"
#include "AIController.h"
#include "Animation/AnimSequence.h"
#include "BehaviorTree/BehaviorTree.h"
#include "Components/CapsuleComponent.h"
#include "Engine/Level.h"
#include "GameFramework/CharacterMovementComponent.h"

ARuinsPatrolGuard::ARuinsPatrolGuard()
{
    AIControllerClass = AAIController::StaticClass();
    AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;
    bUseControllerRotationYaw = false;
    GetCharacterMovement()->bOrientRotationToMovement = true;
    GetCharacterMovement()->RotationRate.Yaw = 240;
    GetCharacterMovement()->MaxWalkSpeed = 145;
    GetMesh()->SetRelativeLocation(FVector(0,0,-GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight()));
}

void ARuinsPatrolGuard::BeginPlay()
{
    Super::BeginPlay();
    if (MonsterMesh) GetMesh()->SetSkeletalMesh(MonsterMesh);
    if (WalkAnimation) GetMesh()->PlayAnimation(WalkAnimation, true);
}

void ARuinsPatrolGuard::Populate(ULevel* Level, TSubclassOf<ARuinsPatrolGuard> GuardClass)
{
    if (!GuardClass) return;
    TMap<FName,TArray<ARuinsPatrolPoint*>> Routes;
    for (AActor* Actor : Level->Actors)
        if (auto* Point = Cast<ARuinsPatrolPoint>(Actor); Point && !Point->Route.IsNone())
            Routes.FindOrAdd(Point->Route).Add(Point);

    int32 Started = 0;
    for (auto& Pair : Routes)
    {
        auto& Points = Pair.Value;
        Points.Sort([](const ARuinsPatrolPoint& A,const ARuinsPatrolPoint& B){ return A.Order < B.Order; });
        if (Points.Num()<2) continue;
        const auto* First = Points[0];
        for (int32 Slot=0; Slot<First->GuardCount; ++Slot)
        {
            const int32 Start = First->bClosedLoop ? Slot*Points.Num()/First->GuardCount : (Points.Num()-1)/2;
            for (int32 Attempt=0; Attempt<Points.Num(); ++Attempt)
            {
                int32 Index = (Start+Attempt)%Points.Num();
                FVector Location = Points[Index]->GetActorLocation();
                Location.Z += GuardClass.GetDefaultObject()->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()+2;
                FActorSpawnParameters Params;
                Params.OverrideLevel = Level;
                Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButDontSpawnIfColliding;
                auto* Guard = Level->GetWorld()->SpawnActor<ARuinsPatrolGuard>(GuardClass,Location,FRotator::ZeroRotator,Params);
                if (!Guard) continue;
                for (auto* P : Points) Guard->Points.Add(P);
                Guard->NextPoint = Index;
                Guard->AdvancePatrolTarget();
                if (auto* AI = Cast<AAIController>(Guard->GetController()); AI && Guard->PatrolTree && AI->RunBehaviorTree(Guard->PatrolTree))
                    ++Started;
                break;
            }
        }
    }
    UE_LOG(LogTemp, Display, TEXT("Patrol trees started: %d, routes: %d, level: %s"), Started,Routes.Num(),*Level->GetName());
}

ARuinsPatrolPoint* ARuinsPatrolGuard::GetPatrolTarget() const
{
    return Points.IsValidIndex(NextPoint) ? Points[NextPoint].Get() : nullptr;
}

void ARuinsPatrolGuard::AdvancePatrolTarget()
{
    if (Points.Num()<2) return;
    if (!Points[0]->bClosedLoop)
    {
        if (NextPoint == 0) Direction = 1;
        if (NextPoint == Points.Num()-1) Direction = -1;
    }
    NextPoint = (NextPoint+Direction+Points.Num())%Points.Num();
}

void ARuinsPatrolGuard::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    GetMesh()->SetPlayRate(FMath::Clamp(GetVelocity().Size2D()/145.f,0.f,1.5f));
}
