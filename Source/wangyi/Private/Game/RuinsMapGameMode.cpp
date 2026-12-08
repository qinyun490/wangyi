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
#include "Engine/LevelStreaming.h"
#include "AI/RuinsPatrolPoint.h"
#include "Gameplay/RuinsRitual.h"

AMatchGameMode::AMatchGameMode()
{
    PlayerControllerClass = AMatchPlayerController::StaticClass();
}

void AMatchGameMode::HandleDeath(AController* DeadController, AController* AttackController)
{
    if (APlayerController* PC = Cast<APlayerController>(DeadController))
    {
        PC->ChangeState(NAME_Spectating);
        PC->ClientGotoState(NAME_Spectating);
    }
}
bool AMatchGameMode::PlayerCanRestart_Implementation(APlayerController* Player)
{
    // Respawn is scheduled by the mode, never by spectator input.
    return Player && !Player->IsInState(NAME_Spectating) && Super::PlayerCanRestart_Implementation(Player);
}

ASurvivalGameMode::ASurvivalGameMode()
{
 PrimaryActorTick.bCanEverTick=true;
 DefaultPawnClass=AMyCharacter::StaticClass();
}
bool ASurvivalGameMode::StartRun(ACombatCharacter* Player)
{
 if (!HasAuthority() || Result!=EExtractionResult::Waiting || !IsValid(Player) || Player->Health<=0.f) return false;
 if (auto* GI=GetGameInstance()) if (!GI->GetSubsystem<URuinsQuests>()->BeginRun(Player->FindComponentByClass<UInventoryComponent>())) return false;
 RunPlayer=Player; Result=EExtractionResult::Playing;
 Remaining=FMath::Max(1.f,RoundDuration); Elapsed=0.f; Gold=Kills=ExtractedValue=Score=0;
 ExitProgress=0.f; bExitOpen=false; TideStage=0; SpawnCountdown=0.f;
 OnUpdated.Broadcast(); return true;
}
void ASurvivalGameMode::Tick(float DeltaSeconds)
{
 Super::Tick(DeltaSeconds);
 if (!HasAuthority()) return;
 if (Result==EExtractionResult::Waiting)
 {
  if (ACombatCharacter* Player=Cast<ACombatCharacter>(UGameplayStatics::GetPlayerPawn(this,0))) StartRun(Player);
 }
 AdvanceRun(DeltaSeconds);
}
void ASurvivalGameMode::AdvanceRun(float DeltaSeconds)
{
 if (!IsRunning() || DeltaSeconds<=0.f) return;
 ACombatCharacter* Player=RunPlayer.Get();
 if (!Player || Player->Health<=0.f) { FinishRun(EExtractionResult::Dead); return; }
 Elapsed=FMath::Min(Elapsed+DeltaSeconds,FMath::Max(1.f,RoundDuration));
 Remaining=FMath::Max(0.f,RoundDuration-Elapsed);
 // Timeout always wins over extraction on the deadline.
 if (Remaining<=0.f) { FinishRun(EExtractionResult::TimedOut); return; }
 bExitOpen=Elapsed>=FMath::Max(0.f,ExitOpenTime);
 TideStage=Elapsed>=240.f ? 2 : (Elapsed>=120.f ? 1 : 0);
 bool bInsideExit=false;
 if (bExitOpen)
 {
  for (TActorIterator<AExtractionZone> It(GetWorld()); It; ++It)
   if (!It->IsA<AExtractionFogZone>() && It->ContainsPlayer(Player)) { bInsideExit=true; break; }
 }
 // Only the portion of this frame after opening counts.
 const float OpenDelta=FMath::Min(DeltaSeconds,FMath::Max(0.f,Elapsed-ExitOpenTime));
 ExitProgress=bInsideExit ? ExitProgress+OpenDelta : 0.f;
 if (bInsideExit && ExitProgress>=FMath::Max(0.1f,ExtractionDuration)) { FinishRun(EExtractionResult::Extracted); return; }
 SpawnCountdown-=DeltaSeconds;
 if (SpawnCountdown<=0.f) { SpawnWave(); SpawnCountdown=FMath::Max(1.f,SpawnInterval)/(TideStage+1); }
 OnUpdated.Broadcast();
}
bool ASurvivalGameMode::AddGold(int32 Amount)
{
 if (!HasAuthority() || !IsRunning() || Amount<=0 || Gold>=FMath::Max(0,GoldLimit)) return false;
 Gold+=FMath::Min(Amount,FMath::Max(0,GoldLimit)-Gold); OnUpdated.Broadcast(); return true;
}
bool ASurvivalGameMode::BuyUpgrade(bool bSpeedUpgrade)
{
 ACombatCharacter* Player=RunPlayer.Get();
 if (!HasAuthority() || !IsRunning() || !Player || Gold<50 || (bSpeedUpgrade ? bSpeedPurchased : bHealthPurchased)) return false;
 // Purchases are only available beside an open extraction point.
 bool bAtShop=false;
 for (TActorIterator<AExtractionZone> It(GetWorld()); It; ++It) if (!It->IsA<AExtractionFogZone>() && bExitOpen && It->ContainsPlayer(Player)) { bAtShop=true; break; }
 if (!bAtShop) return false;
 Gold-=50;
 if (bSpeedUpgrade)
 {
  bSpeedPurchased=true;
  if (AMyCharacter* ThirdPerson=Cast<AMyCharacter>(Player)) { ThirdPerson->WalkSpeed*=1.2f; ThirdPerson->SprintSpeed*=1.2f; }
  Player->GetCharacterMovement()->MaxWalkSpeed*=1.2f;
 }
 else { bHealthPurchased=true; Player->ChangeHealthCapacity(25.f,25.f); }
 OnUpdated.Broadcast(); return true;
}
void ASurvivalGameMode::HandleDeath(AController* DeadController,AController* AttackController)
{
 if (!IsRunning() || !DeadController) return;
 ACombatCharacter* Player=RunPlayer.Get();
 if (Player && DeadController==Player->GetController()) { FinishRun(EExtractionResult::Dead); return; }
 if (AEnemyCharacter* Enemy=Cast<AEnemyCharacter>(DeadController->GetPawn()))
 {
  if (Player && AttackController && AttackController==Player->GetController()) { if (auto* GI=GetGameInstance()) GI->GetSubsystem<URuinsQuests>()->Kill(Enemy); ++Kills; AddGold(Enemy->GoldReward); OnUpdated.Broadcast(); }
 }
}
void ASurvivalGameMode::FinishRun(EExtractionResult Outcome)
{
 if (!IsRunning() || (Outcome!=EExtractionResult::Extracted && Outcome!=EExtractionResult::Dead && Outcome!=EExtractionResult::TimedOut)) return;
 if (auto* GI=GetGameInstance())
 {
  auto* Quest=GI->GetSubsystem<URuinsQuests>();
  auto* Inventory=RunPlayer.IsValid()?RunPlayer->FindComponentByClass<UInventoryComponent>():nullptr;
  if (!Quest->Finish(Outcome==EExtractionResult::Extracted,Inventory)) return;
 }
 Result=Outcome; CarriedValue=0;
 if (ACombatCharacter* Player=RunPlayer.Get())
 {
  if (UInventoryComponent* Inventory=Player->FindComponentByClass<UInventoryComponent>())
  {
   CarriedValue=Inventory->GetRelicValue();
   if (Outcome!=EExtractionResult::Extracted) Inventory->ClearInventory();
  }
  if(auto* Explorer=Cast<ARuinsMapCharacter>(Player)) Explorer->CloseStorage();
  Player->GetCharacterMovement()->StopMovementImmediately();
  if (IsValid(Player->CurrentWeapon)) Player->CurrentWeapon->StopFire();
  Player->GetCharacterMovement()->DisableMovement();
  if (APlayerController* PC=Cast<APlayerController>(Player->GetController())) Player->DisableInput(PC);
 }
 const bool bSuccess=Outcome==EExtractionResult::Extracted;
 ExtractedValue=bSuccess ? CarriedValue : 0;
 Score=bSuccess ? FMath::RoundToInt(Elapsed)+Gold+Kills*10+ExtractedValue : 0;
 if (!bSuccess) Gold=0;
 for (TActorIterator<AAIController> It(GetWorld()); It; ++It)
 {
  It->StopMovement();
  if (auto* Brain = It->GetBrainComponent()) Brain->StopLogic(TEXT("Run ended"));
  if (auto* Guard = Cast<ARuinsPatrolGuard>(It->GetPawn())) Guard->StopEncounter();
 }
 OnUpdated.Broadcast();
}
bool ASurvivalGameMode::PlayerCanRestart_Implementation(APlayerController* Player) { return Result==EExtractionResult::Waiting && Super::PlayerCanRestart_Implementation(Player); }
void ASurvivalGameMode::RestartRun()
{
 if (HasAuthority() && Result!=EExtractionResult::Waiting && !IsRunning()) UGameplayStatics::OpenLevel(this,FName(*UGameplayStatics::GetCurrentLevelName(this,true)));
}
void ASurvivalGameMode::SpawnWave()
{
 if (!AIPawnClass || !IsRunning()) return;
 int32 Alive=0;
 for (TActorIterator<AEnemyCharacter> It(GetWorld()); It; ++It) if (It->Health>0.f) ++Alive;
 if (Alive>=FMath::Max(0,MaxAliveEnemies)) return;
 TArray<ATargetPoint*> Points;
 for (TActorIterator<ATargetPoint> It(GetWorld()); It; ++It) if (It->ActorHasTag(TEXT("AIPoint"))) Points.Add(*It);
 if (Points.IsEmpty()) return;
 ATargetPoint* Point=Points[FMath::RandHelper(Points.Num())];
 FActorSpawnParameters Params; Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButDontSpawnIfColliding;
 if (AEnemyCharacter* Enemy=GetWorld()->SpawnActor<AEnemyCharacter>(AIPawnClass,Point->GetActorTransform(),Params))
 {
  if (!Enemy->GetController()) Enemy->SpawnDefaultController();
  Enemy->GetCharacterMovement()->MaxWalkSpeed*=1.f+0.15f*TideStage;
 }
}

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
    if (ULevelStreaming* Surface = UGameplayStatics::GetStreamingLevel(this, FName(TEXT("L_地表"))))
        Required.Add(Surface);
    else
        UE_LOG(LogTemp, Error, TEXT("单机出生缺少 L_地表 玩法子关卡"));
    for (const FName& Cell : RuinsGridMap::AreaCells(FName(TEXT("L_地表_A01")), SpawnPreloadRadius))
    {
        if (ULevelStreaming* Stream = UGameplayStatics::GetStreamingLevel(this, Cell))
            Required.Add(Stream);
        else
            UE_LOG(LogTemp, Error, TEXT("单机出生缺少网格 %s"), *Cell.ToString());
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
        if (!GetWorld()->LineTraceSingleByChannel(Floor, Position,
            Position - FVector(0, 0, 175.f), ECC_Pawn,
            FCollisionQueryParams(SCENE_QUERY_STAT(LocalRaidSpawnFloor), true)) ||
            Floor.ImpactNormal.Z < .7f) return;
        RestartPlayerAtPlayerStart(Controller, *Start);
        if (Controller->GetPawn()) PendingLocalSpawn.Reset();
        return;
    }
}

void ARuinsMapGameMode::Tick(float DeltaSeconds)
{
    SpawnLocalPlayerWhenReady();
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

