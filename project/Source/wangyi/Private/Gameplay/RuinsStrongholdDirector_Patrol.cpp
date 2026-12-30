// 系统：玩法 / 职责：据点守卫巡逻的每拍推进与自证——各自独立切战斗（CurrentEnemy）/脱战回环、环上弧长取样、白名单胶囊扫掠、穿墙审计与限频日志 / 信号：无 / 方法：TickGuards, AuditStrongholds, LogPatrol / 依赖：AEnemyCharacter, ARuinsSquadDirector, RuinsStrongholdCVars
// 挂载场景：ARuinsStrongholdDirector::Tick 每帧调用（内部按 GuardInterval 20Hz 批量）；一局固定生成、不重生。

#include "Gameplay/RuinsStrongholdDirector.h"

#include "AI/EnemyCharacter.h"
#include "AI/RuinsSquadDirector.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Gameplay/RuinsStrongholdCVars.h"

namespace
{
    float StrongholdPatrolClosestDistance(const TArray<FVector>& Loop, const FVector& Location)
    {
        if (Loop.Num() < 2) return 0.f;
        float BestSq = FLT_MAX;
        float Best = 0.f;
        float Accum = 0.f;
        for (int32 i = 0; i + 1 < Loop.Num(); ++i)
        {
            const FVector A = Loop[i];
            const FVector B = Loop[i + 1];
            const float Len = FVector::Dist2D(A, B);
            if (Len <= 0.01f) continue;
            const FVector AB(B.X - A.X, B.Y - A.Y, 0.f);
            const FVector AP(Location.X - A.X, Location.Y - A.Y, 0.f);
            const float T = FMath::Clamp(FVector::DotProduct(AP, AB) / (Len * Len), 0.f, 1.f);
            const FVector Projected = A + AB * T;
            const float DistSq = FVector::DistSquared2D(Projected, Location);
            if (DistSq < BestSq)
            {
                BestSq = DistSq;
                Best = Accum + Len * T;
            }
            Accum += Len;
        }
        return Best;
    }
}

void ARuinsStrongholdDirector::TickGuards(float StepSeconds)
{
    UWorld* World = GetWorld();
    if (!World) return;
    TArray<AActor*> IgnoredEnemies;
    for (TActorIterator<AEnemyCharacter> It(World); It; ++It) IgnoredEnemies.Add(*It);

    for (FStronghold& Stronghold : Strongholds)
    {
        if (Stronghold.Loop.Num() < 2 || Stronghold.LoopLength <= 1.f) continue;
        for (FGuardState& Guard : Stronghold.Guards)
        {
            AEnemyCharacter* Enemy = Guard.Actor.Get();
            if (!IsValid(Enemy) || Enemy->Health <= 0.f || Enemy->IsDying()) continue;

            // 逐只独立：发现玩家 → 交回 BT/CharacterMovement 各自迎战；脱战 → 交回调度器回环。
            const bool bCombat = Enemy->CurrentEnemy.IsValid();
            if (bCombat == Enemy->IsSchedulerDriven())
            {
                Enemy->SetSchedulerDriven(!bCombat);
            }
            if (bCombat)
            {
                Guard.bWasCombat = true;
                Guard.StallSeconds = 0.f;
                continue;
            }
            if (Guard.bWasCombat)
            {
                Guard.bWasCombat = false;
                Guard.Distance = StrongholdPatrolClosestDistance(Stronghold.Loop, Enemy->GetActorLocation());
                Guard.PreferredAngle = 0.f;
                Guard.StallSeconds = 0.f;
            }

            const float Delta = Guard.Speed * StepSeconds;
            if (Stronghold.bLoopClosed)
            {
                Guard.Distance = FMath::Fmod(Guard.Distance + Guard.Direction * Delta, Stronghold.LoopLength);
                if (Guard.Distance < 0.f) Guard.Distance += Stronghold.LoopLength;
            }
            else
            {
                float Next = Guard.Distance + Guard.Direction * Delta;
                if (Next < 0.f) { Next = -Next; Guard.Direction = 1; }
                if (Next > Stronghold.LoopLength) { Next = 2.f * Stronghold.LoopLength - Next; Guard.Direction = -1; }
                Guard.Distance = FMath::Clamp(Next, 0.f, Stronghold.LoopLength);
            }

            FVector Direction = FVector::ForwardVector;
            int32 Segment = 0;
            const FVector Ground = ARuinsSquadDirector::SamplePathAtDistance(Stronghold.Loop, Guard.Distance, Direction, Segment);
            const FVector Face = Direction * (Guard.Direction < 0 ? -1.f : 1.f);
            const FRotator Desired(0.f, Face.IsNearlyZero() ? Enemy->GetActorRotation().Yaw : Face.Rotation().Yaw, 0.f);
            const FRotator Rotation = FMath::RInterpTo(Enemy->GetActorRotation(), Desired, StepSeconds, 8.f);
            const float HalfHeight = Enemy->GetCapsuleComponent()
                ? Enemy->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 90.f;
            const FVector Target = Ground + FVector(0.f, 0.f, HalfHeight + 2.f);
            const FVector Before = Enemy->GetActorLocation();
            const ARuinsSquadDirector::FMarchSteerResult Result = ARuinsSquadDirector::SteerMarchActor(Enemy, Target,
                FMath::Max(50.f, Guard.Speed * StepSeconds), Rotation, Guard.PreferredAngle, &IgnoredEnemies, false);
            if (Result.bDirectBlocked) ++Guard.DirectBlockedCount;
            if (Result.bBlocked) ++Guard.AllBlockedCount;
            if (Result.bMoved)
            {
                Guard.PreferredAngle = Result.AngleDeg;
                Guard.TravelledCm += FVector::Dist2D(Before, Enemy->GetActorLocation());
                Guard.StallSeconds = 0.f;
            }
            else if (Result.bBlocked)
            {
                Guard.StallSeconds += StepSeconds;
                if (Guard.StallSeconds >= 3.f)
                {
                    // 死角兜底：重新锚到环上最近点继续；不销毁守卫、不丢据点内容。
                    Guard.Distance = StrongholdPatrolClosestDistance(Stronghold.Loop, Enemy->GetActorLocation());
                    Guard.PreferredAngle = 0.f;
                    Guard.StallSeconds = 0.f;
                }
            }

            if (FVector::Dist2D(Enemy->GetActorLocation(), Stronghold.Anchor) > Stronghold.Radius + 250.f)
            {
                ++Stronghold.OutOfZoneCount;
            }
        }
    }
}

