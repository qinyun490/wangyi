#include "Game/SurvivalGameMode.h"
#include "Quests/RuinsQuests.h"
#include "Characters/RuinsMapCharacter.h"
#include "Engine/GameInstance.h"
#include "MyCharacter.h"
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
 else { bHealthPurchased=true; Player->MaxHealth+=25.f; Player->Health=FMath::Min(Player->Health+25.f,Player->MaxHealth); Player->RefreshHUD(); }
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
