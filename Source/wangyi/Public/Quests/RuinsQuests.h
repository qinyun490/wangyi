#pragma once
#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "GameFramework/SaveGame.h"
#include "Game/QuestHubMode.h"
#include "Inventory/ItemTypes.h"
#include "Quests/CampCommerce.h"
#include "Quests/CampNetworkTypes.h"
#include "Engine/EngineTypes.h"
#include "TimerManager.h"
#include "RuinsQuests.generated.h"

UENUM(BlueprintType, meta=(DisplayName="任务目标类型"))
enum class EQuestGoal : uint8 { Kill UMETA(DisplayName="击败怪物"), Deliver UMETA(DisplayName="提交物品"), SurveyExtract UMETA(DisplayName="调查并撤离") };
USTRUCT(BlueprintType, meta=(DisplayName="前置条件组"))
struct FQuestRequirement
{
 GENERATED_BODY()
 UPROPERTY(EditAnywhere, Category="前置条件组", meta=(DisplayName="完成组内任一任务即可", ToolTip="勾选时，完成本组任一任务即可。取消勾选时，需要完成本组全部任务。")) bool bAny = false;
 UPROPERTY(EditAnywhere,meta=(DisplayName="前置任务标识列表", ToolTip="从本任务列表中选择前置任务。每个条件组至少选一项。", GetOptions="QuestIDs"), Category="前置条件组") TArray<FName> IDs;
};
USTRUCT(BlueprintType, meta=(DisplayName="遗迹任务"))
struct FRuinsQuest
{
 GENERATED_BODY()
 UPROPERTY(EditAnywhere, Category="遗迹任务", meta=(DisplayName="任务标识", ToolTip="任务的唯一标识。前置条件和已有存档通过此标识关联任务。")) FName ID;
 UPROPERTY(EditAnywhere, Category="遗迹任务", meta=(DisplayName="任务标题")) FText Title;
 UPROPERTY(EditAnywhere, Category="遗迹任务", meta=(DisplayName="任务说明")) FText Instruction;
 UPROPERTY(EditAnywhere, Category="遗迹任务", meta=(DisplayName="主线任务", ToolTip="勾选为主线任务，取消勾选为支线任务。")) bool bMain = false;
 UPROPERTY(EditAnywhere, Category="遗迹任务", meta=(DisplayName="隐藏任务", ToolTip="勾选后，尚未解锁时在委托板中隐藏。")) bool bHidden = false;
 UPROPERTY(EditAnywhere, Category="遗迹任务", meta=(DisplayName="所属章节")) FName Chapter;
 UPROPERTY(EditAnywhere, Category="遗迹任务", meta=(DisplayName="前置条件组", ToolTip="每个条件组都必须满足。留空表示无需完成前置任务。")) TArray<FQuestRequirement> Requires;
 UPROPERTY(EditAnywhere, Category="遗迹任务", meta=(DisplayName="目标类型")) EQuestGoal Goal = EQuestGoal::Kill;
 UPROPERTY(EditAnywhere,meta=(DisplayName="目标怪物类", ToolTip="选择计入击败进度的怪物类。", EditCondition="Goal == EQuestGoal::Kill"), Category="遗迹任务") TSoftClassPtr<APawn> Enemy;
 UPROPERTY(EditAnywhere,meta=(DisplayName="交付物品标识", ToolTip="填写物品表中的物品标识。交付时从仓库扣除目标数量。", EditCondition="Goal == EQuestGoal::Deliver"), Category="遗迹任务") FName Item;
 UPROPERTY(EditAnywhere,meta=(DisplayName="调查地点", ToolTip="调查点在遗迹地图中的世界坐标，单位为厘米。", EditCondition="Goal == EQuestGoal::SurveyExtract"), Category="遗迹任务") FVector Site = FVector::ZeroVector;
 UPROPERTY(EditAnywhere,meta=(DisplayName="目标数量", ToolTip="击败或交付所需的总数。调查并撤离任务填 1。", ClampMin="1"), Category="遗迹任务") int32 Count=1;
 UPROPERTY(EditAnywhere,meta=(DisplayName="奖励委托币", ToolTip="在营地交付任务时获得的委托币。", ClampMin="0"), Category="遗迹任务") int32 Reward=100;
 bool Unlocked(const TSet<FName>& Done) const;
};
UCLASS(BlueprintType, meta=(DisplayName="遗迹任务列表"))
class WANGYI_API URuinsQuestList : public UDataAsset
{
 GENERATED_BODY()
public:
 UPROPERTY(EditAnywhere,meta=(DisplayName="任务列表", TitleProperty="Title"), Category="遗迹任务列表") TArray<FRuinsQuest> Quests;
 UFUNCTION() TArray<FString> QuestIDs() const;
 const FRuinsQuest* Find(FName ID) const;
 FString Issues() const;
 UFUNCTION(CallInEditor,Category="任务", meta=(DisplayName="检查任务关系", ToolTip="检查标识重复、无效前置和无法解锁的任务，并列出后续任务。")) void CheckRelationships();
 UPROPERTY(VisibleAnywhere,Transient, Category="遗迹任务列表", meta=(DisplayName="任务关系检查结果")) FString RelationshipReport;
 virtual void PostLoad() override;
#if WITH_EDITOR
 virtual void PostEditChangeProperty(FPropertyChangedEvent& Change) override;
#endif
};
UCLASS(meta=(DisplayName="任务与仓库存档"))
class WANGYI_API URuinsQuestSave : public USaveGame
{
 GENERATED_BODY()
public:
 UPROPERTY(BlueprintReadOnly,Category="任务", meta=(DisplayName="已接任务标识")) FName Active;
 UPROPERTY(BlueprintReadOnly,Category="任务", meta=(DisplayName="任务进度")) int32 Progress=0;
 UPROPERTY(BlueprintReadOnly,Category="任务", meta=(DisplayName="委托币余额")) int32 Credits=0;
 UPROPERTY(BlueprintReadOnly,Category="任务", meta=(DisplayName="已完成任务")) TSet<FName> Completed;
 UPROPERTY(BlueprintReadOnly,Category="任务", meta=(DisplayName="旧版仓库记录")) TMap<FName,int32> Stash; // 旧存档仅记录数量，转换为格子仓库后清空。
 UPROPERTY() int32 GridVersion=0;
 UPROPERTY() TArray<FName> Milestones;
    UPROPERTY() int32 ShopLevel=1;
 UPROPERTY() int32 CraftLevel=1;
 UPROPERTY() int32 StorageLevel=1;
 UPROPERTY() int32 WarehouseRows=8;
 UPROPERTY() TArray<FInventoryItem> WarehouseItems;
 UPROPERTY() TArray<FString> PendingRaidClaims;
 UPROPERTY() FGuid RaidAccountCredential;
 UPROPERTY() FString LatestRaidClaim;
 UPROPERTY() FString LatestRaidReconnect;
 UPROPERTY() TArray<FInventoryItem> SafeItems;
 UPROPERTY() TArray<FInventoryItem> PackItems;
 UPROPERTY() TArray<FItemDefinition> ItemCatalog;
};
class UInventoryComponent;
UCLASS(Config=Game, meta=(DisplayName="任务与营地管理"))
class WANGYI_API URuinsQuests : public UGameInstanceSubsystem
{
 GENERATED_BODY()
public:
 virtual void Initialize(FSubsystemCollectionBase& Collection) override;
 virtual void Deinitialize() override;
 /** 进入遗迹前记录原营地地址；网络/切换失败时用它自动返回。 */
 void SetRaidCampURL(const FString& URL);
 void ClearRaidCampURL();
 FString GetNetworkRecoveryStatus() const { return NetworkRecoveryStatus; }
 UPROPERTY() TObjectPtr<URuinsQuestList> List;
 UPROPERTY(BlueprintReadOnly,Category="任务", meta=(DisplayName="存档状态")) TObjectPtr<URuinsQuestSave> State;
 const FRuinsQuest* Active() const;
 bool Hub() const;
 UFUNCTION(BlueprintCallable,Category="任务", meta=(DisplayName="接取任务")) bool Accept(UPARAM(DisplayName="任务标识") FName ID);
 UFUNCTION(BlueprintCallable,Category="任务", meta=(DisplayName="放弃任务")) bool Abandon();
 UFUNCTION(BlueprintCallable,Category="任务", meta=(DisplayName="交付任务并领取奖励")) bool Claim();
 bool BeginRun(UInventoryComponent* Bag);
 bool UsesRemoteCamp() const;
 bool RequestRemoteCamp(const FString& Command, FSimpleDelegate Complete = {});
 FSimpleMulticastDelegate OnRemoteCampChanged;

