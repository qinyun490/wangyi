// 系统：关卡解密 / 职责：谜题的世界侧流程——地图中心求点并生成密码箱、把 4 张箱源纸条绑到不同容器旁、怪物死亡掉怪源纸条、纸条拾取入账 / 信号：无 / 方法：EnsureInitialized, NotifyEnemyDied, CollectNote, SpawnNoteActor / 依赖：URuinsPuzzleSubsystem, ARuinsCryptexChest, ARuinsPasswordNote, AExtractionChest, UNavigationSystemV1, ARuinsMapCharacter
// 挂载场景：随 URuinsPuzzleSubsystem 编译；纯逻辑见 RuinsPuzzleSubsystem.cpp，不在任何关卡里预摆

#include "Gameplay/RuinsPuzzleSubsystem.h"
#include "Gameplay/RuinsPuzzleActors.h"
#include "Gameplay/ExtractionActors.h"
#include "Gameplay/RaidLoot.h"
#include "Inventory/InventoryComponent.h"
#include "Characters/RuinsMapCharacter.h"
#include "Engine/World.h"
#include "Engine/Level.h"
#include "Engine/StaticMeshActor.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerStart.h"
#include "Kismet/GameplayStatics.h"
#include "NavigationSystem.h"

namespace
{
// 等地图容器流送加载的宽限：超时仍无容器则退化到“中央密码箱旁补位”，并在日志里写明。
constexpr double ContainerWaitSeconds = 12.0;
constexpr float NoteLift = 8.f;

bool TraceFloor(UWorld* World, const FVector& From, const FVector& To, FHitResult& OutHit, const AActor* Ignore = nullptr)
{
    if (!World) return false;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(PuzzleFloor), false, Ignore);
    return World->LineTraceSingleByChannel(OutHit, From, To, ECC_WorldStatic, Query)
        && OutHit.ImpactNormal.Z >= .55f;
}

FVector RingOffset(const FVector& Anchor, float Radius, FRandomStream& Random)
{
    const float Angle = Random.FRandRange(0.f, 2.f * PI);
    return Anchor + FVector(FMath::Cos(Angle) * Radius, FMath::Sin(Angle) * Radius, 0.f);
}

// 在锚点周围找一个落地点：向下打 WorldStatic 射线，只接受与锚点同高（±90cm）的地面，
// 避免随机方向落到墙顶/屋顶/下层；找不到就抬到锚点旁边空中（仍可交互，且不嵌进墙体）。
FVector NoteSpot(UWorld* World, const FVector& Anchor, float Radius, FRandomStream& Random, const AActor* Ignore, float FallbackLift)
{
    for (int32 Attempt = 0; Attempt < 6; ++Attempt)
    {
        const FVector Candidate = RingOffset(Anchor, Radius, Random);
        FHitResult Hit;
        if (TraceFloor(World, Candidate + FVector(0.f, 0.f, 80.f), Candidate - FVector(0.f, 0.f, 220.f), Hit, Ignore)
            && FMath::Abs(Hit.ImpactPoint.Z - Anchor.Z) <= 90.f)
            return Hit.ImpactPoint + FVector(0.f, 0.f, NoteLift);
    }
    const FVector Candidate = RingOffset(Anchor, Radius, Random);
    return FVector(Candidate.X, Candidate.Y, Anchor.Z + FallbackLift);
}

// 把一张箱源纸条物品放进容器的 Loot 网格：先按物品池尺寸准备格子与物品表，再用 ReceiveLoot 找空位，
// 绝不覆盖已有物品；且放在物品池 Roll 之前（Roll 只会绕开已占格，不会挤掉纸条）。
bool AddChestNoteItem(AExtractionChest* Chest, FName ItemID, int32& OutX, int32& OutY)
{
    OutX = OutY = INDEX_NONE;
    if (!Chest || !Chest->Loot || ItemID.IsNone()) return false;
    const URaidLootSettings* Settings = GetDefault<URaidLootSettings>();
    const FRaidLootPool* Pool = Settings ? Settings->Find(Chest->LootPool) : nullptr;
    if (!Pool) return false;
    UInventoryComponent* Loot = Chest->Loot;
    Loot->GridWidth = FMath::Clamp(Pool->Width, 1, 8);
    Loot->GridHeight = FMath::Clamp(Pool->Height, 1, 9);
    if (!Loot->ItemTable && Settings) Loot->ItemTable = Settings->ItemDefinitions.LoadSynchronous();
    if (Loot->ReceiveLoot(ItemID, 1) <= 0) return false;
    for (const FInventoryItem& Item : Loot->GetGridItems())
        if (Item.ItemID == ItemID) { OutX = Item.GridX; OutY = Item.GridY; break; }
    return true;
}

