// 系统：刷怪 / 职责：边缘过境队直驱行进的碰撞处理——胶囊扫掠 + 沿法线切平面滑动、被挡停滞时左右 45°/90° 试探绕行、生成路径时逐段胶囊预检并横向插入绕行点（不寻路/不 MoveTo） / 信号：无 / 方法：SlideAlongNormal, SweepMarchActor, FindMarchDetour, RepairMarchPath / 依赖：ARuinsSquadDirector, AEnemyCharacter, UCapsuleComponent, UWorld
// 挂载场景：ARuinsSquadDirector::TickMarchEdgeSquads（March.cpp）与 TrySpawnEdgeSquad（Edge.cpp）调用；2026-12-23 新增

#include "AI/RuinsSquadDirector.h"

#include "AI/EnemyCharacter.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"

namespace
{
    // 落点抬高（与路径点生成时 HalfHeight + 2 一致）
    constexpr float MarchSweepGroundClearanceCm = 2.f;
    // 贴到命中点后往回退一点，避免胶囊停在恰好接触/轻微嵌进表面的位置
    constexpr float MarchSweepBackoffCm = 0.5f;
    // 沿切平面最多滑 3 次；3 次都还顶着就是正面死角，交给停滞绕行
    constexpr int32 MarchMaxSlides = 3;
    // 绕行探测：左右 45°/90°、每次探 220cm；能挪出 60cm 才算这条路能走
    constexpr float MarchDetourProbeCm = 220.f;
    constexpr float MarchDetourMinTravelCm = 60.f;
    // 预检插点横向偏移（左右 100/200/300cm）
    const float MarchRepairOffsets[] = { 100.f, -100.f, 200.f, -200.f, 300.f, -300.f };

    FCollisionObjectQueryParams MarchBlockingObjects()
    {
        FCollisionObjectQueryParams Objects;
        Objects.AddObjectTypesToQuery(ECC_WorldStatic);
        Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
        return Objects;
    }

    void MarchCapsuleFor(const AActor* Actor, FCollisionShape& OutShape, float& OutHalfHeight)
    {
        const UCapsuleComponent* Capsule = Actor ? Actor->FindComponentByClass<UCapsuleComponent>() : nullptr;
        if (Capsule)
        {
            OutShape = FCollisionShape::MakeCapsule(Capsule->GetScaledCapsuleRadius(),
                Capsule->GetScaledCapsuleHalfHeight());
            OutHalfHeight = Capsule->GetScaledCapsuleHalfHeight();
            return;
        }
        OutShape = FCollisionShape::MakeCapsule(42.f, 90.f);
        OutHalfHeight = 90.f;
    }
}

FVector ARuinsSquadDirector::SlideAlongNormal(const FVector& Delta, const FVector& Normal)
{
    if (Normal.IsNearlyZero())
    {
        return Delta;
    }
    const FVector N = Normal.GetSafeNormal();
    return Delta - N * FVector::DotProduct(Delta, N);
}

bool ARuinsSquadDirector::SweepMarchActor(AActor* Actor, const FVector& TargetLocation, const FRotator& TargetRotation,
    FHitResult& OutFirstHit, int32& OutSlideCount) const
{
    OutFirstHit = FHitResult();
    OutSlideCount = 0;
    UWorld* World = IsValid(Actor) ? Actor->GetWorld() : nullptr;
    if (!World)
    {
        return false;
    }

    FCollisionShape Shape;
    float HalfHeight = 90.f;
    MarchCapsuleFor(Actor, Shape, HalfHeight);
    FCollisionQueryParams Params(SCENE_QUERY_STAT(RuinsSquadMarchSweep), false);
    Params.AddIgnoredActor(Actor);
    const FCollisionObjectQueryParams Objects = MarchBlockingObjects();
    const FQuat Rotation = TargetRotation.Quaternion();

    FVector Desired = TargetLocation;
    bool bBlocked = false;
    for (int32 Attempt = 0; Attempt <= MarchMaxSlides; ++Attempt)
    {
        const FVector Current = Actor->GetActorLocation();
        FHitResult Hit;
        const bool bHit = World->SweepSingleByObjectType(Hit, Current, Desired, Rotation, Objects, Shape, Params);
        if (!bHit)
        {
            Actor->SetActorLocationAndRotation(Desired, TargetRotation, false, nullptr, ETeleportType::None);
            break;
        }
        if (!bBlocked)
        {
            OutFirstHit = Hit;
            bBlocked = true;
        }
        if (Hit.bStartPenetrating)
        {
            // 起点已经在几何里（出生点/上一帧残留）：直接摆到目标，由后续帧的滑动慢慢脱出，
            // 否则扫掠会原地返回"命中"而永远不动。
            Actor->SetActorLocationAndRotation(TargetLocation, TargetRotation, false, nullptr, ETeleportType::None);
            break;
        }

        // 贴到命中点（略微退让），再把剩余位移投影到命中法线的切平面继续滑
        const FVector Normal = Hit.ImpactNormal.GetSafeNormal();
        FVector Stop = Hit.Location;
        if (!Normal.IsNearlyZero())
        {
            Stop -= Normal * MarchSweepBackoffCm;
        }
        Actor->SetActorLocationAndRotation(Stop, TargetRotation, false, nullptr, ETeleportType::None);

        FVector Remaining = TargetLocation - Stop;
        Remaining.Z = 0.f;
        const FVector FlatNormal(Normal.X, Normal.Y, 0.f);
        const FVector Slide = FlatNormal.IsNearlyZero() ? Remaining : SlideAlongNormal(Remaining, FlatNormal.GetSafeNormal());
        if (Slide.SizeSquared() < 1.f)
        {
            break;
        }
        // Z 仍回到目标高度：只做水平滑动，避免沿墙角法线把怪往上/往下推
        Desired = FVector(Stop.X + Slide.X, Stop.Y + Slide.Y, TargetLocation.Z);
        ++OutSlideCount;
    }
    return bBlocked;
}

