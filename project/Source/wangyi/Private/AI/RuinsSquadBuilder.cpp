// 系统：刷怪 / 职责：遗迹巡逻编队生成的实现——旧固定点位模式的路线编队；边缘过境两种队型（小怪 Basic/Scout、单只首领）/ 信号：无 / 方法：见头文件 / 依赖：见头文件
// 挂载场景：见头文件
#include "AI/RuinsSquadBuilder.h"

#include "AI/EnemyCharacter.h"
#include "AI/RuinsSquadDirector.h"
#include "AI/RuinsPatrolPoint.h"
#include "Characters/MJEnemy_Basic.h"
#include "Characters/MJEnemy_Ranged.h"
#include "Characters/MJEnemy_Support.h"
#include "Characters/MJEnemy_Scout.h"
#include "Characters/MJEnemy_Heavy.h"
#include "Components/CapsuleComponent.h"
#include "Engine/Level.h"
#include "Engine/World.h"
#include "Systems/RuinsPerfStats.h"

FRuinsSquadBuilder::FSquadRoster FRuinsSquadBuilder::ComposeSquad(int32 TotalMembers)
{
    FSquadRoster Roster;

    // 先按比例分，再逐项夹到需求方给的区间里
    Roster.Support = 1;                                                        // 固定 1
    Roster.Basic   = FMath::Clamp(FMath::RoundToInt(TotalMembers * 0.35f), 3, 5);
    Roster.Ranged  = FMath::Clamp(FMath::RoundToInt(TotalMembers * 0.30f), 1, 5);
    Roster.Scout   = FMath::Clamp(TotalMembers - Roster.Support - Roster.Basic - Roster.Ranged, 1, 3);

    // 夹紧后总数可能和目标不一致：从区间更宽的基础/远程里补或退，最后才动侦察
    int32 Diff = TotalMembers - Roster.Total();
    while (Diff > 0 && Roster.Basic < 5)  { ++Roster.Basic;  --Diff; }
    while (Diff > 0 && Roster.Ranged < 5) { ++Roster.Ranged; --Diff; }
    while (Diff < 0 && Roster.Ranged > 1) { --Roster.Ranged; ++Diff; }
    while (Diff < 0 && Roster.Basic > 3)  { --Roster.Basic;  ++Diff; }
    while (Diff < 0 && Roster.Scout > 1)  { --Roster.Scout;  ++Diff; }

    return Roster;
}

int32 FRuinsSquadBuilder::SquadSizeForStrength(int32 Strength)
{
    const int32 S = FMath::Clamp(Strength, 1, 3);
    return (S >= 3) ? SquadSizeLarge : (S == 2 ? SquadSizeMedium : SquadSizeSmall);
}

FRuinsSquadBuilder::ESquadKind FRuinsSquadBuilder::RollEdgeSquadKind(float BossChance, FRandomStream& Stream)
{
    // 每次刷新独立掷骰：< 概率则首领队，否则小怪队（0/1 边界也能正确强制）
    return (Stream.FRand() < FMath::Clamp(BossChance, 0.f, 1.f)) ? ESquadKind::Boss : ESquadKind::Normal;
}

void FRuinsSquadBuilder::ComposeEdgeSquad(ESquadKind Kind, int32 NormalSize, FRandomStream& Stream,
    TArray<TSubclassOf<AEnemyCharacter>>& OutOrder)
{
    OutOrder.Reset();

    if (Kind == ESquadKind::Boss)
    {
        // 首领队：只有一个首领，从 Ranged(B01) / Heavy(B02) / Support(H01) 随机一种
        const int32 Pick = Stream.RandRange(0, 2);
        OutOrder.Add(Pick == 0 ? AMJEnemy_Ranged::StaticClass()
            : (Pick == 1 ? AMJEnemy_Heavy::StaticClass() : AMJEnemy_Support::StaticClass()));
        return;
    }

    // 小怪队：只用 Basic(M01) + Scout(M02)，**不含首领单位**；人数在 NormalSize ±2 内随机
    const int32 Base = FMath::Clamp(NormalSize, 1, 40);
    const int32 MinCount = FMath::Max(1, Base - 2);
    const int32 MaxCount = FMath::Max(MinCount, Base + 2);
    const int32 Count = Stream.RandRange(MinCount, MaxCount);
    OutOrder.Reserve(Count);
    for (int32 i = 0; i < Count; ++i)
    {
        OutOrder.Add(Stream.FRand() < 0.5f ? AMJEnemy_Basic::StaticClass() : AMJEnemy_Scout::StaticClass());
    }
    // 两种小怪都要在场（全队同一种太单调）；成员 ≥2 时固定前两只各一种，其余仍随机
    if (OutOrder.Num() >= 2)
    {
        OutOrder[0] = AMJEnemy_Basic::StaticClass();
        OutOrder[1] = AMJEnemy_Scout::StaticClass();
    }
}