// 地图中心：优先导航世界包围盒，其次可见关卡静态网格包围盒；XY 取包围盒中心，Z 用向下射线贴地。
// 都找不到时退回玩家/出生点/原点（把来源写进 OutSource 供日志和复核）。
FVector LocateCenter(UWorld* World, FString& OutSource)
{
    FBox Box(ForceInit);
    if (UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World))
    {
        const FBox NavBox = Nav->GetWorldBounds();
        if (NavBox.IsValid && NavBox.GetSize().X > 1000.f && NavBox.GetSize().Y > 1000.f)
        {
            Box = NavBox;
            OutSource = TEXT("导航世界包围盒");
        }
    }
    if (!Box.IsValid)
    {
        FBox Geo(ForceInit);
        for (TActorIterator<AStaticMeshActor> It(World); It; ++It)
        {
            AStaticMeshActor* Actor = *It;
            if (!IsValid(Actor) || Actor->IsHidden() || !Actor->GetStaticMeshComponent()
                || !Actor->GetStaticMeshComponent()->GetStaticMesh()) continue;
            if (ULevel* Level = Actor->GetLevel(); Level && !Level->bIsVisible) continue;
            FVector Origin, Extent;
            Actor->GetActorBounds(false, Origin, Extent);
            // 排除天空壳/远景大壳，避免中心被拉到场景之外。
            if (Extent.X <= 0.f || Extent.Y <= 0.f || Extent.X > 30000.f || Extent.Y > 30000.f) continue;
            Geo += FBox(Origin - Extent, Origin + Extent);
        }
        if (Geo.IsValid && Geo.GetSize().X > 1000.f && Geo.GetSize().Y > 1000.f)
        {
            Box = Geo;
            OutSource = TEXT("关卡静态网格包围盒");
        }
    }
    FHitResult Hit;
    if (Box.IsValid)
    {
        const FVector Center = Box.GetCenter();
        const float Top = Box.Max.Z + 1000.f;
        const float Bottom = Box.Min.Z - 1000.f;
        if (TraceFloor(World, FVector(Center.X, Center.Y, Top), FVector(Center.X, Center.Y, Bottom), Hit))
            return Hit.ImpactPoint + FVector(0.f, 0.f, 2.f);
        // 正中心落在天井/墙里时，在附近网格找第一个有地面法线的点；仍算“地图中心附近”。
        for (const float Radius : {1500.f, 3000.f, 5000.f})
        {
            for (int32 Step = 0; Step < 8; ++Step)
            {
                const float Angle = Step * PI * .25f;
                const float X = Center.X + FMath::Cos(Angle) * Radius;
                const float Y = Center.Y + FMath::Sin(Angle) * Radius;
                if (TraceFloor(World, FVector(X, Y, Top), FVector(X, Y, Bottom), Hit))
                    return Hit.ImpactPoint + FVector(0.f, 0.f, 2.f);
            }
        }
    }
    if (APawn* Pawn = UGameplayStatics::GetPlayerPawn(World, 0))
    {
        const FVector Origin = Pawn->GetActorLocation();
        OutSource = TEXT("玩家初始位置兜底");
        if (TraceFloor(World, Origin + FVector(0.f, 0.f, 120.f), Origin - FVector(0.f, 0.f, 600.f), Hit, Pawn))
            return Hit.ImpactPoint + FVector(0.f, 0.f, 2.f);
        return Origin;
    }
    for (TActorIterator<APlayerStart> It(World); It; ++It)
    {
        const FVector Origin = It->GetActorLocation();
        OutSource = TEXT("出生点兜底");
        if (TraceFloor(World, Origin + FVector(0.f, 0.f, 120.f), Origin - FVector(0.f, 0.f, 600.f), Hit, *It))
            return Hit.ImpactPoint + FVector(0.f, 0.f, 2.f);
        return Origin;
    }
    OutSource = TEXT("世界原点兜底");
    return FVector(0.f, 0.f, 100.f);
}
}

