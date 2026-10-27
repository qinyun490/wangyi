// 系统: B 交互与物品搜集
// 职责: 把单个物品实例加入背包；支持自动靠近拾取与手动 E 交互两种模式。
// 信号: ItemPickupCollected；蓝图反馈事件 PickedUpFeedback。
// 方法: CanInteract / GetPrompt / Interact 与可直接测试的 TryPickup。
// 依赖: IInteractableInterface 与 UInventoryComponent。

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Interaction/InteractableInterface.h"
#include "ItemPickup.generated.h"

class UBoxComponent;
class UStaticMeshComponent;
class USphereComponent;
class UPrimitiveComponent;
class AItemPickup;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(
	FItemPickupCollected, AItemPickup*, Pickup, AActor*, Collector, int32, Quantity);

UCLASS(Blueprintable)
class WANGYI_API AItemPickup : public AActor, public IInteractableInterface
{
	GENERATED_BODY()

public:
	AItemPickup();

	// 拾取后进背包的物品（在编辑器/生成时设置）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pickup")
	FName ItemID = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pickup")
	int32 StackCount = 1;

	// 旧行为保持默认开启；遗物等高价值物品可关闭，强制玩家按 E 决策。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pickup")
	bool bAutoPickupOnOverlap = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pickup")
	bool bDestroyAfterPickup = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pickup|Text")
	FText PickupPrompt;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pickup|Text")
	FText InventoryFullPrompt;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pickup|Text")
	FText CollectedPrompt;

	UPROPERTY(BlueprintAssignable, Category = "Pickup")
	FItemPickupCollected ItemPickupCollected;

	// 成功时返回 true；已领取、物品无效或背包放不下时返回 false。
	UFUNCTION(BlueprintCallable, Category = "Pickup")
	bool TryPickup(AActor* Collector);

	// 已领取后返回 true，避免重复广播与重复生成物品。
	UFUNCTION(BlueprintPure, Category = "Pickup")
	bool IsCollected() const { return bCollected; }

	virtual bool CanInteract_Implementation(AActor* Interactor) const override;
	virtual FText GetPrompt_Implementation(AActor* Interactor) const override;
	virtual bool Interact_Implementation(AActor* Interactor) override;

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Pickup")
	UStaticMeshComponent* Mesh;

	// 手动交互射线命中此盒体；自动拾取仍由 Trigger 负责。
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Pickup")
	UBoxComponent* InteractionBounds;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Pickup")
	USphereComponent* Trigger;

	UFUNCTION()
	void OnOverlapBegin(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
		UPrimitiveComponent* OtherComp, int32 OtherBodyIndex,
		bool bFromSweep, const FHitResult& SweepResult);

	UFUNCTION(BlueprintImplementableEvent, Category = "Pickup")
	void PickedUpFeedback(AActor* Collector);

private:
	UPROPERTY(
		VisibleInstanceOnly,
		BlueprintReadOnly,
		Category = "Pickup",
		meta = (AllowPrivateAccess = "true"))
	bool bCollected = false;
};
