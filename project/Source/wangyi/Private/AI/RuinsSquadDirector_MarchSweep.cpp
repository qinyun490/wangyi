// 系统：刷怪 / 职责：边缘过境队直驱行进的碰撞处理——白名单式候选方向胶囊扫掠（0°→±30°…180°）、起点嵌进几何只沿脱出法线弹开、纯函数方向选择/弧长提交、自由空间检查 / 信号：无 / 方法：SlideAlongNormal, GetMarchSteerAngles, PickMarchSteerAngle, CommitMarchAdvance, IsMarchCapsuleFree, SteerMarchActor / 依赖：ARuinsSquadDirector, AEnemyCharacter, UCapsuleComponent, UWorld

#include "AI/RuinsSquadDirector.h"

#include "AI/EnemyCharacter.h"
#include "Components/CapsuleComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"

// 排查用打点：1=被挡时输出命中对象/法线/贴地偏差与写前复核的重叠对象（默认 0，只在排查时打开）
static TAutoConsoleVariable<int32> CVarRuinsSquadMarchCollisionDiag(
    TEXT("Ruins.SquadMarchCollisionDiag"), 0,
    TEXT("行进碰撞排查打点：1=输出被挡对象/法线/候选点贴地偏差与写前复核重叠对象（默认 0；统计计数仍常驻行进日志）"), ECVF_Default);

