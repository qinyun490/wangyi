// 系统：刷怪 / 职责：遗迹巡逻编队调度器——维持地表/地下的巡逻总量上限（死亡或离场后补刷），并让"横穿队伍"沿开放路线走到终点后离场（过程中发现过玩家的队伍不离场）/ 信号：无 / 方法：RegisterLevel, Tick, CountAlive, TrySpawnOne / 依赖：FRuinsSquadBuilder, AEnemyCharacter, ARuinsPatrolPoint, ULevel
// 挂载场景：由 ARuinsMapGameMode 在子关卡可见后创建/登记；每个 GameMode 一个
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Systems/RuinsPerfStats.h"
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

        // ==== 边缘过境（Ruins.SquadMode=1，2026-12-10）====
        // true = 本队由"随机边缘出生 → 自动路径 → 另一侧离场"生成：Points 是**运行时临时点位**，
        // 离场/清队时必须 Destroy，不能像旧固定路线那样留着（那些点属于关卡）。
        bool bEdgeTransit = false;
        bool bBossSquad = false;       // 首领巡逻队（单只 Ranged/Heavy/Support）还是小怪巡逻队（L0 2026-12-29）
        int32 SpawnEdge = -1;          // 出生边（0=西/1=东/2=南/3=北）
        int32 DestEdge = -1;           // 目的地边
        float SpawnTimeSeconds = 0.f;  // 生成时刻：离场日志的"用时"
        // 冻结推进（AI 移动 LOD 把远处队伍 Movement 关掉）：按步行速度沿路径廉价前进的累计量
        float FrozenAdvanceCm = 0.f;
        int32 LastFrozenSeg = -1;      // 上次打日志时的路径段，用来"每段一条"限频
        double LastFrozenLogTime = 0.0;
        bool bWasFrozen = false;       // 解冻时清锚点，让看门狗从当前位置重新计时
        float FrozenMoveAccum = 0.f;   // 冻结推进的批量计时（按 Ruins.SquadFrozenInterval 攒够再位移）

        // ==== 朝向自证（2026-12-10 治"怪侧着身子走"）====
        // 每队每 10 秒最多一条 `[Squad] X 朝向对齐：速度 …°，朝向 …°，夹角 …°`，
        // 用来量出"朝向与速度夹角"到底有没有收敛到 45° 以内。
        double LastFacingLogTime = -1000.0;

        // ==== 侧向绕行（2026-12-10 治"楼梯前顶住不动"）====
        // 顶墙/顶台阶的特征是 MoveStatus=Moving 而速度≈0（不是 Idle，换路点那条分支治不到）。
        // 累计到这个时长就先左右各试一次 200cm，而不是继续硬顶。
        float StallWhileMovingSeconds = 0.f;
        float SideStepEndTime = 0.f;        // >0 = 正在绕行，到这个时刻收工回车路点
        float SideStepCooldownUntil = 0.f;  // 两次绕行之间的最小间隔（失败也要退避，别每 0.5 秒重试）
        int32 SideStepCount = 0;            // 本队累计绕行次数（日志用）
        // 绕行到底有没有用：2 秒后用"实际位移"验收，连续 2 次没挪窝就退避 20 秒，
        // 把处理权交回看门狗的"换路点 / 跳过路点"分支（否则会一直在原地左右横跳）。
        FVector SideStepOrigin = FVector::ZeroVector;
        int32 SideStepFailStreak = 0;
        // 连续"重下移动指令仍无位移"的次数：到 2 次说明这个路点根本到不了（墙后/楼里），
        // 直接跳过它（见 TickHeadWatchdog 的第二条分支）。
        int32 PushRetryStreak = 0;

        // ==== 调度器直驱行进（2026-12-21 治"原地打转"）====
        // 边缘过境队非战斗时由调度器按弧长沿路径直接摆位（不寻路/不 AddMovementInput/行为树不发 MoveTo），
        // 战斗时交回真实移动（CharacterMovement + BT 追击），脱战后从当前位置重新锚到最近路径段继续行进。
        bool bMarchDriving = false;        // 当前是否处于"调度器直驱"状态
        bool bMarchReanchor = true;        // 下次行进前按当前位置重新锚定到最近路径段（脱战/初刷）
        float MarchDistanceCm = 0.f;       // 队头沿路径的累计弧长（XY）
        float MarchTotalLengthCm = 0.f;    // 路径总长（XY，缓存；日志用）
        float MarchAccum = 0.f;            // 批量推进的节流计时（默认 20Hz）
        TArray<FVector> MarchPath;         // 缓存的路径折线（Points 的世界位置）
        double LastMarchLogTime = -1000.0; // 上一次"行进"限频日志的世界时刻

        // ==== 行进碰撞（2026-12-24 白名单式候选方向；只写已扫掠+复核位置）====
        float MarchStallSeconds = 0.f;        // 连续"所有候选方向都被挡"的累计时长
        float MarchSteerAngleDeg = 0.f;       // 上一次成功的方向偏角（防抖，0° 被挡时下一拍优先沿用）
        int32 MarchBlockedCount = 0;          // 正对目标（0°）被挡次数（队头 + 跟随者）
        int32 MarchSteerCount = 0;            // 绕行（选中非 0° 已验证方向并移动）次数
        int32 MarchStuckCount = 0;            // 所有候选方向都有命中、原地不动次数
        int32 MarchEscapeCount = 0;           // 起点嵌进几何 → 沿脱出法线弹开次数
        int32 MarchRejectedWriteCount = 0;    // 写前复核没通过而被拦下（未写入）的次数；安全拦截，不是穿墙
        int32 MarchPathRepairCount = 0;       // 生成时路径预检成功插入绕行点的段数
        int32 MarchPathUnrepairedCount = 0;   // 生成时路径预检没能修正的段数
    };

    /** 由 GameMode 在子关卡可见后调用：登记该层的路线，并立刻按上限刷满 */
    void RegisterLevel(ULevel* Level, bool bDungeon);

    /** 边缘过境（Ruins.SquadMode=1）的每帧入口：行进推进 + 错峰生成 + 到边离场。
        @return true = 本帧由新模式接管（调用方不要再跑旧的"按刷新周期补满"分支） */
    bool TickEdgeTransit(float DeltaSeconds);

    /**
     * 纯函数（2026-12-21 行进核心，可单测）：沿折线路径按累计弧长推进 StepCm（弧长按 XY 累计；Z 沿段线性插值）。
     * @param InOutDistanceCm 输入=当前已走弧长；输出=推进后弧长（夹到 [0, 总长]）
     * @param OutLocation    推进后的路径点（不含胶囊半高偏移）
     * @param OutDirection   推进后所在段的水平单位方向（Z=0）
     * @param OutSegment     推进后所在段序号（0..Path.Num()-2）
     * @return 推进后是否到达路径终点
     */
    static bool AdvanceAlongPath(const TArray<FVector>& Path, float StepCm, float& InOutDistanceCm,
        FVector& OutLocation, FVector& OutDirection, int32& OutSegment);

    /** 纯函数：取折线路径上弧长 DistanceCm 处的位置/方向/段；DistanceCm < 0 时沿首段方向向后延伸（队形退位用） */
    static FVector SamplePathAtDistance(const TArray<FVector>& Path, float DistanceCm,
        FVector& OutDirection, int32& OutSegment);

    /** 纯函数：折线上某个路径点对应的累计弧长（XY）；越界夹到端点。跳过路点时用来把弧长推进到下一个点 */
    static float DistanceToPoint(const TArray<FVector>& Path, int32 PointIndex);

    /** 纯函数（2026-12-23 行进碰撞，可单测）：把位移投影到命中法线的切平面（沿表面滑动）；法线为零时原样返回 */
    static FVector SlideAlongNormal(const FVector& Delta, const FVector& Normal);

    /** 纯函数（2026-12-24 行进碰撞，可单测）：候选偏角表 / 方向选择（0° 优先，其次上次成功偏角，再按偏角从小到大）/ 弧长提交 */
    static const TArray<float>& GetMarchSteerAngles();
    static bool PickMarchSteerAngle(float PreferredAngleDeg, const bool* bClearFlags, int32 FlagCount, float& OutAngleDeg);
    static float CommitMarchAdvance(const FVector& ActualDelta, const FVector& PathDirection, float ProposedAdvanceCm);
    static FVector ComputeMarchEscapeLocation(const FVector& Current, const FVector& Normal, float PenetrationDepth);

    /** 把当前编队状态打到日志（控制台命令 Ruins.SquadStatus 用；也可在蓝图里调） */
    void DumpStatus() const;

    virtual void Tick(float DeltaSeconds) override;

    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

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
    // 用"一个时间窗口内的实际位移"判定队头是否卡住（不看瞬时速度）：
    //   ① 待命/寻路没下：HeadStuckWindow（短，3 秒）；② 被队员顶住仍在挤：HeadPushRetryWindow（长，6 秒）。
    UPROPERTY(EditAnywhere, Category = "Squad", meta = (DisplayName = "队头卡住观察窗口（秒）", ClampMin = "0.5"))
    float HeadStuckWindow = 3.f;

    UPROPERTY(EditAnywhere, Category = "Squad", meta = (DisplayName = "队头卡住最小位移（厘米）", ClampMin = "1"))
    float HeadStuckMinMove = 50.f;

    UPROPERTY(EditAnywhere, Category = "Squad", meta = (DisplayName = "队头被推挤重下指令窗口（秒）", ClampMin = "1"))
    float HeadPushRetryWindow = 6.f;

    // ==== 限频与自证（2026-12-07 治"卡顿"）====
    // 看门狗原每帧跑，这张图多数队伍长期"卡住"→ 每帧重诊断顿卡；改为定时跑（时间由累加器给）。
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

    // ==== 帧时间 / 顿卡现场仪表（2026-12-08）====
    // 为什么由调度器来打：它本来就每帧 tick，是唯一"一定在、且只一个"的每帧挂点。
    // 仪表只做定长环形缓冲 + 整数累加，**每帧零字符串拼接**，输出时才格式化。
    UPROPERTY(EditAnywhere, Category = "Squad|Perf", meta = (DisplayName = "帧时间仪表开关"))
    bool bEnableFrameInstrument = true;

    UPROPERTY(EditAnywhere, Category = "Squad|Perf", meta = (DisplayName = "帧时间汇总间隔（秒）", ClampMin = "1"))
    float FrameLogInterval = 5.f;

    // 单帧超过这个毫秒数就算一次"顿卡"，并打一条 [Hitch] 现场（同一秒最多一条）。
    UPROPERTY(EditAnywhere, Category = "Squad|Perf", meta = (DisplayName = "顿卡阈值（毫秒）", ClampMin = "1"))
    float HitchThresholdMs = 50.f;

    // 胶囊中心（脚底点 + 半高 + 2）是否不与 WorldStatic/WorldDynamic 重叠（生成点/跟随者落点/初始站位共用；公开供 RuinsSquadBuilder 调用）
    static bool IsMarchCapsuleFree(UWorld* World, const FVector& CapsuleCenter, const AActor* IgnoreActor = nullptr,
        const TArray<AActor*>* IgnoredActors = nullptr);

    // ==== 白名单移动（2026-12-30 公开给据点守卫复用；仍只写经过扫掠+写前复核的位置）====
    struct FMarchSteerResult
    {
        bool bMoved = false, bBlocked = false, bEscaped = false, bDirectBlocked = false;
        float AngleDeg = 0.f;
        int32 Hits = 0, RejectedWrites = 0;
    };
    // bStraightOnly=true：只试正前方（SquadMarchSweep=0 的性能基线）——仍做扫掠与写前复核，不再关碰撞。
    static FMarchSteerResult SteerMarchActor(AActor* Actor, const FVector& TargetLocation, float MaxStepCm,
        const FRotator& TargetRotation, float PreferredAngleDeg, const TArray<AActor*>* IgnoredActors = nullptr,
        bool bStraightOnly = false);
    static bool RepairMarchPath(UWorld* World, TArray<FVector>& Path, float Radius, float HalfHeight,
        int32& OutRepaired, int32& OutUnrepaired);
