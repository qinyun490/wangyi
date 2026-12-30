// 系统：游戏 / 职责：见头文件 / 信号：无 / 方法：见头文件 / 依赖：见头文件
// 挂载场景：见头文件
#include "Game/RuinsMapGameMode.h"
#include "Game/RuinsGridMap.h"
#include "Player/MatchPlayerController.h"
#include "Quests/RuinsQuests.h"
#include "Characters/RuinsMapCharacter.h"
#include "Engine/GameInstance.h"
#include "AI/EnemyCharacter.h"
#include "AI/RuinsPatrolGuard.h"
#include "AIController.h"
#include "BrainComponent.h"
#include "Gameplay/ExtractionActors.h"
#include "Gameplay/RuinsPuzzleSubsystem.h"
#include "Gameplay/RuinsStrongholdDirector.h"
#include "Inventory/InventoryComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/TargetPoint.h"
#include "EngineUtils.h"
#include "Weapons/Weapon_Base.h"
#include "UI/RuinsMapHUD.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerStart.h"
#include "InputCoreTypes.h"
#include "UObject/ConstructorHelpers.h"
#include "AI/RuinsPatrolGuard.h"
#include "AI/RuinsSquadBuilder.h"
#include "AI/RuinsSquadDirector.h"
#include "Characters/MJEnemy_Basic.h"
#include "Characters/MJEnemy_Ranged.h"
#include "Characters/MJEnemy_Support.h"
#include "Characters/MJEnemy_Scout.h"
#include "Characters/MJEnemy_Heavy.h"
#include "Engine/Level.h"
#include "Engine/LevelStreaming.h"
#include "AI/RuinsPatrolPoint.h"
#include "Gameplay/RuinsRitual.h"

ARuinsMapGameMode::ARuinsMapGameMode()
{
    // 两种守卫各一只：地表用 BP_MossGuard，地下用 BP_TombGuard。
    // 路径写死且一定会用到 → 引用期加载；蓝图不在时只是留空，不会崩。
    static ConstructorHelpers::FClassFinder<ARuinsPatrolGuard> M01(TEXT("/Game/AI/BP_MossGuard"));
    static ConstructorHelpers::FClassFinder<ARuinsPatrolGuard> M02(TEXT("/Game/AI/BP_TombGuard"));
    // 首领三型（自 main 并入，中文路径照抄；与上面的英文路径并存，两套资产都在）
    static ConstructorHelpers::FClassFinder<ARuinsPatrolGuard> Sun(TEXT("/Game/怪物/区域首领/日轮圣卫/BP_日轮圣卫"));
    static ConstructorHelpers::FClassFinder<ARuinsPatrolGuard> Vault(TEXT("/Game/怪物/区域首领/深庭典狱长/BP_深庭典狱长"));
    static ConstructorHelpers::FClassFinder<ARuinsPatrolGuard> King(TEXT("/Game/怪物/隐藏首领/无冕之王/BP_无冕之王"));
    SentinelClass=Sun.Class;
    WardenClass=Vault.Class;
    KingClass=King.Class;
    SurfaceGuard = M01.Class;
    UndergroundGuard = M02.Class;
    MaxAliveEnemies = 32;
    DefaultPawnClass = ARuinsMapCharacter::StaticClass();
    HUDClass = ARuinsMapHUD::StaticClass();

    // ==== 刷怪源唯一化（需求方 2026-12-02：巡逻队互相卡位）====
    // 秘境图的怪只由 ARuinsSquadDirector（编队调度器）刷。之前同时还有另外两套在跑：
    //   ① ASurvivalGameMode::AdvanceRun 里的波次刷怪：按 SpawnInterval 往带 AIPoint 标签的
    //      ATargetPoint 塞 AIPawnClasses，和编队怪挤同一片区域；它还按"全世界存活数"算上限，
    //      编队怪一多它就自己静默，属于时灵时不灵的隐藏第二套——必须显式关掉，而不是靠它撞上限。
    //   ② EnsurePatrolSquadSpawner 补出来的 AMJPatrolSquadSpawner：按样条路线再刷一套过境队，
    //      和编队的"横穿队伍"走同一批走廊。
    // 注意：AMJResourcePoint 的驻军不在这里管（那是资源点设计的一部分，保留）。
    bEnableWaveSpawning = false;
    bEnsurePatrolSquadSpawner = false;

    // 分阶段刷怪的类型池：5 种怪物类型（03 §3.6.4 的基础/远程/支援/侦察/强力）。
    // 用池而不是单个 AIPawnClass，是为了让 5 种真的都能上场——单个 AIPawnClass 永远只出一种，
    // M3 的"5 种怪物类型各自机制正确"就没法体现。
    // 用 Add() 逐个加（不用初始化列表）：TArray<TSubclassOf<>> 的花括号初始化在不同编译器上推导不稳
    AIPawnClasses.Add(AMJEnemy_Basic::StaticClass());
    AIPawnClasses.Add(AMJEnemy_Ranged::StaticClass());
    AIPawnClasses.Add(AMJEnemy_Support::StaticClass());
    AIPawnClasses.Add(AMJEnemy_Scout::StaticClass());
    AIPawnClasses.Add(AMJEnemy_Heavy::StaticClass());
}