FVector ARuinsSquadDirector::FindMarchDetour(const AActor* Head, const FVector& DesiredDirection, float ProbeCm) const
{
    UWorld* World = Head ? Head->GetWorld() : nullptr;
    const FVector Flat = DesiredDirection.GetSafeNormal2D();
    if (!World || Flat.IsNearlyZero() || ProbeCm <= 1.f)
    {
        return FVector::ZeroVector;
    }

    FCollisionShape Shape;
    float HalfHeight = 90.f;
    MarchCapsuleFor(Head, Shape, HalfHeight);
    FCollisionQueryParams Params(SCENE_QUERY_STAT(RuinsSquadDetourProbe), false);
    Params.AddIgnoredActor(Head);
    const FCollisionObjectQueryParams Objects = MarchBlockingObjects();
    const FVector Origin = Head->GetActorLocation();
    const FQuat Rotation = FQuat::Identity;
    const float Angles[] = { 45.f, -45.f, 90.f, -90.f };

    float BestTravel = 0.f;
    FVector BestDirection = FVector::ZeroVector;
    for (const float Angle : Angles)
    {
        const FVector Direction = Flat.RotateAngleAxis(Angle, FVector::UpVector);
        FHitResult Hit;
        const bool bHit = World->SweepSingleByObjectType(Hit, Origin, Origin + Direction * ProbeCm,
            Rotation, Objects, Shape, Params);
        if (!bHit)
        {
            // 完全通畅：优先选偏角最小的方向（45° 先于 90°）
            return Direction;
        }
        const float Travel = FVector::Dist2D(Origin, Hit.Location);
        if (Travel > BestTravel + 1.f)
        {
            BestTravel = Travel;
            BestDirection = Direction;
        }
    }
    return BestTravel >= MarchDetourMinTravelCm ? BestDirection : FVector::ZeroVector;
}

FVector2D ARuinsSquadDirector::RepairMarchPath(UWorld* World, TArray<FVector>& Path, float Radius, float HalfHeight) const
{
    FVector2D Result(0.f, 0.f);
    if (!World || Path.Num() < 2)
    {
        return Result;
    }

    const FCollisionShape Shape = FCollisionShape::MakeCapsule(FMath::Max(1.f, Radius), FMath::Max(1.f, HalfHeight));
    const FCollisionObjectQueryParams Objects = MarchBlockingObjects();
    FCollisionQueryParams Params(SCENE_QUERY_STAT(RuinsSquadPathRepair), false);
    const float Lift = HalfHeight + MarchSweepGroundClearanceCm;

    // A→B 直线段是否整段都扫得过去（胶囊中心沿段移动，形状与怪物一致）
    auto IsClear = [&](const FVector& A, const FVector& B) -> bool
    {
        FHitResult Hit;
        return !World->SweepSingleByObjectType(Hit, A + FVector(0.f, 0.f, Lift), B + FVector(0.f, 0.f, Lift),
            FQuat::Identity, Objects, Shape, Params);
    };
    // 横向偏移点先贴地：落在空中/别的楼层就放弃这个偏移，避免把队伍引到屋顶
    auto SnapToGround = [&](const FVector& In, float RefZ, FVector& Out) -> bool
    {
        FHitResult Hit;
        const FVector Start(In.X, In.Y, RefZ + 120.f);
        const FVector End(In.X, In.Y, RefZ - 500.f);
        if (!World->LineTraceSingleByObjectType(Hit, Start, End, Objects, Params))
        {
            return false;
        }
        Out = FVector(In.X, In.Y, Hit.Location.Z);
        return true;
    };

    TArray<FVector> Out;
    Out.Reserve(Path.Num() * 2);
    Out.Add(Path[0]);
    int32 Index = 0;
    while (Index + 1 < Path.Num())
    {
        const FVector A = Out.Last();
        const FVector B = Path[Index + 1];
        if (IsClear(A, B))
        {
            Out.Add(B);
            ++Index;
            continue;
        }

        const FVector Dir = (B - A).GetSafeNormal2D();
        const FVector Side(-Dir.Y, Dir.X, 0.f);
        bool bRepaired = false;
        if (!Dir.IsNearlyZero())
        {
            for (const float Offset : MarchRepairOffsets)
            {
                FVector A2 = A + Side * Offset;
                FVector B2 = B + Side * Offset;
                FVector GroundedA;
                FVector GroundedB;
                if (!SnapToGround(A2, A.Z, GroundedA) || !SnapToGround(B2, B.Z, GroundedB))
                {
                    continue;
                }
                A2 = GroundedA;
                B2 = GroundedB;
                if (FMath::Abs(A2.Z - A.Z) > 200.f || FMath::Abs(B2.Z - B.Z) > 200.f)
                {
                    continue;
                }
                if (!IsClear(A, A2) || !IsClear(A2, B2) || !IsClear(B2, B))
                {
                    continue;
                }
                Out.Add(A2);
                Out.Add(B2);
                Out.Add(B);
                ++Result.X;
                bRepaired = true;
                break;
            }
        }
        if (bRepaired)
        {
            ++Index;
            continue;
        }

        // 绕不开：保留该段（不丢中间点——丢点会把两段并成更长的直线，反而更容易穿墙），
        // 记一次"未修正"，运行时扫掠 + 滑动/绕行兜底。
        ++Result.Y;
        Out.Add(B);
        ++Index;
    }

    Path = MoveTemp(Out);
    return Result;
}
