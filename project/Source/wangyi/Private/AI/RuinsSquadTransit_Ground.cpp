// 系统：刷怪 / 职责：导航路径点的贴地/同层化（2026-12-30 治"导航 Z 与运行时贴地不一致"）——只改 Z、保留首尾端点，逐点向下打射线取地面并做同层连续性过滤 / 信号：无 / 方法：IsFloorContinuous, CanonicalizeGroundPath / 依赖：FRuinsSquadTransit, UWorld, AEnemyCharacter
// 挂载场景：RuinsSquadDirector_Edge.cpp 在 FindPathToLocationSynchronously 之后、RepairMarchPath 之前调用。

#include "AI/RuinsSquadTransit.h"

#include "AI/EnemyCharacter.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"

float GRuinsSquadPathMaxStepZ = 300.f;
static FAutoConsoleVariableRef GRuinsSquadPathMaxStepZRef(
    TEXT("Ruins.SquadPathMaxStepZ"),
    GRuinsSquadPathMaxStepZ,
    TEXT("导航路径点贴地后与上一贴地点允许的最大高度差（cm，默认 300；超过视为跨层点丢弃）"),
    ECVF_Default);

bool FRuinsSquadTransit::IsFloorContinuous(float FromGroundZ, float ToGroundZ, float MaxStepZ)
{
    return FMath::Abs(ToGroundZ - FromGroundZ) <= FMath::Max(0.f, MaxStepZ);
}

void FRuinsSquadTransit::CanonicalizeGroundPath(UWorld* World, TArray<FVector>& Path, float MaxStepZ,
    float LayerMinZ, float LayerMaxZ, int32& OutAdjusted, int32& OutDropped, float& OutMaxDelta)
{
    OutAdjusted = 0;
    OutDropped = 0;
    OutMaxDelta = 0.f;
    if (!World || Path.Num() < 3)
    {
        return;
    }

    FCollisionObjectQueryParams Objects;
    Objects.AddObjectTypesToQuery(ECC_WorldStatic);
    Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
    FCollisionQueryParams Params(SCENE_QUERY_STAT(RuinsSquadPathGround), false);
    // 同类怪物不是地面：取地面时忽略，避免射线打在同伴身上。
    for (TActorIterator<AEnemyCharacter> It(World); It; ++It)
    {
        Params.AddIgnoredActor(*It);
    }

    TArray<FVector> Out;
    Out.Reserve(Path.Num());
    Out.Add(Path[0]);
    float PreviousGroundZ = Path[0].Z;
    const float StepLimit = FMath::Max(0.f, MaxStepZ);

    for (int32 Index = 1; Index < Path.Num() - 1; ++Index)
    {
        const FVector& Point = Path[Index];
        FHitResult Hit;
        float GroundZ = 0.f;
        bool bHit = false;

        // ① 以"导航 Z 与上一贴地点"中较高的那个为参照向下找地面：既能吸到导航点所在层，也不会上浮到屋顶。
        const float High = FMath::Max(Point.Z, PreviousGroundZ) + 150.f;
        const float Low = FMath::Min(Point.Z, PreviousGroundZ) - 600.f;
        if (World->LineTraceSingleByObjectType(Hit, FVector(Point.X, Point.Y, High),
            FVector(Point.X, Point.Y, Low), Objects, Params))
        {
            GroundZ = Hit.Location.Z;
            bHit = true;
        }

        // ② 导航 Z 落在别的楼层：宁可在同一 XY 上按"上一贴地点所在层"重新找地面，也不让路径跳层。
        if (!bHit || !IsFloorContinuous(PreviousGroundZ, GroundZ, StepLimit)
            || GroundZ < LayerMinZ - 400.f || GroundZ > LayerMaxZ + 400.f)
        {
            const FVector Start(Point.X, Point.Y, PreviousGroundZ + 150.f);
            const FVector End(Point.X, Point.Y, PreviousGroundZ - 600.f);
            if (World->LineTraceSingleByObjectType(Hit, Start, End, Objects, Params))
            {
                const float SameFloorZ = Hit.Location.Z;
                if (IsFloorContinuous(PreviousGroundZ, SameFloorZ, FMath::Min(StepLimit, 80.f))
                    && SameFloorZ >= LayerMinZ - 400.f && SameFloorZ <= LayerMaxZ + 400.f)
                {
                    GroundZ = SameFloorZ;
                    bHit = true;
                }
                else
                {
                    bHit = false;
                }
            }
            else
            {
                bHit = false;
            }
        }

        if (!bHit)
        {
            ++OutDropped;
            continue;
        }

        FVector Grounded = Point;
        // 与地面差 <=30cm 的导航点保持原样：本图实测只差 3~10cm，预检行为与改动前一致（不因微调降低生成成功率）；
        // 超过 30cm（悬空/跨层）才真正贴地或丢弃。
        if (FMath::Abs(GroundZ - Point.Z) > 30.f)
        {
            Grounded.Z = GroundZ;
            OutMaxDelta = FMath::Max(OutMaxDelta, FMath::Abs(GroundZ - Point.Z));
            ++OutAdjusted;
        }
        Out.Add(Grounded);
        PreviousGroundZ = GroundZ;
    }

    Out.Add(Path.Last());
    Path = MoveTemp(Out);
}