 // ==== 营地网络层（已连接营地后走 UE RPC，HTTP 只保留注册） ====
 /** 绑定当前 Pawn 的营地网络组件；换 Pawn 或回到营地时重新绑定。 */
 void BindCampNetwork(class UCampNetworkComponent* Network);
 void UnbindCampNetwork(class UCampNetworkComponent* Network);
 /** 组件收到并合并完分页后调用：先应用快照，再执行完成回调。返回数据是否可用于打开界面。 */
 bool HandleCampNetworkResponse(const FCampCommandResponse& Response);
 /** 把服务器快照（完整或增量）应用到本地缓存；基线不一致时返回 false，由调用方刷新。 */
 bool ApplyCampSnapshot(const FCampCommandResponse& Response);
 /** 地图切换或断线时清空等待中的请求，避免过期回调操作已销毁的界面。 */
 void CancelCampNetworkRequests(const FString& Reason);
 /** 切换档案或新的营地会话开始时重置版本缓存。 */
 void ResetCampNetworkState();
 bool SelectLocalCampProfile(const FString& Name);
 bool RememberRaidAccount(const FGuid& Credential, bool bAllowSwitch = false);
 bool RememberRaidClaim(const FString& Claim, const FString& Reconnect = FString());
 bool ImportRaidClaim(const FString& Claim, const TArray<TPair<FName, int32>>& Loot);
 UPROPERTY(BlueprintReadOnly,Category="背包", meta=(DisplayName="仓库")) TObjectPtr<UInventoryComponent> Warehouse;
 UPROPERTY(BlueprintReadOnly,Category="背包", meta=(DisplayName="保险箱")) TObjectPtr<UInventoryComponent> Safe;
 UPROPERTY(BlueprintReadOnly,Category="背包", meta=(DisplayName="营地背包")) TObjectPtr<UInventoryComponent> CampPack;
 UFUNCTION(BlueprintCallable,Category="背包", meta=(DisplayName="转移物品")) bool TransferItem(UPARAM(DisplayName="来源容器") UInventoryComponent* From, UPARAM(DisplayName="实例编号") int32 UID, UPARAM(DisplayName="目标容器") UInventoryComponent* To, UPARAM(DisplayName="已旋转") bool Rotated, UPARAM(DisplayName="目标格") FIntPoint Cell, UPARAM(DisplayName="目标槽位") int32 Slot);
 UFUNCTION(BlueprintCallable,Category="背包", meta=(DisplayName="全部存入仓库")) bool DepositAll();
 int32 FacilityLevel(ECampFacility Facility) const;
 FString UpgradeRequirements(ECampFacility Facility) const;
 FString UpgradeLabel(ECampFacility Facility) const;
 bool UpgradeFacility(ECampFacility Facility);
 int32 UnitSalePrice(int32 Base) const;
 int32 IngredientCount(int32 Base) const;
 FCampQuote QuoteCamp(const FCampOrder& Order) const;
 bool ConfirmCamp(const FCampOrder& Order, const FCampQuote& Displayed);
 private:
    friend class URaidAccountSave;
    friend class URaidDesignLibrary;
    bool bServerCampTransaction = false;
 void InitStorage();
 friend class ARuinsMapCharacter;
 bool SaveStorage();
 TWeakObjectPtr<UInventoryComponent> RunBag;
 public:
 void Kill(APawn* Pawn);
 bool SitePending() const;
 bool NearSite(const FVector& P) const;
 UFUNCTION(BlueprintCallable,Category="任务", meta=(DisplayName="调查地点")) bool Survey(UPARAM(DisplayName="调查位置") const FVector& P);
 bool Finish(bool Success,const UInventoryComponent* Inventory);
 int32 Score(const FRuinsQuest& Q) const;
 FString Track(const UInventoryComponent* Inventory) const;
 FString Error;
private:
 UPROPERTY(Config) FString ProfileSlot=TEXT("RuinsQuestProfile01");
 bool Commit(URuinsQuestSave* Next);
 bool bRemotePending = false;
 int32 RemoteCampRevision = INDEX_NONE;
 struct FPendingCampRequest
 {
     FSimpleDelegate Complete;
 };
 TMap<int32, FPendingCampRequest> CampRequests;
 TWeakObjectPtr<class UCampNetworkComponent> CampNetwork;
 mutable bool bLegacyCampWarningLogged = false;
 bool bRun=false;
 bool bSurveyed=false;
 bool bWritable=true;

 void HandleNetworkFailure(UWorld* World, class UNetDriver* Driver, ENetworkFailure::Type FailureType,
     const FString& ErrorString);
 void HandleTravelFailure(UWorld* World, ETravelFailure::Type FailureType, const FString& ErrorString);
 void ScheduleCampRecovery(const FString& Reason);
 void AttemptCampRecovery();
 FString RaidCampURL;
 FString NetworkRecoveryStatus;
 int32 RecoveryAttempts = 0;
 bool bRecoveryTraveling = false;
 FTimerHandle CampRecoveryTimer;
};


