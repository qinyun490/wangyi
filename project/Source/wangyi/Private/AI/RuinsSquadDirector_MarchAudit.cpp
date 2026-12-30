// 系统：刷怪 / 职责：边缘过境队"行进穿墙"运行中审计——按间隔用成员实际胶囊复核当前位置 overlap、单段位移超过胶囊直径才扫掠复核，统计穿透/隧道（应为 0） / 信号：无 / 方法：AuditMarchOverlap, GetMarchIgnoredEnemies / 依赖：ARuinsSquadDirector, AEnemyCharacter, UCapsuleComponent, UWorld
// 挂载场景：ARuinsSquadDirector::Tick 每帧调用（只做廉价的位移取样，重查询按 Ruins.Squad.MarchAuditInterval 限频）；只读查询，不移动/不修正任何 Actor。

#include "AI/RuinsSquadDirector.h"

#include "AI/EnemyCharacter.h"
#include "Components/CapsuleComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"

// 2026-12-30 性能：overlap 复核间隔（秒）；原为硬编码每 0.5s，改成可调，默认 1.0。
static float GRuinsSquadMarchAuditInterval = 1.0f;
static FAutoConsoleVariableRef CVarRuinsSquadMarchAuditInterval(
    TEXT("Ruins.Squad.MarchAuditInterval"), GRuinsSquadMarchAuditInterval,
    TEXT("边缘队行进审计的 overlap 复核间隔（秒，默认 1.0；<=0 关闭 overlap 复核）"), ECVF_Default);

namespace
{
    FCollisionObjectQueryParams MarchAuditObjects()
    {
        FCollisionObjectQueryParams Objects;
        Objects.AddObjectTypesToQuery(ECC_WorldStatic);
        Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
        return Objects;
    }

    bool MarchAuditShape(const AEnemyCharacter* Enemy, FCollisionShape& OutShape, float& OutRadius)
    {
        const UCapsuleComponent* Capsule = Enemy ? Enemy->GetCapsuleComponent() : nullptr;
        if (!Capsule) return false;
        OutRadius = Capsule->GetScaledCapsuleRadius();
        OutShape = FCollisionShape::MakeCapsule(OutRadius, Capsule->GetScaledCapsuleHalfHeight());
        return true;
    }
}

const TArray<AActor*>& ARuinsSquadDirector::GetMarchIgnoredEnemies(UWorld* World)
{
    // 用 AEnemyCharacter 的注册表 + 版本号：有怪生成/销毁才重建（O(怪数)），新增成员当帧就进列表；
    // 不再每帧 TActorIterator 全场景（2173 个 Actor）也不会出现"新刷的怪 0.5s 内没被忽略"的假穿墙。
    if (AEnemyCharacter::GetRegistryVersion() != MarchIgnoredEnemiesVersion)
    {
        MarchIgnoredEnemies.Reset();
        for (const TWeakObjectPtr<AEnemyCharacter>& Weak : AEnemyCharacter::GetRegistry())
        {
            AEnemyCharacter* Enemy = Weak.Get();
            if (IsValid(Enemy) && (!World || Enemy->GetWorld() == World)) MarchIgnoredEnemies.Add(Enemy);
        }
        MarchIgnoredEnemiesVersion = AEnemyCharacter::GetRegistryVersion();
    }
    return MarchIgnoredEnemies;
}

void ARuinsSquadDirector::AuditMarchOverlap()
{
    UWorld* World = GetWorld();
    if (!World) return;
    const double Now = World->GetTimeSeconds();
    const TArray<AActor*>& IgnoredEnemies = GetMarchIgnoredEnemies(World);
    const bool bDue = (GRuinsSquadMarchAuditInterval > 0.f) && (Now - LastMarchAuditTime >= GRuinsSquadMarchAuditInterval);
    const FCollisionObjectQueryParams Objects = MarchAuditObjects();

    for (const FSquad& Squad : Squads)
    {
        if (!Squad.bEdgeTransit) continue;
        for (const TWeakObjectPtr<AEnemyCharacter>& Member : Squad.Members)
        {
            AEnemyCharacter* Enemy = Member.Get();
            if (!IsValid(Enemy) || Enemy->Health <= 0.f || Enemy->IsDying()) continue;
            FCollisionShape Shape;
            float CapsuleRadius = 34.f;
            if (!MarchAuditShape(Enemy, Shape, CapsuleRadius)) continue;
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

            // 隧道：位置取样每帧做（便宜）；只有"单帧位移比胶囊直径还长"才可能隧穿，这时才做扫掠复核。
            // 战斗期间不跟踪、清掉旧锚点，脱战回直驱后从新位置重新开始。
            if (!Enemy->IsSchedulerDriven())
            {
                MarchAuditLastLocations.Remove(Enemy);
                continue;
            }
            if (const FVector* Previous = MarchAuditLastLocations.Find(Enemy))
            {
                if (!Previous->Equals(Location, 1.f))
                {
                    const float MovedCm = FVector::Dist(*Previous, Location);
                    if (MovedCm > CapsuleRadius * 2.f + 2.f)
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
