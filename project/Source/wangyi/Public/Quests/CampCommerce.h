// 系统：营地 / 职责：营地经济配置（UDeveloperSettings）与解锁条件/配方/价格数据结构，供合成台、商店与训练界面共用 / 信号：无 / 方法：UpgradeMaterials, Check / 依赖：UDeveloperSettings, FItemDefinition, URuinsQuestSave
#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "Inventory/ItemTypes.h"
#include "CampCommerce.generated.h"

USTRUCT(meta=(DisplayName="配方原料"))
struct FCampIngredient
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, Category="配方原料", meta=(DisplayName="物品标识")) FName Item;
    UPROPERTY(EditAnywhere, meta=(DisplayName="每次合成用量", ToolTip="每次合成的基础消耗量，会受合成台等级影响。", ClampMin="1"), Category="配方原料") int32 Count = 1;
};

UENUM(meta=(ScriptName="CampRequirementKind"))
enum class ECampRequirement:uint8 {
 Shop UMETA(DisplayName="商店等级"), Craft UMETA(DisplayName="合成台等级"), Storage UMETA(DisplayName="仓库等级"),
 Quest UMETA(DisplayName="完成任务"), Stat UMETA(DisplayName="训练等级"), Escape UMETA(DisplayName="撤离次数"),
 Reputation UMETA(DisplayName="商人信誉"), Kill UMETA(DisplayName="击杀记录"), Submitted UMETA(DisplayName="累计提交"), Blueprint UMETA(DisplayName="图纸登记") };
USTRUCT()
struct FCampRequirement
{
 GENERATED_BODY()
 UPROPERTY(EditAnywhere,meta=(DisplayName="条件")) ECampRequirement Kind=ECampRequirement::Craft;
 UPROPERTY(EditAnywhere,meta=(DisplayName="任务、属性、怪物或材料标识")) FName Key;
 UPROPERTY(EditAnywhere,meta=(DisplayName="最低要求",ClampMin="1")) int32 Count=1;
 UPROPERTY(EditAnywhere,meta=(DisplayName="提示文字")) FString Hint;
};
USTRUCT()
struct FCampGate
{
 GENERATED_BODY()
 UPROPERTY(EditAnywhere,meta=(DisplayName="全部满足")) TArray<FCampRequirement> All;
 UPROPERTY(EditAnywhere,meta=(DisplayName="至少满足一项（空则忽略）")) TArray<FCampRequirement> Any;
 FString Check(const class URuinsQuestSave* State)const;
};
USTRUCT(meta=(DisplayName="合成配方"))
struct FCampRecipe : public FTableRowBase
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere,meta=(DisplayName="解锁条件")) FCampGate Gate;
    UPROPERTY(EditAnywhere,meta=(DisplayName="委托币",ClampMin="0")) int32 Fee=0;
    UPROPERTY(EditAnywhere, Category="合成配方", meta=(DisplayName="产物标识")) FName Product;
    UPROPERTY(EditAnywhere, meta=(DisplayName="每次产出数量", ClampMin="1"), Category="合成配方") int32 Yield = 1;
    UPROPERTY(EditAnywhere, meta=(DisplayName="所需原料", TitleProperty="Item"), Category="合成配方") TArray<FCampIngredient> Materials;
};

USTRUCT(meta=(DisplayName="商店定价"))
struct FCampPrice : public FTableRowBase
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere,meta=(DisplayName="购买条件")) FCampGate BuyGate;
    UPROPERTY(EditAnywhere,meta=(DisplayName="回收条件")) FCampGate SellGate;
    UPROPERTY(EditAnywhere, Category="商店定价", meta=(DisplayName="物品标识")) FName Item;
    UPROPERTY(EditAnywhere, Category="商店定价", meta=(DisplayName="仅向玩家回收", ToolTip="勾选后玩家可向商店出售此物品，但无法从商店购买。")) bool bSellOnly=false;
    UPROPERTY(EditAnywhere, meta=(DisplayName="玩家购买单价", ToolTip="玩家购买一件物品需要支付的委托币。", ClampMin="1"), Category="商店定价") int32 Buy = 1;
    UPROPERTY(EditAnywhere, meta=(DisplayName="商店回收单价", ToolTip="商店回收一件物品的基础委托币价格，会受商店等级影响。", ClampMin="1"), Category="商店定价") int32 Sell = 1;
};

enum class ECampFacility : uint8 { Shop, Craft, Storage };

USTRUCT(meta=(DisplayName="设施升级材料"))
struct FCampUpgradeCosts
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere,meta=(DisplayName="升至 2 级（物品 ID → 数量）"), Category="设施升级材料") TMap<FName,int32> Level2;
    UPROPERTY(EditAnywhere,meta=(DisplayName="升至 3 级（物品 ID → 数量）"), Category="设施升级材料") TMap<FName,int32> Level3;
};

UCLASS(Config=Game, DefaultConfig, meta=(DisplayName="营地合成与商店"))
class WANGYI_API UCampCommerceSettings : public UDeveloperSettings
{
    GENERATED_BODY()
public:
    virtual FName GetCategoryName() const override { return TEXT("Game"); }
    UPROPERTY(EditAnywhere,Config,Category="合成台",meta=(DisplayName="合成配方列表", TitleProperty="Product")) TArray<FCampRecipe> Recipes;
    UPROPERTY(EditAnywhere,Config,Category="商店",meta=(DisplayName="商品价格表", TitleProperty="Item")) TArray<FCampPrice> Prices;
    UPROPERTY(EditAnywhere,Config,Category="设施升级",meta=(DisplayName="商店升级材料")) FCampUpgradeCosts ShopCosts;
    UPROPERTY(EditAnywhere,Config,Category="设施升级",meta=(DisplayName="合成台升级材料")) FCampUpgradeCosts CraftCosts;
    UPROPERTY(EditAnywhere,Config,Category="设施升级",meta=(DisplayName="仓库升级材料")) FCampUpgradeCosts StorageCosts;

    const TMap<FName,int32>& UpgradeMaterials(ECampFacility Facility,int32 Level) const
    {
        const auto& Costs=Facility==ECampFacility::Shop?ShopCosts:Facility==ECampFacility::Craft?CraftCosts:StorageCosts;
        return Level==1?Costs.Level2:Costs.Level3;
    }
};

UENUM(BlueprintType, meta=(DisplayName="营地交易操作"))
enum class ECampAction : uint8 { Craft UMETA(DisplayName="合成"), Buy UMETA(DisplayName="购买"), Sell UMETA(DisplayName="出售") };
struct FCampOrder
{
    ECampAction Action = ECampAction::Craft;
    int32 Index = INDEX_NONE;
    int32 UID = INDEX_NONE;
    int32 Quantity = 1;
};
struct FCampQuote
{
    FString Issue;
    int32 Credits = 0;
    TArray<FInventoryItem> Items;
    TMap<int32,int32> Consumed;
    TMap<int32,int32> Added;
    FName Training;
    int32 Rank=0;
};