void ARuinsStrongholdDirector::AuditStrongholds()
{
    if (GRuinsStrongholdAuditInterval <= 0.f) return;
    UWorld* World = GetWorld();
    if (!World) return;
    const double Now = World->GetTimeSeconds();
    TArray<AActor*> IgnoredEnemies;
    for (TActorIterator<AEnemyCharacter> It(World); It; ++It) IgnoredEnemies.Add(*It);

    FCollisionObjectQueryParams Objects;
    Objects.AddObjectTypesToQuery(ECC_WorldStatic);
    Objects.AddObjectTypesToQuery(ECC_WorldDynamic);

    for (FStronghold& Stronghold : Strongholds)
    {
        const bool bDue = (Now - Stronghold.LastAuditTime >= GRuinsStrongholdAuditInterval);
        if (bDue) Stronghold.LastAuditTime = Now;
        for (FGuardState& Guard : Stronghold.Guards)
        {
            AEnemyCharacter* Enemy = Guard.Actor.Get();
            if (!IsValid(Enemy) || Enemy->Health <= 0.f || Enemy->IsDying()) continue;
            const UCapsuleComponent* Capsule = Enemy->GetCapsuleComponent();
            if (!Capsule) continue;
            const FCollisionShape Shape = FCollisionShape::MakeCapsule(Capsule->GetScaledCapsuleRadius(),
                Capsule->GetScaledCapsuleHalfHeight());
            FCollisionQueryParams Params(SCENE_QUERY_STAT(RuinsStrongholdAudit), false);
            Params.AddIgnoredActor(Enemy);
            Params.AddIgnoredActors(IgnoredEnemies);
            const FVector Location = Enemy->GetActorLocation();
            if (bDue && World->OverlapAnyTestByObjectType(Location, FQuat::Identity, Objects, Shape, Params))
            {
                ++Stronghold.PenetrationCount;
                if (Stronghold.PenetrationCount == 1)
                {
                    UE_LOG(LogTemp, Warning, TEXT("[Stronghold] 守卫审计：穿透 %s loc=(%.0f,%.0f,%.0f)"),
                        *Enemy->GetName(), Location.X, Location.Y, Location.Z);
                }
            }
            if (!Enemy->IsSchedulerDriven())
            {
                Stronghold.AuditLast.Remove(Enemy);
                continue;
            }
            if (const FVector* Previous = Stronghold.AuditLast.Find(Enemy))
            {
                if (!Previous->Equals(Location, 1.f))
                {
                    FHitResult Hit;
                    if (World->SweepSingleByObjectType(Hit, *Previous, Location, FQuat::Identity, Objects, Shape, Params))
                    {
                        ++Stronghold.TunnelCount;
                        if (Stronghold.TunnelCount == 1)
                        {
                            UE_LOG(LogTemp, Warning, TEXT("[Stronghold] 守卫审计：隧道 %s prev=%s now=%s hit=%s"),
                                *Enemy->GetName(), *Previous->ToCompactString(), *Location.ToCompactString(),
                                Hit.GetActor() ? *Hit.GetActor()->GetName() : TEXT("?"));
                        }
                    }
                }
            }
            Stronghold.AuditLast.Add(Enemy, Location);
        }
        if (Stronghold.AuditLast.Num() > 256)
        {
            for (auto It = Stronghold.AuditLast.CreateIterator(); It; ++It)
            {
                if (!It.Key().IsValid()) It.RemoveCurrent();
            }
        }
    }
}

