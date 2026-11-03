// 系统: B 局内商店与临时强化
// 职责: 用局内金币购买移速/生命强化；扣款与强化只执行一次；强化仅限本局。
// 信号: OnUpgradePurchased(Kind, Amount, NewLevel)，A 绑定后改角色属性；OnPurchaseRejected。
// 方法: TryPurchase / GetLevel / GetMoveSpeedBonusPercent / GetMaxHealthBonus / ResetForNewRun。
// 依赖: URunLootComponent 作为唯一金币出口。

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Inventory/ShopTypes.h"
#include "ShopComponent.generated.h"

class URunLootComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(
	FOnUpgradePurchased, EShopUpgradeKind, Kind, int32, AmountPerLevel, int32, NewLevel);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(
	FOnPurchaseRejected, FName, OfferID, EShopPurchaseResult, Reason);

UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class WANGYI_API UShopComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UShopComponent();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shop")
	TArray<FShopOffer> Offers;

	UPROPERTY(BlueprintAssignable, Category = "Shop")
	FOnUpgradePurchased OnUpgradePurchased;

	UPROPERTY(BlueprintAssignable, Category = "Shop")
	FOnPurchaseRejected OnPurchaseRejected;

	// 校验全部通过后才扣款；失败不扣款、不升级。
	UFUNCTION(BlueprintCallable, Category = "Shop")
	EShopPurchaseResult TryPurchase(FName OfferID, URunLootComponent* RunLoot);

	UFUNCTION(BlueprintPure, Category = "Shop")
	int32 GetLevel(FName OfferID) const;

	// 所有移速商品累计加成（百分比）。
	UFUNCTION(BlueprintPure, Category = "Shop")
	int32 GetMoveSpeedBonusPercent() const;

	// 所有生命商品累计加成（点数）。
	UFUNCTION(BlueprintPure, Category = "Shop")
	int32 GetMaxHealthBonus() const;

	// 重开调用：清空全部强化等级。
	UFUNCTION(BlueprintCallable, Category = "Shop")
	void ResetForNewRun();

protected:
	virtual void BeginPlay() override;

private:
	int32 GetBonus(EShopUpgradeKind Kind) const;
	const FShopOffer* FindOffer(FName OfferID) const;

	UFUNCTION()
	void HandleRunLootReset();

	UPROPERTY(VisibleInstanceOnly, Category = "Shop")
	TMap<FName, int32> Levels;
};
