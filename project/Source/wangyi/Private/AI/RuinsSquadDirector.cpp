// 系统：刷怪 / 职责：遗迹巡逻编队调度的实现——登记层路线、维持上限补刷、横穿队伍到终点离场 / 信号：无 / 方法：见头文件 / 依赖：见头文件
// 挂载场景：见头文件
#include "AI/RuinsSquadDirector.h"

#include "AI/EnemyCharacter.h"
#include "AI/RuinsPatrolPoint.h"
#include "AI/RuinsSquadBuilder.h"
#include "Engine/Level.h"
#include "Engine/World.h"
#include "EngineUtils.h"   // TActorIterator（控制台命令里找调度器）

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
        bool bAnyInCombat = false;
        for (const TWeakObjectPtr<AEnemyCharacter>& Member : Squad.Members)
        {
            if (Member.IsValid() && Member->IsInCombat())
            {
                bAnyInCombat = true;
                break;
            }
        }
        Squad.bInCombat = bAnyInCombat;
    }
    Squads.RemoveAll([](const FSquad& Squad) { return Squad.Members.Num() == 0; });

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

void ARuinsSquadDirector::DumpStatus() const
{
    UE_LOG(LogTemp, Display, TEXT("[Squad] ==== 编队状态：地表 %d/%d、地下 %d/%d，共 %d 支队伍，已登记 %d 层 ===="),
        CountAlive(false), SurfaceCap, CountAlive(true), DungeonCap, Squads.Num(), Levels.Num());

    for (const FSquad& Squad : Squads)
    {
        const AEnemyCharacter* Head = Squad.Members.Num() > 0 ? Squad.Members[0].Get() : nullptr;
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
    }
}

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
