#include "Gameplay/RaidLoot.h"
#include "Gameplay/RaidDesign.h"
#include "Net/UnrealNetwork.h"
#include "Inventory/InventoryComponent.h"
#include "Quests/RuinsQuests.h"
#include "Characters/RuinsMapCharacter.h"
#include "Engine/GameInstance.h"
#include "Components/StaticMeshComponent.h"
#include "Kismet/GameplayStatics.h"

const FRaidLootPool* URaidLootSettings::Find(FName ID)const
{
    if(auto* D=URaidDesign::Get())if(auto* A=D->Caches.FindRef(ID).Get())return &A->Pool;
    return Pools.FindByPredicate([ID](const auto& P){return P.ID==ID;});
}
void FRaidLootPool::Roll(UInventoryComponent* Grid,FRandomStream& Random,bool Single)const
{
    Grid->GridWidth=FMath::Clamp(Width,1,8);
    Grid->GridHeight=FMath::Clamp(Height,1,9);
    if(Random.FRand()<EmptyChance)return;
    float Continue=1.f;
    for(int32 Part=0;Part<=ContinueChances.Num();++Part)
    {
        if(Part){Continue=FMath::Clamp(ContinueChances[Part-1],0.f,Continue);if(Random.FRand()>=Continue)break;}
        float Total=0;
        for(const auto& T:TierWeights)Total+=FMath::Max(0.f,T.Value);
        if(Total<=0)break;
        float Ticket=Random.FRand()*Total;
        ELootTier Tier=ELootTier::Common;
        for(const auto& T:TierWeights){Ticket-=FMath::Max(0.f,T.Value);if(Ticket<0){Tier=T.Key;break;}}
        TArray<const FLootChoice*> Options;
        for(const auto& C:Choices)
            if(C.Tier==Tier && C.Weight>0 && Grid->GetDefinition(C.Item))Options.Add(&C);
        bool Placed=false;
        while(!Options.IsEmpty() && !Placed)
        {
            double Sum=0;for(auto C:Options)Sum+=C->Weight;
            double Draw=Random.FRand()*Sum;
            int32 Index=0;
            while(Index+1<Options.Num() && (Draw-=Options[Index]->Weight)>=0)++Index;
            auto C=Options[Index];Options.RemoveAt(Index);
            int32 Count=Random.RandRange(FMath::Max(1,C->MinCount),FMath::Max3(1,C->MinCount,C->MaxCount));
            if(Single)Count=FMath::Min(Count,Grid->GetItemMaxStack(C->Item));
            Placed=Grid->ReceiveLoot(C->Item,Count)>0;
        }
        if(!Placed || Single)break;
    }
}
ARaidGroundLoot::ARaidGroundLoot()
{
    bReplicates = true;
    Visual=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PickupMesh"));RootComponent=Visual;
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Mesh(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    if(Mesh.Succeeded())Visual->SetStaticMesh(Mesh.Object);
    Visual->SetCollisionEnabled(ECollisionEnabled::QueryOnly);Visual->SetCanEverAffectNavigation(false);
    // 用现有展示模型的碰撞做视线命中，不新增碰撞体；大小和位置即模型本身。
    Visual->SetCollisionObjectType(ECC_WorldDynamic);
    Visual->SetCollisionResponseToAllChannels(ECR_Ignore);
    Visual->SetCollisionResponseToChannel(ECC_Visibility,ECR_Block);
    Items=CreateDefaultSubobject<UInventoryComponent>(TEXT("GroundStack"));Items->Slots.Reset();
}
void ARaidGroundLoot::BeginPlay()
{
    Super::BeginPlay();
    if(auto* GI=GetGameInstance())if(auto* Q=GI->GetSubsystem<URuinsQuests>();Q && Q->Warehouse)Items->ItemTable=Q->Warehouse->ItemTable;
    if (!HasAuthority()) return;
    if(PointID.IsEmpty())PointID=GetPathName();
    auto* State=GetWorld()->GetSubsystem<URaidLootState>();
    auto& Record=State->Records.FindOrAdd(PointID);
    if(!Record.Searched){
        auto Random=State->Stream(PointID);Record.Searched=true;
        if(Random.FRand()<AppearanceChance)
            if(auto P=GetDefault<URaidLootSettings>()->Find(Pool))P->Roll(Items,Random,true);
        Record.Items=Items->GetGridItems();
    }else Items->LoadContents(Record.Items);
    Sync();
}
void ARaidGroundLoot::Sync()
{
    if (!HasAuthority()) return;
    GroundItems = Items->GetGridItems();
    GetWorld()->GetSubsystem<URaidLootState>()->Records.FindOrAdd(PointID).Items=GroundItems;
    ++LootVersion;
    SnapshotVersion=LootVersion;
    if(GroundItems.IsEmpty()){Destroy();return;}
    UpdateVisual(GroundItems);
    ForceNetUpdate();
}

void ARaidGroundLoot::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ARaidGroundLoot, GroundItems);
    DOREPLIFETIME(ARaidGroundLoot, LootVersion);
}

