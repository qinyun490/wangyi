// 系统：刷怪 / 职责：遗迹巡逻编队调度器——维持地表/地下的巡逻总量上限（死亡或离场后补刷），并让"横穿队伍"沿开放路线走到终点后离场（过程中发现过玩家的队伍不离场）/ 信号：无 / 方法：RegisterLevel, Tick, CountAlive, TrySpawnOne / 依赖：FRuinsSquadBuilder, AEnemyCharacter, ARuinsPatrolPoint, ULevel
// 挂载场景：由 ARuinsMapGameMode 在子关卡可见后创建/登记；每个 GameMode 一个
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RuinsSquadDirector.generated.h"

class AAIController;
class AEnemyCharacter;
class ARuinsPatrolPoint;
class ULevel;

UCLASS()
class WANGYI_API ARuinsSquadDirector : public AActor
{
    GENERATED_BODY()

public:
    ARuinsSquadDirector();

    /** 一支在编的巡逻队 */
    struct FSquad
    {
        TArray<TWeakObjectPtr<AEnemyCharacter>> Members;
        TArray<ARuinsPatrolPoint*> Points;
        FName RouteName;
        bool bDungeon = false;
        // 开放路线（首点=地图边缘入口、末点=出口）→ 走到终点可以"离场"
        bool bTransit = false;
        // 当前是否处于战斗（每帧刷新，**不是粘性标记**）：
        // 脱战后队伍会自己回到路线继续巡逻，走到终点照常离场（需求方 2026-12-02 口径）。
        bool bInCombat = false;
        // 队头卡住看门狗（2026-12-02）：锚点 + 在锚点附近原地不动的累计时长。
        // 放在队伍上而不是怪物上，是为了"每队只判一次队头"，代价与队伍数成正比。
        FVector HeadAnchor = FVector::ZeroVector;
        float HeadNoProgressSeconds = 0.f;
        bool bHeadAnchorValid = false;
        // 上一次"换路点 / 重下移动指令"的世界时刻（秒）。两条触发分支都受它的最小间隔约束
        // （RepathMinInterval，2026-12-07 治"卡顿"）：反复 MoveTo 会把寻路请求一直打回起点。
        float LastRepathTime = -1000.f;
    };

    /** 由 GameMode 在子关卡可见后调用：登记该层的路线，并立刻按上限刷满 */
    void RegisterLevel(ULevel* Level, bool bDungeon);

    /** 把当前编队状态打到日志（控制台命令 Ruins.SquadStatus 用；也可在蓝图里调） */
    void DumpStatus() const;

    virtual void Tick(float DeltaSeconds) override;

    // 补刷检查间隔（秒）
    UPROPERTY(EditAnywhere, Category = "Squad")
    float RefreshInterval = 1.5f;

    // 到达"终点"的判定半径：横穿队伍走到离末点这么近就算出图
    UPROPERTY(EditAnywhere, Category = "Squad")
    float ExitRadius = 400.f;

    // 同时在场上限
    UPROPERTY(EditAnywhere, Category = "Squad")
    int32 SurfaceCap = 30;

    UPROPERTY(EditAnywhere, Category = "Squad")
    int32 DungeonCap = 12;

    // ==== 队头卡住看门狗（2026-12-02）====
    // 需求方反馈"巡逻队原地不动"。实测两个来源：
    //   ① 队头的 MoveTo 早就停了（到了点没人推进 / 寻路请求失败后没人重下）——AI 认为自己在待命；
    //   ② 队头被后面的队员顶住（MoveStatus 还是 Moving，但位移≈0）。
    // 用"一个时间窗口内的实际位移"判定，不看瞬时速度：BTTask_Wait 之类会让速度短暂为 0。
    // 窗口内位移 < HeadStuckMinMove 才算没动；两条分支的窗口分开：
    //   ① 用 HeadStuckWindow（短，3 秒：待命是明确信号）；
    //   ② 用 HeadPushRetryWindow（长，6 秒：给"正在挤过去"留余地，别误伤）。
    UPROPERTY(EditAnywhere, Category = "Squad", meta = (DisplayName = "队头卡住观察窗口（秒）", ClampMin = "0.5"))
    float HeadStuckWindow = 3.f;

    UPROPERTY(EditAnywhere, Category = "Squad", meta = (DisplayName = "队头卡住最小位移（厘米）", ClampMin = "1"))
    float HeadStuckMinMove = 50.f;

