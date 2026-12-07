// 系统：刷怪 / 职责：遗迹巡逻编队调度的实现——登记层路线、维持上限补刷、横穿队伍到终点离场 / 信号：无 / 方法：见头文件 / 依赖：见头文件
// 挂载场景：见头文件
#include "AI/RuinsSquadDirector.h"

#include "AI/EnemyCharacter.h"
#include "AI/RuinsPatrolPoint.h"
#include "AI/RuinsSquadBuilder.h"
#include "AI/RuinsSquadDiag.h"
#include "AIController.h"
#include "Engine/Level.h"
#include "Engine/World.h"
#include "EngineUtils.h"   // TActorIterator（控制台命令里找调度器）
#include "Game/SurvivalGameMode.h"
#include "Gameplay/MJPatrolRoute.h"
#include "Navigation/PathFollowingComponent.h"   // EPathFollowingStatus
#include "NavigationPath.h"                      // 导航诊断（FindPathToLocationSynchronously 的返回值）
#include "NavigationSystem.h"                    // 导航诊断（ProjectPointToNavigation / 默认导航数据）
#include "GameFramework/CharacterMovementComponent.h"
#include "Systems/MJPatrolSquadSpawner.h"

// ==== 诊断开关（2026-12-07）====
// 重诊断（同步全路径查询 / 点投影 / 导航数据名）只在它打开时才做。
// 默认 0：看门狗热路径上一次都不做 —— 这是"卡顿"的直接成因（导航网格不连通时，
// 多数队伍长期处于卡住状态，每队每几秒就来一次同步寻路 + 一条超长日志）。
int32 GRuinsSquadDiag = 0;
static FAutoConsoleVariableRef GRuinsSquadDiagRef(
    TEXT("Ruins.SquadDiag"),
    GRuinsSquadDiag,
    TEXT("编队重诊断（0=关，>0=开）：打开后队头看门狗才做同步寻路/点投影并把完整诊断打进日志；默认只打一行短日志"),
    ECVF_Default);


ARuinsSquadDirector::ARuinsSquadDirector()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickInterval = 0.f;
}

void ARuinsSquadDirector::RegisterLevel(ULevel* Level, bool bDungeon)
{
    if (!Level) return;

    // 同一层只登记一次
    for (const FLevelRoutes& Existing : Levels)
    {
        if (Existing.Level.Get() == Level) return;
    }

    FLevelRoutes Entry;
    Entry.Level = Level;
    Entry.bDungeon = bDungeon;

    for (AActor* Actor : Level->Actors)
    {
        if (ARuinsPatrolPoint* Point = Cast<ARuinsPatrolPoint>(Actor); Point && !Point->Route.IsNone())
        {
            Entry.Routes.FindOrAdd(Point->Route).Add(Point);
        }
    }

    Entry.Routes.GetKeys(Entry.RouteNames);
    Entry.RouteNames.Sort([](const FName& A, const FName& B) { return A.ToString() < B.ToString(); });

    // 路线内按 Order 排序（首点决定档位与闭环/开放）
    int32 TransitCount = 0;
    for (const FName& Name : Entry.RouteNames)
    {
        TArray<ARuinsPatrolPoint*>& Points = Entry.Routes[Name];
        Points.Sort([](const ARuinsPatrolPoint& A, const ARuinsPatrolPoint& B) { return A.Order < B.Order; });
        if (Points.Num() >= 2 && !Points[0]->bClosedLoop) ++TransitCount;
    }

    UE_LOG(LogTemp, Display, TEXT("[Squad] 登记 %s：%d 条路线（其中开放/横穿路线 %d 条），地下=%d"),
        *Level->GetName(), Entry.RouteNames.Num(), TransitCount, bDungeon ? 1 : 0);

    // 一行看清"这张图现在到底有几套刷怪在跑"（2026-12-02 加）。
    // 之前秘境图同时跑着编队调度器 / 波次刷怪 / 样条过境队三套，表现是巡逻队互相卡位，
    // 但没有一处日志能直接看出来——只能靠翻代码猜。这里把实际生效的源打出来。
    UE_LOG(LogTemp, Display, TEXT("[Squad] 刷怪源：%s"), *DescribeSpawnSources());

    // 开局移速审计（2026-12-07）：谁比玩家快，一行看清（只在第一次登记时打一次）
    LogWalkSpeedAudit(/*bForce*/ false);

    Levels.Add(MoveTemp(Entry));

    // 登记后立刻按上限刷满（不等下一个刷新周期）
    RefreshTimer = 0.f;
}

