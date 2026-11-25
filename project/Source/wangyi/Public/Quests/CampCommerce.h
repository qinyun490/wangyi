// 系统：营地 / 职责：营地经济配置（UDeveloperSettings）——合成配方、商店买卖价格、设施升级材料 / 信号：无 / 方法：UpgradeMaterials, GetCategoryName / 依赖：UDeveloperSettings, FItemDefinition
// 挂载场景：配在 DefaultGame.ini 的 [/Script/wangyi.CampCommerceSettings]
#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "Inventory/ItemTypes.h"
#include "CampCommerce.generated.h"

USTRUCT()
struct FCampIngredient
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere) FName Item;
    UPROPERTY(EditAnywhere, meta=(ClampMin="1")) int32 Count = 1;
};

USTRUCT()
struct FCampRecipe
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere) FName Product;
    UPROPERTY(EditAnywhere, meta=(ClampMin="1")) int32 Yield = 1;
    UPROPERTY(EditAnywhere, meta=(TitleProperty="Item")) TArray<FCampIngredient> Materials;
};

USTRUCT()
struct FCampPrice
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere) FName Item;
    UPROPERTY(EditAnywhere) bool bSellOnly=false;
    UPROPERTY(EditAnywhere, meta=(ClampMin="1")) int32 Buy = 1;
    UPROPERTY(EditAnywhere, meta=(ClampMin="1")) int32 Sell = 1;
};

enum class ECampFacility : uint8 { Shop, Craft, Storage };

USTRUCT()
struct FCampUpgradeCosts
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere,meta=(DisplayName="升至 2 级（物品 ID → 数量）")) TMap<FName,int32> Level2;
    UPROPERTY(EditAnywhere,meta=(DisplayName="升至 3 级（物品 ID → 数量）")) TMap<FName,int32> Level3;
};

UCLASS(Config=Game, DefaultConfig, meta=(DisplayName="营地合成与商店"))
class WANGYI_API UCampCommerceSettings : public UDeveloperSettings
{
    GENERATED_BODY()
public:
    virtual FName GetCategoryName() const override { return TEXT("Game"); }
    UPROPERTY(EditAnywhere,Config,Category="合成台",meta=(TitleProperty="Product")) TArray<FCampRecipe> Recipes;
    UPROPERTY(EditAnywhere,Config,Category="商店",meta=(TitleProperty="Item")) TArray<FCampPrice> Prices;
    UPROPERTY(EditAnywhere,Config,Category="设施升级",meta=(DisplayName="商店升级材料")) FCampUpgradeCosts ShopCosts;
    UPROPERTY(EditAnywhere,Config,Category="设施升级",meta=(DisplayName="合成台升级材料")) FCampUpgradeCosts CraftCosts;
    UPROPERTY(EditAnywhere,Config,Category="设施升级",meta=(DisplayName="仓库升级材料")) FCampUpgradeCosts StorageCosts;

    const TMap<FName,int32>& UpgradeMaterials(ECampFacility Facility,int32 Level) const
    {
        const auto& Costs=Facility==ECampFacility::Shop?ShopCosts:Facility==ECampFacility::Craft?CraftCosts:StorageCosts;
        return Level==1?Costs.Level2:Costs.Level3;
    }
};

UENUM(BlueprintType)
enum class ECampAction : uint8 { Craft, Buy, Sell };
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
};