    UPROPERTY(EditAnywhere, Category = "Squad", meta = (DisplayName = "队头被推挤重下指令窗口（秒）", ClampMin = "1"))
    float HeadPushRetryWindow = 6.f;

    // ==== 限频与自证（2026-12-07 治"卡顿"）====
    // 看门狗原来**每帧**跑，而这张图导航网格不连通、多数队伍长期处于"卡住"状态，
    // 于是每帧都在做重诊断 → 周期性顿卡。改成定时跑；实际经过的时间由累加器给出（不用硬编码）。
    UPROPERTY(EditAnywhere, Category = "Squad", meta = (DisplayName = "队头看门狗间隔（秒）", ClampMin = "0.05"))
    float HeadWatchdogInterval = 0.5f;

    // 同一支队伍两次"换路点 / 重下移动指令"之间的最小间隔（秒）：给寻路留出完成时间，
    // 避免刚下发就被下一次触发打回起点。
    UPROPERTY(EditAnywhere, Category = "Squad", meta = (DisplayName = "重下指令最小间隔（秒）", ClampMin = "0.5"))
    float RepathMinInterval = 2.f;

    // [Perf] 看门狗耗时日志的打印间隔（秒）：每满一个窗口打一行，
    // 这样"卡顿到底有没有被治住"能直接看数字，而不是靠体感。
    UPROPERTY(EditAnywhere, Category = "Squad", meta = (DisplayName = "看门狗耗时日志间隔（秒）", ClampMin = "1"))
    float PerfLogInterval = 5.f;

    // 开局移速审计（只在第一次登记路线时打一次）：谁太快，一行看清。
    UPROPERTY(EditAnywhere, Category = "Squad", meta = (DisplayName = "打印开局移速审计"))
    bool bLogWalkSpeedAudit = true;

private:
    /** 一个子关卡里的路线集合 */
    struct FLevelRoutes
    {
        TWeakObjectPtr<ULevel> Level;
        bool bDungeon = false;
        TArray<FName> RouteNames;                            // 已排序，保证结果可复现
        TMap<FName, TArray<ARuinsPatrolPoint*>> Routes;       // 已按 Order 排序
    };

    TArray<FLevelRoutes> Levels;
    TArray<FSquad> Squads;
    float RefreshTimer = 0.f;

    // 看门狗 / 耗时统计的累加器（2026-12-07）
    float HeadWatchdogTimer = 0.f;
    float PerfTimer = 0.f;
    int32 PerfCallCount = 0;        // 本窗口内看门狗跑了几次
    double PerfTotalSeconds = 0.0;  // 本窗口内累计耗时
    double PerfMaxSeconds = 0.0;    // 本窗口内单次最坏耗时（"有没有尖峰"就靠它看）
    int32 PerfLastSquadCount = 0;   // 最近一次看门狗评估了几支队伍
    mutable bool bSpeedAuditLogged = false; // 开局移速审计只打一次（DumpStatus 里 bForce 跳过它）

    // 该层当前**存活**的巡逻怪数量（死亡/离场后自动不算）
    int32 CountAlive(bool bDungeon) const;

    // 挑一条"没被在编队伍占用"的路线刷一队；优先开放路线（保证有横穿发生）
    bool TrySpawnOne(bool bDungeon);

    // 横穿队伍到终点：未发现玩家就整队销毁（离场）。返回离场队伍数
    int32 TickExitDespawn();

    // 队头卡住看门狗：定时看队头，窗口内没位移就推进路点 / 重下移动指令。
    // 返回值 = 本次真正评估过的队伍数（[Perf] 日志用）
    int32 TickHeadWatchdog(float DeltaSeconds);

    // 重诊断串（同步寻路 / 点投影 / 导航数据名）：**只有** Ruins.SquadDiag 打开，
    // 或人工敲 Ruins.SquadStatus 时才调用 —— 默认热路径上一次都不做。
    FString CollectHeavyDiag(AEnemyCharacter* Head, const FVector& Now, const ARuinsPatrolPoint* Next) const;

    // 开局移速审计：五种怪的 CDO 移速 vs 玩家的行走/冲刺速度；bForce=true 时忽略"只打一次"
    void LogWalkSpeedAudit(bool bForce) const;

    // 当前实际生效的刷怪源（写进登记日志，方便一眼确认没有第二套在刷）
    FString DescribeSpawnSources() const;
};
