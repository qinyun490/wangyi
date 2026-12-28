// 系统：刷怪 / 职责：边缘过境路径工具与模式开关（Ruins.SquadMode / SquadSpawnInterval / SquadNormalSize / SquadBossChance / SquadMaxCount / SquadFrozen*）的实现 / 信号：无 / 方法：见头文件 / 依赖：见头文件
// 挂载场景：见头文件
#include "AI/RuinsSquadTransit.h"

#include "HAL/IConsoleManager.h"

// ==== 开关（2026-12-10）====
// Ruins.SquadMode：0 = 旧"固定点位 + 手工路点 + 一次刷满"（保留，供 A/B 与回退）；1 = 新边缘过境。
int32 GRuinsSquadMode = 1;
static FAutoConsoleVariableRef GRuinsSquadModeRef(
    TEXT("Ruins.SquadMode"),
    GRuinsSquadMode,
    TEXT("巡逻队生成方式：1=边缘过境（默认：离玩家最近的地图边界出生→自动路径横穿→对侧边界离场，错峰一支支刷）；0=旧固定点位+手工路点+一次刷满"),
    ECVF_Default);

float GRuinsSquadSpawnInterval = 15.f;
static FAutoConsoleVariableRef GRuinsSquadSpawnIntervalRef(
    TEXT("Ruins.SquadSpawnInterval"),
    GRuinsSquadSpawnInterval,
    TEXT("边缘过境刷新时钟：每多少秒只尝试生成一支队伍（默认 15.0；最多 Ruins.SquadMaxCount 队）"),
    ECVF_Default);

int32 GRuinsSquadNormalSize = 12;
static FAutoConsoleVariableRef GRuinsSquadNormalSizeRef(
    TEXT("Ruins.SquadNormalSize"),
    GRuinsSquadNormalSize,
    TEXT("边缘过境小怪队人数（默认 12；实际在 ±2 内随机 → 10~14；首领队恒 1）"),
    ECVF_Default);

float GRuinsSquadBossChance = 0.1f;
static FAutoConsoleVariableRef GRuinsSquadBossChanceRef(
    TEXT("Ruins.SquadBossChance"),
    GRuinsSquadBossChance,
    TEXT("边缘过境刷新时替换为首领队的概率（默认 0.1 = 10%；1.0 可在验收时强制首领队）"),
    ECVF_Default);

int32 GRuinsSquadMaxCount = 4;
static FAutoConsoleVariableRef GRuinsSquadMaxCountRef(
    TEXT("Ruins.SquadMaxCount"),
    GRuinsSquadMaxCount,
    TEXT("边缘过境场上队伍总数上限（地表+地下、两种队型合计，默认 4；达到上限后不再刷新）"),
    ECVF_Default);

int32 GRuinsSquadFrozenAdvance = 1;
static FAutoConsoleVariableRef GRuinsSquadFrozenAdvanceRef(
    TEXT("Ruins.SquadFrozenAdvance"),
    GRuinsSquadFrozenAdvance,
    TEXT("边缘过境：被 AI 移动 LOD 冻结的队伍是否沿路径廉价推进（1=开，默认；0=冻结就停住，便于对照）"),
    ECVF_Default);

float GRuinsSquadFrozenInterval = 0.2f;
static FAutoConsoleVariableRef GRuinsSquadFrozenIntervalRef(
    TEXT("Ruins.SquadFrozenInterval"),
    GRuinsSquadFrozenInterval,
    TEXT("边缘过境：冻结推进的批量间隔（秒，默认 0.2=5Hz；远处看不见，批量位移换取帧时间）"),
    ECVF_Default);

namespace
{
    // 出生/目的地边上的内缩范围（厘米）：2~5 米，避免正好卡在边界外
    constexpr float EdgeInsetMin = 200.f;
    constexpr float EdgeInsetMax = 500.f;
}

const TCHAR* FRuinsSquadTransit::EdgeName(int32 Edge)
{
    switch (Edge)
    {
    case West:  return TEXT("西");
    case East:  return TEXT("东");
    case South: return TEXT("南");
    case North: return TEXT("北");
    default:    return TEXT("未知");
    }
}

