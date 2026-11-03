// 普通宝箱：E 交互、整批奖励原子入包、一次性开启。
// 连锁：红箱（UnlocksGroup）开启后解锁同组蓝箱（GroupID，初始锁定），解锁只发生一次。

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Interaction/InteractableInterface.h"
#include "LootChest.generated.h"

class UChestData;
class UBoxComponent;
class UStaticMeshComponent;
class ALootChest;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLootChestOpened, ALootChest*, Chest, AActor*, Interactor);

UCLASS(Blueprintable)
class WANGYI_API ALootChest : public AActor, public IInteractableInterface
{
	GENERATED_BODY()

public:
	ALootChest();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chest")
	UChestData* ChestData = nullptr;

	UPROPERTY(BlueprintReadOnly, Category = "Chest")
	bool bOpened = false;

	// 开箱成功事件；后续连锁宝箱/音效/UI 可监听，不直接依赖具体宝箱实现。
	UPROPERTY(BlueprintAssignable, Category = "Chest")
	FOnLootChestOpened OnLootChestOpened;

	UFUNCTION(BlueprintCallable, Category = "Chest")
	bool TryOpen(AActor* Interactor);

	// 本箱所属连锁组；为空表示不参与被解锁。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chest|Chain")
	FName GroupID = NAME_None;

	// 开启本箱时解锁的目标组；为空表示不触发连锁。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chest|Chain")
	FName UnlocksGroup = NAME_None;

	// 开局是否锁定（蓝箱设为 true）。锁定期间不能交互。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chest|Chain")
	bool bStartsLocked = false;

	UPROPERTY(BlueprintReadOnly, Category = "Chest|Chain")
	bool bLocked = false;

	// 解除锁定；已解锁或已开启时返回 false，不重复触发。
	UFUNCTION(BlueprintCallable, Category = "Chest|Chain")
	bool Unlock();

	// 重开用：恢复到开局锁定状态与未开启状态（需宝箱未被销毁，故连锁箱应关闭销毁）。
	UFUNCTION(BlueprintCallable, Category = "Chest|Chain")
	void ResetChest();

	// IInteractableInterface
	virtual bool CanInteract_Implementation(AActor* Interactor) const override;
	virtual FText GetPrompt_Implementation(AActor* Interactor) const override;
	virtual bool Interact_Implementation(AActor* Interactor) override;

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Chest")
	UBoxComponent* InteractionBounds;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Chest")
	UStaticMeshComponent* ChestMesh;

	// 蓝图在此播放开箱动画/音效，随后可保留或移除 Actor。
	UFUNCTION(BlueprintImplementableEvent, Category = "Chest")
	void OnOpenedVisuals(AActor* Interactor);

	virtual void BeginPlay() override;

	// 蓝图在此播放解锁提示/特效。
	UFUNCTION(BlueprintImplementableEvent, Category = "Chest|Chain")
	void OnUnlockedVisuals();

	bool HasRoomForAllLoot(AActor* Interactor) const;
	void UnlockGroupTargets();
};