int32 ARuinsSquadDirector::CountAlive(bool bDungeon) const
{
    int32 Alive = 0;
    for (const FSquad& Squad : Squads)
    {
        if (Squad.bDungeon != bDungeon) continue;
        for (const TWeakObjectPtr<AEnemyCharacter>& Member : Squad.Members)
        {
            if (Member.IsValid()) ++Alive;
        }
    }
    return Alive;
}

bool ARuinsSquadDirector::TrySpawnOne(bool bDungeon)
{
    // 找一层、找一条"没被在编队伍占用"的路线
    for (FLevelRoutes& LevelRoutes : Levels)
    {
        if (LevelRoutes.bDungeon != bDungeon) continue;
        ULevel* Level = LevelRoutes.Level.Get();
        if (!Level) continue;

        // 已被占用的路线名（同一条路线同时只跑一队，避免叠在一起）
        TSet<FName> UsedRoutes;
        for (const FSquad& Squad : Squads)
        {
            if (Squad.bDungeon == bDungeon && Squad.Members.Num() > 0) UsedRoutes.Add(Squad.RouteName);
        }

        // 先挑开放路线（横穿地图那类），没有再退回闭环路线
        for (int32 Pass = 0; Pass < 2; ++Pass)
        {
            for (const FName& RouteName : LevelRoutes.RouteNames)
            {
                if (UsedRoutes.Contains(RouteName)) continue;
                TArray<ARuinsPatrolPoint*>& Points = LevelRoutes.Routes[RouteName];
                if (Points.Num() < 2) continue;

                const bool bTransit = !Points[0]->bClosedLoop;
                if ((Pass == 0) != bTransit) continue;   // Pass 0 只挑开放路线

                const int32 Strength = FMath::Clamp(Points[0]->GuardCount, 1, 3);
                TArray<AEnemyCharacter*> Members;
                const int32 Cap = bDungeon ? DungeonCap : SurfaceCap;
                const int32 Built = FRuinsSquadBuilder::BuildSquad(Level, Points, Strength, Members, Cap - CountAlive(bDungeon));
                if (Built <= 0) continue;

                FSquad Squad;
                Squad.Points = Points;
                Squad.RouteName = RouteName;
                Squad.bDungeon = bDungeon;
                Squad.bTransit = bTransit;
                for (AEnemyCharacter* Member : Members)
                {
                    Squad.Members.Add(Member);
                }
                Squads.Add(MoveTemp(Squad));

                UE_LOG(LogTemp, Display, TEXT("[Squad] 补刷 %s（%s，%d 只%s）"),
                    *RouteName.ToString(), bDungeon ? TEXT("地下") : TEXT("地表"), Built,
                    bTransit ? TEXT("，横穿队伍") : TEXT(""));
                return true;
            }
        }
    }
    return false;
}

int32 ARuinsSquadDirector::TickExitDespawn()
{
    int32 Exited = 0;
    for (FSquad& Squad : Squads)
    {
        // 只处理"横穿队伍"：开放路线 + **当前不在战斗**
        // （在打的队伍不会被终点"吃掉"；脱战后它们会回到路线，走到这里就会离场）
        if (!Squad.bTransit || Squad.bInCombat) continue;
        if (Squad.Members.Num() == 0 || Squad.Points.Num() < 2) continue;

        // 用队头（第 0 个成员＝侦察领队）判断是否走到终点
        AEnemyCharacter* Head = Squad.Members[0].Get();
        ARuinsPatrolPoint* ExitPoint = Squad.Points.Last();
        if (!Head || !ExitPoint) continue;

        if (FVector::DistSquared2D(Head->GetActorLocation(), ExitPoint->GetActorLocation()) > FMath::Square(ExitRadius))
        {
            continue;
        }

        // 整队离场：全部销毁（不是死亡，不触发掉落）
        int32 Removed = 0;
        for (TWeakObjectPtr<AEnemyCharacter>& Member : Squad.Members)
        {
            if (AEnemyCharacter* Enemy = Member.Get())
            {
                Enemy->Destroy();
                ++Removed;
            }
        }
        Squad.Members.Reset();
        ++Exited;
        UE_LOG(LogTemp, Display, TEXT("[Squad] %s 横穿到终点且已脱战 → 离场（%d 只）"),
            *Squad.RouteName.ToString(), Removed);
    }
    return Exited;
}

