// 系统：交互 / 职责：统一交互接口，所有可交互物（宝箱/金币/门/商店）实现此接口，玩家侧仅依赖接口不依赖具体物品类 / 信号：无 / 方法：CanInteract, GetPrompt, Interact / 依赖：无
// 挂载场景：被所有可交互物 Actor 继承实现
// 系统：交互 / 职责：统一交互接口，所有可交互物（宝箱/金币/门/商店）实现此接口，玩家侧仅依赖接口不依赖具体物品类 / 信号：无 / 方法：CanInteract, GetPrompt, Interact / 依赖：无
// 挂载场景：被所有可交互物 Actor 继承实现
#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "IInteractableInterface.generated.h"

// 交互执行者上下文，由 MJInteractionComponent 填充
USTRUCT(BlueprintType)
struct FInteractContext
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Interaction")
	class AActor* Interactor = nullptr;

	UPROPERTY(BlueprintReadOnly, Category = "Interaction")
	class AActor* Target = nullptr;

	UPROPERTY(BlueprintReadOnly, Category = "Interaction")
	float Distance = 0.f;
};

UINTERFACE(MinimalAPI)
class WANGYI_API UInteractableInterface : public UInterface
{
	GENERATED_BODY()
};

/**
 * 可交互物接口。所有可交互物（宝箱/金币/撤离门/商店）实现此接口，
 * 玩家侧 MJInteractionComponent 仅通过此接口与物品通信，符合开闭原则。
 */
class WANGYI_API IInteractableInterface
{
	GENERATED_IINTERFACE_BODY()

public:
	// 判断执行者能否与目标交互（距离、状态、前置条件等）
	UFUNCTION(BlueprintCallable, BlueprintNativeEvent, Category = "Interaction")
	bool CanInteract(AActor* Interactor) const;

	// 返回屏幕中央交互提示文字（如"开箱"、"拾取"、"撤离"）
	UFUNCTION(BlueprintCallable, BlueprintNativeEvent, Category = "Interaction")
	FText GetPrompt() const;

	// 执行交互（由玩家按 E 调用）
	UFUNCTION(BlueprintCallable, BlueprintNativeEvent, Category = "Interaction")
	void Interact(AActor* Interactor);
};
