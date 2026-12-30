// 系统：玩法 / 职责：怪物据点世界侧生成——箱子/金币堆（贴地+自由空间+不重叠）、巡逻环（环上每点贴地+逐段白名单扫掠）、守卫（Basic/Scout，进环即调度器直驱） / 信号：无 / 方法：SpawnChest, SpawnGoldPile, BuildPatrolLoop, SpawnGuards / 依赖：AExtractionChest, AExtractionGold, AEnemyCharacter, ARuinsSquadDirector
// 挂载场景：ARuinsStrongholdDirector::BuildStrongholds 调用；箱子拒绝纸条宿主靠"等谜题先初始化"+ RuinsStronghold 标签双保险。

#include "Gameplay/RuinsStrongholdDirector.h"

#include "AI/EnemyCharacter.h"
#include "AI/RuinsSquadDirector.h"
#include "AI/RuinsSquadTransit.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Level.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Gameplay/ExtractionActors.h"
#include "Gameplay/RuinsStrongholdCVars.h"
#include "Materials/MaterialInterface.h"

namespace
{
    int32 GStrongholdSpawnSerial = 0;

    FCollisionObjectQueryParams StrongholdBuildObjects()
    {
        FCollisionObjectQueryParams Objects;
        Objects.AddObjectTypesToQuery(ECC_WorldStatic);
        Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
        return Objects;
    }

    bool StrongholdBuildGround(UWorld* World, const FVector& XYWithZ, float RefZ, float Tolerance, FVector& OutGround)
    {
        if (!World) return false;
        FHitResult Hit;
        if (!World->LineTraceSingleByObjectType(Hit, FVector(XYWithZ.X, XYWithZ.Y, RefZ + 300.f),
            FVector(XYWithZ.X, XYWithZ.Y, RefZ - 500.f), StrongholdBuildObjects(), FCollisionQueryParams(SCENE_QUERY_STAT(StrongholdBuildGround), false)))
        {
            return false;
        }
        if (FMath::Abs(Hit.Location.Z - RefZ) > Tolerance) return false;
        OutGround = Hit.Location;
        return true;
    }

    bool StrongholdBuildFree(UWorld* World, const FVector& Ground, const TArray<AActor*>& IgnoredEnemies)
    {
        return ARuinsSquadDirector::IsMarchCapsuleFree(World, Ground + FVector(0.f, 0.f, 90.f), nullptr, &IgnoredEnemies);
    }

    bool StrongholdBuildNearAny(const FVector& Point, const TArray<FVector>& Others, float Radius)
    {
        for (const FVector& Other : Others)
        {
            if (FVector::Dist2D(Point, Other) < Radius) return true;
        }
        return false;
    }

    float StrongholdBuildDistanceToPath(const FVector& Point, const TArray<FVector>& Path)
    {
        if (Path.Num() < 2) return FLT_MAX;
        float Best = FLT_MAX;
        for (int32 i = 0; i + 1 < Path.Num(); ++i)
        {
            const FVector A = Path[i];
            const FVector B = Path[i + 1];
            const float Len = FVector::Dist2D(A, B);
            if (Len <= 0.01f) continue;
            const FVector AB(B.X - A.X, B.Y - A.Y, 0.f);
            const FVector AP(Point.X - A.X, Point.Y - A.Y, 0.f);
            const float T = FMath::Clamp(FVector::DotProduct(AP, AB) / (Len * Len), 0.f, 1.f);
            Best = FMath::Min(Best, FVector::Dist2D(Point, A + AB * T));
        }
        return Best;
    }

    struct FStrongholdChestVisual
    {
        UStaticMesh* Mesh = nullptr;
        FVector RelativeLocation = FVector::ZeroVector;
        FRotator RelativeRotation = FRotator::ZeroRotator;
        FVector RelativeScale = FVector::OneVector;
    };

    void StrongholdBuildFindChestVisual(UWorld* World, FStrongholdChestVisual& Out)
    {
        for (TActorIterator<AExtractionChest> It(World); It; ++It)
        {
            AExtractionChest* Chest = *It;
            if (!IsValid(Chest) || Chest->IsActorBeingDestroyed() || Chest->ActorHasTag(TEXT("RuinsStronghold"))) continue;
            if (!Chest->BodyMesh || !Chest->BodyMesh->GetStaticMesh()) continue;
            if (const ULevel* Level = Chest->GetLevel(); Level && !Level->bIsVisible) continue;
            Out.Mesh = Chest->BodyMesh->GetStaticMesh();
            Out.RelativeLocation = Chest->BodyMesh->GetRelativeLocation();
            Out.RelativeRotation = Chest->BodyMesh->GetRelativeRotation();
            Out.RelativeScale = Chest->BodyMesh->GetRelativeScale3D();
            return;
        }
    }