bool URuinsPuzzleSubsystem::EnsureInitialized()
{
    UWorld* World = GetWorld();
    if (!World || bWorldInitialized) return bWorldInitialized;
    if (World->IsNetMode(NM_Client)) return false;

    TArray<AExtractionChest*> Containers;
    for (TActorIterator<AExtractionChest> It(World); It; ++It)
    {
        AExtractionChest* ChestActor = *It;
        if (!IsValid(ChestActor) || ChestActor->IsActorBeingDestroyed()) continue;
        if (ChestActor->ActorHasTag(TEXT("RuinsPuzzleVault"))) continue;
        // 2026-12-30：据点箱子只做搜刮奖励，不参与 4 张箱源纸条的宿主随机绑定。
        if (ChestActor->ActorHasTag(TEXT("RuinsStronghold"))) continue;
        if (ChestActor->GetOwner() && ChestActor->GetOwner()->IsA<ARuinsCryptexChest>()) continue;
        if (ULevel* Level = ChestActor->GetLevel(); Level && !Level->bIsVisible) continue;
        Containers.Add(ChestActor);
    }
    const double Now = World->GetTimeSeconds();
    if (Containers.Num() == 0)
    {
        if (ContainerWaitStart < 0.0) ContainerWaitStart = Now;
        if (Now - ContainerWaitStart < ContainerWaitSeconds)
        {
            if (!bContainerWaitLogged)
            {
                bContainerWaitLogged = true;
                UE_LOG(LogTemp, Display, TEXT("[Puzzle] 等待地图容器(AExtractionChest)加载：最多 %.0f 秒；超时则箱源纸条改为中央密码箱旁补位"), ContainerWaitSeconds);
            }
            return false;
        }
    }

    FRandomStream Random(int32(FMath::Rand() ^ int32(FPlatformTime::Cycles() & 0x7fffffff)));
    // 怪先死时 NotifyEnemyDied 已经生成过密码与纸条；这里不能重掷，否则已掉落纸条的线索会失效。
    if (!bCodeReady || Notes.Num() == 0) ResetForRaid(Random);

    FString CenterSource;
    const FVector ChestLocation = LocateCenter(World, CenterSource);
    FActorSpawnParameters SpawnParams;
    SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    ARuinsCryptexChest* NewChest = World->SpawnActor<ARuinsCryptexChest>(
        ARuinsCryptexChest::StaticClass(), ChestLocation, FRotator::ZeroRotator, SpawnParams);
    if (!NewChest)
    {
        UE_LOG(LogTemp, Error, TEXT("[Puzzle] 中央密码箱生成失败（位置 %s），谜题初始化中止，下一秒重试"), *ChestLocation.ToCompactString());
        return false;
    }
    NewChest->EnsureVault();
    Chest = NewChest;

    // 容器洗牌：每张箱源纸条绑定不同容器并放进该容器 Loot 的格子；不足 4 个或放不下时，
    // 剩余纸条仍退化到中央密码箱旁的世界拾取物并报退化。
    for (int32 Index = Containers.Num() - 1; Index > 0; --Index)
        Containers.Swap(Index, Random.RandRange(0, Index));
    int32 Bound = 0;
    int32 NextContainer = 0;
    int32 Degraded = 0;
    for (int32 NoteIndex = 0; NoteIndex < Notes.Num(); ++NoteIndex)
    {
        if (Notes[NoteIndex].Source != ERuinsPuzzleNoteSource::Chest) continue;
        if (Notes[NoteIndex].State != ERuinsPuzzleNoteState::Pending) continue;
        bool bPlaced = false;
        while (NextContainer < Containers.Num() && Bound < NotesPerSource)
        {
            AExtractionChest* Host = Containers[NextContainer++];
            int32 GridX = INDEX_NONE, GridY = INDEX_NONE;
            if (!AddChestNoteItem(Host, Notes[NoteIndex].ItemID, GridX, GridY)) continue;
            Notes[NoteIndex].State = ERuinsPuzzleNoteState::Spawned;
            Notes[NoteIndex].Host = FString::Printf(TEXT("容器:%s"), *Host->GetName());
            Host->SyncLoot(); // 立刻写进本局搜刮记录，容器流送卸载/重载也不丢纸条
            ++Bound;
            bPlaced = true;
            UE_LOG(LogTemp, Display, TEXT("[Puzzle] 箱源纸条[%d] 已放入容器：容器=%s 物品=%s 格子=(%d,%d) 第 %d 位"),
                NoteIndex, *Host->GetName(), *Notes[NoteIndex].ItemID.ToString(), GridX, GridY, Notes[NoteIndex].Slot + 1);
            break;
        }
        if (!bPlaced)
        {
            ++Degraded;
            const FVector Spot = NoteSpot(World, ChestLocation, Random.FRandRange(130.f, 180.f), Random, nullptr, 25.f);
            SpawnNoteActor(NoteIndex, Spot, TEXT("中央密码箱旁补位"));
        }
    }

    bWorldInitialized = true;
    const bool bVaultReady = IsValid(NewChest->Vault);
    UE_LOG(LogTemp, Display, TEXT("[Puzzle] 初始化完成：密码已生成（%d 位，不打印明文；调试用 Ruins.Puzzle.DebugCode）"), CodeLength);
    UE_LOG(LogTemp, Display, TEXT("[Puzzle] 中央密码箱：位置=%s 中心取法=%s 奖励容器=%s（%dx%d）"),
        *ChestLocation.ToCompactString(), *CenterSource, bVaultReady ? TEXT("已生成") : TEXT("缺失"),
        ARuinsCryptexChest::RewardWidth, ARuinsCryptexChest::RewardHeight);
    UE_LOG(LogTemp, Display, TEXT("[Puzzle] 纸条分配：共 %d 张 = 箱源 %d + 怪源 %d；每位置 2 张；可见候选容器=%d；已放入容器=%d；退化补位=%d；怪源待掉落=%d"),
        Notes.Num(), NotesPerSource, NotesPerSource, Containers.Num(), Bound, Degraded, GetPendingMonsterNotes());
    for (const int32 Index : {0, 1, 2, 3})
        if (Notes.IsValidIndex(Index))
            UE_LOG(LogTemp, Display, TEXT("[Puzzle] 箱源纸条[%d]：揭示第 %d 位；宿主=%s"), Index, Notes[Index].Slot + 1, *Notes[Index].Host);
    for (int32 Index = NotesPerSource; Index < Notes.Num(); ++Index)
        UE_LOG(LogTemp, Display, TEXT("[Puzzle] 怪源纸条[%d]：揭示第 %d 位；状态=%s"), Index, Notes[Index].Slot + 1,
            Notes[Index].State == ERuinsPuzzleNoteState::Pending ? TEXT("待掉落") : TEXT("已掉落"));
    return true;
}