bool ARuinsMapGameMode::PlayerCanRestart_Implementation(APlayerController* Player)
{
    // A newly logged-in controller starts in Spectating before it has its first pawn.
    // Use the engine's readiness / spectator-only checks for this initial spawn;
    // the match-mode filter treats that temporary state as a post-death spectator.
    return Result == EExtractionResult::Waiting && AGameModeBase::PlayerCanRestart_Implementation(Player);
}

void ARuinsMapGameMode::RestartPlayer(AController* NewPlayer)
{
    if (GetNetMode() != NM_Standalone || !GetWorld()->GetMapName().EndsWith(TEXT("L_遗迹总图")))
    {
        Super::RestartPlayer(NewPlayer);
        return;
    }
    if (IsValid(NewPlayer) && !NewPlayer->GetPawn()) PendingLocalSpawn = NewPlayer;
}

void ARuinsMapGameMode::SpawnLocalPlayerWhenReady()
{
    AController* Controller = PendingLocalSpawn.Get();
    if (!Controller || Controller->GetPawn()) return;

    // 与联机共用同一套网格查询：出生中心 + 相邻网格（默认 3×3）。
    TArray<ULevelStreaming*> Required;
    bool bPreloadComplete = true;
    if (ULevelStreaming* Surface = UGameplayStatics::GetStreamingLevel(this, FName(TEXT("L_地表"))))
        Required.Add(Surface);
    else
        bPreloadComplete = false;
    for (const FName& Cell : RuinsGridMap::AreaCells(FName(TEXT("L_地表_A01")), SpawnPreloadRadius))
    {
        if (ULevelStreaming* Stream = UGameplayStatics::GetStreamingLevel(this, Cell))
            Required.Add(Stream);
        else
            bPreloadComplete = false;
    }

    // 网格不全（精简地图 / 测试关卡）时不能干等：退回原逻辑立刻出生，
    // 否则玩家会永远停在"等待流送"里，永远拿不到 pawn。
    if (!bPreloadComplete)
    {
        UE_LOG(LogTemp, Verbose, TEXT("单机出生：流送网格不完整，改用默认出生点"));
        PendingLocalSpawn.Reset();
        Super::RestartPlayer(Controller);
        return;
    }

    for (ULevelStreaming* Stream : Required)
    {
        Stream->SetShouldBeLoaded(true);
        Stream->SetShouldBeVisible(true);
    }
    for (const ULevelStreaming* Stream : Required)
        if (!Stream->IsLevelVisible() || !Stream->GetLoadedLevel()) return;

    for (TActorIterator<APlayerStart> Start(GetWorld()); Start; ++Start)
    {
        if (Start->PlayerStartTag != FName(TEXT("RaidSpawn1"))) continue;
        const FVector Position = Start->GetActorLocation();
        FHitResult Floor;
        if (GetWorld()->LineTraceSingleByChannel(Floor, Position,
            Position - FVector(0, 0, 175.f), ECC_Pawn,
            FCollisionQueryParams(SCENE_QUERY_STAT(LocalRaidSpawnFloor), true)) &&
            Floor.ImpactNormal.Z >= .7f)
        {
            RestartPlayerAtPlayerStart(Controller, *Start);
            if (Controller->GetPawn()) PendingLocalSpawn.Reset();
            return;
        }
        break;   // 该起点不可用，别再干等，走下面的兜底
    }

    // 没有可用的 RaidSpawn1 起点（或地面探测失败）：退回默认出生点。
    PendingLocalSpawn.Reset();
    Super::RestartPlayer(Controller);
}

