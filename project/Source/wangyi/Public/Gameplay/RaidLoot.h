// 系统：搜刮 / 职责：战利品掉落配置（UDeveloperSettings）与世界子系统——按箱子类型/怪物配掉落池、怪物死亡时掉落材料 / 信号：无 / 方法：DropFor, Roll, Find, Stream / 依赖：UDeveloperSettings, UWorldSubsystem, UInventoryComponent
// 挂载场景：怪物（AEnemyCharacter）死亡时调用；掉落池配在 DefaultGame.ini 的 [/Script/wangyi.RaidLootSettings]
#pragma once
#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "Subsystems/WorldSubsystem.h"
#include "GameFramework/Actor.h"
#include "Inventory/ItemTypes.h"
#include "RaidLoot.generated.h"

class UInventoryComponent;

UENUM()
enum class ELootTier:uint8 { Common, Fine, Rare, Epic };
USTRUCT()
struct FLootChoice
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere) FName Item;
    UPROPERTY(EditAnywhere) ELootTier Tier=ELootTier::Common;
    UPROPERTY(EditAnywhere,meta=(ClampMin="1")) int32 Weight=1;
    UPROPERTY(EditAnywhere,meta=(ClampMin="1")) int32 MinCount=1;
    UPROPERTY(EditAnywhere,meta=(ClampMin="1")) int32 MaxCount=1;
};
USTRUCT()
struct FRaidLootPool
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere) FName ID;
    UPROPERTY(EditAnywhere) FString Label;
    UPROPERTY(EditAnywhere,meta=(ClampMin="1",ClampMax="8")) int32 Width=4;
    UPROPERTY(EditAnywhere,meta=(ClampMin="1",ClampMax="9")) int32 Height=3;
    UPROPERTY(EditAnywhere,meta=(ClampMin="0",ClampMax="1")) float EmptyChance=0;
    UPROPERTY(EditAnywhere) TMap<ELootTier,float> TierWeights;
    UPROPERTY(EditAnywhere,meta=(ClampMin="0",ClampMax="1")) TArray<float> ContinueChances;
    UPROPERTY(EditAnywhere,meta=(TitleProperty="Item")) TArray<FLootChoice> Choices;
    void Roll(UInventoryComponent* Grid,FRandomStream& Random,bool Single=false) const;
};
USTRUCT()
struct FMonsterMaterialDrop
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere) FName Item;
    UPROPERTY(EditAnywhere,meta=(ClampMin="0",ClampMax="1")) float Chance=1;
    UPROPERTY(EditAnywhere,meta=(ClampMin="1",ClampMax="99")) int32 MinCount=1;
    UPROPERTY(EditAnywhere,meta=(ClampMin="1",ClampMax="99")) int32 MaxCount=1;
};
USTRUCT()
struct FMonsterLootProfile
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere) TSoftClassPtr<AActor> Monster;
    UPROPERTY(EditAnywhere,meta=(TitleProperty="Item")) TArray<FMonsterMaterialDrop> Materials;
};
UCLASS(Config=Game,DefaultConfig,meta=(DisplayName="遗迹搜刮与地面掉落"))
class WANGYI_API URaidLootSettings:public UDeveloperSettings
{
    GENERATED_BODY()
public:
    virtual FName GetCategoryName()const override{return TEXT("Game");}
    UPROPERTY(Config,EditAnywhere,Category="怪物死亡掉落",meta=(TitleProperty="Monster")) TArray<FMonsterLootProfile> MonsterDrops;
    void DropFor(AActor* Enemy) const;
    UPROPERTY(Config,EditAnywhere,Category="刷新",meta=(TitleProperty="ID")) TArray<FRaidLootPool> Pools;
    UPROPERTY(Config,EditAnywhere,Category="搜索",meta=(ClampMin="1")) float SearchRadius=250;
    UPROPERTY(Config,EditAnywhere,Category="搜索",meta=(ClampMin="1")) float SearchHeight=130;
    UPROPERTY(Config,EditAnywhere,Category="地面",meta=(ClampMin="0",ClampMax="1")) float GroundChance=.55f;
    UPROPERTY(Config,EditAnywhere,Category="物品",meta=(RequiredAssetDataTags="RowStructure=/Script/wangyi.ItemDefinition")) TSoftObjectPtr<UDataTable> ItemDefinitions;
    UPROPERTY(VisibleAnywhere,Transient,Category="刷新") FString PoolReport;
#if WITH_EDITOR
    virtual void PostEditChangeProperty(FPropertyChangedEvent& Change)override;
#endif
    const FRaidLootPool* Find(FName ID)const;
};

struct FLootRecord
{
    TArray<FInventoryItem> Items;
    bool Searched=false;
    bool Unlocked=false;
};
UCLASS()
class WANGYI_API URaidLootState:public UWorldSubsystem
{
    GENERATED_BODY()
public:
    int32 Seed=FMath::Rand();
    TMap<FString,FLootRecord> Records;
    FRandomStream Stream(const FString& Key)const{return FRandomStream(HashCombine(Seed,GetTypeHash(Key)));}
};
UCLASS()
class WANGYI_API ARaidGroundLoot:public AActor
{
    GENERATED_BODY()
public:
    ARaidGroundLoot();
    UPROPERTY(VisibleAnywhere) TObjectPtr<UInventoryComponent> Items;
    UPROPERTY(EditAnywhere,Category="Loot") FName Pool=TEXT("SurfaceGround");
    UPROPERTY(EditAnywhere,Category="Loot",meta=(ClampMin="0",ClampMax="1")) float AppearanceChance=.55f;
    UPROPERTY(EditAnywhere,Category="Loot") FString PointID;
    bool Reachable(const AActor* Player)const;
    void Sync();
    virtual void BeginPlay() override;
private:
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Visual;
};