FVector FRuinsSquadTransit::SampleEdgePoint(const FBox& Bounds, int32 Edge, FRandomStream& Stream, float Inset)
{
    const FVector Min = Bounds.Min;
    const FVector Max = Bounds.Max;

    // 小图保护：内缩量不超过短边的 1/4，否则 X0 > X1 会采出界
    const float InX = FMath::Min(Inset, FMath::Max(0.f, (Max.X - Min.X) * 0.25f));
    const float InY = FMath::Min(Inset, FMath::Max(0.f, (Max.Y - Min.Y) * 0.25f));
    const float X0 = Min.X + InX, X1 = Max.X - InX;
    const float Y0 = Min.Y + InY, Y1 = Max.Y - InY;
    const float Z = (Min.Z + Max.Z) * 0.5f;

    switch (Edge)
    {
    case West:  return FVector(X0, Stream.FRandRange(Y0, Y1), Z);
    case East:  return FVector(X1, Stream.FRandRange(Y0, Y1), Z);
    case South: return FVector(Stream.FRandRange(X0, X1), Y0, Z);
    case North: return FVector(Stream.FRandRange(X0, X1), Y1, Z);
    default:    return FVector((X0 + X1) * 0.5f, (Y0 + Y1) * 0.5f, Z);
    }
}

FVector FRuinsSquadTransit::FarthestCorner(const FBox& Bounds, const FVector& Start, float Inset, int32& OutEdge)
{
    const FVector Min = Bounds.Min;
    const FVector Max = Bounds.Max;
    const float InX = FMath::Min(Inset, FMath::Max(0.f, (Max.X - Min.X) * 0.25f));
    const float InY = FMath::Min(Inset, FMath::Max(0.f, (Max.Y - Min.Y) * 0.25f));
    const float X0 = Min.X + InX, X1 = Max.X - InX;
    const float Y0 = Min.Y + InY, Y1 = Max.Y - InY;
    const float Z = (Min.Z + Max.Z) * 0.5f;

    const FVector Corners[4] = {
        FVector(X0, Y0, Z), FVector(X1, Y0, Z), FVector(X0, Y1, Z), FVector(X1, Y1, Z)
    };
    int32 Best = 0;
    float BestDist = -1.f;
    for (int32 i = 0; i < 4; ++i)
    {
        const float D = FVector::Dist2D(Start, Corners[i]);
        if (D > BestDist)
        {
            BestDist = D;
            Best = i;
        }
    }

    // 角落同时属于两条边：按"与出生点拉开得更多"的那条轴给边名，日志里方向感更直观
    const FVector Corner = Corners[Best];
    const float MidX = (X0 + X1) * 0.5f;
    const float MidY = (Y0 + Y1) * 0.5f;
    if (FMath::Abs(Corner.X - Start.X) >= FMath::Abs(Corner.Y - Start.Y))
    {
        OutEdge = (Corner.X <= MidX) ? West : East;
    }
    else
    {
        OutEdge = (Corner.Y <= MidY) ? South : North;
    }
    return Corner;
}