namespace
{
    // 与标准怪物胶囊一致（ACharacter 默认 34/88）；路径预检与自由空间检查共用
    constexpr float MarchCapsuleRadiusCm = 34.f;
    constexpr float MarchCapsuleHalfHeightCm = 88.f;
    // 脚底点到胶囊中心的抬高余量（与运行时落点 Z = 路径点 Z + 半高 + 2 一致）
    constexpr float MarchSweepGroundClearanceCm = 2.f;
    // 起点已嵌进几何：沿脱出法线多挪 2cm，避免停在恰好接触处
    constexpr float MarchEscapeMarginCm = 2.f;
    // 候选方向偏角（度）：按偏角从小到大，同绝对值正方向优先
    const float MarchSteerAngleTable[] = { 0.f, 30.f, -30.f, 60.f, -60.f, 90.f, -90.f, 120.f, -120.f, 150.f, -150.f, 180.f };
    constexpr int32 MarchSteerAngleCount = UE_ARRAY_COUNT(MarchSteerAngleTable);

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
        OutShape = FCollisionShape::MakeCapsule(MarchCapsuleRadiusCm, MarchCapsuleHalfHeightCm);
        OutHalfHeight = MarchCapsuleHalfHeightCm;
    }

    // 胶囊中心处是否没有阻挡（WorldStatic + WorldDynamic）
    bool InFreeSpace(UWorld* World, const FVector& CapsuleCenter, const FCollisionObjectQueryParams& Objects,
        const FCollisionShape& Shape, const FCollisionQueryParams& Params)
    {
        return World && !World->OverlapAnyTestByObjectType(CapsuleCenter, FQuat::Identity, Objects, Shape, Params);
    }

    // 候选点贴地（2026-12-24）：在候选 XY 向下打 WorldStatic/WorldDynamic 射线取地面，
    // 胶囊中心 Z = 地面 Z + 半高 + 贴地余量 + 坡度补偿；坡越陡补偿越大（胶囊底半球前缘不切进坡面）。
    // 返回 false = 候选点脚下打不到地面 / 起点已嵌进地面，调用方按"被挡"处理。
    bool SnapMarchCandidateToGround(UWorld* World, const FVector& Candidate, float CurrentCenterZ, float HalfHeight,
        const FCollisionObjectQueryParams& Objects, const FCollisionShape& Shape, const FCollisionQueryParams& Params,
        FVector& OutCandidate)
    {
        FHitResult GroundHit;
        const FVector Start(Candidate.X, Candidate.Y, CurrentCenterZ + 150.f);
        const FVector End(Candidate.X, Candidate.Y, CurrentCenterZ - 500.f);
        if (!World || !World->LineTraceSingleByObjectType(GroundHit, Start, End, Objects, Params))
        {
            return false;
        }
        const float Nz = FMath::Max(0.2f, GroundHit.ImpactNormal.Z);
        const float Slope = FMath::Sqrt(FMath::Max(0.f, 1.f - Nz * Nz)) / Nz;
        const float SlopeLift = FMath::Clamp(0.5f * Shape.GetCapsuleRadius() * Slope * Slope, 0.f, 15.f);
        OutCandidate = FVector(Candidate.X, Candidate.Y, GroundHit.Location.Z + HalfHeight + MarchSweepGroundClearanceCm + SlopeLift);
        // 单步抬升/下落过大（台阶 > 30cm、悬崖）不接受：宁可被挡，也不让候选点"跳"到高处/悬空
        return FMath::Abs(OutCandidate.Z - CurrentCenterZ) <= 30.f;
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

const TArray<float>& ARuinsSquadDirector::GetMarchSteerAngles()
{
    static const TArray<float> Angles = []() { TArray<float> Out; for (const float Angle : MarchSteerAngleTable) { Out.Add(Angle); } return Out; }();
    return Angles;
}

bool ARuinsSquadDirector::PickMarchSteerAngle(float PreferredAngleDeg, const bool* bClearFlags, int32 FlagCount,
    float& OutAngleDeg)
{
    OutAngleDeg = 0.f;
    if (!bClearFlags || FlagCount <= 0)
    {
        return false;
    }
    const int32 Count = FMath::Min(FlagCount, MarchSteerAngleCount);
    // 正对目标（0°）可走时永远走直线，不沿用旧偏角，避免绕完墙后一直偏离路径
    if (bClearFlags[0]) { OutAngleDeg = MarchSteerAngleTable[0]; return true; }
    // 防抖：上一次成功的偏角仍然可走就优先继续，避免左右摇摆/原地打转
    if (!FMath::IsNearlyZero(PreferredAngleDeg, 0.01f))
    {
        for (int32 i = 0; i < Count; ++i)
        {
            if (FMath::IsNearlyEqual(MarchSteerAngleTable[i], PreferredAngleDeg, 0.01f))
            {
                if (bClearFlags[i]) { OutAngleDeg = MarchSteerAngleTable[i]; return true; }
                break;
            }
        }
    }
    for (int32 i = 0; i < Count; ++i)
    {
        if (bClearFlags[i]) { OutAngleDeg = MarchSteerAngleTable[i]; return true; }
    }
    return false;
}

float ARuinsSquadDirector::CommitMarchAdvance(const FVector& ActualDelta, const FVector& PathDirection,
    float ProposedAdvanceCm)
{
    // 2026-12-24：弧长按实际位移沿路径方向的投影提交（0° 被挡、靠绕行斜着前进也算进度；
    if (ProposedAdvanceCm <= 0.f)
    {
        return 0.f;
    }
    const FVector FlatDir = PathDirection.GetSafeNormal2D();
    if (FlatDir.IsNearlyZero())
    {
        return 0.f;
    }
    const FVector FlatDelta(ActualDelta.X, ActualDelta.Y, 0.f);
    const float Forward = FVector::DotProduct(FlatDelta, FlatDir);
    return FMath::Clamp(Forward, 0.f, ProposedAdvanceCm);
}

FVector ARuinsSquadDirector::ComputeMarchEscapeLocation(const FVector& Current, const FVector& Normal,
    float PenetrationDepth)
{
    const FVector SafeNormal = Normal.GetSafeNormal();
    if (SafeNormal.IsNearlyZero())
    {
        return Current;
    }
    return Current + SafeNormal * (FMath::Max(0.f, PenetrationDepth) + MarchEscapeMarginCm);
}

bool ARuinsSquadDirector::IsMarchCapsuleFree(UWorld* World, const FVector& CapsuleCenter, const AActor* IgnoreActor,
    const TArray<AActor*>* IgnoredActors)
{
    if (!World)
    {
        return false;
    }
    const FCollisionShape Shape = FCollisionShape::MakeCapsule(MarchCapsuleRadiusCm, MarchCapsuleHalfHeightCm);
    FCollisionQueryParams Params(SCENE_QUERY_STAT(RuinsSquadMarchFree), false);
    if (IgnoreActor)
    {
        Params.AddIgnoredActor(IgnoreActor);
    }
    if (IgnoredActors)
    {
        Params.AddIgnoredActors(*IgnoredActors);
    }
    return InFreeSpace(World, CapsuleCenter, MarchBlockingObjects(), Shape, Params);
}

ARuinsSquadDirector::FMarchSteerResult ARuinsSquadDirector::SteerMarchActor(AActor* Actor,
    const FVector& TargetLocation, float MaxStepCm, const FRotator& TargetRotation, float PreferredAngleDeg,
    const TArray<AActor*>* IgnoredActors, bool bStraightOnly)
{
    FMarchSteerResult Result;
    UWorld* World = IsValid(Actor) ? Actor->GetWorld() : nullptr;
    if (!World)
    {
        Result.bBlocked = true;
        return Result;
    }
    FCollisionShape Shape;
    float HalfHeight = MarchCapsuleHalfHeightCm;
    MarchCapsuleFor(Actor, Shape, HalfHeight);
    FCollisionQueryParams Params(SCENE_QUERY_STAT(RuinsSquadMarchSteer), false);
    Params.AddIgnoredActor(Actor);
    if (IgnoredActors)
    {
        // 2026-12-24：同类怪物的部位碰撞体（WorldDynamic）会造成大量"自己被同伴挡"的假被挡，整类忽略
        Params.AddIgnoredActors(*IgnoredActors);
    }
    const FCollisionObjectQueryParams Objects = MarchBlockingObjects();
    const FQuat Rotation = TargetRotation.Quaternion();
    const FVector Current = Actor->GetActorLocation();
    const bool bDiag = CVarRuinsSquadMarchCollisionDiag.GetValueOnGameThread() != 0;
    // 唯一写入口：写前用同形状做一次 overlap 复核；复核不过绝不写，记一次"拒绝写入"（安全拦截，默认应尽量为 0）
    auto WriteVerified = [&](const FVector& Location) -> bool
    {
        if (!InFreeSpace(World, Location, Objects, Shape, Params))
        {
            ++Result.RejectedWrites;
            if (bDiag)
            {
                TArray<FOverlapResult> Overlaps;
                World->OverlapMultiByObjectType(Overlaps, Location, FQuat::Identity, Objects, Shape, Params);
                FString Names;
                for (int32 i = 0; i < Overlaps.Num() && i < 4; ++i)
                {
                    const AActor* Other = Overlaps[i].GetActor();
                    const UPrimitiveComponent* OtherComp = Overlaps[i].GetComponent();
                    Names += FString::Printf(TEXT("%s/%s "), Other ? *Other->GetName() : TEXT("?"),
                        OtherComp ? *OtherComp->GetClass()->GetName() : TEXT("?"));
                }
                UE_LOG(LogTemp, Display, TEXT("[MarchDiag] 写前复核失败 actor=%s loc=(%.0f,%.0f,%.0f) 重叠[%d]=%s"),
                    *Actor->GetName(), Location.X, Location.Y, Location.Z, Overlaps.Num(), *Names);
            }
            return false;
        }
        Actor->SetActorLocationAndRotation(Location, TargetRotation, false, nullptr, ETeleportType::None);
        return true;
    };
    // ① 起点已嵌在几何里（出生点/上一帧残留）：只沿脱出法线挪 PenetrationDepth+2cm（限 1 次/拍），
    {
        FHitResult StartHit;
        const FVector ProbeEnd = Current + FVector(0.f, 0.f, 1.f);
        if (World->SweepSingleByObjectType(StartHit, Current, ProbeEnd, Rotation, Objects, Shape, Params)
            && StartHit.bStartPenetrating)
        {
            if (bDiag)
            {
                UE_LOG(LogTemp, Display, TEXT("[MarchDiag] 起点穿透 actor=%s hit=%s comp=%s n=(%.2f,%.2f,%.2f) depth=%.1f"),
                    *Actor->GetName(), StartHit.GetActor() ? *StartHit.GetActor()->GetName() : TEXT("?"),
                    StartHit.GetComponent() ? *StartHit.GetComponent()->GetClass()->GetName() : TEXT("?"),
                    StartHit.Normal.X, StartHit.Normal.Y, StartHit.Normal.Z, StartHit.PenetrationDepth);
            }
            const FVector Normal = StartHit.Normal.GetSafeNormal();
            const FVector EscapeLocation = ComputeMarchEscapeLocation(Current, Normal, StartHit.PenetrationDepth);
            if (!Normal.IsNearlyZero() && WriteVerified(EscapeLocation))
            {
                Result.bMoved = true;
                Result.bEscaped = true;
                return Result;
            }
            Result.bBlocked = true;
            return Result;
        }
    }
    // ② 候选方向试探：每个候选都做胶囊扫掠，只接受无命中的方向
    const FVector Delta = TargetLocation - Current;
    const FVector FlatDelta(Delta.X, Delta.Y, 0.f);
    const float DesiredDist = FlatDelta.Size();
    if (DesiredDist <= 0.05f)
    {
        // 已经到位：只写朝向（位置不变），不算被挡也不写未验证位置
        Actor->SetActorLocationAndRotation(Current, TargetRotation, false, nullptr, ETeleportType::None);
        return Result;
    }
    const FVector DesiredDir = FlatDelta / DesiredDist;
    const float StepLen = (MaxStepCm > 0.f) ? FMath::Min(DesiredDist, MaxStepCm) : DesiredDist;
    // 早停（2026-12-24）：按偏好顺序逐一扫掠，找到第一个无命中的方向就停——
    float ChosenAngle = 0.f;
    FVector ChosenLocation = FVector::ZeroVector;
    auto SweepAngle = [&](int32 AngleIndex) -> bool
    {
        const FVector Dir = DesiredDir.RotateAngleAxis(MarchSteerAngleTable[AngleIndex], FVector::UpVector);
        FVector Candidate(Current.X + Dir.X * StepLen, Current.Y + Dir.Y * StepLen, TargetLocation.Z);
        // 2026-12-24：候选点 Z 不再用路径折线线性插值，而是贴当地地面（坡度补偿 + 单步限幅），
        // 否则一偏出路径就落在坡面/台阶里：胶囊与地面 overlap（写前复核失败）或被地面扫掠挡住
        if (!SnapMarchCandidateToGround(World, Candidate, Current.Z, HalfHeight, Objects, Shape, Params, Candidate))
        {
            if (AngleIndex == 0)
            {
                Result.bDirectBlocked = true;
            }
            return false;
        }
        FHitResult Hit;
        const bool bHit = World->SweepSingleByObjectType(Hit, Current, Candidate, Rotation, Objects, Shape, Params);
        if (bHit)
        {
            ++Result.Hits;
            if (AngleIndex == 0)
            {
                Result.bDirectBlocked = true;
            }
            if (bDiag)
            {
                float GroundDelta = 0.f;
                FHitResult GroundHit;
                const FVector GroundStart(Candidate.X, Candidate.Y, Candidate.Z + 150.f);
                const FVector GroundEnd(Candidate.X, Candidate.Y, Candidate.Z - 500.f);
                const bool bGround = World->LineTraceSingleByObjectType(GroundHit, GroundStart, GroundEnd, Objects, Params);
                if (bGround)
                {
                    GroundDelta = Candidate.Z - (GroundHit.Location.Z + HalfHeight + MarchSweepGroundClearanceCm);
                }
                UE_LOG(LogTemp, Display, TEXT("[MarchDiag] 被挡 actor=%s angle=%.0f hit=%s comp=%s n=(%.2f,%.2f,%.2f) startPen=%d depth=%.1f groundHit=%d dz=%.1f candZ=%.0f groundZ=%.0f"),
                    *Actor->GetName(), MarchSteerAngleTable[AngleIndex],
                    Hit.GetActor() ? *Hit.GetActor()->GetName() : TEXT("?"),
                    Hit.GetComponent() ? *Hit.GetComponent()->GetClass()->GetName() : TEXT("?"),
                    Hit.Normal.X, Hit.Normal.Y, Hit.Normal.Z, Hit.bStartPenetrating ? 1 : 0, Hit.PenetrationDepth,
                    bGround ? 1 : 0, GroundDelta, Candidate.Z, bGround ? GroundHit.Location.Z : 0.f);
            }
            return false;
        }
        ChosenAngle = MarchSteerAngleTable[AngleIndex];
        ChosenLocation = Candidate;
        return true;
    };
    bool bFound = SweepAngle(0);   // 正对目标可走 → 永远走直线
    if (!bFound && !bStraightOnly)
    {
        // 防抖：上次成功的偏角仍可走就优先沿用；否则按偏角从小到大找第一个通畅方向
        if (!FMath::IsNearlyZero(PreferredAngleDeg, 0.01f))
        {
            for (int32 i = 1; i < MarchSteerAngleCount && !bFound; ++i)
            {
                if (FMath::IsNearlyEqual(MarchSteerAngleTable[i], PreferredAngleDeg, 0.01f))
                {
                    bFound = SweepAngle(i);
                }
            }
        }
        for (int32 i = 1; i < MarchSteerAngleCount && !bFound; ++i)
        {
            if (FMath::IsNearlyEqual(MarchSteerAngleTable[i], PreferredAngleDeg, 0.01f))
            {
                continue;   // 偏好方向上面已经试过
            }
            bFound = SweepAngle(i);
        }
    }
    if (!bFound)
    {
        // 所有候选方向都有命中（被围死）：原地不动，绝不写未验证位置
        Result.bBlocked = true;
        if (bDiag)
        {
            UE_LOG(LogTemp, Display, TEXT("[MarchDiag] 全方向被挡 actor=%s hits=%d"), *Actor->GetName(), Result.Hits);
        }
        return Result;
    }
    if (!WriteVerified(ChosenLocation))
    {
        Result.bBlocked = true;
        return Result;
    }
    Result.bMoved = true;
    Result.AngleDeg = ChosenAngle;
    if (bDiag && Result.Hits > 0)
    {
        UE_LOG(LogTemp, Display, TEXT("[MarchDiag] 选角 actor=%s angle=%.0f hits=%d"), *Actor->GetName(), ChosenAngle, Result.Hits);
    }
    return Result;
}