bool URuinsPuzzleSubsystem::NotifyEnemyDied(AActor* Enemy)
{
    UWorld* World = GetWorld();
    if (!World || World->IsNetMode(NM_Client) || !IsValid(Enemy)) return false;
    // 极端情况（初始化还没跑完就打死怪）：先把纯逻辑备好，保证这张纸条的线索将来仍有效。
    if (!bCodeReady || Notes.Num() == 0)
    {
        FRandomStream Random(int32(FMath::Rand() ^ int32(FPlatformTime::Cycles() & 0x7fffffff)));
        ResetForRaid(Random);
    }
    const TWeakObjectPtr<AActor> HostKey(Enemy);
    if (MonsterNoteHosts.Contains(HostKey)) return false;
    TArray<int32> Pending;
    for (int32 Index = 0; Index < Notes.Num(); ++Index)
        if (Notes[Index].Source == ERuinsPuzzleNoteSource::Monster && Notes[Index].State == ERuinsPuzzleNoteState::Pending)
            Pending.Add(Index);
    if (Pending.IsEmpty()) return false; // 4 张怪源纸条已掉完
    MonsterNoteHosts.Add(HostKey);

    const FVector Origin = Enemy->GetActorLocation();
    FHitResult Hit;
    const FVector Spot = TraceFloor(World, Origin + FVector(0.f, 0.f, 80.f), Origin - FVector(0.f, 0.f, 400.f), Hit, Enemy)
        ? Hit.ImpactPoint + FVector(0.f, 0.f, NoteLift)
        : FVector(Origin.X, Origin.Y, Origin.Z - 70.f);
    FRandomStream Random(int32(FMath::Rand() ^ int32(FPlatformTime::Cycles() & 0x7fffffff)));
    const int32 NoteIndex = Pending[Random.RandRange(0, Pending.Num() - 1)];
    if (!SpawnNoteActor(NoteIndex, Spot, FString::Printf(TEXT("怪物:%s"), *Enemy->GetName())))
        return false;
    UE_LOG(LogTemp, Display, TEXT("[Puzzle] 怪源纸条掉落：来自 %s；剩余待掉落 %d 张"), *Enemy->GetName(), GetPendingMonsterNotes());
    return true;
}