bool FRuinsSquadTransit::BuildRawPath(const FBox& Bounds, FRandomStream& Stream, TArray<FVector>& OutPoints,
    int32& OutStartEdge, int32& OutDestEdge, float MinDistanceRatio)
{
    OutPoints.Reset();
    OutStartEdge = -1;
    OutDestEdge = -1;
    if (!Bounds.IsValid) return false;

    const FVector Size = Bounds.GetSize();
    const float Diag = FMath::Sqrt(Size.X * Size.X + Size.Y * Size.Y);
    if (Diag < 500.f) return false;   // 退化包围盒：采出来的"边缘"没有意义

    const float Inset = Stream.FRandRange(EdgeInsetMin, EdgeInsetMax);
    OutStartEdge = Stream.RandRange(0, 3);
    const FVector Start = SampleEdgePoint(Bounds, OutStartEdge, Stream, Inset);

    // 目的地：换一条边取样（相对边权重 50%，两条相邻边各 25%——保证方向感明显）
    const int32 Opposite = (OutStartEdge % 2 == 0) ? (OutStartEdge + 1) : (OutStartEdge - 1);
    const int32 AdjA = (OutStartEdge >= 2) ? 0 : 2;
    const int32 AdjB = (OutStartEdge >= 2) ? 1 : 3;
    const float MinDist = Diag * FMath::Clamp(MinDistanceRatio, 0.f, 0.95f);

    FVector End = FVector::ZeroVector;
    FVector BestEnd = FVector::ZeroVector;
    int32 BestEdge = Opposite;
    float BestDist = -1.f;
    bool bFound = false;
    for (int32 Attempt = 0; Attempt < 12 && !bFound; ++Attempt)
    {
        const float Roll = Stream.FRand();
        const int32 Edge = (Roll < 0.5f) ? Opposite : ((Roll < 0.75f) ? AdjA : AdjB);
        const FVector Candidate = SampleEdgePoint(Bounds, Edge, Stream, Inset);
        const float Distance = FVector::Dist2D(Start, Candidate);
        if (Distance > BestDist)
        {
            BestDist = Distance;
            BestEnd = Candidate;
            BestEdge = Edge;
        }
        if (Distance >= MinDist)
        {
            End = Candidate;
            OutDestEdge = Edge;
            bFound = true;
        }
    }
    if (!bFound)
    {
        // 兜底：最远的内缩角。任意内点到最远角的距离 ≥ 半个对角线，天然满足 40% 要求。
        End = FarthestCorner(Bounds, Start, Inset, OutDestEdge);
    }
    else
    {
        // BestEnd/BestEdge 只是"最好的一次尝试"，命中时不需要它们
        (void)BestEnd;
        (void)BestEdge;
    }

    // 中间点：等分 3~5 个，每个加 5%~10% 短边的横向抖动（垂直于主方向），再夹回内缩后的包围盒
    const int32 MidCount = Stream.RandRange(3, 5);
    const FVector Dir = (End - Start).GetSafeNormal2D();
    if (Dir.IsNearlyZero()) return false;
    const FVector Right(-Dir.Y, Dir.X, 0.f);
    const float JitterBase = FMath::Max(1000.f, FMath::Min(Size.X, Size.Y));

    const float InX = FMath::Min(Inset, FMath::Max(0.f, Size.X * 0.25f));
    const float InY = FMath::Min(Inset, FMath::Max(0.f, Size.Y * 0.25f));
    const float X0 = Bounds.Min.X + InX, X1 = Bounds.Max.X - InX;
    const float Y0 = Bounds.Min.Y + InY, Y1 = Bounds.Max.Y - InY;

    OutPoints.Reserve(MidCount + 2);
    OutPoints.Add(Start);
    for (int32 i = 1; i <= MidCount; ++i)
    {
        const float T = (float)i / (float)(MidCount + 1);
        FVector Point = FMath::Lerp(Start, End, T);
        const float Amplitude = Stream.FRandRange(0.05f, 0.10f) * JitterBase;
        Point += Right * (Stream.FRandRange(-1.f, 1.f) * Amplitude);
        Point.X = FMath::Clamp(Point.X, X0, X1);
        Point.Y = FMath::Clamp(Point.Y, Y0, Y1);
        OutPoints.Add(Point);
    }
    OutPoints.Add(End);
    return true;
}

int32 FRuinsSquadTransit::NearestEdge(const FBox& Bounds, const FVector& NearPoint)
{
    const float DistWest = FMath::Abs(NearPoint.X - Bounds.Min.X);
    const float DistEast = FMath::Abs(NearPoint.X - Bounds.Max.X);
    const float DistSouth = FMath::Abs(NearPoint.Y - Bounds.Min.Y);
    const float DistNorth = FMath::Abs(NearPoint.Y - Bounds.Max.Y);

    // 并列时按 西/东/南/北 的固定顺序，保证同一玩家位置不会随机换边
    if (DistWest <= DistEast && DistWest <= DistSouth && DistWest <= DistNorth) return West;
    if (DistEast <= DistSouth && DistEast <= DistNorth) return East;
    return (DistSouth <= DistNorth) ? South : North;
}

