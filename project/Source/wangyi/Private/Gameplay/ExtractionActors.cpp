#include "Gameplay/ExtractionActors.h"
#include "Components/BoxComponent.h"
#include "Components/SceneComponent.h"
#include "Characters/CombatCharacter.h"
#include "Game/SurvivalGameMode.h"
#include "Inventory/InventoryComponent.h"
#include "Interaction/IInteractableInterface.h"
#include "Kismet/GameplayStatics.h"
#include "EngineUtils.h"
#include "Systems/MJGameConfigData.h"

AExtractionZone::AExtractionZone()
{
 Bounds=CreateDefaultSubobject<UBoxComponent>(TEXT("Bounds")); RootComponent=Bounds;
 Bounds->SetBoxExtent(FVector(200.f,200.f,150.f)); Bounds->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}
bool AExtractionZone::ContainsPlayer(const AActor* Player) const
{
 if (!IsValid(Player)) return false;
 const FVector Local=Bounds->GetComponentTransform().InverseTransformPosition(Player->GetActorLocation());
 return FBox(-Bounds->GetUnscaledBoxExtent(),Bounds->GetUnscaledBoxExtent()).IsInsideOrOn(Local);
}
AExtractionChest::AExtractionChest() { RootComponent=CreateDefaultSubobject<USceneComponent>(TEXT("Root")); }
bool AExtractionChest::CanInteract_Implementation(AActor* Interactor) const
{
 if (!Interactor) return false;
 if (bOpened || bLocked) return false;
 ACombatCharacter* Player=Cast<ACombatCharacter>(Interactor);
 if (!Player || Player->Health<=0.f) return false;
 return GetDistanceTo(Player) <= 200.f;
}

FText AExtractionChest::GetPrompt_Implementation() const
{
 if (bLocked) return FText::FromString(TEXT("箱子已锁定"));
 if (bOpened) return FText::FromString(TEXT("已开启"));
 return FText::FromString(TEXT("开启宝箱"));
}

void AExtractionChest::Interact_Implementation(AActor* Interactor)
{
 ACombatCharacter* Player=Cast<ACombatCharacter>(Interactor);
 if (!Player) return;
 Open(Player);
}

bool AExtractionChest::Open(ACombatCharacter* Player)
{
 ASurvivalGameMode* Mode=GetWorld()->GetAuthGameMode<ASurvivalGameMode>();
 if (!HasAuthority() || !Mode || !Mode->IsRunning() || !Player || Player!=Mode->GetRunPlayer() || Player->Health<=0.f || bOpened || bLocked || GetDistanceTo(Player)>200.f) return false;
 if (!RelicID.IsNone())
 {
  UInventoryComponent* Inventory=Player->FindComponentByClass<UInventoryComponent>();
  if (!Inventory || !Inventory->GetDefinition(RelicID) || Inventory->AddItemAuto(RelicID)==INDEX_NONE) return false;
 }
 bOpened=true; Mode->AddGold(GoldReward);
 if (bTriggersChain && !ChainGroup.IsNone())
 {
  for (TActorIterator<AExtractionChest> It(GetWorld()); It; ++It)
  {
   if (*It!=this && It->ChainGroup==ChainGroup && It->bLocked) { It->bLocked=false; It->OnUnlocked(); }
  }
 }
 OnOpened(); return true;
}
AExtractionGold::AExtractionGold() { RootComponent=CreateDefaultSubobject<USceneComponent>(TEXT("Root")); }
bool AExtractionGold::CanInteract_Implementation(AActor* Interactor) const
{
 if (!Interactor) return false;
 if (bCollected) return false;
 ACombatCharacter* Player=Cast<ACombatCharacter>(Interactor);
 if (!Player || Player->Health<=0.f) return false;
 return GetDistanceTo(Player) <= 200.f;
}
FText AExtractionGold::GetPrompt_Implementation() const
{
 if (bCollected) return FText::FromString(TEXT("已拾取"));
 return FText::FromString(TEXT("拾取金币"));
}
void AExtractionGold::Interact_Implementation(AActor* Interactor)
{
 ACombatCharacter* Player=Cast<ACombatCharacter>(Interactor);
 if (!Player) return;
 Collect(Player);
}
bool AExtractionGold::Collect(ACombatCharacter* Player)
{
 ASurvivalGameMode* Mode=GetWorld()->GetAuthGameMode<ASurvivalGameMode>();
 if (!HasAuthority() || bCollected || !Mode || Player!=Mode->GetRunPlayer() || !IsValid(Player) || GetDistanceTo(Player)>200.f || !Mode->AddGold(Amount)) return false;
 bCollected=true; Destroy(); return true;
}
AExtractionFogZone::AExtractionFogZone() { PrimaryActorTick.bCanEverTick=true; }
void AExtractionFogZone::Tick(float DeltaSeconds)
{
 Super::Tick(DeltaSeconds);
 ASurvivalGameMode* Mode=GetWorld()->GetAuthGameMode<ASurvivalGameMode>();
 if (!HasAuthority() || !Mode || !Mode->IsRunning()) return;
 const bool Active=Mode->Elapsed>=ActivateAt;
 const bool Warning=!Active && Mode->Elapsed>=ActivateAt-FMath::Max(0.f,WarningSeconds);
 if (Active!=bActive || Warning!=bWarning) { bActive=Active; bWarning=Warning; OnFogChanged(); }
 ACombatCharacter* Player=Mode->GetRunPlayer();
 // Keep extraction areas safe even if a fog volume overlaps them.
 bool bSafe=false;
 for (TActorIterator<AExtractionZone> It(GetWorld()); It; ++It)
  if (!It->IsA<AExtractionFogZone>() && It->ContainsPlayer(Player)) { bSafe=true; break; }
 if (bActive && !bSafe && ContainsPlayer(Player)) UGameplayStatics::ApplyDamage(Player,FMath::Max(0.f,DamagePerSecond)*DeltaSeconds,nullptr,this,nullptr);
 if (bActive && !bTreasureSpawned && TreasureClass && Mode->Elapsed>=TreasureAt)
 {
  if (GetWorld()->SpawnActor<AExtractionChest>(TreasureClass,GetActorTransform())) bTreasureSpawned=true;
 }
}