void ARuinsSquadDirector::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);

    // ① 每帧：清理已销毁的成员；并刷新"当前是否在战斗"（脱战后会自动回到路线巡逻）
    for (FSquad& Squad : Squads)
    {
        for (int32 i = Squad.Members.Num() - 1; i >= 0; --i)
        {
            if (!Squad.Members[i].IsValid())
            {
                Squad.Members.RemoveAt(i);
            }
        }
        // 2026-12-02 改口径：原来是"发现过玩家就永久不离场"的粘性标记；
        // 现在改成**当前是否在战斗**——脱战后队员会自己回到路线继续巡逻，
        // 走到终点照常离场（这正是"脱战以后回到原路径继续巡逻然后离开"）。
        //
        // 2026-12-02 修：原来读 Member->IsInCombat()，但 ACombatCharacter::bInCombat 只在**玩家**身上
        // 会被 NotifyDetectedBy 置位，怪物自己的那个标记永远是 false —— 于是"在战 0 队"是恒定值，
        // 横穿队伍在交火中照样被终点吃掉、消失。改成读怪物自己的当前目标（CurrentEnemy）。
        bool bAnyInCombat = false;
        for (const TWeakObjectPtr<AEnemyCharacter>& Member : Squad.Members)
        {
            const AEnemyCharacter* Enemy = Member.Get();
            if (Enemy && Enemy->Health > 0.f && Enemy->CurrentEnemy.IsValid())
            {
                bAnyInCombat = true;
                break;
            }
        }
        Squad.bInCombat = bAnyInCombat;
    }
    Squads.RemoveAll([](const FSquad& Squad) { return Squad.Members.Num() == 0; });

    // ①.5 定时（**不是每帧**）：队头卡住看门狗（"原地不动"的兜底；与补刷节奏无关，所以放在刷新早退之前）。
    //     2026-12-07 治"卡顿"：原来每帧跑，而这张图导航网格不连通、多数队伍长期"卡住"，
    //     于是每帧都在做重诊断（同步寻路）→ 周期性顿卡。现在按 HeadWatchdogInterval 定时跑，
    //     并把**实际经过的时间**传进去（不是硬编码 0.5），掉帧/长帧时窗口计时才不会失真。
    HeadWatchdogTimer -= DeltaSeconds;
    if (HeadWatchdogTimer <= 0.f)
    {
        const float WatchdogElapsed = FMath::Max(0.01f, HeadWatchdogInterval - HeadWatchdogTimer);
        HeadWatchdogTimer = HeadWatchdogInterval;

        const double WatchdogStart = FPlatformTime::Seconds();
        PerfLastSquadCount = TickHeadWatchdog(WatchdogElapsed);
        const double WatchdogSeconds = FPlatformTime::Seconds() - WatchdogStart;

        ++PerfCallCount;
        PerfTotalSeconds += WatchdogSeconds;
        PerfMaxSeconds = FMath::Max(PerfMaxSeconds, WatchdogSeconds);

        // 可量的自证：每满一个窗口打一行，卡顿有没有被治住看这里的"均/峰"就够了。
        // 耗时用真实前后取差（FPlatformTime::Seconds），不是估算。
        PerfTimer -= DeltaSeconds;
        if (PerfTimer <= 0.f)
        {
            const double AvgMs = (PerfCallCount > 0) ? (PerfTotalSeconds / PerfCallCount * 1000.0) : 0.0;
            UE_LOG(LogTemp, Display, TEXT("[Perf] 编队看门狗：本轮 %d 队 / 耗时 %.2f ms（近 %.1f 秒 %d 次调用，峰 %.2f ms）"),
                PerfLastSquadCount, AvgMs, PerfLogInterval, PerfCallCount, PerfMaxSeconds * 1000.0);
            PerfTimer = PerfLogInterval;
            PerfCallCount = 0;
            PerfTotalSeconds = 0.0;
            PerfMaxSeconds = 0.0;
        }
    }

    // ② 按刷新周期：先处理离场，再按上限补刷（死亡也算空缺）
    RefreshTimer -= DeltaSeconds;
    if (RefreshTimer > 0.f) return;
    RefreshTimer = RefreshInterval;

    const int32 Exited = TickExitDespawn();

    int32 Spawned = 0;
    for (int32 Pass = 0; Pass < 2; ++Pass)
    {
        const bool bDungeon = (Pass == 1);
        const int32 Cap = bDungeon ? DungeonCap : SurfaceCap;
        int32 Guard = 0;
        while (CountAlive(bDungeon) < Cap && Guard++ < 8)
        {
            if (!TrySpawnOne(bDungeon)) break;
            ++Spawned;
        }
    }

    if (Exited > 0 || Spawned > 0)
    {
        // 在战队伍数（便于确认"脱战后才会离场"这条口径真的在起作用）
        int32 CombatSquads = 0;
        for (const FSquad& Squad : Squads)
        {
            if (Squad.bInCombat) ++CombatSquads;
        }
        UE_LOG(LogTemp, Display, TEXT("[Squad] 调度：离场 %d 队，补刷 %d 队 → 地表 %d/%d、地下 %d/%d（在战 %d 队）"),
            Exited, Spawned, CountAlive(false), SurfaceCap, CountAlive(true), DungeonCap, CombatSquads);
    }
}