int32 FRuinsSquadBuilder::BuildSquad(ULevel* Level, const TArray<ARuinsPatrolPoint*>& Points, int32 Strength,
    TArray<AEnemyCharacter*>& OutMembers, int32 MaxMembers)
{
    OutMembers.Reset();
    if (!Level || Points.Num() < 2 || MaxMembers <= 0) return 0;

    const FSquadRoster Roster = ComposeSquad(SquadSizeForStrength(Strength));

    // 队员型别序列：侦察探路 → 基础中段 → 远程后段 → 支援压队尾。
    // 排位直接决定"从第几个路点起步"，所以队伍是沿路线拉开的一列，不是挤在一坨。
    TArray<TSubclassOf<AEnemyCharacter>> Order;
    for (int32 i = 0; i < Roster.Scout;   ++i) Order.Add(AMJEnemy_Scout::StaticClass());
    for (int32 i = 0; i < Roster.Basic;   ++i) Order.Add(AMJEnemy_Basic::StaticClass());
    for (int32 i = 0; i < Roster.Ranged;  ++i) Order.Add(AMJEnemy_Ranged::StaticClass());
    for (int32 i = 0; i < Roster.Support; ++i) Order.Add(AMJEnemy_Support::StaticClass());

    for (int32 Slot = 0; Slot < Order.Num() && OutMembers.Num() < MaxMembers; ++Slot)
    {
        // 沿路线错开：按比例摊到路线上（不是按"点序号"硬取整，那样路点少时会两人同点），
        // 同一段上再按排位做横向错开，避免胶囊重叠。
        const float Fraction = (Order.Num() > 1) ? (float)Slot / (float)Order.Num() : 0.f;
        const int32 StartIndex = FMath::Clamp(FMath::FloorToInt(Fraction * Points.Num()), 0, Points.Num() - 1);
        const float LateralOffset = ((Slot % 3) - 1) * 80.f;   // -80 / 0 / +80
        if (AEnemyCharacter* Member = SpawnOnRoute(Level, Order[Slot], Points, StartIndex, LateralOffset))
        {
            OutMembers.Add(Member);
        }
    }

    // ==== 队头领队 ====
    // 第一个刷出来的队员是侦察型（Order 里侦察排最前），由它当领队沿路线走；
    // 其余队员跟着它走（BTTaskNode_Patrol 的跟随模式）。领队死了跟随者自动退回沿路线巡逻。
    if (OutMembers.Num() > 1)
    {
        AEnemyCharacter* Leader = OutMembers[0];
        for (int32 i = 1; i < OutMembers.Num(); ++i)
        {
            OutMembers[i]->AssignSquadLeader(Leader, i);
        }
    }
    return OutMembers.Num();
}

AEnemyCharacter* FRuinsSquadBuilder::SpawnOnRoute(ULevel* Level, TSubclassOf<AEnemyCharacter> Class,
    const TArray<ARuinsPatrolPoint*>& Points, int32 StartIndex, float LateralOffset)
{
    if (!Level || !Class || Points.Num() < 2) return nullptr;

    const int32 Index = ((StartIndex % Points.Num()) + Points.Num()) % Points.Num();
    // 抬高一个胶囊半高，避免出生就卡在地面里（沿用原守卫刷怪的做法）
    const AEnemyCharacter* CDO = Class->GetDefaultObject<AEnemyCharacter>();
    const float HalfHeight = CDO ? CDO->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 90.f;
    // 2026-12-02：同一路点上会落多个队员（路点数常少于队员数），必须横向错开，
    // 否则胶囊互相重叠 —— 原来用 DontSpawnIfColliding，实测一半队员直接被拒、队伍缩水一半。
    const FVector Right = Points[Index]->GetActorRightVector();
    const FVector Location = Points[Index]->GetActorLocation()
        + Right * LateralOffset + FVector(0.f, 0.f, HalfHeight + 2.f);

    AEnemyCharacter* Enemy = SpawnAtLocation(Level, Class, Location);
    if (!Enemy) return nullptr;

    // 起 AI 之前就把路线挂好：否则第一帧会先按"随机游荡"跑偏
    Enemy->AssignPatrolPoints(Points, Index);
    return Enemy;
}

