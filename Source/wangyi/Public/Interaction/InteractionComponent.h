// 玩家侧交互检测组件：从视线方向找可交互物，缓存提示并响应 E 键。

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "InteractionComponent.generated.h"

class AActor;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(
	FOnInteractionTargetChanged, AActor*, Interactable, const FText&, Prompt);

UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class WANGYI_API UInteractionComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UInteractionComponent();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction", meta = (ClampMin = "1.0"))
	float MaxInteractionDistance = 300.f;

	// 不需要逐帧追踪；默认每 0.1 秒刷新一次准星目标。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction", meta = (ClampMin = "0.02"))
	float PromptRefreshInterval = 0.1f;

	UPROPERTY(BlueprintReadOnly, Category = "Interaction")
	AActor* CurrentInteractable = nullptr;

	UPROPERTY(BlueprintReadOnly, Category = "Interaction")
	FText CurrentPrompt;

	// 准星目标或提示变化时广播；F 角色的 HUD 可直接绑定。
	UPROPERTY(BlueprintAssignable, Category = "Interaction")
	FOnInteractionTargetChanged OnInteractionTargetChanged;

	// 立即重新检测当前准星目标
	UFUNCTION(BlueprintCallable, Category = "Interaction")
	void RefreshInteraction();

	// E 键调用；成功执行 Interact 时返回 true。
	UFUNCTION(BlueprintCallable, Category = "Interaction")
	bool TryInteract();

	UFUNCTION(BlueprintPure, Category = "Interaction")
	bool HasInteractable() const { return IsValid(CurrentInteractable); }

	UFUNCTION(BlueprintPure, Category = "Interaction")
	FText GetCurrentPrompt() const { return CurrentPrompt; }

protected:
	virtual void BeginPlay() override;
	virtual void TickComponent(
		float DeltaTime,
		ELevelTick TickType,
		FActorComponentTickFunction* ThisTickFunction) override;

private:
	void SetCurrentTarget(AActor* NewTarget, const FText& NewPrompt);
	bool CanOwnerInteractWith(AActor* Target) const;

	float RefreshAccumulator = 0.f;
};
