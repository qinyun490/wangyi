// 所有可交互物共用的最小接口。玩家侧只依赖此接口，不依赖宝箱、商店等具体类。

#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "InteractableInterface.generated.h"

class AActor;

UINTERFACE(MinimalAPI, Blueprintable)
class UInteractableInterface : public UInterface
{
	GENERATED_BODY()
};

class WANGYI_API IInteractableInterface
{
	GENERATED_BODY()

public:
	// 能否交互。例如宝箱已开启、背包已满时返回 false。
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Interaction")
	bool CanInteract(AActor* Interactor) const;
	virtual bool CanInteract_Implementation(AActor*) const
	{
		return false;
	}

	// 交互提示文案。即使 CanInteract 为 false，也可以返回不可交互的原因。
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Interaction")
	FText GetPrompt(AActor* Interactor) const;
	virtual FText GetPrompt_Implementation(AActor*) const
	{
		return FText::GetEmpty();
	}

	// 执行交互。返回 true 表示交互成功。
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Interaction")
	bool Interact(AActor* Interactor);
	virtual bool Interact_Implementation(AActor*)
	{
		return false;
	}
};