    void StrongholdBuildGoldVisual(AExtractionGold* Gold)
    {
        if (!Gold || !Gold->GetRootComponent()) return;
        UStaticMesh* CoinMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
        UMaterialInterface* GoldMaterial = LoadObject<UMaterialInterface>(nullptr,
            TEXT("/Game/Ruins/v009/Chunks/chunk_000/Materials/Gold.Gold"));
        UStaticMeshComponent* Visual = NewObject<UStaticMeshComponent>(Gold, TEXT("StrongholdGoldVisual"));
        Visual->SetupAttachment(Gold->GetRootComponent());
        Visual->SetStaticMesh(CoinMesh);
        Visual->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Visual->SetCanEverAffectNavigation(false);
        Visual->SetRelativeLocation(FVector(0.f, 0.f, 5.f));
        Visual->SetRelativeScale3D(FVector(0.32f, 0.32f, 0.12f));
        if (GoldMaterial) Visual->SetMaterial(0, GoldMaterial);
        Visual->RegisterComponent();
    }
}

bool ARuinsStrongholdDirector::SpawnChest(UWorld* World, FStronghold& Stronghold, const FVector& Anchor,
    TArray<FVector>& Occupied, const TArray<AActor*>& IgnoredEnemies, float MaxRadius, int32 Index,
    const TArray<FVector>& AvoidPath)
{
    if (!World) return false;
    FStrongholdChestVisual Visual;
    StrongholdBuildFindChestVisual(World, Visual);
    const TArray<FName> Pools = LootPools();
    for (int32 Attempt = 0; Attempt < 48; ++Attempt)
    {
        const float Angle = FMath::FRandRange(0.f, 2.f * PI);
        const float Radius = FMath::Sqrt(FMath::FRand()) * MaxRadius;
        const FVector Probe(Anchor.X + FMath::Cos(Angle) * Radius, Anchor.Y + FMath::Sin(Angle) * Radius, Anchor.Z);
        FVector Ground;
        if (!StrongholdBuildGround(World, Probe, Anchor.Z, 220.f, Ground)) continue;
        if (StrongholdBuildNearAny(Ground, Occupied, 160.f)) continue;
        if (StrongholdBuildDistanceToPath(Ground, AvoidPath) < 140.f) continue;
        if (!StrongholdBuildFree(World, Ground, IgnoredEnemies)) continue;

        const FVector Location = Ground + FVector(0.f, 0.f, 2.f);
        const FRotator Rotation(0.f, FMath::FRandRange(0.f, 360.f), 0.f);
        AExtractionChest* Chest = World->SpawnActorDeferred<AExtractionChest>(AExtractionChest::StaticClass(),
            FTransform(Rotation, Location), nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
        if (!Chest) continue;
        Chest->LootPool = Pools.Num() > 0 ? Pools[FMath::RandRange(0, Pools.Num() - 1)] : FName(TEXT("Armory"));
        Chest->GoldReward = FMath::Max(1, GRuinsStrongholdChestGold);
        Chest->PointID = FString::Printf(TEXT("Stronghold%d_Chest%d"), ++GStrongholdSpawnSerial, Index);
        Chest->bPlaceGroundPoint = false;
        Chest->Tags.Add(TEXT("RuinsStronghold"));
        if (Visual.Mesh)
        {
            Chest->BodyMesh->SetStaticMesh(Visual.Mesh);
            Chest->BodyMesh->SetRelativeLocation(Visual.RelativeLocation);
            Chest->BodyMesh->SetRelativeRotation(Visual.RelativeRotation);
            Chest->BodyMesh->SetRelativeScale3D(Visual.RelativeScale);
        }
        Chest->FinishSpawning(FTransform(Rotation, Location));
        Stronghold.Chests.Add(Chest);
        Occupied.Add(Location);
        return true;
    }
    return false;
}

bool ARuinsStrongholdDirector::SpawnGoldPile(UWorld* World, ULevel* Level, FStronghold& Stronghold,
    const FVector& Anchor, TArray<FVector>& Occupied, const TArray<AActor*>& IgnoredEnemies, float MaxRadius,
    int32 Index, int32 Amount, const TArray<FVector>& AvoidPath)
{
    (void)Index;
    if (!World) return false;
    for (int32 Attempt = 0; Attempt < 48; ++Attempt)
    {
        const float Angle = FMath::FRandRange(0.f, 2.f * PI);
        const float Radius = FMath::Sqrt(FMath::FRand()) * MaxRadius;
        const FVector Probe(Anchor.X + FMath::Cos(Angle) * Radius, Anchor.Y + FMath::Sin(Angle) * Radius, Anchor.Z);
        FVector Ground;
        if (!StrongholdBuildGround(World, Probe, Anchor.Z, 220.f, Ground)) continue;
        if (StrongholdBuildNearAny(Ground, Occupied, 160.f)) continue;
        if (StrongholdBuildDistanceToPath(Ground, AvoidPath) < 140.f) continue;
        if (!StrongholdBuildFree(World, Ground, IgnoredEnemies)) continue;

        FActorSpawnParameters Params;
        Params.OverrideLevel = Level;
        Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        AExtractionGold* Gold = World->SpawnActor<AExtractionGold>(AExtractionGold::StaticClass(),
            Ground + FVector(0.f, 0.f, 5.f), FRotator(0.f, FMath::FRandRange(0.f, 360.f), 0.f), Params);
        if (!Gold) continue;
        Gold->Amount = FMath::Max(1, Amount);
        Gold->Tags.Add(TEXT("RuinsStronghold"));
        StrongholdBuildGoldVisual(Gold);
        Stronghold.GoldPiles.Add(Gold);
        Stronghold.PileGold += Gold->Amount;
        Occupied.Add(Ground);
        return true;
    }
    return false;
}

bool ARuinsStrongholdDirector::BuildPatrolLoop(UWorld* World, FStronghold& Stronghold, const TArray<AActor*>& IgnoredEnemies)
{
    if (!World) return false;
    const FVector Anchor = Stronghold.Anchor;
    const float Radius = FMath::Max(300.f, Stronghold.Radius);

    // ① 闭环：从大到小试半径、从多到少试点数；每点贴地+自由，整环逐段白名单扫掠必须 0 修正 0 未修正。
    const float Fractions[] = { 1.f, 0.8f, 0.65f, 0.5f, 0.38f };
    const int32 Counts[] = { 10, 8, 6 };
    for (const float Fraction : Fractions)
    {
        for (const int32 Count : Counts)
        {
            TArray<FVector> Raw;
            BuildLoopPoints(Anchor, Radius * Fraction, Count, 0.37f, Raw);
            TArray<FVector> Grounded;
            Grounded.Reserve(Raw.Num());
            bool bAllValid = true;
            for (const FVector& Point : Raw)
            {
                FVector Ground;
                if (!StrongholdBuildGround(World, Point, Anchor.Z, 220.f, Ground)
                    || !StrongholdBuildFree(World, Ground, IgnoredEnemies))
                {
                    bAllValid = false;
                    break;
                }
                Grounded.Add(Ground);
            }
            if (!bAllValid || Grounded.Num() < 3) continue;
            TArray<FVector> Loop = Grounded;
            Loop.Add(Grounded[0]);
            int32 Repaired = 0;
            int32 Unrepaired = 0;
            ARuinsSquadDirector::RepairMarchPath(World, Loop, 34.f, 88.f, Repaired, Unrepaired);
            if (Repaired == 0 && Unrepaired == 0 && Loop.Num() >= 3)
            {
                Stronghold.Loop = MoveTemp(Loop);
                Stronghold.bLoopClosed = true;
                Stronghold.LoopLength = FRuinsSquadTransit::PathLength(Stronghold.Loop);
                if (Stronghold.LoopLength > 100.f) return true;
            }
        }
    }

    // ② 兜底：据点内沿某个方向找一条两点往返走廊（仍在据点半径内）。
    for (int32 Step = 0; Step < 8; ++Step)
    {
        const float Angle = (2.f * PI * Step) / 8.f;
        const FVector Direction(FMath::Cos(Angle), FMath::Sin(Angle), 0.f);
        for (const float Fraction : { 1.f, 0.7f, 0.5f })
        {
            const float Half = Radius * Fraction * 0.5f;
            FVector GroundA;
            FVector GroundB;
            if (!StrongholdBuildGround(World, Anchor - Direction * Half, Anchor.Z, 220.f, GroundA)
                || !StrongholdBuildGround(World, Anchor + Direction * Half, Anchor.Z, 220.f, GroundB))
            {
                continue;
            }
            if (!StrongholdBuildFree(World, GroundA, IgnoredEnemies) || !StrongholdBuildFree(World, GroundB, IgnoredEnemies))
            {
                continue;
            }
            TArray<FVector> Loop;
            Loop.Add(GroundA);
            Loop.Add(GroundB);
            int32 Repaired = 0;
            int32 Unrepaired = 0;
            ARuinsSquadDirector::RepairMarchPath(World, Loop, 34.f, 88.f, Repaired, Unrepaired);
            if (Repaired == 0 && Unrepaired == 0 && Loop.Num() == 2)
            {
                Stronghold.Loop = MoveTemp(Loop);
                Stronghold.bLoopClosed = false;
                Stronghold.LoopLength = FRuinsSquadTransit::PathLength(Stronghold.Loop);
                if (Stronghold.LoopLength > 100.f) return true;
            }
        }
    }
    return false;
}

void ARuinsStrongholdDirector::SpawnGuards(UWorld* World, ULevel* Level, FStronghold& Stronghold,
    FRandomStream& Stream, TArray<AActor*>& IgnoredEnemies)
{
    const int32 Count = FMath::Clamp(GRuinsStrongholdGuards, 0, 32);
    if (!World || Count <= 0 || Stronghold.Loop.Num() < 2 || Stronghold.LoopLength <= 1.f) return;

    TArray<TSubclassOf<AEnemyCharacter>> Roster;
    ComposeGuardRoster(Count, Stream, Roster);
    TArray<float> Distances;
    TArray<int32> Directions;
    DistributeGuardPhases(Stronghold.LoopLength, Roster.Num(), Stream, Distances, Directions);

    const AEnemyCharacter* CDO = AEnemyCharacter::StaticClass()->GetDefaultObject<AEnemyCharacter>();
    const float HalfHeight = CDO && CDO->GetCapsuleComponent() ? CDO->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 90.f;

    for (int32 Index = 0; Index < Roster.Num(); ++Index)
    {
        FVector Direction = FVector::ForwardVector;
        int32 Segment = 0;
        const FVector Ground = ARuinsSquadDirector::SamplePathAtDistance(Stronghold.Loop, Distances[Index], Direction, Segment);
        if (!StrongholdBuildFree(World, Ground, IgnoredEnemies)) continue;
        const FVector Face = Direction * (Directions[Index] < 0 ? -1.f : 1.f);
        const FRotator Rotation(0.f, Face.IsNearlyZero() ? 0.f : Face.Rotation().Yaw, 0.f);

        FActorSpawnParameters Params;
        Params.OverrideLevel = Level;
        Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        AEnemyCharacter* Enemy = World->SpawnActor<AEnemyCharacter>(Roster[Index],
            Ground + FVector(0.f, 0.f, HalfHeight + 2.f), Rotation, Params);
        if (!Enemy) continue;
        static bool bSpawnedSizeLogged = false;
        if (!bSpawnedSizeLogged)
        {
            bSpawnedSizeLogged = true;
            const USkeletalMesh* Mesh = Enemy->GetMesh() ? Enemy->GetMesh()->GetSkeletalMeshAsset() : nullptr;
            const FBoxSphereBounds Bounds = Mesh ? Mesh->GetBounds() : FBoxSphereBounds();
            const FBoxSphereBounds CompBounds = Enemy->GetMesh() ? Enemy->GetMesh()->Bounds : FBoxSphereBounds();
            UE_LOG(LogTemp, Display, TEXT("[Stronghold] 首只守卫实际尺寸 %s：胶囊 R%.0f/H%.0f；资产半宽 %.0f/%.0f、半高 %.0f；组件半宽 %.0f/%.0f、半高 %.0f"),
                *Enemy->GetName(), Enemy->GetCapsuleComponent()->GetScaledCapsuleRadius(),
                Enemy->GetCapsuleComponent()->GetScaledCapsuleHalfHeight(),
                FMath::Abs(Bounds.BoxExtent.X), FMath::Abs(Bounds.BoxExtent.Y), FMath::Abs(Bounds.BoxExtent.Z),
                FMath::Abs(CompBounds.BoxExtent.X), FMath::Abs(CompBounds.BoxExtent.Y), FMath::Abs(CompBounds.BoxExtent.Z));
        }
        Enemy->SetSchedulerDriven(true);
        Enemy->Tags.Add(TEXT("RuinsStrongholdGuard"));
        IgnoredEnemies.Add(Enemy);   // 后面几只不再把刚刷出的同伴部位体当墙（守卫之间按编队间距落位）

        FGuardState Guard;
        Guard.Actor = Enemy;
        Guard.Distance = Distances[Index];
        Guard.Direction = Directions[Index];
        Guard.Speed = FMath::Clamp(GRuinsStrongholdGuardSpeed * Stream.FRandRange(0.9f, 1.1f), 50.f, 600.f);
        Stronghold.Guards.Add(Guard);
    }
}
