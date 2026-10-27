// 系统: B 局内经济与带出收益
// 职责: 以单一出口管理金币、遗物快照和本局结算终态。
// 信号: RunGoldChanged / RunLootFinalized / RunLootReset。
// 方法: AddGold / TrySpendGold / CaptureSnapshot；
// 以及 FinalizeExtraction / FinalizeFailure / ResetForNewRun。
// 依赖: UInventoryComponent 提供只读物品数据；不依赖 UI 或具体拾取物。

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Inventory/RunLootTypes.h"
#include "RunLootComponent.generated.h"

class UInventoryComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(
	FRunGoldChanged, int32, CurrentGold, int32, Delta);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(
	FRunLootFinalized, ERunLootOutcome, Outcome, const FRunLootSnapshot&, Snapshot);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FRunLootReset);

UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class WANGYI_API URunLootComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	URunLootComponent();

	UPROPERTY(BlueprintAssignable, Category = "Run Loot")
	FRunGoldChanged RunGoldChanged;

	UPROPERTY(BlueprintAssignable, Category = "Run Loot")
	FRunLootFinalized RunLootFinalized;

	UPROPERTY(BlueprintAssignable, Category = "Run Loot")
	FRunLootReset RunLootReset;

	// Amount 必须大于 0；结算完成后拒绝新增金币。
	UFUNCTION(BlueprintCallable, Category = "Run Loot")
	bool AddGold(int32 Amount);

	// Amount 必须大于 0 且不超过当前余额；失败不扣款。
	UFUNCTION(BlueprintCallable, Category = "Run Loot")
	bool TrySpendGold(int32 Amount);

	UFUNCTION(BlueprintPure, Category = "Run Loot")
	int32 GetGold() const { return Gold; }

	// 返回当前金币与所有遗物；Inventory 为空时只返回金币。
	UFUNCTION(BlueprintPure, Category = "Run Loot")
	FRunLootSnapshot CaptureSnapshot(const UInventoryComponent* Inventory) const;

	// 成功撤离时只结算一次，快照包含当前金币与全部遗物。
	UFUNCTION(BlueprintCallable, Category = "Run Loot")
	bool FinalizeExtraction(const UInventoryComponent* Inventory);

	// 死亡或超时调用；收益清空且不进入局外结算。
	UFUNCTION(BlueprintCallable, Category = "Run Loot")
	bool FinalizeFailure();

	// 重开调用；清理金币、快照和终态，可开始下一局且无返回值。
	UFUNCTION(BlueprintCallable, Category = "Run Loot")
	void ResetForNewRun();

	// 已进入成功或失败终态时返回 true。
	UFUNCTION(BlueprintPure, Category = "Run Loot")
	bool IsFinalized() const { return bFinalized; }

	// 返回最近一次终态；尚未结算时 Outcome 为 None。
	UFUNCTION(BlueprintPure, Category = "Run Loot")
	FRunLootResult GetLastResult() const { return LastResult; }

private:
	bool Finalize(ERunLootOutcome Outcome, const FRunLootSnapshot& Snapshot);

	UPROPERTY(
		VisibleInstanceOnly,
		BlueprintReadOnly,
		Category = "Run Loot",
		meta = (AllowPrivateAccess = "true"))
	int32 Gold = 0;

	UPROPERTY(
		VisibleInstanceOnly,
		BlueprintReadOnly,
		Category = "Run Loot",
		meta = (AllowPrivateAccess = "true"))
	bool bFinalized = false;

	UPROPERTY(
		VisibleInstanceOnly,
		BlueprintReadOnly,
		Category = "Run Loot",
		meta = (AllowPrivateAccess = "true"))
	FRunLootResult LastResult;
};
