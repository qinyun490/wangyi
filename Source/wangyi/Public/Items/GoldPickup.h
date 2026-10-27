// 系统: B 交互与局内金币
// 职责: 作为可交互世界物件，把金币一次性加入执行者的 URunLootComponent。
// 信号: GoldPickupCollected；蓝图反馈事件 CollectedFeedback。
// 方法: CanInteract / GetPrompt / Interact 与可直接测试的 TryCollect。
// 依赖: IInteractableInterface 与 URunLootComponent。

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Interaction/InteractableInterface.h"
#include "GoldPickup.generated.h"

class UBoxComponent;
class URunLootComponent;
class UStaticMeshComponent;
class AGoldPickup;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(
	FGoldPickupCollected, AGoldPickup*, Pickup, AActor*, Collector, int32, Amount);

UCLASS(Blueprintable)
class WANGYI_API AGoldPickup : public AActor, public IInteractableInterface
{
	GENERATED_BODY()

public:
	AGoldPickup();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gold Pickup", meta = (ClampMin = "1"))
	int32 GoldAmount = 1;

	// 文案由蓝图或文案表资源提供，代码不硬编码动态提示。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gold Pickup|Text")
	FText ReadyPrompt;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gold Pickup|Text")
	FText CollectedPrompt;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gold Pickup|Text")
	FText UnavailablePrompt;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gold Pickup")
	bool bDestroyAfterPickup = true;

	UPROPERTY(BlueprintAssignable, Category = "Gold Pickup")
	FGoldPickupCollected GoldPickupCollected;

	// 成功时返回 true；已领取、无收益组件或数量无效时返回 false。
	UFUNCTION(BlueprintCallable, Category = "Gold Pickup")
	bool TryCollect(AActor* Collector);

	// 已领取后返回 true，避免 UI 再次提示可交互。
	UFUNCTION(BlueprintPure, Category = "Gold Pickup")
	bool IsCollected() const { return bCollected; }

	virtual bool CanInteract_Implementation(AActor* Interactor) const override;
	virtual FText GetPrompt_Implementation(AActor* Interactor) const override;
	virtual bool Interact_Implementation(AActor* Interactor) override;

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Gold Pickup")
	UBoxComponent* InteractionBounds;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Gold Pickup")
	UStaticMeshComponent* GoldMesh;

	UFUNCTION(BlueprintImplementableEvent, Category = "Gold Pickup")
	void CollectedFeedback(AActor* Collector);

private:
	URunLootComponent* FindRunLoot(AActor* Actor) const;

	UPROPERTY(
		VisibleInstanceOnly,
		BlueprintReadOnly,
		Category = "Gold Pickup",
		meta = (AllowPrivateAccess = "true"))
	bool bCollected = false;
};
