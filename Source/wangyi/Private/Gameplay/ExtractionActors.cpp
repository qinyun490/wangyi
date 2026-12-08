#include "Gameplay/ExtractionActors.h"
#include "Gameplay/RaidLoot.h"
#include "Gameplay/RuinsMapDoor.h"
#include "Components/BoxComponent.h"
#include "Components/SphereComponent.h"
#include "Characters/RuinsMapCharacter.h"
#include "Components/SceneComponent.h"
#include "Game/RuinsMapGameMode.h"
#include "Inventory/InventoryComponent.h"
#include "Kismet/GameplayStatics.h"
#include "EngineUtils.h"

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
 // 容器本身没有模型，视线交互需要一个可见性查询体；只做查询，不阻挡角色移动。
 InteractBounds=CreateDefaultSubobject<UBoxComponent>(TEXT("InteractBounds"));
 InteractBounds->SetupAttachment(RootComponent);
 InteractBounds->SetBoxExtent(FVector(80,80,60));
 InteractBounds->SetRelativeLocation(FVector(0,0,50));
 InteractBounds->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
 InteractBounds->SetCollisionObjectType(ECC_WorldDynamic);
 InteractBounds->SetCollisionResponseToAllChannels(ECR_Ignore);
 InteractBounds->SetCollisionResponseToChannel(ECC_Visibility,ECR_Block);
 InteractBounds->SetGenerateOverlapEvents(false);
}
void AExtractionChest::BeginPlay()
{
 Super::BeginPlay();
 if(PointID.IsEmpty())PointID=GetPathName();
 const bool Underground=GetLevel()->GetOutermost()->GetName().EndsWith(TEXT("L_地下")) || GetActorLocation().Z < -500;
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
 if(!HasAuthority() || !Mode || !Mode->IsRunning() || !Mode->IsActiveRaidPlayer(Player) || Player->Health<=0 || !CanSearch(Player))return false;
 // 权限校验在服务器完成后，把“打开搜刮界面”这件事定向发给所属客户端；
 // 服务器不直接操作远程客户端的界面。
 auto Show=[&]()
 {
  if(auto* Explorer=Cast<ARuinsMapCharacter>(Player))
  {
   if(Explorer->IsLocallyControlled()){Explorer->CloseStorage();Explorer->SearchedChest=this;Explorer->ToggleStorage();}
   else Explorer->ClientOpenRaidContainer(this,Loot->GetGridItems(),Loot->GridWidth,Loot->GridHeight);
  }
 };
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
AExtractionGold::AExtractionGold()
{
 RootComponent=CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
 // 金币没有模型碰撞，补一个只阻挡 Visibility 的查询球。
 InteractBounds=CreateDefaultSubobject<USphereComponent>(TEXT("InteractBounds"));
 InteractBounds->SetupAttachment(RootComponent);
 InteractBounds->InitSphereRadius(45.f);
 InteractBounds->SetRelativeLocation(FVector(0,0,30));
 InteractBounds->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
 InteractBounds->SetCollisionObjectType(ECC_WorldDynamic);
 InteractBounds->SetCollisionResponseToAllChannels(ECR_Ignore);
 InteractBounds->SetCollisionResponseToChannel(ECC_Visibility,ECR_Block);
 InteractBounds->SetGenerateOverlapEvents(false);
}
bool AExtractionGold::Collect(ACombatCharacter* Player)
{
 ASurvivalGameMode* Mode=GetWorld()->GetAuthGameMode<ASurvivalGameMode>();
 if (!HasAuthority() || bCollected || !Mode || Player!=Mode->GetRunPlayer() || !IsValid(Player) || GetDistanceTo(Player)>200.f || !Mode->AddGold(Amount)) return false;
 bCollected=true; Destroy(); return true;
}
bool AExtractionChest::CanInteract_Implementation(AActor* Interactor)
{
    const auto* Player = Cast<ACombatCharacter>(Interactor);
    const auto* Mode = GetWorld() ? GetWorld()->GetAuthGameMode<ASurvivalGameMode>() : nullptr;
    // 上锁的容器仍然显示提示，按 E 时由 Open 给出具体失败原因，保持原有交互手感。
    return Player && Player->Health > 0.f && GetDistanceTo(Player) <= 200.f && (!Mode || Mode->IsRunning());
}

FString AExtractionChest::GetInteractionText_Implementation(AActor* Interactor)
{
    return bLocked ? FString(TEXT("已上锁 · 先搜索关联宝箱")) : (TEXT("E  搜索") + LootLabel());
}

void AExtractionChest::Interact_Implementation(AActor* Interactor)
{
    auto* Player = Cast<ARuinsMapCharacter>(Interactor);
    if (!HasAuthority() || !Player) return;

    // 原 ServerRaidInteract 的容器分支：首次交互搜索，之后每次交互尝试拿取一摞。
    const bool bAlreadySearched = Player->SearchedChest.Get() == this;
    if (!Open(Player))
    {
        Player->NotifyRaidInteraction(TEXT("当前无法搜索容器"));
        return;
    }
    Player->SearchedChest = this;
    const auto Contents = Loot->GetGridItems();
    if (Contents.IsEmpty())
    {
        Player->NotifyRaidInteraction(TEXT("容器已空"));
        return;
    }
    if (!bAlreadySearched)
    {
        // 首次搜索联动宝箱时授予对应钥匙，与单机流程保持一致。
        if (!ChainGroup.IsNone())
            for (TActorIterator<ARuinsMapDoor> It(GetWorld()); It; ++It)
                if (It->KeyId == ChainGroup) { Player->GrantKey(ChainGroup); break; }
        Player->NotifyRaidInteraction(FString::Printf(TEXT("已搜索 · +%d 金币"), GoldReward));
        return;
    }
    const bool bMoved = Player->InventoryComponent->AutoTransfer(Loot, Contents[0].UID);
    if (bMoved)
    {
        SyncLoot();
        // 拾取后把最新箱内内容再同步给远程客户端，避免已打开的界面停留在旧数量。
        if (!Player->IsLocallyControlled())
            Player->ClientOpenRaidContainer(this, Loot->GetGridItems(), Loot->GridWidth, Loot->GridHeight);
    }
    Player->NotifyRaidInteraction(bMoved ? FString(TEXT("已从容器拾取")) : FString(TEXT("背包空间不足")));
}

float AExtractionChest::GetInteractionRadius_Implementation()
{
    // 与 CanSearch/Open 的 200 cm 搜索距离保持一致，避免提示出现后服务器拒绝。
    return 200.f;
}

FVector AExtractionChest::GetInteractionLocation_Implementation()
{
    return GetActorLocation() + FVector(0.f, 0.f, 35.f);
}

bool AExtractionGold::CanInteract_Implementation(AActor* Interactor)
{
    const auto* Player = Cast<ACombatCharacter>(Interactor);
    return Player && !bCollected && Player->Health > 0.f && GetDistanceTo(Player) <= 200.f;
}

FString AExtractionGold::GetInteractionText_Implementation(AActor* Interactor)
{
    return TEXT("E  拾取金币");
}

void AExtractionGold::Interact_Implementation(AActor* Interactor)
{
    auto* Player = Cast<ACombatCharacter>(Interactor);
    if (!HasAuthority() || !Player) return;
    const int32 Collected = Amount;
    if (!Collect(Player)) return;
    if (auto* Explorer = Cast<ARuinsMapCharacter>(Player))
        Explorer->NotifyRaidInteraction(FString::Printf(TEXT("+%d 金币"), Collected));
}

float AExtractionGold::GetInteractionRadius_Implementation()
{
    return 200.f;
}

FVector AExtractionGold::GetInteractionLocation_Implementation()
{
    return GetActorLocation() + FVector(0.f, 0.f, 35.f);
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