bool FRuinsSquadTransit::BuildBoundaryPath(const FBox& Bounds, const FVector& NearPoint, FRandomStream& Stream,
    TArray<FVector>& OutPoints, int32& OutStartEdge, int32& OutDestEdge)
{
    OutPoints.Reset();
    OutStartEdge = -1;
    OutDestEdge = -1;
    if (!Bounds.IsValid) return false;

    const FVector Size = Bounds.GetSize();
    const float Diag = FMath::Sqrt(Size.X * Size.X + Size.Y * Size.Y);
    if (Diag < 500.f) return false;   // 退化包围盒：采出来的"边界"没有意义

    OutStartEdge = NearestEdge(Bounds, NearPoint);
    OutDestEdge = (OutStartEdge == West) ? East : (OutStartEdge == East) ? West
        : (OutStartEdge == South) ? North : South;

    // 出生/目的地都从边界内侧 2~5 米取点：出生边随机抖动、目的地取对侧边随机抖动
    const float Inset = Stream.FRandRange(EdgeInsetMin, EdgeInsetMax);
    const FVector Start = SampleEdgePoint(Bounds, OutStartEdge, Stream, Inset);
    const FVector End = SampleEdgePoint(Bounds, OutDestEdge, Stream, Inset);

    const FVector Dir = (End - Start).GetSafeNormal2D();
    if (Dir.IsNearlyZero()) return false;
    const FVector Right(-Dir.Y, Dir.X, 0.f);

    // 中间点：等分 3~5 个，每个加 5%~10% 短边的横向抖动，再夹回内缩后的包围盒
    const int32 MidCount = Stream.RandRange(3, 5);
    const float JitterBase = FMath::Max(1000.f, FMath::Min(Size.X, Size.Y));
    const float InX = FMath::Min(Inset, FMath::Max(0.f, Size.X * 0.25f));
    const float InY = FMath::Min(Inset, FMath::Max(0.f, Size.Y * 0.25f));
    const float X0 = Bounds.Min.X + InX, X1 = Bounds.Max.X - InX;
    const float Y0 = Bounds.Min.Y + InY, Y1 = Bounds.Max.Y - InY;

    OutPoints.Reserve(MidCount + 2);
    OutPoints.Add(Start);
    for (int32 i = 1; i <= MidCount; ++i)
    {
        const float T = (float)i / (float)(MidCount + 1);
        FVector Point = FMath::Lerp(Start, End, T);
        const float Amplitude = Stream.FRandRange(0.05f, 0.10f) * JitterBase;
        Point += Right * (Stream.FRandRange(-1.f, 1.f) * Amplitude);
        Point.X = FMath::Clamp(Point.X, X0, X1);
        Point.Y = FMath::Clamp(Point.Y, Y0, Y1);
        OutPoints.Add(Point);
    }
    OutPoints.Add(End);
    return true;
}

float FRuinsSquadTransit::AdvanceSpawnClock(float Timer, float DeltaSeconds)
{
    // 满员/无事可做时 Timer 停在 0，不会变成负数，也不会偷偷攒下一次的额度
    return FMath::Max(0.f, Timer - FMath::Max(0.f, DeltaSeconds));
}

bool FRuinsSquadTransit::CanSpawnEdgeSquad(int32 AliveEdgeSquads, int32 MaxSquads)
{
    return MaxSquads > 0 && AliveEdgeSquads < MaxSquads;
}

float FRuinsSquadTransit::PathLength(const TArray<FVector>& Points)
{
    float Length = 0.f;
    for (int32 i = 1; i < Points.Num(); ++i)
    {
        Length += FVector::Dist2D(Points[i - 1], Points[i]);
    }
    return Length;
}
