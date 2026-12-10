// 系统：刷怪 / 职责：遗迹巡逻编队生成——把巡逻单位从"单体"改成"有编制的队伍"：先定队伍总人数再按比例分型（侦察/支援/基础/远程），沿 ARuinsPatrolPoint 路点路线刷出；强力型不进队、单独刷；地下层按总数封顶 / 信号：无 / 方法：ComposeSquad, SpawnSquadsForLevel / 依赖：ARuinsPatrolPoint, AMJEnemy_*, ULevel
// 挂载场景：由 ARuinsMapGameMode 在子关卡加载后调用（替代原先 ARuinsPatrolGuard::Populate 的单体刷法）
#pragma once

#include "CoreMinimal.h"

class ARuinsPatrolPoint;
class AEnemyCharacter;
class ULevel;

/**
 * 巡逻编队生成器。
 *
 * 口径（需求方 2026-12-02 定）：
 *   1. 所有怪只有五种类型：基础 / 远程 / 支援 / 侦察 / 强力；
 *   2. 寻路复用巡逻守卫那套路点（ARuinsPatrolPoint），不再另起一套；
 *   3. 巡逻单位从"单体"变成"队伍"：侦察 1~3、支援 1、基础 3~5、远程 1~5；
 *   4. 强力型不进队（血厚慢速，会把一支小队拉成肉盾阵），单独刷；
 *   5. 地下层按总数封顶，减少地下怪物数量。
 *
 * 队伍规模按"先定总人数再按比例分型"取，避免直接随机出 14 只挤在窄路上（会互顶）。
 */
class WANGYI_API FRuinsSquadBuilder
{
public:
    /** 一支队伍的构成（按型计数） */
    struct FSquadRoster
    {
        int32 Scout = 1;
        int32 Support = 1;
        int32 Basic = 3;
        int32 Ranged = 1;

        int32 Total() const { return Scout + Support + Basic + Ranged; }
    };

    // 地下层总量上限：超过就不再刷（"减少地下怪物数量"的具体落点）
    static constexpr int32 DungeonEnemyCap = 12;

    // 地表总量上限：同时在场最多 30 只巡逻怪（需求方 2026-12-02 追加）
    static constexpr int32 SurfaceEnemyCap = 30;

    // 每 N 条路线单独刷一只强力型（不进队）
    static constexpr int32 HeavyEveryNRoutes = 3;

    // 三档队伍总人数：普通 / 加强 / 大队
    static constexpr int32 SquadSizeSmall = 6;
    static constexpr int32 SquadSizeMedium = 9;
    static constexpr int32 SquadSizeLarge = 12;

    /**
     * 按"先定总人数再按比例分型"给出队伍构成，并把每型夹在需求方给的区间里：
     * 侦察 1~3 / 支援固定 1 / 基础 3~5 / 远程 1~5。
     * 夹紧后若总数与目标不符，从区间更宽的基础、远程里补/退。
     */
    static FSquadRoster ComposeSquad(int32 TotalMembers);

    /** 强度档位（路线首点 GuardCount 1/2/3）→ 队伍总人数（6/9/12） */
    static int32 SquadSizeForStrength(int32 Strength);

    /**
     * 在一条路线上按编制刷出一支队伍。
     * @param OutMembers 输出成员；**第一个是侦察型领队**，其余已通过 AssignSquadLeader 挂上它
     * @return 实际刷出的数量（= OutMembers.Num()）
     */
    static int32 BuildSquad(ULevel* Level, const TArray<ARuinsPatrolPoint*>& Points, int32 Strength,
        TArray<AEnemyCharacter*>& OutMembers, int32 MaxMembers = MAX_int32);

    /**
     * 边缘过境专用：沿一条"临时生成的穿越路径"刷一支队伍。
     * 与 BuildSquad 的差别只有站位——全体成员从**路径起点附近**一起进场（沿首段拉开），
     * 不再按比例铺满整条路线；路线本身由队伍共享（领队走点、跟随者跟队）。
     */
    static int32 BuildSquadOnPath(ULevel* Level, const TArray<ARuinsPatrolPoint*>& Points, int32 Strength,
        TArray<AEnemyCharacter*>& OutMembers, int32 MaxMembers = MAX_int32, bool bIncludeHeavy = false);

    /**
     * 扫一个子关卡里的路点、按路线刷编队。
     * @param Level    子关卡（持久层或流式层）
     * @param bDungeon 地下层：按 DungeonEnemyCap 封顶
     * @return 实际刷出的怪物数
     */
    static int32 SpawnSquadsForLevel(ULevel* Level, bool bDungeon);

private:
    static AEnemyCharacter* SpawnOnRoute(ULevel* Level, TSubclassOf<AEnemyCharacter> Class,
        const TArray<ARuinsPatrolPoint*>& Points, int32 StartIndex, float LateralOffset);

    /** 在指定世界坐标刷一只（SpawnOnRoute / BuildSquadOnPath 共用；生成耗时计入仪表） */
    static AEnemyCharacter* SpawnAtLocation(ULevel* Level, TSubclassOf<AEnemyCharacter> Class, const FVector& Location);
};
