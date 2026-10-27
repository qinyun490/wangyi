// 普通宝箱：E 交互、整批奖励原子入包、一次性开启。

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

	bool HasRoomForAllLoot(AActor* Interactor) const;
};