void ARaidGroundLoot::OnRep_GroundItems()
{
    // RPC 结果可能已经应用了更高版本；迟到的旧数组不能覆盖新快照。
    if (LootVersion < SnapshotVersion) return;
    if (!Items->ItemTable)
        Items->ItemTable = GetDefault<URaidLootSettings>()->ItemDefinitions.LoadSynchronous();
    Items->LoadContents(GroundItems);
    SnapshotVersion=LootVersion;
    UpdateVisual(GroundItems);
}

void ARaidGroundLoot::UpdateVisual(const TArray<FInventoryItem>& Contents)
{
    Visual->SetVisibility(!Contents.IsEmpty());
    if (Contents.IsEmpty()) return;
    const FName ID=Contents[0].ItemID;
    if(auto D=Items->GetDefinition(ID);D && !D->GroundMesh.IsNull())
        if(auto Mesh=D->GroundMesh.LoadSynchronous()){Visual->SetStaticMesh(Mesh);Visual->SetWorldScale3D(FVector::OneVector);return;}
    Visual->SetWorldScale3D(ID==TEXT("SurveyBlade")?FVector(.08,.42,.09):ID==TEXT("StoneVest")?FVector(.28,.32,.15):FVector(.16,.16,.24));
}
bool ARaidGroundLoot::Reachable(const AActor* Player)const
{
    if(!IsValid(Player)||IsActorBeingDestroyed())return false;
    const auto* Settings=GetDefault<URaidLootSettings>();
    if(GetDistanceTo(Player)>Settings->SearchRadius || FMath::Abs(GetActorLocation().Z-Player->GetActorLocation().Z)>Settings->SearchHeight)return false;
    FHitResult Hit;FCollisionQueryParams Params(SCENE_QUERY_STAT(GroundLootReach),false,Player);
    return !GetWorld()->LineTraceSingleByChannel(Hit,Player->GetActorLocation(),GetActorLocation(),ECC_Visibility,Params) || Hit.GetActor()==this;
}

bool ARaidGroundLoot::CanInteract_Implementation(AActor* Interactor)
{
    return Interactor && Items && !Items->GetGridItems().IsEmpty() && Reachable(Interactor);
}

FString ARaidGroundLoot::GetInteractionText_Implementation(AActor* Interactor)
{
    return TEXT("E  拾取");
}

void ARaidGroundLoot::Interact_Implementation(AActor* Interactor)
{
    // 拾取本身在 PickupGround 内再次检查权威端、距离和背包空间。
    if (auto* Player = Cast<ARuinsMapCharacter>(Interactor)) Player->PickupGround(this);
}

float ARaidGroundLoot::GetInteractionRadius_Implementation()
{
    return FMath::Max(1.f, GetDefault<URaidLootSettings>()->SearchRadius);
}

FVector ARaidGroundLoot::GetInteractionLocation_Implementation()
{
    return GetActorLocation();
}


#if WITH_EDITOR
void URaidLootSettings::PostEditChangeProperty(FPropertyChangedEvent& Change)
{
    TSet<FName> Names;TArray<FString> Errors;
    for(const auto& P:Pools){
        if(P.ID.IsNone() || Names.Contains(P.ID))Errors.Add(TEXT("物品池 ID 为空或重复：")+P.ID.ToString());
        Names.Add(P.ID);
        float Previous=1.f;
        for(float Chance:P.ContinueChances){
            if(Chance<0 || Chance>Previous){Errors.Add(P.ID.ToString()+TEXT("：续刷概率须在 0～1 内且逐份不增"));break;}
            Previous=Chance;
        }
        float Sum=0;
        for(auto& T:P.TierWeights){
            if(T.Value<=0)continue;
            Sum+=T.Value;
            if(!P.Choices.ContainsByPredicate([&](const FLootChoice& C){return C.Tier==T.Key && !C.Item.IsNone() && C.Weight>0;}))
                Errors.Add(P.ID.ToString()+TEXT("：有权重的稀有度缺少候选物品"));
        }
        if(Sum<=0)Errors.Add(P.ID.ToString()+TEXT("：需要至少一个稀有度权重"));
    }
    PoolReport=Errors.IsEmpty()?TEXT("配置有效"):FString::Join(Errors,TEXT("；"));
    Super::PostEditChangeProperty(Change);
}
#endif