private: // 行进审计（穿透/隧道应为 0）；同类怪忽略名单按注册表版本号重建，March 与 Audit 共用。
    void AuditMarchOverlap();
    const TArray<AActor*>& GetMarchIgnoredEnemies(UWorld* World);
    int32 MarchAuditChecks = 0, MarchPenetrationCount = 0, MarchTunnelCount = 0;
    double LastMarchAuditTime = -1000.0, LastMarchAuditLogTime = -1000.0;
    TMap<TWeakObjectPtr<AEnemyCharacter>, FVector> MarchAuditLastLocations;
    TArray<AActor*> MarchIgnoredEnemies; uint64 MarchIgnoredEnemiesVersion = MAX_uint64;
    // ---- 帧时间仪表的实现（RuinsSquadDirector_Perf.cpp，从 .cpp 拆出以守住 ≤400 行）----
    static constexpr int32 FrameRingCapacity = 600;   // 10 秒 @60fps 的定长环形缓冲（p95 就从这里排序取）
    static constexpr int32 EventRingCapacity = 8;     // 最近 8 条关键事件（顿卡现场对应用）
    static constexpr int32 FastWindowBuckets = 8;     // 0.125 秒一格 × 8 = "最近 1 秒" 的快速窗口

    float FrameRing[FrameRingCapacity] = {};
    int32 FrameRingCount = 0;
    int32 FrameRingNext = 0;
    double LastFrameSampleSeconds = 0.0;
    float FrameWindowSeconds = 0.f;
    int32 FrameWindowFrames = 0;

    /** "最近 1 秒"的生成/销毁/路径请求：分桶累加，避免为每一帧存一条历史 */
    int32 FastSpawn[FastWindowBuckets] = {};
    int32 FastDestroy[FastWindowBuckets] = {};
    int32 FastPath[FastWindowBuckets] = {};
    int32 FastBucketIndex = 0;
    float FastBucketElapsed = 0.f;
    // 上一帧看到的全局累计值（用来算本帧增量）
    int32 LastSpawnTotal = 0;
    int32 LastDestroyTotal = 0;
    int32 LastPathTotal = 0;

    /** 5 秒窗口的起点快照：窗口增量 = 当前全局累计 - 这里的值 */
    FRuinsPerfCounters WindowPrev;
    float LastHitchLogSeconds = -1000.f;

    // 窗口内的"单帧峰值"：怪 tick / HUD / 调度器自身 / 世界 tick（都按本帧增量取 max）
    float WindowEnemyTickMax = 0.f;
    float WindowHudMax = 0.f;
    float WindowSquadTickMax = 0.f;
    float WindowWorldTickMax = 0.f;
    double LastEnemyTickTotal = 0.0;
    double LastSquadTickTotal = 0.0;
    double LastWorldTickTotal = 0.0;

    FString EventRing[EventRingCapacity];
    int32 EventRingNext = 0;
    int32 EventRingCount = 0;

    /** 每帧调用：采样帧时长、更新快速窗口、判定顿卡。 */
    void TickFrameInstrument(float DeltaSeconds);

    /** 记一条关键事件（刷队/离场/补刷/换路点）。调用频率与这些动作同阶（每几秒一条），不做节流。 */
    void PushSquadEvent(const FString& Event);

    /** 最近事件拼成一行（只在输出时调用） */
    FString DescribeRecentEvents() const;

    /** [Perf] 三行汇总（帧 / HUD / 分解），每 FrameLogInterval 秒一次 */
    void LogFrameWindow(float NowSeconds);

    /** 一个子关卡里的路线集合 */
    struct FLevelRoutes
    {
        TWeakObjectPtr<ULevel> Level;
        bool bDungeon = false;
        TArray<FName> RouteNames;                            // 已排序，保证结果可复现
        TMap<FName, TArray<ARuinsPatrolPoint*>> Routes;       // 已按 Order 排序

        // ==== 边缘过境（2026-12-10）====
        // 本层的可走范围（优先导航边界，退化到世界/关卡包围盒）：**只算一次**，之后所有边缘取样都用缓存。
        FBox Bounds = FBox(ForceInit);
        bool bBoundsReady = false;
        bool bBoundsWarned = false;
        int32 EdgeSerial = 0;                                // 本层边缘队的编号（日志/调试）
    };

    TArray<FLevelRoutes> Levels;
    TArray<FSquad> Squads;
    float RefreshTimer = 0.f;

    // ==== 临时点位账本（2026-12-10，治"越玩越卡"）====
    // 边缘队每支 SpawnActor 5~7 个 ARuinsPatrolPoint；任何路径漏了 ReleaseSquadPoints 就会累积、拖慢 nav octree。
    // 生成即登记、销毁走 DestroyTempPoint，10 秒对账：累计生成 == 累计销毁 + 当前；同时回收无队伍引用的游离点位。
    // 必须是强引用 TObjectPtr：FSquad::Points 是裸指针，怪一死就没人引用，GC 会悄悄收走点位（实测 29/78）。
    struct FTempPointRecord
    {
        TObjectPtr<ARuinsPatrolPoint> Point;
        bool bCounted = false;   // 已经通过 DestroyTempPoint 记过销毁（否则算"外部销毁"）
    };
    TArray<FTempPointRecord> TempPointRegistry;
    int32 TempPointsSpawned = 0;      // 累计生成
    int32 TempPointsDestroyed = 0;    // 累计销毁（含被外部销毁后由对账补记的）
    int32 TempPointsExternal = 0;     // 其中"外部销毁"的数量（关卡卸载 / 别处 Destroy）
    float TempAuditTimer = 0.f;       // 10 秒清账
    float SurvivalLogTimer = 0.f;     // 30 秒存活统计
    bool bLedgerWarned = false;       // 账目不平只喊一次，别把日志刷爆

    // 边缘过境的错峰计时（秒）：每满一个 Ruins.SquadSpawnInterval 才尝试生成一支
    float SpawnTimer = 0.f;
    bool bEdgeModeLogged = false;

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

    // ==== 边缘过境（Ruins.SquadMode=1，实现见 RuinsSquadDirector_Edge.cpp）====
    // 从指定层的"离玩家最近边界"生成一支：边界取样 → 导航吸附 → 临时路点 → 两种队型 → 记日志
    bool TrySpawnEdgeSquad(int32 LayerIndex);

    // 玩家 Z 最接近哪一层的可走范围（地表/地下优先玩家所在层）；无可用层返回 -1
    int32 PickEdgeLayerForPlayer(const FVector& PlayerLocation);

    // 场上存活边缘队数（地表+地下、两种队型合计）：达到 Ruins.SquadMaxCount 后不再刷新
    int32 CountEdgeSquads() const;

    // 本层可走范围缓存（导航边界优先；只查一次，后续取样不再查导航）
    void CacheLevelBounds(FLevelRoutes& Layer);

    // 被 AI 移动 LOD 冻结的过境队：按步行速度沿路径廉价推进（不扫掠/不寻路）。返回推进的队数
    int32 TickFrozenAdvance(float DeltaSeconds);

    // ==== 调度器直驱行进（实现见 RuinsSquadDirector_March.cpp）====
    // 边缘过境队非战斗时沿 Squad.Points 折线按弧长推进（队头 + 队形）；战斗时停手交回真实移动
    void TickMarchEdgeSquads(float DeltaSeconds);

    // 刷新路径折线缓存（Points → FVector[] + 总长）；有点位失效时返回 false
    bool RefreshMarchPath(FSquad& Squad) const;

    // ==== 行进碰撞（实现见 RuinsSquadDirector_MarchSweep.cpp，2026-12-24 白名单式；SteerMarchActor/RepairMarchPath 已在 public）====
    // 候选方向逐一胶囊扫掠，只写无命中的已验证位置；全被挡原地不动；起点嵌进几何只沿脱出法线弹开（1 次/拍）。

    // 销毁一支边缘队本次生成的临时路点（旧固定路线的点位属于关卡，绝不销毁）
    void ReleaseSquadPoints(FSquad& Squad);

    // ==== 临时点位账本（实现见 RuinsSquadDirector_Leak.cpp）====
    // 生成时登记、销毁时记账：所有销毁**必须**走 DestroyTempPoint，否则对账立刻不平。
    void RegisterTempPoint(ARuinsPatrolPoint* Point);
    void DestroyTempPoint(ARuinsPatrolPoint* Point);

    // 每帧调用（内部按 10 秒 / 30 秒两个窗口）：清全员失效的队伍、回收游离点位、打守恒日志与存活统计
    void AuditTempPoints(float DeltaSeconds);

    // ==== 解冻吸附 / 朝向（实现见 RuinsSquadDirector_Frozen.cpp）====
    // 从"冻结推进"切回"真实移动"前把成员吸附到最近的可行走点：冻结推进不做碰撞，
    // 队伍可能已经被推进墙体/楼梯内部，解冻后胶囊嵌在几何里 → MoveTo 失败 → 卡住。
    void SnapSquadToNavigation(FSquad& Squad);

    // 朝向对齐自证（每队每 10 秒最多一条）：冻结时用"沿路径的方向"当速度方向（Movement 被关，速度恒 0）
    void LogFacingAlignment(FSquad& Squad);

    // 侧向绕行（实现见 RuinsSquadDirector_Watchdog.cpp）：左右各试一次 200cm，成功就绕 2 秒再回路点
    bool TrySideStep(FSquad& Squad, AEnemyCharacter* Head, AAIController* AI, float NowSeconds);

    // 成员全没了的队伍：先清临时点位再从数组里移除
    void RemoveEmptySquads();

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