AEnemyCharacter* FRuinsSquadBuilder::SpawnAtLocation(ULevel* Level, TSubclassOf<AEnemyCharacter> Class,
    const FVector& Location)
{
    if (!Level || !Class) return nullptr;
    UWorld* World = Level->GetWorld();
    if (!World) return nullptr;

    FActorSpawnParameters Params;
    Params.OverrideLevel = Level;                                        // 刷进对应子关卡
    // 允许“调整到能放下的位置”，但无论如何都要生成：队伍编制不能因为挤就少人
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
    // 生成耗时单独累计（2026-12-08 仪表）：SpawnActor 是"生成/销毁抖动"这一假设的核心开销，
    // 次数 × 单次耗时才能判定它值不值得治。
    const double SpawnStart = FPlatformTime::Seconds();
    AEnemyCharacter* Enemy = World->SpawnActor<AEnemyCharacter>(Class, Location, FRotator::ZeroRotator, Params);
    GRuinsPerf.SpawnSeconds += FPlatformTime::Seconds() - SpawnStart;
    if (!Enemy) return nullptr;
    ++GRuinsPerf.ActorsSpawned;
    return Enemy;
}

int32 FRuinsSquadBuilder::BuildEdgeSquadOnPath(ULevel* Level, const TArray<ARuinsPatrolPoint*>& Points,
    ESquadKind Kind, int32 NormalSize, FRandomStream& Stream,
    TArray<AEnemyCharacter*>& OutMembers, int32 MaxMembers)
{
    OutMembers.Reset();
    if (!Level || Points.Num() < 2 || MaxMembers <= 0) return 0;

    // 两种队型共用同一套"从起点侧一起进场"的站位，只是编制不同
    TArray<TSubclassOf<AEnemyCharacter>> Order;
    ComposeEdgeSquad(Kind, NormalSize, Stream, Order);
    if (Order.Num() == 0) return 0;

    const FVector Start = Points[0]->GetActorLocation();
    FVector Direction = (Points[1]->GetActorLocation() - Start).GetSafeNormal2D();
    if (Direction.IsNearlyZero()) Direction = FVector::ForwardVector;
    const FVector Right(-Direction.Y, Direction.X, 0.f);

    const AEnemyCharacter* CDO = AEnemyCharacter::StaticClass()->GetDefaultObject<AEnemyCharacter>();
    const float HalfHeight = CDO ? CDO->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 90.f;

    UWorld* World = Level->GetWorld();
    for (int32 Slot = 0; Slot < Order.Num() && OutMembers.Num() < MaxMembers; ++Slot)
    {
        const float Along = (float)(Slot / 3) * 150.f;                 // 每 3 人往路径内侧退 1.5 米
        const float Lateral = (float)((Slot % 3) - 1) * 70.f;          // -70 / 0 / +70
        FVector Location = Start + Direction * Along + Right * Lateral
            + FVector(0.f, 0.f, HalfHeight + 2.f);
        // 初始站位必须在自由空间：被占就收一收纵距/横偏（退回路径线）；仍被占就少放一只
        bool bFree = ARuinsSquadDirector::IsMarchCapsuleFree(World, Location);
        if (!bFree)
        {
            const float ShrinkSteps[] = { 0.5f, 0.f };
            for (const float S : ShrinkSteps)
            {
                const FVector Candidate = Start + Direction * (Along * S) + Right * (Lateral * S)
                    + FVector(0.f, 0.f, HalfHeight + 2.f);
                if (ARuinsSquadDirector::IsMarchCapsuleFree(World, Candidate))
                {
                    Location = Candidate;
                    bFree = true;
                    break;
                }
            }
        }
        if (!bFree)
        {
            continue;
        }
        if (AEnemyCharacter* Member = SpawnAtLocation(Level, Order[Slot], Location))
        {
            Member->AssignPatrolPoints(Points, 0);                     // 全队共享同一条路径，从起点开始
            OutMembers.Add(Member);
        }
    }

    // 多成员时第一个为领队，其余跟着它走；单只首领队跳过（没有跟随者）
    if (OutMembers.Num() > 1)
    {
        AEnemyCharacter* Leader = OutMembers[0];
        for (int32 i = 1; i < OutMembers.Num(); ++i)
        {
            OutMembers[i]->AssignSquadLeader(Leader, i);
        }
    }
    return OutMembers.Num();
}