void URaidLootSettings::DropFor(AActor* Enemy) const
{
    if (!IsValid(Enemy) || !Enemy->HasAuthority()) return;
    const FMonsterLootProfile* Profile=nullptr;
    auto* D=URaidDesign::Get();
    if(D && D->Monsters){
        D->Monsters->ForeachRow<FMonsterLootProfile>(TEXT("掉落"),[&](FName,const FMonsterLootProfile& Row){
            for(auto* C=Enemy->GetClass();C;C=C->GetSuperClass())if(Row.Monster.ToSoftObjectPath()==FSoftObjectPath(C))Profile=&Row;
        });
    }else for (auto* Class=Enemy->GetClass(); Class && !Profile; Class=Class->GetSuperClass())
        Profile=MonsterDrops.FindByPredicate([Class](const auto& P){return P.Monster.ToSoftObjectPath()==FSoftObjectPath(Class);});
    if (!Profile) return;
    UE_LOG(LogTemp,Verbose,TEXT("MaterialDrops %s: %d entries"),*Enemy->GetName(),Profile->Materials.Num());
    auto* World=Enemy->GetWorld();
    auto* GI=World->GetGameInstance();
    auto* Quest=GI?GI->GetSubsystem<URuinsQuests>():nullptr;
    if (!Quest || !Quest->Warehouse) return;
    auto* State=World->GetSubsystem<URaidLootState>();
    auto Random=State->Stream(FGuid::NewGuid().ToString());
    const FVector Origin=Enemy->GetActorLocation();
    FCollisionQueryParams Query(SCENE_QUERY_STAT(MaterialDrop),false,Enemy);
    TSet<FName> Groups;
    for (const auto& Row:Profile->Materials)
    {
        if(Groups.Contains(Row.Group))continue;
        int32& CountSoFar=State->DropCounts.FindOrAdd(Row.Item);
        if(Row.Limit>0 && CountSoFar>=Row.Limit)continue;
        int32& Miss=State->Misses.FindOrAdd(Row.Item);
        const float Rate=FMath::Clamp(Row.Chance*(D?D->DropScale:1.f),0.f,1.f);
        if(Rate<=0 || ((++Miss<Row.Guarantee || Row.Guarantee<=0) && Random.FRand()>=Rate))continue;
        if (Row.MinCount<1 || Row.MinCount>99 || Row.MaxCount<Row.MinCount || !Quest->Warehouse->GetDefinition(Row.Item)) continue;
        int32 Left=Random.RandRange(Row.MinCount,FMath::Min(Row.MaxCount,99));
        if(Row.Limit>0)Left=FMath::Min(Left,Row.Limit-CountSoFar);
        while (Left>0)
        {
            const int32 Count=FMath::Min(Left,FMath::Max(1,Quest->Warehouse->GetItemMaxStack(Row.Item)));
            Left-=Count;
            FVector At=Origin;
            FHitResult Floor;
            const FVector Side=Origin+FVector(Random.FRandRange(-42,42),Random.FRandRange(-42,42),0);
            const bool Free=!World->LineTraceTestByChannel(Origin,Side,ECC_Visibility,Query);
            if (!World->LineTraceSingleByChannel(Floor,Free?Side:Origin,(Free?Side:Origin)-FVector(0,0,1000),ECC_Visibility,Query))
                continue;
            At=Floor.ImpactPoint+FVector(0,0,3);
            FTransform T(At);
            auto* Ground=World->SpawnActorDeferred<ARaidGroundLoot>(ARaidGroundLoot::StaticClass(),T);
            if(!Ground)continue;
            Ground->PointID=FGuid::NewGuid().ToString();
            auto& Record=State->Records.FindOrAdd(Ground->PointID);
            FInventoryItem Item; Item.UID=1; Item.ItemID=Row.Item; Item.StackCount=Count;
            Record.Items={Item};Record.Searched=true;
            Ground->FinishSpawning(T);
            Miss=0;CountSoFar+=Count;
            if(!Row.Group.IsNone())Groups.Add(Row.Group);
        }
    }
}
