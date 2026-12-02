#include "Gameplay/ExtractionActors.h"
#include "Gameplay/RaidLoot.h"
#include "Components/BoxComponent.h"
#include "Characters/RuinsMapCharacter.h"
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
AExtractionChest::AExtractionChest()
{
 RootComponent=CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
 Loot=CreateDefaultSubobject<UInventoryComponent>(TEXT("Loot"));Loot->Slots.Reset();
}
// 交互三件套保留 develop 这版：头文件里 IInteractableInterface 的三个 override 声明着，
// 没有定义会链接期炸；main 侧改成了 CanSearch + 储物面板，但那三个 override 仍然要有人实现。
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
void AExtractionChest::BeginPlay()
{
 Super::BeginPlay();
 if(PointID.IsEmpty())PointID=GetPathName();
 const bool Underground=GetLevel()->GetOutermost()->GetName().EndsWith(TEXT("L_地下")) || GetActorLocation().Z < -2500;
 if(LootPool.IsNone())LootPool=Underground?TEXT("Altar"):((FCrc::StrCrc32(*GetName())%3)==0?TEXT("Armory"):TEXT("Crate"));
 auto* State=GetWorld()->GetSubsystem<URaidLootState>();
 if(!ChainGroup.IsNone() && State->UnlockedChains.Contains(ChainGroup))bLocked=false;
 if(auto R=State->Records.Find(PointID)){
    bOpened=R->Searched;if(R->Unlocked)bLocked=false;
    if(auto Pool=GetDefault<URaidLootSettings>()->Find(LootPool)){
        Loot->GridWidth=FMath::Clamp(Pool->Width,1,8);Loot->GridHeight=FMath::Clamp(Pool->Height,1,9);
    }
    Loot->LoadContents(R->Items);
 }
 if(!HasAuthority() || !bPlaceGroundPoint)return;
 const FString GroundID=PointID+TEXT("/Ground");
 for(TActorIterator<ARaidGroundLoot> It(GetWorld());It;++It)if(It->PointID==GroundID)return;
 const FVector Start=GetActorTransform().TransformPositionNoScale(GroundOffset)+FVector(0,0,50);
 FHitResult Floor;
 if(!GetWorld()->LineTraceSingleByChannel(Floor,Start,Start-FVector(0,0,360),ECC_Visibility,FCollisionQueryParams(SCENE_QUERY_STAT(LootFloor),false,this)) || Floor.ImpactNormal.Z<.6f)return;
 FActorSpawnParameters Params;Params.OverrideLevel=GetLevel();Params.bDeferConstruction=true;
 FTransform T(Floor.ImpactPoint+FVector(0,0,14));
 auto* Ground=GetWorld()->SpawnActor<ARaidGroundLoot>(ARaidGroundLoot::StaticClass(),T,Params);
 if(Ground){Ground->PointID=GroundID;Ground->Pool=Underground?TEXT("DungeonGround"):TEXT("SurfaceGround");
 Ground->AppearanceChance=GetDefault<URaidLootSettings>()->GroundChance;Ground->FinishSpawning(T);}
}
FString AExtractionChest::LootLabel()const
{
 auto P=GetDefault<URaidLootSettings>()->Find(LootPool);return P?P->Label:TEXT("容器");
}
void AExtractionChest::SyncLoot()
{
 auto& Record=GetWorld()->GetSubsystem<URaidLootState>()->Records.FindOrAdd(PointID);
 Record.Items=Loot->GetGridItems();Record.Searched=bOpened;
}
bool AExtractionChest::CanSearch(const AActor* Player)const
{
 if(!IsValid(Player)||bLocked||GetDistanceTo(Player)>200.f)return false;
 FHitResult Hit;FVector End=GetActorLocation()+FVector(0,0,35);
 return !GetWorld()->LineTraceSingleByChannel(Hit,Player->GetActorLocation()+FVector(0,0,35),End,ECC_Visibility,FCollisionQueryParams(SCENE_QUERY_STAT(SearchChest),false,Player))
 || Hit.GetActor()==this || (Hit.GetActor() && Hit.GetActor()->ActorHasTag(TEXT("RuinsLootVisual")) && FVector::Dist(Hit.ImpactPoint,End)<=100);
}
bool AExtractionChest::Open(ACombatCharacter* Player)
{
 auto* Mode=GetWorld()->GetAuthGameMode<ASurvivalGameMode>();
 if(!HasAuthority() || !Mode || !Mode->IsRunning() || !Player || Player!=Mode->GetRunPlayer() || Player->Health<=0 || !CanSearch(Player))return false;
 auto Show=[&](){if(auto* Explorer=Cast<ARuinsMapCharacter>(Player)){Explorer->CloseStorage();Explorer->SearchedChest=this;Explorer->ToggleStorage();}};
 if(bOpened){Show();return true;}
 auto P=GetDefault<URaidLootSettings>()->Find(LootPool);
 if(!P)return false;
 if(auto* Bag=Player->FindComponentByClass<UInventoryComponent>())Loot->ItemTable=Bag->ItemTable;
 auto Random=GetWorld()->GetSubsystem<URaidLootState>()->Stream(PointID);
 Loot->GridWidth=FMath::Clamp(P->Width,1,8);Loot->GridHeight=FMath::Clamp(P->Height,1,9);
 if(ChainGroup=="Market_Key")Loot->ReceiveLoot("TaxSilver",1);
 if(ChainGroup=="Astral_Key")Loot->ReceiveLoot("StarRubbing",1);
 if(!RelicID.IsNone())Loot->ReceiveLoot(RelicID,1);
 P->Roll(Loot,Random);
 bOpened=true;SyncLoot();Mode->AddGold(GoldReward);
 UnlockLinkedChests();
 OnOpened();Show();return true;
}
bool AExtractionChest::UnlockLinkedChests()
{
 auto* State=GetWorld()->GetSubsystem<URaidLootState>();
 if (HasAuthority() && bOpened && bTriggersChain && !ChainGroup.IsNone() && !State->UnlockedChains.Contains(ChainGroup))
 {
  State->UnlockedChains.Add(ChainGroup);
  for (TActorIterator<AExtractionChest> It(GetWorld()); It; ++It)
  {
   if (*It!=this && It->ChainGroup==ChainGroup && It->bLocked) { It->bLocked=false; GetWorld()->GetSubsystem<URaidLootState>()->Records.FindOrAdd(It->PointID).Unlocked=true; It->OnUnlocked(); }
  }
  return true;
 }
 return false;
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
  if(auto* Treasure=GetWorld()->SpawnActor<AExtractionChest>(TreasureClass,GetActorTransform())){
      Treasure->RelicID="MistPearl";bTreasureSpawned=true;
  }
 }
}