int32 FRuinsSquadBuilder::SpawnSquadsForLevel(ULevel* Level, bool bDungeon)
{
    if (!Level) return 0;

    // 收集路线：同 Route 的点连成一条，按 Order 排序（与守卫原逻辑一致）
    TMap<FName, TArray<ARuinsPatrolPoint*>> Routes;
    for (AActor* Actor : Level->Actors)
    {
        if (ARuinsPatrolPoint* Point = Cast<ARuinsPatrolPoint>(Actor); Point && !Point->Route.IsNone())
        {
            Routes.FindOrAdd(Point->Route).Add(Point);
        }
    }

    // 路线名排序：同一张地图每次跑出来的结果要可复现，便于对照日志
    TArray<FName> RouteNames;
    Routes.GetKeys(RouteNames);
    RouteNames.Sort([](const FName& A, const FName& B) { return A.ToString() < B.ToString(); });

    int32 Spawned = 0;
    int32 RouteIndex = 0;
    int32 SquadCount = 0;

    // 总量上限：地表 30 / 地下 12（需求方口径：同时在场最多这么多只巡逻怪）
    const int32 Cap = bDungeon ? DungeonEnemyCap : SurfaceEnemyCap;
    // 有上限时不能"从第一条路线一路刷到上限"——那样 30 只全会挤在排序最前的 5 条路线上，
    // 地图其余部分空着。这里改成在可用路线里**均匀抽**，让有限的名额摊到整张图。
    const int32 MaxSquads = FMath::Max(1, Cap / FMath::Max(1, SquadSizeSmall));
    const int32 RouteStep = FMath::Max(1, RouteNames.Num() / MaxSquads);

    for (const FName& RouteName : RouteNames)
    {
        const int32 Considered = RouteIndex++;
        // 隔 RouteStep 条路线刷一队（均匀分布）；名额用完后不再刷
        if (Spawned >= Cap) break;
        if (RouteStep > 1 && (Considered % RouteStep) != 0) continue;

        TArray<ARuinsPatrolPoint*>& Points = Routes[RouteName];
        Points.Sort([](const ARuinsPatrolPoint& A, const ARuinsPatrolPoint& B) { return A.Order < B.Order; });
        if (Points.Num() < 2) continue;

        // 队伍档位看路线首点配的 GuardCount（1=普通 / 2=加强 / 3=大队）
        const int32 Strength = FMath::Clamp(Points[0]->GuardCount, 1, 3);
        TArray<AEnemyCharacter*> Members;
        const int32 SpawnedInSquad = BuildSquad(Level, Points, Strength, Members, Cap - Spawned);
        Spawned += SpawnedInSquad;

        ++SquadCount;

        // 强力型单独刷（不进队）：每 HeavyEveryNRoutes 条路线，在该路线中点放一只
        if ((SquadCount % HeavyEveryNRoutes) == 0 && Spawned < Cap)
        {
            if (SpawnOnRoute(Level, AMJEnemy_Heavy::StaticClass(), Points, Points.Num() / 2, 0.f))
            {
                ++Spawned;
            }
        }

        // 编制按同一口径重算一次，只为了打日志（实现仍是 BuildSquad 里那一份，不另写规则）
        const FSquadRoster Roster = ComposeSquad(SquadSizeForStrength(Strength));
        UE_LOG(LogTemp, Display, TEXT("[Squad] %s：%s 强%d → 侦察%d 基础%d 远程%d 支援%d，实际刷出 %d 只（领队=%s）"),
            *Level->GetName(), *RouteName.ToString(), Strength,
            Roster.Scout, Roster.Basic, Roster.Ranged, Roster.Support, SpawnedInSquad,
            Members.Num() > 0 ? *Members[0]->GetName() : TEXT("<无>"));
    }

    UE_LOG(LogTemp, Display, TEXT("[Squad] %s 汇总：%d 条路线 → %d 支队伍，共 %d 只（地下=%d 上限=%d）"),
        *Level->GetName(), RouteIndex, SquadCount, Spawned, bDungeon ? 1 : 0, Cap);   // 用本次实际生效的上限，别硬写地下那个

    return Spawned;
}