void ARuinsStrongholdDirector::LogPatrol(float NowSeconds)
{
    for (int32 Index = 0; Index < Strongholds.Num(); ++Index)
    {
        FStronghold& Stronghold = Strongholds[Index];
        if (NowSeconds - Stronghold.LastPatrolLogTime < 10.0) continue;
        Stronghold.LastPatrolLogTime = NowSeconds;

        int32 Alive = 0;
        int32 Combat = 0;
        int32 Patrolling = 0;
        int32 DirectBlocked = 0;
        int32 AllBlocked = 0;
        float MaxDistance = 0.f;
        float MaxTravelled = 0.f;
        const AEnemyCharacter* Sample = nullptr;
        for (const FGuardState& Guard : Stronghold.Guards)
        {
            const AEnemyCharacter* Enemy = Guard.Actor.Get();
            if (!IsValid(Enemy) || Enemy->Health <= 0.f || Enemy->IsDying()) continue;
            ++Alive;
            DirectBlocked += Guard.DirectBlockedCount;
            AllBlocked += Guard.AllBlockedCount;
            if (Enemy->CurrentEnemy.IsValid())
            {
                ++Combat;
                continue;
            }
            ++Patrolling;
            MaxDistance = FMath::Max(MaxDistance, FVector::Dist2D(Enemy->GetActorLocation(), Stronghold.Anchor));
            MaxTravelled = FMath::Max(MaxTravelled, Guard.TravelledCm);
            if (!Sample) Sample = Enemy;
        }
        UE_LOG(LogTemp, Display, TEXT("[Stronghold] 巡逻：据点%d 守卫 %d/%d（在战 %d、在环 %d；被挡 %d/全挡 %d），最远离中心 %.0fcm（环半径 %.0fcm，%s %.0fcm），累计行进最大 %.0fcm，超环 %d 次，审计[穿透 %d/隧道 %d]%s"),
            Index + 1, Alive, Stronghold.Guards.Num(), Combat, Patrolling, DirectBlocked, AllBlocked, MaxDistance, Stronghold.Radius,
            Stronghold.bLoopClosed ? TEXT("闭环") : TEXT("往返"), Stronghold.LoopLength, MaxTravelled,
            Stronghold.OutOfZoneCount, Stronghold.PenetrationCount, Stronghold.TunnelCount,
            Sample ? *FString::Printf(TEXT("；样本=%s 位置=(%.0f,%.0f,%.0f) 模型半宽 %.0f/%.0f"), *Sample->GetName(),
                Sample->GetActorLocation().X, Sample->GetActorLocation().Y, Sample->GetActorLocation().Z,
                Sample->GetMesh() ? FMath::Abs(Sample->GetMesh()->Bounds.BoxExtent.X) : 0.f,
                Sample->GetMesh() ? FMath::Abs(Sample->GetMesh()->Bounds.BoxExtent.Y) : 0.f) : TEXT(""));
    }
}
