// 系统：刷怪 / 职责：边缘过境路径的纯几何工具——四条边取样、按玩家位置选最近的地图边界出生并去对侧边界、3~5 个中间点横向抖动；以及刷新时钟与队伍上限的纯判定 / 信号：无 / 方法：EdgeName, SampleEdgePoint, FarthestCorner, BuildRawPath, NearestEdge, BuildBoundaryPath, AdvanceSpawnClock, CanSpawnEdgeSquad, PathLength / 依赖：CoreMinimal, FBox, FRandomStream
// 挂载场景：ARuinsSquadDirector 的边缘过境生成（RuinsSquadDirector_Edge.cpp）调用；本文件不碰世界与导航，便于回归测试
#pragma once

#include "CoreMinimal.h"

class UWorld;

/**
 * 边缘过境（Ruins.SquadMode=1）的路径几何。
 *
 * L0 口径（2026-12-29）：巡逻队从**离玩家最近的地图边界**生成，沿自动生成的路径横穿走到**对侧边界**后离场。
 * 本文件只负责"点从哪来"：在包围盒四条边上取点、向内侧收缩 2~5 米、目的地取对侧边、
 * 中间 3~5 个等分点带 5%~10% 的横向抖动。导航吸附由调用方做，这样几何规则可以脱离世界单测。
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

    /** 四个"内缩角"里离 Start 最远的那个（目的地兜底） */
    static FVector FarthestCorner(const FBox& Bounds, const FVector& Start, float Inset, int32& OutEdge);

    /**
     * 生成 [出生点, 中间点×3~5, 目的地] 的原始路径（**未做导航吸附**）。
     * 出生边随机、目的地换一条边且距离不小于对角线的 40%。
     * @param OutStartEdge/OutDestEdge 采样到的边编号（日志用）
     * @param MinDistanceRatio 目的地与出生点的最小距离 / 对角线，默认 0.4
     * @return Bounds 无效或退化（短边 < 500cm）时返回 false
     */
    static bool BuildRawPath(const FBox& Bounds, FRandomStream& Stream, TArray<FVector>& OutPoints,
        int32& OutStartEdge, int32& OutDestEdge, float MinDistanceRatio = 0.4f);

    /** 距 NearPoint 最近的地图边界（按 XY 到四条边的垂直距离；并列时按 西/东/南/北 优先） */
    static int32 NearestEdge(const FBox& Bounds, const FVector& NearPoint);

    /**
     * L0 2026-12-29：出生点取**离玩家最近的边界**、目的地取**对侧边界**（West↔East / South↔North），
     * 沿边随机抖动 2~5 米；中间 3~5 点等分 + 5%~10% 短边的横向抖动（夹回内缩后的包围盒）。
     * 契约：Bounds 无效或退化时返回 false；返回 true 时 OutPoints 至少 5 点（首=出生点、末=目的地）。
     */
    static bool BuildBoundaryPath(const FBox& Bounds, const FVector& NearPoint, FRandomStream& Stream,
        TArray<FVector>& OutPoints, int32& OutStartEdge, int32& OutDestEdge);

    /** 刷新时钟纯推进：返回 max(0, Timer - max(0, DeltaSeconds))；满员时调用方停在 0 等名额 */
    static float AdvanceSpawnClock(float Timer, float DeltaSeconds);

    /** 上限判定纯函数：当前边缘队数 < 上限才允许生成（上限 <= 0 视为不允许） */
    static bool CanSpawnEdgeSquad(int32 AliveEdgeSquads, int32 MaxSquads);

    /** 折线长度（厘米，只算 XY）：验收"位移持续增长"和日志用 */
    static float PathLength(const TArray<FVector>& Points);

    /** 纯判定：两点地面高度差是否还在同一层可走范围（楼梯/坡道连续）。 */
    static bool IsFloorContinuous(float FromGroundZ, float ToGroundZ, float MaxStepZ);

    /**
     * 2026-12-30：把导航路径的**内部点**逐点贴到"从上一个贴地点可达的地面"（只改 Z、不动 XY，保留首尾端点）。
     * 导航网格点可能悬空/落在别的楼层，运行时却按地面贴地；不贴地会让预检通过、运行时被挡。
     * OutAdjusted=修正 Z 的点数、OutDropped=与上一层不连续而丢弃的点数、OutMaxDelta=修正点与导航原 Z 的最大偏差。
     */
    static void CanonicalizeGroundPath(UWorld* World, TArray<FVector>& Path, float MaxStepZ,
        float LayerMinZ, float LayerMaxZ, int32& OutAdjusted, int32& OutDropped, float& OutMaxDelta);
};

// ==== 边缘过境开关（变量实体与 FAutoConsoleVariableRef 在 RuinsSquadTransit.cpp）====
// 0 = 旧固定点位（A/B 与回退用，保留原逻辑）；1 = 新边缘过境（默认）
extern int32 GRuinsSquadMode;
// 刷新时钟间隔（秒）：每过一个间隔才尝试生成一支队伍（默认 15 秒）
extern float GRuinsSquadSpawnInterval;
// 小怪巡逻队人数（默认 12；实际在 ±2 内随机 → 10~14；首领队恒 1）
extern int32 GRuinsSquadNormalSize;
// 首领巡逻队概率（默认 0.1 = 10%）
extern float GRuinsSquadBossChance;
// 场上边缘巡逻队总数上限（地表+地下、两种队型合计，默认 4）
extern int32 GRuinsSquadMaxCount;
// 1 = 被 AI 移动 LOD 冻结的队伍沿路径廉价推进（不扫掠/不寻路），默认开
extern int32 GRuinsSquadFrozenAdvance;
// 导航路径点贴地/同层连续性最大高度差（cm，默认 300；超过视为跨层/跳层点）
extern float GRuinsSquadPathMaxStepZ;
// 冻结推进的批量间隔（秒）：远处看不见，按间隔批量位移（默认 0.2s = 5Hz）
extern float GRuinsSquadFrozenInterval;
