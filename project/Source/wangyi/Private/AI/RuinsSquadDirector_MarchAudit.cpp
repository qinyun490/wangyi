// 系统：刷怪 / 职责：边缘过境队"行进穿墙"运行中审计——每 0.5s 用成员实际胶囊复核当前位置 overlap 与上段位移扫掠，统计穿透/隧道（应为 0） / 信号：无 / 方法：AuditMarchOverlap / 依赖：ARuinsSquadDirector, AEnemyCharacter, UCapsuleComponent, UWorld
// 挂载场景：ARuinsSquadDirector::Tick 每帧调用（内部限频 0.5s）；只做只读查询，不移动/不修正任何 Actor。

#include "AI/RuinsSquadDirector.h"

#include "AI/EnemyCharacter.h"
#include "Components/CapsuleComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "EngineUtils.h"

namespace
{
    FCollisionObjectQueryParams MarchAuditObjects()
    {
        FCollisionObjectQueryParams Objects;
        Objects.AddObjectTypesToQuery(ECC_WorldStatic);
        Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
        return Objects;
    }

    bool MarchAuditShape(const AEnemyCharacter* Enemy, FCollisionShape& OutShape)
    {
        const UCapsuleComponent* Capsule = Enemy ? Enemy->GetCapsuleComponent() : nullptr;
        if (!Capsule) return false;
        OutShape = FCollisionShape::MakeCapsule(Capsule->GetScaledCapsuleRadius(), Capsule->GetScaledCapsuleHalfHeight());
        return true;
    }
}

void ARuinsSquadDirector::AuditMarchOverlap()
{
    UWorld* World = GetWorld();
    if (!World) return;
    const double Now = World->GetTimeSeconds();
    const bool bDue = (Now - LastMarchAuditTime >= 0.5);

    TArray<AActor*> IgnoredEnemies;
    for (TActorIterator<AEnemyCharacter> It(World); It; ++It)
    {
        if (IsValid(*It)) IgnoredEnemies.Add(*It);
    }
    const FCollisionObjectQueryParams Objects = MarchAuditObjects();

    for (const FSquad& Squad : Squads)
    {
        if (!Squad.bEdgeTransit) continue;
        for (const TWeakObjectPtr<AEnemyCharacter>& Member : Squad.Members)
        {
            AEnemyCharacter* Enemy = Member.Get();
            if (!IsValid(Enemy) || Enemy->Health <= 0.f || Enemy->IsDying()) continue;
            FCollisionShape Shape;
            if (!MarchAuditShape(Enemy, Shape)) continue;
            FCollisionQueryParams Params(SCENE_QUERY_STAT(RuinsSquadMarchAudit), false);
            Params.AddIgnoredActor(Enemy);
            Params.AddIgnoredActors(IgnoredEnemies);
            const FVector Location = Enemy->GetActorLocation();

            if (bDue)
            {
                ++MarchAuditChecks;
                if (World->OverlapAnyTestByObjectType(Location, FQuat::Identity, Objects, Shape, Params))
                {
                    ++MarchPenetrationCount;
                    if (Now - LastMarchAuditLogTime >= 5.0)
                    {
                        UE_LOG(LogTemp, Warning, TEXT("[Squad] 行进审计：穿透 %s loc=(%.0f,%.0f,%.0f)（累计 %d 次）"),
                            *Enemy->GetName(), Location.X, Location.Y, Location.Z, MarchPenetrationCount);
                    }
                }
            }

            // 隧道：每帧只比较"调度器直驱的相邻两帧"（0.05s 内一步是直线写入，不会把绕行的弧线误报成直线穿墙）。
            // 战斗期间（CharacterMovement 会拐弯）不跟踪、并清掉旧锚点，脱战回直驱后从新位置重新开始。
            if (!Enemy->IsSchedulerDriven())
            {
                MarchAuditLastLocations.Remove(Enemy);
                continue;
            }
            if (const FVector* Previous = MarchAuditLastLocations.Find(Enemy))
            {
                if (!Previous->Equals(Location, 1.f))
                {
                    FHitResult Hit;
                    if (World->SweepSingleByObjectType(Hit, *Previous, Location, FQuat::Identity, Objects, Shape, Params))
                    {
                        ++MarchTunnelCount;
                        if (Now - LastMarchAuditLogTime >= 5.0)
                        {
                            UE_LOG(LogTemp, Warning, TEXT("[Squad] 行进审计：隧道 %s prev=%s now=%s hit=%s（累计 %d 次）"),
                                *Enemy->GetName(), *Previous->ToCompactString(), *Location.ToCompactString(),
                                Hit.GetActor() ? *Hit.GetActor()->GetName() : TEXT("?"), MarchTunnelCount);
                        }
                    }
                }
            }
            MarchAuditLastLocations.Add(Enemy, Location);
        }
    }
    if (bDue) LastMarchAuditTime = Now;

    if (Now - LastMarchAuditLogTime >= 10.0)
    {
        LastMarchAuditLogTime = Now;
        UE_LOG(LogTemp, Display, TEXT("[Squad] 行进审计：胶囊检查 %d 次，穿透 %d，隧道 %d（只看边缘队；0 = 未发现穿墙）"),
            MarchAuditChecks, MarchPenetrationCount, MarchTunnelCount);
    }
    if (MarchAuditLastLocations.Num() > 256)
    {
        for (auto It = MarchAuditLastLocations.CreateIterator(); It; ++It)
        {
            if (!It.Key().IsValid()) It.RemoveCurrent();
        }
    }
}