// ==== 队头卡住看门狗（2026-12-02）====
// 判定完全基于"时间窗口内的实际位移"，不看瞬时速度：BTTask_Wait / 到点停等等等都会让速度短暂为 0，
// 用速度判会误伤（守卫那边踩过：90 秒空绕 559 次）。位移小于阈值才说明真的没挪窝。
void ARuinsSquadDirector::DumpStatus() const
{
    // 人工敲命令时顺带两件事：① 移速审计（谁太快一眼有数）② 每队的**完整诊断**
    // （同步寻路 + 点投影 + 导航数据名）。这两件都是"热路径上默认一次都不做"的重活，
    // 放在手动命令里正合适 —— 人也等着看结果，跑得起。
    LogWalkSpeedAudit(/*bForce*/ true);

    UE_LOG(LogTemp, Display, TEXT("[Squad] ==== 编队状态：地表 %d/%d、地下 %d/%d，共 %d 支队伍，已登记 %d 层 ===="),
        CountAlive(false), SurfaceCap, CountAlive(true), DungeonCap, Squads.Num(), Levels.Num());

    for (const FSquad& Squad : Squads)
    {
        AEnemyCharacter* Head = Squad.Members.Num() > 0 ? Squad.Members[0].Get() : nullptr;
        float DistToExitMeters = -1.f;
        if (Head && Squad.Points.Num() > 0)
        {
            // 队头到"终点"的直线距离（米），用来判断它是不是快走到出口了
            DistToExitMeters = FVector::Dist(Head->GetActorLocation(), Squad.Points.Last()->GetActorLocation()) / 100.f;
        }
        UE_LOG(LogTemp, Display, TEXT("[Squad]   %-28s 成员 %d | %s·%s | 在战 %d | 队头到出口 %.1f m"),
            *Squad.RouteName.ToString(), Squad.Members.Num(),
            Squad.bDungeon ? TEXT("地下") : TEXT("地表"),
            Squad.bTransit ? TEXT("横穿") : TEXT("闭环"),
            Squad.bInCombat ? 1 : 0,
            DistToExitMeters);

        // 完整诊断（同步寻路）：只有手动命令走这一条，默认看门狗不打
        AAIController* AI = IsValid(Head) ? Cast<AAIController>(Head->GetController()) : nullptr;
        if (IsValid(Head) && IsValid(AI))
        {
            UE_LOG(LogTemp, Display, TEXT("[Squad]   %-28s 诊断：MoveStatus=%d%s"),
                *Squad.RouteName.ToString(), (int32)AI->GetMoveStatus(),
                *CollectHeavyDiag(Head, Head->GetActorLocation(), Head->GetPatrolTarget()));
        }
    }
}

// ==== 开局移速审计（2026-12-07）====
// 实现见 RuinsSquadDirector_Audit.cpp（原文件加它之后超 400 行，按职责拆出）。
// 调用点：RegisterLevel 第一次登记时打一次；Ruins.SquadStatus 手动触发时也会再打一次。

#if !UE_BUILD_SHIPPING
// 自测入口：控制台敲 Ruins.SquadStatus 就能看到当前编队全貌（上限/存活/在战/队头到出口的距离）。
// 为什么要有：编队系统的关键行为（补刷、横穿离场）都是时间相关的，光看画面很难确认"是不是在按规则跑"。
static FAutoConsoleCommandWithWorld GSquadStatusCommand(
    TEXT("Ruins.SquadStatus"),
    TEXT("打印巡逻编队状态：上限/存活/在战/横穿，以及每支队伍的路线与队头到出口的距离"),
    FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
    {
        if (!World) return;
        int32 Found = 0;
        for (TActorIterator<ARuinsSquadDirector> It(World); It; ++It)
        {
            It->DumpStatus();
            ++Found;
        }
        if (Found == 0)
        {
            UE_LOG(LogTemp, Warning, TEXT("[Squad] 没找到编队调度器：先在遗迹地图里跑起来（L_Ruins_v009）再敲这条命令"));
        }
    }));
#endif
