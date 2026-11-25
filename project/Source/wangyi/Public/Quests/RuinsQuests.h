// 系统：任务 / 职责：委托与局外存档——任务定义资产、进度存档、仓库与设施等级；同时作为 GameInstanceSubsystem 提供全局访问 / 信号：无 / 方法：QuestIDs, Find, Issues, Unlocked, CheckRelationships, PostLoad / 依赖：UGameInstanceSubsystem, UDataAsset, USaveGame
// 挂载场景：随 GameInstance 常驻；任务定义资产放 /Game/Quests/DA_RuinsQuests
#pragma once
#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "GameFramework/SaveGame.h"
#include "GameFramework/GameModeBase.h"
#include "Inventory/ItemTypes.h"
#include "Quests/CampCommerce.h"
#include "RuinsQuests.generated.h"

UENUM(BlueprintType)
enum class EQuestGoal : uint8 { Kill, Deliver, SurveyExtract };
USTRUCT(BlueprintType)
struct FQuestRequirement
{
 GENERATED_BODY()
 UPROPERTY(EditAnywhere) bool bAny = false;
 UPROPERTY(EditAnywhere,meta=(GetOptions="QuestIDs")) TArray<FName> IDs;
};
USTRUCT(BlueprintType)
struct FRuinsQuest
{
 GENERATED_BODY()
 UPROPERTY(EditAnywhere) FName ID;
 UPROPERTY(EditAnywhere) FText Title;
 UPROPERTY(EditAnywhere) FText Instruction;
 UPROPERTY(EditAnywhere) bool bMain = false;
 UPROPERTY(EditAnywhere) bool bHidden = false;
 UPROPERTY(EditAnywhere) FName Chapter;
 UPROPERTY(EditAnywhere) TArray<FQuestRequirement> Requires;
 UPROPERTY(EditAnywhere) EQuestGoal Goal = EQuestGoal::Kill;
 UPROPERTY(EditAnywhere,meta=(EditCondition="Goal == EQuestGoal::Kill")) TSoftClassPtr<APawn> Enemy;
 UPROPERTY(EditAnywhere,meta=(EditCondition="Goal == EQuestGoal::Deliver")) FName Item;
 UPROPERTY(EditAnywhere,meta=(EditCondition="Goal == EQuestGoal::SurveyExtract")) FVector Site = FVector::ZeroVector;
 UPROPERTY(EditAnywhere,meta=(ClampMin="1")) int32 Count=1;
 UPROPERTY(EditAnywhere,meta=(ClampMin="0")) int32 Reward=100;
 bool Unlocked(const TSet<FName>& Done) const;
};
UCLASS(BlueprintType)
class WANGYI_API URuinsQuestList : public UDataAsset
{
 GENERATED_BODY()
public:
 UPROPERTY(EditAnywhere,meta=(TitleProperty="Title")) TArray<FRuinsQuest> Quests;
 UFUNCTION() TArray<FString> QuestIDs() const;
 const FRuinsQuest* Find(FName ID) const;
 FString Issues() const;
 UFUNCTION(CallInEditor,Category="Tasks") void CheckRelationships();
 UPROPERTY(VisibleAnywhere,Transient) FString RelationshipReport;
 virtual void PostLoad() override;
#if WITH_EDITOR
 virtual void PostEditChangeProperty(FPropertyChangedEvent& Change) override;
#endif
};
UCLASS()
class WANGYI_API URuinsQuestSave : public USaveGame
{
 GENERATED_BODY()
public:
 UPROPERTY(BlueprintReadOnly,Category="Tasks") FName Active;
 UPROPERTY(BlueprintReadOnly,Category="Tasks") int32 Progress=0;
 UPROPERTY(BlueprintReadOnly,Category="Tasks") int32 Credits=0;
 UPROPERTY(BlueprintReadOnly,Category="Tasks") TSet<FName> Completed;
 UPROPERTY(BlueprintReadOnly,Category="Tasks") TMap<FName,int32> Stash; // Legacy count-only profiles, cleared after migration.
 UPROPERTY() int32 GridVersion=0;
 UPROPERTY() int32 ShopLevel=1;
 UPROPERTY() int32 CraftLevel=1;
 UPROPERTY() int32 StorageLevel=1;
 UPROPERTY() int32 WarehouseRows=32;
 UPROPERTY() TArray<FInventoryItem> WarehouseItems;
 UPROPERTY() TArray<FInventoryItem> SafeItems;
 UPROPERTY() TArray<FInventoryItem> PackItems;
 UPROPERTY() TArray<FItemDefinition> ItemCatalog;
};
class UInventoryComponent;
UCLASS(Config=Game)
class WANGYI_API URuinsQuests : public UGameInstanceSubsystem
{
 GENERATED_BODY()
public:
 virtual void Initialize(FSubsystemCollectionBase& Collection) override;
 UPROPERTY() TObjectPtr<URuinsQuestList> List;
 UPROPERTY(BlueprintReadOnly,Category="Tasks") TObjectPtr<URuinsQuestSave> State;
 const FRuinsQuest* Active() const;
 bool Hub() const;
 UFUNCTION(BlueprintCallable,Category="Tasks") bool Accept(FName ID);
 UFUNCTION(BlueprintCallable,Category="Tasks") bool Abandon();
 UFUNCTION(BlueprintCallable,Category="Tasks") bool Claim();
 bool BeginRun(UInventoryComponent* Bag);
 UPROPERTY(BlueprintReadOnly,Category="Inventory") TObjectPtr<UInventoryComponent> Warehouse;
 UPROPERTY(BlueprintReadOnly,Category="Inventory") TObjectPtr<UInventoryComponent> Safe;
 UPROPERTY(BlueprintReadOnly,Category="Inventory") TObjectPtr<UInventoryComponent> CampPack;
 UFUNCTION(BlueprintCallable,Category="Inventory") bool TransferItem(UInventoryComponent* From,int32 UID,UInventoryComponent* To,bool Rotated,FIntPoint Cell,int32 Slot);
 UFUNCTION(BlueprintCallable,Category="Inventory") bool DepositAll();
 int32 FacilityLevel(ECampFacility Facility) const;
 FString UpgradeRequirements(ECampFacility Facility) const;
 FString UpgradeLabel(ECampFacility Facility) const;
 bool UpgradeFacility(ECampFacility Facility);
 int32 UnitSalePrice(int32 Base) const;
 int32 IngredientCount(int32 Base) const;
 FCampQuote QuoteCamp(const FCampOrder& Order) const;
 bool ConfirmCamp(const FCampOrder& Order, const FCampQuote& Displayed);
 private:
 void InitStorage();
 friend class ARuinsMapCharacter;
 bool SaveStorage();
 TWeakObjectPtr<UInventoryComponent> RunBag;
 public:
 void Kill(APawn* Pawn);
 bool SitePending() const;
 bool NearSite(const FVector& P) const;
 UFUNCTION(BlueprintCallable,Category="Tasks") bool Survey(const FVector& P);
 bool Finish(bool Success,const UInventoryComponent* Inventory);
 int32 Score(const FRuinsQuest& Q) const;
 FString Track(const UInventoryComponent* Inventory) const;
 FString Error;
private:
 UPROPERTY(Config) FString ProfileSlot=TEXT("RuinsQuestProfile01");
 bool Commit(URuinsQuestSave* Next);
 bool bRun=false;
 bool bSurveyed=false;
 bool bWritable=true;
};
UCLASS()
class WANGYI_API AQuestHubMode : public AGameModeBase
{
 GENERATED_BODY()
public:
 AQuestHubMode();
 UFUNCTION(BlueprintCallable,Category="Camp") void ShowBoard();
 UFUNCTION(BlueprintCallable,Category="Camp") void ReturnToHouse();
 bool HasCampPanel()const{return Board.IsValid();}
 UFUNCTION(BlueprintCallable,Category="Inventory") void OpenStorage();
 UFUNCTION(BlueprintCallable,Category="Commerce") void OpenCommerce(ECampAction Action);
 virtual void BeginPlay() override;
 virtual void EndPlay(const EEndPlayReason::Type Reason) override;
private:


 FString Notice;
 TSharedPtr<SWidget> Board;
};