void ARuinsMapGameMode::Tick(float DeltaSeconds)
{
    SpawnLocalPlayerWhenReady();
    Super::Tick(DeltaSeconds);

    // 每 1 秒看一眼：地表/地下子关卡一加载出来，就按巡逻路点把守卫刷进去。
    // 守卫是"加载后生成"而不是"预先摆在关卡里"，所以重开/换图不会残留上一局的尸体。
    PatrolLevelCheck -= DeltaSeconds;
    if (IsRunning() && PatrolLevelCheck <= 0.f)
    {
        PatrolLevelCheck = 1.f;
        // 关卡解密：raid 开始且子关卡/容器就绪后生成地图中心密码箱与纸条（幂等；容器未加载时等待/退化）。
        if (auto* Puzzle = GetWorld()->GetSubsystem<URuinsPuzzleSubsystem>()) Puzzle->EnsureInitialized();
        // 诊断（2026-12-02 加）：只在"还没刷过任何一层"时每秒打一次，用来量清卡在哪一步——
        // 是流送层没到、还是可见性没置、还是名字没匹配上。刷过之后就不再刷屏。
        if (PopulatedPatrolLevels.Num() == 0)
        {
            int32 VisibleCount = 0;
            for (const ULevelStreaming* S : GetWorld()->GetStreamingLevels())
            {
                if (S && S->IsLevelVisible()) ++VisibleCount;
            }
            UE_LOG(LogTemp, Display, TEXT("[Squad] 流送层检查：请求=%d 可见=%d（尚未刷过任何层）"),
                GetWorld()->GetStreamingLevels().Num(), VisibleCount);
        }
        // 首领是否出现：每局只掷一次（自 main 并入）
        if (!bRolledBosses)
        {
            bSpawnSentinel=FMath::FRand()<SentinelChance;
            bSpawnWarden=FMath::FRand()<WardenChance;
            bRolledBosses=true;
        }
        for (const ULevelStreaming* Stream : GetWorld()->GetStreamingLevels())
        {
            if (!Stream || !Stream->IsLevelVisible()) continue;
            ULevel* Level = Stream->GetLoadedLevel();
            if (!Level || PopulatedPatrolLevels.Contains(Level)) continue;
            const FString Name = Stream->GetWorldAssetPackageName();
            // 两套资产并存：main 的中文关卡名与我们的英文关卡名都认
            const bool bDungeon = Name.EndsWith(TEXT("L_地下")) || Name.EndsWith(TEXT("L_Underground"));
            if (bDungeon || Name.EndsWith(TEXT("L_地表")) || Name.EndsWith(TEXT("L_Surface")))
            {
                PopulatedPatrolLevels.Add(Level);
                // 2026-12-02：从"刷单体守卫"改成"交给编队调度器"——
                // 所有怪只用五种类型、寻路复用守卫那套路点；
                // 调度器负责维持地表/地下上限（死亡补刷）与横穿队伍到终点离场。
                // （原来的 ARuinsPatrolGuard::Populate + SurfaceGuard/UndergroundGuard 保留但不再使用，
                //   守卫类与 5 个 BP_* 资产按需求方口径留着，不删。）
                if (!SquadDirector)
                {
                    SquadDirector = GetWorld()->SpawnActor<ARuinsSquadDirector>();
                }
                if (SquadDirector)
                {
                    SquadDirector->RegisterLevel(Level, bDungeon);
                }
                // 怪物据点：与边缘队分开计数；自己等谜题初始化完成后再选建筑区生成（幂等）。
                if (!StrongholdDirector)
                {
                    StrongholdDirector = GetWorld()->SpawnActor<ARuinsStrongholdDirector>();
                }
                // 供奉台与区域首领（自 main 并入；刷的是 Warden/Sentinel/King 三型，与编队调度不重叠）
                UpdateBossRoom(Level, bDungeon);
            }
        }
        const auto& Streams = GetWorld()->GetStreamingLevels();
        NextPatrolLevel = Streams.IsEmpty() ? 0 : (NextPatrolLevel+1)%Streams.Num();
    }
    // develop：结算后按 R 立刻重开本局（原对局模式在结算瞬间禁用了 pawn 输入，重启只能由 GameMode 负责）
    if (Result != EExtractionResult::Waiting && !IsRunning())
        if (APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0))
            if (PC->WasInputKeyJustPressed(EKeys::R)) { RestartRun(); return; }

    // main：结算画面停留 3 秒后自动回营地枢纽（L_QuestHub）；上面那句已经吃掉了"结算后按 R"，这里只管计时
    if (Result == EExtractionResult::Waiting || IsRunning() || bReturningToCamp) return;
    if (Result == EExtractionResult::Extracted) ExtractionResultSeconds += DeltaSeconds;
    if (ExtractionResultSeconds >= 3.f)
    {
        bReturningToCamp = true;
        UGameplayStatics::OpenLevel(this,TEXT("/Game/地图/营地/L_营地"));
    }
}

