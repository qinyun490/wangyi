#include "Game/RuinsMapGameMode.h"
#include "Characters/RuinsMapCharacter.h"
#include "UI/RuinsMapHUD.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "InputCoreTypes.h"
#include "UObject/ConstructorHelpers.h"
#include "AI/RuinsPatrolGuard.h"
#include "Engine/LevelStreaming.h"
#include "AI/RuinsPatrolPoint.h"
#include "Gameplay/RuinsRitual.h"

ARuinsMapGameMode::ARuinsMapGameMode()
{
    static ConstructorHelpers::FClassFinder<ARuinsPatrolGuard> M01(TEXT("/Game/怪物/普通怪物/苔石守卫/BP_苔石守卫"));
    static ConstructorHelpers::FClassFinder<ARuinsPatrolGuard> M02(TEXT("/Game/怪物/普通怪物/幽蓝墓卫/BP_幽蓝墓卫"));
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
}

bool ARuinsMapGameMode::PlayerCanRestart_Implementation(APlayerController* Player)
{
    // A newly logged-in controller starts in Spectating before it has its first pawn.
    // Use the engine's readiness / spectator-only checks for this initial spawn;
    // the match-mode filter treats that temporary state as a post-death spectator.
    return Result == EExtractionResult::Waiting && AGameModeBase::PlayerCanRestart_Implementation(Player);
}

void ARuinsMapGameMode::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    PatrolLevelCheck -= DeltaSeconds;
    if (IsRunning() && PatrolLevelCheck <= 0.f)
    {
        PatrolLevelCheck = 1.f;
        if(!bRolledBosses)
        {
            bSpawnSentinel=FMath::FRand()<SentinelChance;
            bSpawnWarden=FMath::FRand()<WardenChance;
            bRolledBosses=true;
        }
        const auto& Streams = GetWorld()->GetStreamingLevels();
        int32 Budget = FMath::Clamp(SpawnBudgetPerSecond,1,8);
        for (int32 Offset = 0; Offset < Streams.Num(); ++Offset)
        {
            const ULevelStreaming* Stream = Streams[(NextPatrolLevel+Offset)%Streams.Num()];
            if (!Stream || !Stream->IsLevelVisible()) continue;
            ULevel* Level = Stream->GetLoadedLevel();
            if (!Level) continue;
            const FString Name = Stream->GetWorldAssetPackageName();
            const bool bDungeon = Name.EndsWith(TEXT("L_地下"));
            if (bDungeon || Name.EndsWith(TEXT("L_地表")))
            {
                UpdateBossRoom(Level,bDungeon);
                Budget -= ARuinsPatrolGuard::Populate(Level, bDungeon ? UndergroundGuard : SurfaceGuard,
                    this, Budget, MaxEnemiesPerLevel, AmbushRoutes);
            }
        }
        NextPatrolLevel = Streams.IsEmpty() ? 0 : (NextPatrolLevel+1)%Streams.Num();
    }
    if (Result == EExtractionResult::Waiting || IsRunning() || bReturningToCamp) return;
    if (Result == EExtractionResult::Extracted) ExtractionResultSeconds += DeltaSeconds;
    auto* PC = UGameplayStatics::GetPlayerController(this, 0);
    if (ExtractionResultSeconds >= 3.f || (PC && PC->WasInputKeyJustPressed(EKeys::R)))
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
