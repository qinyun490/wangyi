// 系统：刷怪 / 职责：边缘过境路径的纯几何工具——四条边随机取样、目的地挑选（≥40% 对角线）、3~5 个中间点的横向抖动；以及玩家附近动态加载的绕人路径取样 / 信号：无 / 方法：EdgeName, SampleEdgePoint, FarthestCorner, BuildRawPath, BuildPlayerCenteredPath, PathLength / 依赖：CoreMinimal, FBox, FRandomStream
// 挂载场景：ARuinsSquadDirector 的边缘过境生成（RuinsSquadDirector_Edge.cpp）调用；本文件不碰世界与导航，便于回归测试
#pragma once

#include "CoreMinimal.h"

/**
 * 边缘过境（Ruins.SquadMode=1）的路径几何。
 *
 * 需求口径（L0，2026-12-10）：巡逻队从**地图随机边缘**生成，沿**自动生成**的路径走向**另一个边缘**后离场。
 * 本文件只负责"点从哪来"：在包围盒四条边上随机取点、向内侧收缩 2~5 米、目的地换一条边且
 * 距离不小于对角线的 40%、中间 3~5 个等分点带 5%~10% 的横向抖动。导航吸附由调用方做
 * （吸不上就保留原点 / 丢弃中间点），这样几何规则可以脱离世界单测。
 */
class WANGYI_API FRuinsSquadTransit
{
public:
    // 边编号：与 FBox 的 Min/Max 轴一一对应（0/1 一组、2/3 一组），日志里翻成中文
    enum EEdge : int32
    {
        West = 0,    // X = Min
        East = 1,    // X = Max
        South = 2,   // Y = Min
        North = 3,   // Y = Max
    };

    /** 边的中文名（日志用）：西 / 东 / 南 / 北 */
    static const TCHAR* EdgeName(int32 Edge);

    /**
     * 在一条边上随机取一点，并向地图内侧收缩 Inset 厘米（XY），Z 取包围盒中心。
     * 契约：Bounds 必须有效（调用方保证）；Inset 会被夹到短边的 1/4，避免小图采样点越界。
     */
    static FVector SampleEdgePoint(const FBox& Bounds, int32 Edge, FRandomStream& Stream, float Inset);

    /** 四个"内缩角"里离 Start 最远的那个（目的地兜底：任意内点到最远角的距离 ≥ 半个对角线） */
    static FVector FarthestCorner(const FBox& Bounds, const FVector& Start, float Inset, int32& OutEdge);

    /**
     * 生成 [出生点, 中间点×3~5, 目的地] 的原始路径（**未做导航吸附**）。
     * @param OutStartEdge/OutDestEdge 采样到的边编号（日志用）
     * @param MinDistanceRatio 目的地与出生点的最小距离 / 对角线，默认 0.4
     * @return Bounds 无效或退化（短边 < 500cm）时返回 false
     */
    static bool BuildRawPath(const FBox& Bounds, FRandomStream& Stream, TArray<FVector>& OutPoints,
        int32& OutStartEdge, int32& OutDestEdge, float MinDistanceRatio = 0.4f);

    /**
     * 玩家附近的动态加载（Ruins.SquadMode=1，L0 2026-12-16）：以 PlayerLocation 为圆心取样一条
     * 从一侧经过玩家附近、走向另一侧的原始路径（**未做导航吸附**）。
     * 出生点半径 ∈ [MinRadius, MaxRadius]、角度均匀随机；目的地半径同样在该区间，
     * 与出生方向夹角 ∈ [120°, 240°]；中间 3~5 点等分并加 5%~10% 弦长的横向抖动。
     * 契约：MaxRadius <= 0 或退化时返回 false；返回 true 时 OutPoints 至少 5 点（首=出生点、末=目的地）。
     */
    static bool BuildPlayerCenteredPath(const FVector& PlayerLocation, float MinRadius, float MaxRadius,
        FRandomStream& Stream, TArray<FVector>& OutPoints);

    /** 折线长度（厘米，只算 XY）：验收"位移持续增长"和日志用 */
    static float PathLength(const TArray<FVector>& Points);
};

// ==== 边缘过境开关（变量实体与 FAutoConsoleVariableRef 在 RuinsSquadTransit.cpp）====
// 0 = 旧固定点位（A/B 与回退用，保留原逻辑）；1 = 新边缘过境（默认，需求方 2026-12-10 口径）
extern int32 GRuinsSquadMode;
// 错峰生成间隔（秒）：每过一个间隔才尝试生成**一支**队伍，默认 6 秒
extern float GRuinsSquadSpawnInterval;
// 1 = 被 AI 移动 LOD 冻结的队伍沿路径廉价推进（不扫掠/不寻路），默认开
extern int32 GRuinsSquadFrozenAdvance;
// 冻结推进的批量间隔（秒）：远处看不见，按间隔批量位移（默认 0.2s = 5Hz），
// 避免每帧几十次 SetActorLocation 带来的重叠/物理侧开销
extern float GRuinsSquadFrozenInterval;

// ==== 玩家附近动态加载（L0 2026-12-16）====
// 生成用的最大半径（厘米，默认 8000 = 80 米）：出生点只在玩家这个圈内取
extern float GRuinsLoadRadius;
// 卸载半径（厘米，默认 10000 = 100 米，必须 > LoadRadius 形成滞回）：任何成员超出就整队卸载
extern float GRuinsUnloadRadius;
// 最小生成距离（厘米，默认 3000 = 30 米）：不在玩家脸上凭空刷
extern float GRuinsSpawnMinDistance;