void ARuinsMapGameMode::UpdateBossRoom(ULevel* Level,bool Dungeon)
{
    const FName Route=Dungeon?TEXT("U04"):TEXT("D02");
    TArray<ARuinsPatrolPoint*> Points;
    TSet<FString> Occupied;
    ARuinsCoreAltar* Altar=nullptr;
    AActor* Landmark=nullptr;
    const FName LandmarkTag=Dungeon?TEXT("Source_R09_Detailed_BossAltar"):TEXT("Source_R02_Detailed_SunAltar");
    for(AActor* A:Level->Actors)
    {
        if(!IsValid(A) || A->IsActorBeingDestroyed())continue;
        if(A->ActorHasTag(LandmarkTag))Landmark=A;
        if(auto* P=Cast<ARuinsPatrolPoint>(A); P && P->Route==Route)Points.Add(P);
        else if(auto* G=Cast<ARuinsPatrolGuard>(A))Occupied.Add(G->SpawnSlot);
        else if(auto* Existing=Cast<ARuinsCoreAltar>(A); Existing && Existing->IsDungeon()==Dungeon)Altar=Existing;
    }
    if(Points.Num()<2)return;
    Points.Sort([](const ARuinsPatrolPoint& A,const ARuinsPatrolPoint& B){return A.Order<B.Order;});
    if(!Altar)
    {
        FActorSpawnParameters Params;
        Params.OverrideLevel=Level;
        FVector Base=Points[0]->GetActorLocation();
        if(Landmark)
        {
            FVector Center,Extent;
            Landmark->GetActorBounds(false,Center,Extent);
            const FVector TowardRoute=(Base-Center).GetSafeNormal2D();
            Base=Center+TowardRoute*(FMath::Max(Extent.X,Extent.Y)+65);
            Base.Z=Center.Z-Extent.Z;
            FHitResult Floor;
            FCollisionQueryParams Query(SCENE_QUERY_STAT(RitualFloor),true,Landmark);
            if(GetWorld()->LineTraceSingleByChannel(Floor,Base+FVector(0,0,100),Base-FVector(0,0,120),ECC_WorldStatic,Query))
                Base.Z=Floor.ImpactPoint.Z;
        }
        Altar=GetWorld()->SpawnActor<ARuinsCoreAltar>(ARuinsCoreAltar::StaticClass(),
            Base+FVector(0,0,18),FRotator::ZeroRotator,Params);
        if(Altar)Altar->Configure(Dungeon,IsAltarLit(Dungeon));
    }
    auto Spawn=[&](TSubclassOf<ARuinsPatrolGuard> Class,const FString& Slot,int32 Start)
    {
        if(!Class || Occupied.Contains(Slot) || GetWorld()->GetSubsystem<URuinsEncounterState>()->DefeatedSlots.Contains(Slot))return;
        for(int32 I=0;I<Points.Num();++I)
        {
            const int32 Index=(Start+I)%Points.Num();
            if(auto* Player=GetRunPlayer(); Player && Player->GetDistanceTo(Points[Index])<600)continue;
            if(ARuinsPatrolGuard::SpawnOnRoute(Level,Class,Points,Index,Slot))break;
        }
    };
    if(Dungeon && bSpawnWarden)Spawn(WardenClass,TEXT("Boss/Warden"),1);
    if(!Dungeon && bSpawnSentinel)Spawn(SentinelClass,TEXT("Boss/Sentinel"),1);
    if(!Dungeon && bSunLit && bVaultLit)Spawn(KingClass,TEXT("Boss/King"),Points.Num()/2);
}

