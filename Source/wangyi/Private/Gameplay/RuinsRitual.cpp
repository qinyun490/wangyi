#include "Gameplay/RuinsRitual.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Characters/RuinsMapCharacter.h"
#include "Game/RuinsMapGameMode.h"
#include "Kismet/GameplayStatics.h"
#include "Inventory/InventoryComponent.h"
#include "Gameplay/RaidLoot.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"
#include "Engine/StaticMesh.h"

namespace
{
void Shape(UStaticMeshComponent* Mesh, const TCHAR* Asset, FVector Scale)
{
    Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, Asset));
    Mesh->SetRelativeScale3D(Scale);
    Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Mesh->SetCanEverAffectNavigation(false);
    Mesh->SetCastShadow(false);
}
void Paint(UStaticMeshComponent* Mesh, FLinearColor Color)
{
    if(auto* Mat=Mesh->CreateAndSetMaterialInstanceDynamic(0))
        Mat->SetVectorParameterValue(TEXT("Color"), Color);
}
FLinearColor RitualColor(bool Dungeon)
{
    return Dungeon ? FLinearColor(.65f,.06f,1.f) : FLinearColor(1.f,.55f,.04f);
}
}

ARuinsSpellBolt::ARuinsSpellBolt()
{
    PrimaryActorTick.bCanEverTick=true;
    bReplicates = true;
    SetReplicateMovement(true);
    Orb=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Bolt"));
    SetRootComponent(Orb);
    Shape(Orb,TEXT("/Engine/BasicShapes/Sphere.Sphere"),FVector(.55,.16,.16));
    Glow=CreateDefaultSubobject<UPointLightComponent>(TEXT("Glow"));
    Glow->SetupAttachment(Orb);
    Glow->SetAttenuationRadius(220);
    Glow->SetIntensity(2200);
    Glow->SetCastShadows(false);
}
void ARuinsSpellBolt::Launch(AActor* Caster,ACombatCharacter* Victim,FVector Direction,float InDamage,FLinearColor Tint)
{
    SetOwner(Caster);
    Target=Victim;
    Velocity=Direction.GetSafeNormal()*1250;
    SetActorRotation(Direction.Rotation());
    Color=Tint;
    ReplicatedColor=Tint;
    Paint(Orb,Tint);
    Glow->SetLightColor(Tint);
    Damage=InDamage;
    SetLifeSpan(2.f);
}
void ARuinsSpellBolt::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ARuinsSpellBolt, ReplicatedColor);
}
void ARuinsSpellBolt::OnRep_BoltColor()
{
    Paint(Orb, ReplicatedColor);
    if (Glow) Glow->SetLightColor(ReplicatedColor);
}
void ARuinsSpellBolt::Tick(float Dt)
{
    Super::Tick(Dt);
    // 客户端只显示复制后的飞行轨迹，绝不执行权威伤害/销毁判定。
    if (!HasAuthority()) return;
    auto* Mode=GetWorld()->GetAuthGameMode<ASurvivalGameMode>();
    if(!Mode || !Mode->IsRunning() || !Target.IsValid()){Destroy();return;}
    const FVector Start=GetActorLocation(), End=Start+Velocity*Dt;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(RuinsMagic),false,GetOwner());
    Query.AddIgnoredActor(this);
    FHitResult Hit;
    FCollisionObjectQueryParams Objects;
    Objects.AddObjectTypesToQuery(ECC_WorldStatic);
    Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
    Objects.AddObjectTypesToQuery(ECC_Pawn);
    if(!GetWorld()->SweepSingleByObjectType(Hit,Start,End,FQuat::Identity,Objects,FCollisionShape::MakeSphere(8),Query))
    { SetActorLocation(End); return; }
    if(Hit.GetActor()==Target.Get())
        UGameplayStatics::ApplyDamage(Target.Get(),Damage,GetInstigatorController(),this,nullptr);
    if(auto* FX=GetWorld()->SpawnActor<ARuinsMagicFlash>(Hit.Location,FRotator::ZeroRotator))FX->Ignite(Color,85);
    Destroy();
}
ARuinsMagicFlash::ARuinsMagicFlash()
{
    PrimaryActorTick.bCanEverTick=true;
    bReplicates = true;
    Ring=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Pulse"));
    SetRootComponent(Ring);
    Shape(Ring,TEXT("/Engine/BasicShapes/Sphere.Sphere"),FVector(.1));
    Glow=CreateDefaultSubobject<UPointLightComponent>(TEXT("Flash"));
    Glow->SetupAttachment(Ring);
    Glow->SetCastShadows(false);
}
void ARuinsMagicFlash::Ignite(FLinearColor Tint,float Size)
{
    Radius=Size;
    ReplicatedColor=Tint;
    ReplicatedSize=Size;
    bReplicatedIgnited=true;
    Paint(Ring,Tint);
    Glow->SetLightColor(Tint);
    Glow->SetAttenuationRadius(Size*2.5f);
    // 给短生命周期 Actor 留出复制到客户端的窗口；视觉仍在前 0.3 秒衰减。
    SetLifeSpan(.6f);
}
void ARuinsMagicFlash::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ARuinsMagicFlash, ReplicatedColor);
    DOREPLIFETIME(ARuinsMagicFlash, ReplicatedSize);
    DOREPLIFETIME(ARuinsMagicFlash, bReplicatedIgnited);
}
void ARuinsMagicFlash::OnRep_Flash()
{
    if (!bReplicatedIgnited) return;
    Radius=ReplicatedSize;
    Paint(Ring,ReplicatedColor);
    if (Glow)
    {
        Glow->SetLightColor(ReplicatedColor);
        Glow->SetAttenuationRadius(ReplicatedSize*2.5f);
    }
}
void ARuinsMagicFlash::Tick(float Dt)
{
    Super::Tick(Dt);
    Age+=Dt;
    const float T=FMath::Clamp(Age/.3f,0.f,1.f);
    const float Scale=FMath::Max(.05f,T*Radius/50.f);
    SetActorScale3D(FVector(Scale,Scale,.045f));
    Glow->SetIntensity(3500*(1-T));
}
ARuinsCoreAltar::ARuinsCoreAltar()
{
    bReplicates = true;
    static ConstructorHelpers::FObjectFinder<UStaticMesh> SunStone(TEXT("/Game/地图/交互设施/祭坛/SM_日轮供奉台"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> VaultStone(TEXT("/Game/地图/交互设施/祭坛/SM_地牢供奉台"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> SunCore(TEXT("/Game/物品/怪物掉落/模型/SM_日轮圣卫核心"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> VaultCore(TEXT("/Game/物品/怪物掉落/模型/SM_典狱长核心"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Finish(TEXT("/Game/地图/交互设施/材质/M_供奉晶面"));
    PedestalMeshes[0]=SunStone.Object;PedestalMeshes[1]=VaultStone.Object;
    CoreMeshes[0]=SunCore.Object;CoreMeshes[1]=VaultCore.Object;
    CrystalMaterial=Finish.Object;
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Sandstone(TEXT("/Game/地图/遗迹/场景材质/MI_砂岩"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Bronze(TEXT("/Game/地图/遗迹/场景材质/MI_深色青铜"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Ivory(TEXT("/Game/地图/遗迹/场景材质/MI_礼拜堂石材"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Iron(TEXT("/Game/地图/遗迹/场景材质/MI_铁"));
    CoreSurfaceMaterials.Add(TEXT("Salvage_Sandstone"),Sandstone.Object);
    CoreSurfaceMaterials.Add(TEXT("Salvage_Bronze"),Bronze.Object);
    CoreSurfaceMaterials.Add(TEXT("Salvage_Ivory"),Ivory.Object);
    CoreSurfaceMaterials.Add(TEXT("Salvage_Iron"),Iron.Object);
    OfferingStone=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("OfferingStone"));
    SetRootComponent(OfferingStone);
    OfferingStone->SetStaticMesh(PedestalMeshes[0]);
    // 沿用祭坛模型本身的碰撞做视线命中，不额外加碰撞盒。
    OfferingStone->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    OfferingStone->SetCollisionObjectType(ECC_WorldDynamic);
    OfferingStone->SetCollisionResponseToAllChannels(ECR_Ignore);
    OfferingStone->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
    OfferingStone->SetCanEverAffectNavigation(false);
    Crystal=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("OfferingCrystal"));
    Crystal->SetupAttachment(OfferingStone);
    Crystal->SetStaticMesh(CoreMeshes[0]);
    Crystal->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    Crystal->SetCollisionObjectType(ECC_WorldDynamic);
    Crystal->SetCollisionResponseToAllChannels(ECR_Ignore);
    Crystal->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
    Crystal->SetCanEverAffectNavigation(false);
    Crystal->SetRelativeLocation(FVector(0,0,24));
    Crystal->SetRelativeScale3D(FVector(1.45));
    Glow=CreateDefaultSubobject<UPointLightComponent>(TEXT("RitualLight"));
    Glow->SetupAttachment(Crystal);
    Glow->SetRelativeLocation(FVector(0,-18,32));
    Glow->SetAttenuationRadius(480);
    Glow->SetCastShadows(false);
}
void ARuinsCoreAltar::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ARuinsCoreAltar, bDungeon);
    DOREPLIFETIME(ARuinsCoreAltar, bLit);
}

void ARuinsCoreAltar::OnRep_Configure()
{
    Configure(bDungeon, bLit);
}

void ARuinsCoreAltar::Configure(bool Dungeon,bool Lit)
{
    bDungeon=Dungeon;    bLit=Lit;
    const auto Tint=RitualColor(Dungeon);
    const int32 Region=Dungeon?1:0;
    if(OfferingStone->GetStaticMesh()!=PedestalMeshes[Region]){
        OfferingStone->EmptyOverrideMaterials();
        OfferingStone->SetStaticMesh(PedestalMeshes[Region]);
        InlayFinish=nullptr;
    }
    if(!InlayFinish){
        const int32 Slot=OfferingStone->GetMaterialIndex(TEXT("Seal"));
        if(Slot!=INDEX_NONE)InlayFinish=OfferingStone->CreateDynamicMaterialInstance(Slot);
    }
    if(InlayFinish)InlayFinish->SetScalarParameterValue(TEXT("InlayGlow"),Lit?24.f:(Dungeon?3.f:1.f));
    if(Crystal->GetStaticMesh()!=CoreMeshes[Region]){
        Crystal->EmptyOverrideMaterials();
        Crystal->SetStaticMesh(CoreMeshes[Region]);
        CrystalFinish=nullptr;
    }
    if(!CrystalFinish && CrystalMaterial){
        for(const auto& Pair:CoreSurfaceMaterials){
            const int32 Index=Crystal->GetMaterialIndex(Pair.Key);
            if(Index!=INDEX_NONE && Pair.Value)Crystal->SetMaterial(Index,Pair.Value);
        }
        const int32 Slot=Crystal->GetMaterialIndex(TEXT("Salvage_Crystal"));
        if(Slot!=INDEX_NONE)CrystalFinish=Crystal->CreateDynamicMaterialInstance(Slot,CrystalMaterial);
    }
    if(CrystalFinish){
        CrystalFinish->SetVectorParameterValue(TEXT("Color"),Tint*(Lit?1.f:.42f));
        CrystalFinish->SetScalarParameterValue(TEXT("GlowStrength"),Lit?16.f:.16f);
    }
    Crystal->SetVisibility(Lit,false);
    Glow->SetLightColor(FMath::Lerp(FLinearColor(.68f,.71f,.82f),Tint,Lit?.56f:.31f));
    Glow->SetIntensity(Lit?7100:(Dungeon?1700:450));
}
FString ARuinsCoreAltar::Prompt()const
{
    if(bLit)return TEXT("祭坛已点亮");
    return bDungeon?TEXT("E  献上典狱长核心"):TEXT("E  献上日轮圣卫核心");
}

bool ARuinsCoreAltar::CanInteract_Implementation(AActor* Interactor)
{
    const auto* Player = Cast<ARuinsMapCharacter>(Interactor);
    const auto* Mode = GetWorld() ? GetWorld()->GetAuthGameMode<ASurvivalGameMode>() : nullptr;
    return Player && Player->Health > 0.f && GetDistanceTo(Player) <= 220.f && (!Mode || Mode->IsRunning());
}

FString ARuinsCoreAltar::GetInteractionText_Implementation(AActor* Interactor)
{
    return Prompt();
}

void ARuinsCoreAltar::Interact_Implementation(AActor* Interactor)
{
    if (auto* Player = Cast<ARuinsMapCharacter>(Interactor)) Offer(Player);
}

float ARuinsCoreAltar::GetInteractionRadius_Implementation()
{
    return 220.f;
}

FVector ARuinsCoreAltar::GetInteractionLocation_Implementation()
{
    return GetActorLocation() + FVector(0.f, 0.f, 35.f);
}
void ARuinsCoreAltar::Offer(ARuinsMapCharacter* Player)
{
    auto* Mode=GetWorld()->GetAuthGameMode<ARuinsMapGameMode>();
    if(!Player || !Mode || !Mode->IsRunning() || !Mode->IsActiveRaidPlayer(Player) || Player->Health<=0 ||
       GetDistanceTo(Player)>220 || Mode->IsAltarLit(bDungeon))return;
    const FName Core=bDungeon?TEXT("B02VaultCore"):TEXT("B01SolarCore");
    auto* Bag=Player->FindComponentByClass<UInventoryComponent>();
    if(!Bag || !Bag->ConsumeOne(Core)){Player->NotifyRaidInteraction(TEXT("背包中缺少祭坛对应的核心"));return;}
    Activate(Player);
}
bool ARuinsCoreAltar::OfferDropped(ARuinsMapCharacter* Player,ARaidGroundLoot* Ground)
{
    auto* Mode=GetWorld()->GetAuthGameMode<ARuinsMapGameMode>();
    if(!Player || !Ground || !Mode || !Mode->IsRunning() || !Mode->IsActiveRaidPlayer(Player)
        || Player->Health<=0 || Mode->IsAltarLit(bDungeon) || GetDistanceTo(Ground)>180 || GetDistanceTo(Player)>220)return false;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(CoreOffering),false,Player);
    Query.AddIgnoredActor(Ground);
    // 祭坛自身参与视线查询，检测献祭路线时必须忽略自己的碰撞。
    Query.AddIgnoredActor(this);
    if(GetWorld()->LineTraceTestByChannel(Player->GetActorLocation(),GetActorLocation()+FVector(0,0,35),ECC_Visibility,Query))return false;
    if(!Ground->Items->ConsumeOne(bDungeon?TEXT("B02VaultCore"):TEXT("B01SolarCore")))return false;
    Ground->Sync();
    Activate(Player);
    return true;
}
void ARuinsCoreAltar::Activate(ARuinsMapCharacter* Player)
{
    auto* Mode=GetWorld()->GetAuthGameMode<ARuinsMapGameMode>();
    Mode->LightAltar(bDungeon);
    Configure(bDungeon,true);
    if(auto* FX=GetWorld()->SpawnActor<ARuinsMagicFlash>(GetActorLocation(),FRotator::ZeroRotator))FX->Ignite(RitualColor(bDungeon),220);
    Player->NotifyRaidInteraction(Mode->IsAltarLit(true)&&Mode->IsAltarLit(false)?TEXT("双坛共鸣 · 无冕之王将在地表日环神殿现身"):TEXT("核心已献上 · 祭坛点亮"));
}
