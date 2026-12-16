// 系统：搜刮 / 职责：战利品掉落配置（UDeveloperSettings）与世界子系统——按箱子类型/怪物配掉落池、怪物死亡时掉落材料 / 信号：无 / 方法：DropFor, Roll, Find, Stream / 依赖：UDeveloperSettings, UWorldSubsystem, UInventoryComponent
// 挂载场景：怪物（AEnemyCharacter）死亡时调用；掉落池配在 DefaultGame.ini 的 [/Script/wangyi.RaidLootSettings]
#pragma once
#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "Subsystems/WorldSubsystem.h"
#include "GameFramework/Actor.h"
#include "Inventory/ItemTypes.h"
#include "Gameplay/Interactable.h"
#include "RaidLoot.generated.h"

class UInventoryComponent;

UENUM(meta=(DisplayName="掉落稀有度"))
enum class ELootTier:uint8 { Common UMETA(DisplayName="普通"), Fine UMETA(DisplayName="精良"), Rare UMETA(DisplayName="稀有"), Epic UMETA(DisplayName="史诗"), Gold UMETA(DisplayName="传说"), Myth UMETA(DisplayName="至宝") };
USTRUCT(meta=(DisplayName="候选掉落物"))
struct FLootChoice
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, Category="候选掉落物", meta=(DisplayName="物品标识")) FName Item;
    UPROPERTY(EditAnywhere, Category="候选掉落物", meta=(DisplayName="稀有度")) ELootTier Tier=ELootTier::Common;
    UPROPERTY(EditAnywhere,meta=(DisplayName="抽取权重", ToolTip="同一稀有度内的相对权重。权重越大，抽中的机会越高。", ClampMin="1"), Category="候选掉落物") int32 Weight=1;
    UPROPERTY(EditAnywhere,meta=(DisplayName="最少数量", ClampMin="1"), Category="候选掉落物") int32 MinCount=1;
    UPROPERTY(EditAnywhere,meta=(DisplayName="最多数量", ClampMin="1"), Category="候选掉落物") int32 MaxCount=1;
};
USTRUCT(meta=(DisplayName="搜刮物品池"))
struct FRaidLootPool
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, Category="搜刮物品池", meta=(DisplayName="物品池标识")) FName ID;
    UPROPERTY(EditAnywhere, Category="搜刮物品池", meta=(DisplayName="显示名称")) FString Label;
    UPROPERTY(EditAnywhere,meta=(DisplayName="容器列数", ClampMin="1",ClampMax="8"), Category="搜刮物品池") int32 Width=4;
    UPROPERTY(EditAnywhere,meta=(DisplayName="容器行数", ClampMin="1",ClampMax="9"), Category="搜刮物品池") int32 Height=3;
    UPROPERTY(EditAnywhere,meta=(DisplayName="空箱概率", ToolTip="抽取第一份物品前判定。0 表示跳过空箱判定，1 表示一定为空。", ClampMin="0",ClampMax="1"), Category="搜刮物品池") float EmptyChance=0;
    UPROPERTY(EditAnywhere, Category="搜刮物品池", meta=(DisplayName="各稀有度权重", ToolTip="先按相对权重抽选稀有度，再从这一档的候选物品中抽选。")) TMap<ELootTier,float> TierWeights;
    UPROPERTY(EditAnywhere,meta=(DisplayName="逐份追加概率", ToolTip="第一个值是追加第二份物品的概率，后续值依次对应下一份。判定失败即停止，取值为 0 到 1。", ClampMin="0",ClampMax="1"), Category="搜刮物品池") TArray<float> ContinueChances;
    UPROPERTY(EditAnywhere,meta=(DisplayName="候选物品", TitleProperty="Item"), Category="搜刮物品池") TArray<FLootChoice> Choices;
    UPROPERTY(EditAnywhere,Category="搜索",meta=(DisplayName="首次搜索秒数",ClampMin="0")) float SearchSeconds=0;
    UPROPERTY(EditAnywhere,Category="搜索",meta=(DisplayName="消耗钥匙物品")) FName KeyItem;
    void Roll(UInventoryComponent* Grid,FRandomStream& Random,bool Single=false) const;
};
USTRUCT(meta=(DisplayName="怪物材料掉落项"))
struct FMonsterMaterialDrop
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, Category="怪物材料掉落项", meta=(DisplayName="物品标识")) FName Item;
    UPROPERTY(EditAnywhere,Category="掉落",meta=(DisplayName="本局保底击杀数（零关闭）",ClampMin="0")) int32 Guarantee=0;
    UPROPERTY(EditAnywhere,Category="掉落",meta=(DisplayName="本局最多掉落件数（零不限）",ClampMin="0")) int32 Limit=0;
    UPROPERTY(EditAnywhere,Category="掉落",meta=(DisplayName="互斥组（留空独立）")) FName Group;
    UPROPERTY(EditAnywhere,meta=(DisplayName="掉落概率", ToolTip="每种材料独立判定。0.4 表示有 40% 的概率掉落该项。", ClampMin="0",ClampMax="1"), Category="怪物材料掉落项") float Chance=1;
    UPROPERTY(EditAnywhere,meta=(DisplayName="最少数量", ToolTip="此项判定成功后，随机掉落数量的下限。", ClampMin="1",ClampMax="99"), Category="怪物材料掉落项") int32 MinCount=1;
    UPROPERTY(EditAnywhere,meta=(DisplayName="最多数量", ToolTip="此项判定成功后，随机掉落数量的上限。", ClampMin="1",ClampMax="99"), Category="怪物材料掉落项") int32 MaxCount=1;
};
USTRUCT(meta=(DisplayName="怪物掉落配置"))
struct FMonsterLootProfile : public FTableRowBase
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, Category="怪物掉落配置", meta=(DisplayName="怪物类")) TSoftClassPtr<AActor> Monster;
    UPROPERTY(EditAnywhere,meta=(DisplayName="可掉落的材料", TitleProperty="Item"), Category="怪物掉落配置") TArray<FMonsterMaterialDrop> Materials;
};
UCLASS(Config=Game,DefaultConfig,meta=(DisplayName="遗迹搜刮与地面掉落"))
class WANGYI_API URaidLootSettings:public UDeveloperSettings
{
    GENERATED_BODY()
public:
    virtual FName GetCategoryName()const override{return TEXT("Game");}
    UPROPERTY(Config,EditAnywhere,Category="怪物死亡掉落",meta=(DisplayName="各怪物掉落表", TitleProperty="Monster")) TArray<FMonsterLootProfile> MonsterDrops;
    void DropFor(AActor* Enemy) const;
    UPROPERTY(Config,EditAnywhere,Category="刷新",meta=(DisplayName="搜刮物品池", TitleProperty="ID")) TArray<FRaidLootPool> Pools;
    UPROPERTY(Config,EditAnywhere,Category="搜索",meta=(DisplayName="地面物品搜索半径", ClampMin="1")) float SearchRadius=250;
    UPROPERTY(Config,EditAnywhere,Category="搜索",meta=(DisplayName="搜索最大高差", ClampMin="1")) float SearchHeight=130;
    UPROPERTY(Config,EditAnywhere,Category="地面",meta=(DisplayName="地面物品出现概率", ClampMin="0",ClampMax="1")) float GroundChance=.55f;
    UPROPERTY(Config,EditAnywhere,Category="物品",meta=(DisplayName="物品定义表", RequiredAssetDataTags="RowStructure=/Script/wangyi.ItemDefinition")) TSoftObjectPtr<UDataTable> ItemDefinitions;
    UPROPERTY(VisibleAnywhere,Transient,Category="刷新", meta=(DisplayName="物品池检查结果")) FString PoolReport;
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
UCLASS(meta=(DisplayName="本局搜刮记录"))
class WANGYI_API URaidLootState:public UWorldSubsystem
{
    GENERATED_BODY()
public:
    int32 Seed=FMath::Rand();
    TMap<FString,FLootRecord> Records;
    // Group state survives unloading a streamed level for the duration of this run.
    TMap<FName,int32> Misses, DropCounts;
    TSet<FName> UnlockedChains;
    FRandomStream Stream(const FString& Key)const{return FRandomStream(HashCombine(Seed,GetTypeHash(Key)));}
};
UCLASS(meta=(DisplayName="地面掉落点"))
class WANGYI_API ARaidGroundLoot:public AActor, public IInteractable
{
    GENERATED_BODY()
public:
    ARaidGroundLoot();
    UPROPERTY(VisibleAnywhere, Category="地面掉落点", meta=(DisplayName="物品容器")) TObjectPtr<UInventoryComponent> Items;
    UPROPERTY(EditAnywhere,Category="搜刮", meta=(DisplayName="地面物品池标识")) FName Pool=TEXT("SurfaceGround");
    UPROPERTY(EditAnywhere,Category="搜刮",meta=(DisplayName="出现概率", ClampMin="0",ClampMax="1")) float AppearanceChance=.55f;
    UPROPERTY(EditAnywhere,Category="搜刮", meta=(DisplayName="刷新点标识")) FString PointID;
    /** 地面容器内容版本，供统一转移请求校验。 */
    UPROPERTY(Replicated, BlueprintReadOnly, Category="地面掉落点", meta=(DisplayName="容器版本")) int32 LootVersion=0;
    /** 客户端最近一次收到完整地面内容的版本。 */
    int32 SnapshotVersion=0;
    bool Reachable(const AActor* Player)const;
    void Sync();
    virtual void BeginPlay() override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

    // ==== IInteractable ====
    virtual bool CanInteract_Implementation(AActor* Interactor) override;
    virtual FString GetInteractionText_Implementation(AActor* Interactor) override;
    virtual void Interact_Implementation(AActor* Interactor) override;
    virtual float GetInteractionRadius_Implementation() override;
    virtual FVector GetInteractionLocation_Implementation() override;
private:
    UFUNCTION() void OnRep_GroundItems();
    UPROPERTY(ReplicatedUsing=OnRep_GroundItems) TArray<FInventoryItem> GroundItems;
    void UpdateVisual(const TArray<FInventoryItem>& Contents);
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Visual;
};