bool URuinsPuzzleSubsystem::CollectNote(ARuinsPasswordNote* NoteActor, ARuinsMapCharacter* Player)
{
    UWorld* World = GetWorld();
    if (!World || World->IsNetMode(NM_Client) || !IsValid(NoteActor) || !IsValid(Player)) return false;
    const int32 NoteIndex = NoteActor->NoteIndex;
    if (!Notes.IsValidIndex(NoteIndex) || Notes[NoteIndex].State == ERuinsPuzzleNoteState::Collected) return false;
    const int32 Slot = Notes[NoteIndex].Slot;
    const TCHAR Digit = Notes[NoteIndex].Digit;
    const ERuinsPuzzleNoteSource Source = Notes[NoteIndex].Source;
    if (!RevealNote(NoteIndex)) return false;
    Notes[NoteIndex].Actor.Reset();
    Notes[NoteIndex].Host = FString::Printf(TEXT("已拾取:%s"), *NoteActor->GetName());
    // 玩家提示就是线索本身（第 X 位是 Y）；日志只记位置与已揭示数量，不落明文密码。
    Player->NotifyRaidInteraction(FString::Printf(TEXT("密码纸条：第 %d 位是 %c"), Slot + 1, Digit));
    int32 Known = 0;
    for (int32 Index = 0; Index < CodeLength; ++Index) if (GetKnownDigit(Index) >= 0) ++Known;
    UE_LOG(LogTemp, Display, TEXT("[Puzzle] 纸条已拾取：纸条[%d] 来源=%s 第 %d 位；已揭示 %d / %d 位"),
        NoteIndex, Source == ERuinsPuzzleNoteSource::Chest ? TEXT("箱") : TEXT("怪"), Slot + 1, Known, CodeLength);
    return true;
}

bool URuinsPuzzleSubsystem::SpawnNoteActor(int32 NoteIndex, const FVector& Location, const FString& Host)
{
    UWorld* World = GetWorld();
    if (!World || !Notes.IsValidIndex(NoteIndex) || Notes[NoteIndex].State != ERuinsPuzzleNoteState::Pending) return false;
    FActorSpawnParameters Params;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    ARuinsPasswordNote* Note = World->SpawnActor<ARuinsPasswordNote>(
        ARuinsPasswordNote::StaticClass(), Location, FRotator::ZeroRotator, Params);
    if (!Note) return false;
    Note->NoteIndex = NoteIndex;
    Notes[NoteIndex].State = ERuinsPuzzleNoteState::Spawned;
    Notes[NoteIndex].Actor = Note;
    Notes[NoteIndex].Host = Host;
    UE_LOG(LogTemp, Display, TEXT("[Puzzle] 纸条[%d] 生成：来源=%s 第 %d 位 位置=%s 宿主=%s"),
        NoteIndex, Notes[NoteIndex].Source == ERuinsPuzzleNoteSource::Chest ? TEXT("箱") : TEXT("怪"),
        Notes[NoteIndex].Slot + 1, *Location.ToCompactString(), *Host);
    return true;
}
