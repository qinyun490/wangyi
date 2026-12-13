#include "Gameplay/ExtractionActors.h"
#include "Gameplay/RaidDesign.h"
#include "Gameplay/RaidLoot.h"
#include "Gameplay/RuinsMapDoor.h"
#include "Components/BoxComponent.h"
#include "Characters/RuinsMapCharacter.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Engine/StaticMesh.h"
#include "UObject/ConstructorHelpers.h"
#include "CollisionQueryParams.h"
#include "Engine/OverlapResult.h"
#include "Engine/StaticMeshActor.h"
#include "Game/RuinsMapGameMode.h"
#include "Inventory/InventoryComponent.h"
#include "Kismet/GameplayStatics.h"
#include "EngineUtils.h"
#include "Net/UnrealNetwork.h"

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
 bReplicates=true;
 BodyMesh=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ContainerBody"));
 BodyMesh->SetupAttachment(RootComponent);
 BodyMesh->SetCollisionProfileName(TEXT("BlockAllDynamic"));
 LidMesh=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ContainerLid"));
 LidMesh->SetupAttachment(RootComponent);
 LidMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
 LidMesh->SetCanEverAffectNavigation(false);
 Loot=CreateDefaultSubobject<UInventoryComponent>(TEXT("Loot"));Loot->Slots.Reset();
 PrimaryActorTick.bCanEverTick=true;
}
void AExtractionChest::BeginPlay()
{
 Super::BeginPlay();
 // 仅为旧式合并家具绑定搜索点，射线命中模型时通过 Owner
 // 解析到真正的容器，沿用的是美术模型原本的大小和位置，不额外加碰撞盒。
 if (UWorld* World = GetWorld(); World && !BodyMesh->GetStaticMesh())
 {
  TArray<FOverlapResult> Overlaps;
  FCollisionObjectQueryParams Objects;
  Objects.AddObjectTypesToQuery(ECC_WorldStatic);
  Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
  FCollisionQueryParams Params(SCENE_QUERY_STAT(ChestVisualMap), false, this);
  if (World->OverlapMultiByObjectType(Overlaps, GetActorLocation(), FQuat::Identity, Objects,
      FCollisionShape::MakeSphere(160.f), Params))
  {
   for (const FOverlapResult& Overlap : Overlaps)
   {
    AActor* Visual = Overlap.GetActor();
    if (!Visual || Visual == this || !Visual->ActorHasTag(TEXT("RuinsLootVisual")) ||
        Visual->GetOwner()) continue;
    Visual->SetOwner(this);
    // 若外观模型本身没有可见性碰撞，就在原模型上启用查询碰撞，尺寸和位置保持不变。
    if (auto* MeshActor = Cast<AStaticMeshActor>(Visual))
    {
     if (auto* Mesh = MeshActor->GetStaticMeshComponent();
         Mesh && Mesh->GetCollisionEnabled() == ECollisionEnabled::NoCollision)
     {
      Mesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
      Mesh->SetCollisionObjectType(ECC_WorldDynamic);
      Mesh->SetCollisionResponseToAllChannels(ECR_Ignore);
      Mesh->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
     }
    }
    break;
   }
  }
 }
 if(PointID.IsEmpty())PointID=GetPathName();
 const bool Underground=GetLevel()->GetOutermost()->GetName().EndsWith(TEXT("L_地下")) || GetActorLocation().Z < -500;
 if(LootPool.IsNone())LootPool=Underground?TEXT("Altar"):((FCrc::StrCrc32(*GetName())%3)==0?TEXT("Armory"):TEXT("Crate"));
 if(auto* D=URaidDesign::Get())if(auto* A=D->Caches.FindRef(LootPool).Get()){
  OpeningDuration=FMath::Max(.1f,A->OpenTime);
  if(!A->Body.IsNull())BodyMesh->SetStaticMesh(A->Body.LoadSynchronous());
 }
 auto* State=GetWorld()->GetSubsystem<URaidLootState>();
 if(!ChainGroup.IsNone() && State->UnlockedChains.Contains(ChainGroup))bLocked=false;
 if(auto R=State->Records.Find(PointID)){
    bOpened=R->Searched;if(R->Unlocked)bLocked=false;
    if(auto Pool=GetDefault<URaidLootSettings>()->Find(LootPool)){
        Loot->GridWidth=FMath::Clamp(Pool->Width,1,8);Loot->GridHeight=FMath::Clamp(Pool->Height,1,9);
    }
    Loot->LoadContents(R->Items);
 }
 if(bOpened) ApplyOpening(1.f);
 SetActorTickEnabled(false);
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
 ++LootVersion;
 ForceNetUpdate();
}
void AExtractionChest::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
 Super::GetLifetimeReplicatedProps(OutLifetimeProps);
 DOREPLIFETIME(AExtractionChest, LootVersion);
 DOREPLIFETIME(AExtractionChest, bOpened);
 DOREPLIFETIME(AExtractionChest, bLocked);
}
bool AExtractionChest::AddObserver(ARuinsMapCharacter* Player)
{
 if(!HasAuthority()||!IsValid(Player)||!Player->CanPerformAuthorityAction()||!CanSearch(Player))return false;
 if(!Observers.Contains(Player)) ++AccessGeneration;
 Observers.Add(Player);
 SetActorTickEnabled(true);
 return true;
}
void AExtractionChest::RemoveObserver(ARuinsMapCharacter* Player)
{
 if(Player && Observers.Remove(Player) > 0) ++AccessGeneration;
}
bool AExtractionChest::IsObserver(const ARuinsMapCharacter* Player) const
{
 return Player && Observers.Contains(const_cast<ARuinsMapCharacter*>(Player));
}
void AExtractionChest::NotifyObservers()
{
 if(!HasAuthority())return;
 TArray<TWeakObjectPtr<ARuinsMapCharacter>> Snapshot=Observers.Array();
 for(const auto& Weak:Snapshot)
 {
  auto* Player=Weak.Get();
  if(!Player)continue;
  if(Player->IsLocallyControlled())
   Player->ApplyRaidContainerSnapshot(this,Loot->GetGridItems(),Loot->GridWidth,Loot->GridHeight,LootVersion,AccessGeneration);
  else
   Player->ClientOpenRaidContainer(this,Loot->GetGridItems(),Loot->GridWidth,Loot->GridHeight,LootVersion,AccessGeneration);
 }
}
void AExtractionChest::ApplyOpening(float Alpha)
{
 if(!LidMesh->GetStaticMesh())return;
 // 两件网格共用底部原点，围绕铰链转动时补偿原点偏移。
 const float T=Alpha*Alpha*(3.f-2.f*Alpha);
 const FQuat Rotation=FQuat::Slerp(FQuat::Identity,OpenRotation.Quaternion(),T);
 const FVector Shift=OpenPivot-Rotation.RotateVector(OpenPivot)+OpenOffset*T;
 LidMesh->SetRelativeLocationAndRotation(Shift,Rotation);
}
void AExtractionChest::OnRep_Opened()
{
 if(!bOpened || !HasActorBegunPlay() || GetNetMode()==NM_DedicatedServer || !LidMesh->GetStaticMesh())return;
 OpeningTime=OpeningDuration;
 SetActorTickEnabled(true);
}
void AExtractionChest::Tick(float DeltaSeconds)
{
 Super::Tick(DeltaSeconds);
 if(OpeningTime>0.f)
 {
  OpeningTime=FMath::Max(0.f,OpeningTime-DeltaSeconds);
  ApplyOpening(1.f-OpeningTime/OpeningDuration);
 }
 if(!HasAuthority()||Observers.IsEmpty())
 {
  if(OpeningTime<=0.f)SetActorTickEnabled(false);
  return;
 }
 TArray<TWeakObjectPtr<ARuinsMapCharacter>> Snapshot=Observers.Array();
 for(const auto& Weak:Snapshot)
 {
  auto* Player=Weak.Get();
  if(!Player){Observers.Remove(Weak);continue;}
  if(!Player->CanPerformAuthorityAction()||!CanSearch(Player)||Player->SearchedChest.Get()!=this)
  {
   Player->CloseRaidContainerAuthority(this);
  }
 }
}
void AExtractionChest::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
 if(HasAuthority())
 {
  TArray<TWeakObjectPtr<ARuinsMapCharacter>> Snapshot=Observers.Array();
  for(const auto& Weak:Snapshot)
   if(auto* Player=Weak.Get())Player->CloseRaidContainerAuthority(this);
  Observers.Reset();
 }
 Super::EndPlay(EndPlayReason);
}
bool AExtractionChest::CanSearch(const AActor* Player)const
{
 if(!IsValid(Player)||bLocked||GetDistanceTo(Player)>220.f)return false;
 FHitResult Hit;FVector End=GetActorLocation()+FVector(0,0,35);
 return !GetWorld()->LineTraceSingleByChannel(Hit,Player->GetActorLocation()+FVector(0,0,35),End,ECC_Visibility,FCollisionQueryParams(SCENE_QUERY_STAT(SearchChest),false,Player))
 || Hit.GetActor()==this || (Hit.GetActor() && Hit.GetActor()->ActorHasTag(TEXT("RuinsLootVisual")) && FVector::Dist(Hit.ImpactPoint,End)<=100);
}
bool AExtractionChest::Open(ACombatCharacter* Player)
{
 auto* Mode=GetWorld()->GetAuthGameMode<ASurvivalGameMode>();
 auto* Explorer=Cast<ARuinsMapCharacter>(Player);
 if(!HasAuthority() || !Mode || !Mode->IsRunning() || !Mode->IsActiveRaidPlayer(Player)
  || !Explorer || Player->Health<=0 || !CanSearch(Player))return false;

 // 打开新容器前先撤销旧容器的观察资格，服务器只保留一个授权容器。
 if(auto* Old=Explorer->SearchedChest.Get(); Old && Old!=this) Explorer->CloseRaidContainerAuthority(Old);

 if(!bOpened)
 {
  auto P=GetDefault<URaidLootSettings>()->Find(LootPool);
  if(!P)return false;
  if(!P->KeyItem.IsNone() && !Explorer->InventoryComponent->ConsumeOne(P->KeyItem))return false;
  if(auto* Bag=Player->FindComponentByClass<UInventoryComponent>())Loot->ItemTable=Bag->ItemTable;
  auto Random=GetWorld()->GetSubsystem<URaidLootState>()->Stream(PointID);
  Loot->GridWidth=FMath::Clamp(P->Width,1,8);Loot->GridHeight=FMath::Clamp(P->Height,1,9);
  if(ChainGroup=="Market_Key")Loot->ReceiveLoot("TaxSilver",1);
  if(ChainGroup=="Astral_Key")Loot->ReceiveLoot("StarRubbing",1);
  if(!RelicID.IsNone())Loot->ReceiveLoot(RelicID,1);
  P->Roll(Loot,Random);
  bOpened=true;OnRep_Opened();SyncLoot();Mode->AddGold(GoldReward);
  UnlockLinkedChests();
  OnOpened();
 }
 if(!AddObserver(Explorer))return false;
 Explorer->SearchedChest=this;
 Explorer->SetRaidInventoryOpenAuthority(true);
 NotifyObservers();
 return true;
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
bool AExtractionGold::Collect(ACombatCharacter* Player)
{
 ASurvivalGameMode* Mode=GetWorld()->GetAuthGameMode<ASurvivalGameMode>();
 if (!HasAuthority() || bCollected || !Mode || Player!=Mode->GetRunPlayer() || !IsValid(Player) || GetDistanceTo(Player)>220.f || !Mode->AddGold(Amount)) return false;
 bCollected=true; Destroy(); return true;
}
bool AExtractionChest::CanInteract_Implementation(AActor* Interactor)
{
    const auto* Player = Cast<ACombatCharacter>(Interactor);
    const auto* Mode = GetWorld() ? GetWorld()->GetAuthGameMode<ASurvivalGameMode>() : nullptr;
    // 上锁的容器仍然显示提示，按 E 时由 Open 给出具体失败原因，保持原有交互手感。
    return Player && Player->Health > 0.f && GetDistanceTo(Player) <= 220.f && (!Mode || Mode->IsRunning());
}

FString AExtractionChest::GetInteractionText_Implementation(AActor* Interactor)
{
    return bLocked ? FString(TEXT("已上锁 · 先搜索关联宝箱")) : (TEXT("E  搜索") + LootLabel());
}

void AExtractionChest::Interact_Implementation(AActor* Interactor)
{
    auto* Player = Cast<ARuinsMapCharacter>(Interactor);
    if (!HasAuthority() || !Player) return;

    if(Searching.Contains(Player))return;
    auto* Pool=GetDefault<URaidLootSettings>()->Find(LootPool);
    if(!bOpened && Pool && Pool->SearchSeconds>0 && CanSearch(Player)){
        const float Time=Pool->SearchSeconds/(1.f+Player->SearchBonus*.01f);
        Searching.Add(Player);
        Player->NotifyRaidInteraction(FString::Printf(TEXT("搜索中 · %.1f 秒，离开会中断"),Time));
        FTimerHandle Timer;
        TWeakObjectPtr<ARuinsMapCharacter> Weak(Player);
        const FVector At=Player->GetActorLocation();
        GetWorldTimerManager().SetTimer(Timer,FTimerDelegate::CreateWeakLambda(this,[this,Weak,At]{
            Searching.Remove(Weak);
            if(Weak.IsValid() && FVector::DistSquared(At,Weak->GetActorLocation())<6400)FinishSearch(Weak.Get());
        }),FMath::Max(.1f,Time),false);
        return;
    }
    FinishSearch(Player);
}
void AExtractionChest::FinishSearch(ARuinsMapCharacter* Player)
{
    const bool bFirstSearch = !bOpened;
    if (!Open(Player))
    {
        Player->NotifyRaidInteraction(TEXT("当前无法搜索容器"));
        return;
    }
    if (bFirstSearch)
    {
        // 首次搜索联动宝箱时授予对应钥匙，与单机流程保持一致。
        if (!ChainGroup.IsNone())
            for (TActorIterator<ARuinsMapDoor> It(GetWorld()); It; ++It)
                if (It->KeyId == ChainGroup) { Player->GrantKey(ChainGroup); break; }
        Player->NotifyRaidInteraction(GoldReward>0 ? FString::Printf(TEXT("已搜索 · +%d 金币"), GoldReward) : TEXT("已搜索 · ")+LootLabel());
    }
    else
    {
        Player->NotifyRaidInteraction(TEXT("正在查看容器 · 拖拽物品进行搜刮"));
    }
}

float AExtractionChest::GetInteractionRadius_Implementation()
{
    return 220.f;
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

AExtractionFogZone::AExtractionFogZone()
{
 PrimaryActorTick.bCanEverTick=true;
 bReplicates=true;
 // 视觉体积盒：默认用引擎自带半透明无光照材质，颜色由 Color 参数的 A 通道控制透明度
 static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));
 static ConstructorHelpers::FObjectFinder<UMaterialInterface> FogMat(TEXT("/Engine/EngineDebugMaterials/M_SimpleUnlitTranslucent.M_SimpleUnlitTranslucent"));
 FogVolume=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("FogVolume"));
 FogVolume->SetupAttachment(Bounds);
 if (CubeMesh.Succeeded()) FogVolume->SetStaticMesh(CubeMesh.Object);
 if (FogMat.Succeeded()) FogVolume->SetMaterial(0, FogMat.Object);
 FogVolume->SetCollisionEnabled(ECollisionEnabled::NoCollision);
 FogVolume->SetGenerateOverlapEvents(false);
 FogVolume->SetCastShadow(false);
 FogVolume->SetCanEverAffectNavigation(false);
 FogVolume->bReceivesDecals=false;
 FogVolume->SetVisibility(false);
 FogVolume->SetRelativeLocation(FVector::ZeroVector);
}
void AExtractionFogZone::EnsureFogMID()
{
 if (!FogMID && FogVolume)
 {
  FogMID=FogVolume->CreateDynamicMaterialInstance(0);
 }
}
void AExtractionFogZone::BeginPlay()
{
 Super::BeginPlay();
 EnsureFogMID();
 UpdateFogVisual();
}
void AExtractionFogZone::OnConstruction(const FTransform& Transform)
{
 Super::OnConstruction(Transform);
 // 编辑器里也要能看见体积盒，方便摆放和检查覆盖范围
 EnsureFogMID();
 UpdateFogVisual();
}
void AExtractionFogZone::UpdateFogVisual()
{
 if (!FogVolume) return;
 // 区域范围存的是半尺寸；引擎 Cube 资产是 100x100x100，所以缩放 = 半尺寸/50
 const FVector Ext = Bounds ? Bounds->GetUnscaledBoxExtent() : FVector(200.f,200.f,150.f);
 FogVolume->SetRelativeScale3D(FVector(
  FMath::Max(1.f,Ext.X)/50.f, FMath::Max(1.f,Ext.Y)/50.f, FMath::Max(1.f,Ext.Z)/50.f));

 // 编辑器中始终显示（淡蓝预览）；运行时仅预警/激活时显示
 const bool bGame = GetWorld() && GetWorld()->IsGameWorld();
 FogVolume->SetVisibility(bGame ? (bActive || bWarning) : true);
 if (FogMID)
 {
  FLinearColor C;
  if (!bGame)      C = EditorPreviewColor;
  else if (bActive) C = ActiveColor;
  else              C = WarningColor;
  FogMID->SetVectorParameterValue(TEXT("Color"), C);
 }
}
void AExtractionFogZone::OnRep_FogState()
{
 EnsureFogMID();
 OnFogChanged();
 UpdateFogVisual();
}
void AExtractionFogZone::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
 Super::GetLifetimeReplicatedProps(OutLifetimeProps);
 DOREPLIFETIME(AExtractionFogZone, bActive);
 DOREPLIFETIME(AExtractionFogZone, bWarning);
 DOREPLIFETIME(AExtractionFogZone, FogElapsed);
}
void AExtractionFogZone::Tick(float DeltaSeconds)
{
 Super::Tick(DeltaSeconds);
 ASurvivalGameMode* Mode=GetWorld()->GetAuthGameMode<ASurvivalGameMode>();
 if (!HasAuthority() || !Mode || !Mode->IsRunning()) return;
 FogElapsed=Mode->Elapsed;
 const bool Active=Mode->Elapsed>=ActivateAt;
 const bool Warning=!Active && Mode->Elapsed>=ActivateAt-FMath::Max(0.f,WarningSeconds);
 if (Active!=bActive || Warning!=bWarning)
 {
  bActive=Active; bWarning=Warning;
  OnFogChanged();
  UpdateFogVisual();
  ForceNetUpdate();
 }
 // 每个有效参与者独立判断毒雾与安全区；死亡/已撤离/已结算角色由 IsActiveRaidPlayer 排除。
 for (TActorIterator<ARuinsMapCharacter> It(GetWorld()); It; ++It)
 {
  ARuinsMapCharacter* Player=*It;
  if (!Mode->IsActiveRaidPlayer(Player)) continue;
  bool bSafe=false;
  for (TActorIterator<AExtractionZone> Zone(GetWorld()); Zone; ++Zone)
   if (!Zone->IsA<AExtractionFogZone>() && Zone->ContainsPlayer(Player)) { bSafe=true; break; }
  if (bActive && !bSafe && ContainsPlayer(Player))
   UGameplayStatics::ApplyDamage(Player,FMath::Max(0.f,DamagePerSecond)*DeltaSeconds,nullptr,this,nullptr);
 }
 if (bActive && !bTreasureSpawned && TreasureClass && Mode->Elapsed>=TreasureAt)
 {
  if(auto* Treasure=GetWorld()->SpawnActor<AExtractionChest>(TreasureClass,GetActorTransform())){
      Treasure->RelicID="MistPearl";bTreasureSpawned=true;
  }
 }
}




