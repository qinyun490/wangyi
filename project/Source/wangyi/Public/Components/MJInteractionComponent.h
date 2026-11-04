// 系统：交互 / 职责：交互检测（距离/准星检测 + 调用目标 Interact） / 信号：OnInteractableChanged / 方法：TraceForInteractable, GetCurrentPrompt / 依赖：UActorComponent, IInteractableInterface
// 挂载场景：角色蓝图中作为组件
// 系统：交互 / 职责：交互检测（距离/准星检测 + 调用目标 Interact） / 信号：OnInteractableChanged / 方法：TraceForInteractable, GetCurrentPrompt / 依赖：UActorComponent, IInteractableInterface
// 挂载场景：角色蓝图中作为组件
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Interaction/IInteractableInterface.h"
#include "MJInteractionComponent.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnInteractableChanged, class AActor*, NewInteractable);

/**
 * 交互组件。负责检测玩家面前/准星内的可交互物，
 * 并通过 IInteractableInterface 统一调用交互。
 */
UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class WANGYI_API UMJInteractionComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UMJInteractionComponent();

	// ==== 配置 ====
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction")
	float InteractionDistance = 350.f; // 交互判定距离

	// ==== 事件 ====
	UPROPERTY(BlueprintAssignable, Category = "Interaction")
	FOnInteractableChanged OnInteractableChanged;

public:
	// 执行射线检测，找到准星/面前最近的可交互物
	UFUNCTION(BlueprintCallable, Category = "Interaction")
	class AActor* TraceForInteractable();

	// 获取当前可交互物的提示文字
	UFUNCTION(BlueprintCallable, Category = "Interaction")
	FText GetCurrentPrompt() const;

	// 执行交互（玩家按 E 调用）
	UFUNCTION(BlueprintCallable, Category = "Interaction")
	bool Interact();

	// 当前可交互物
	UPROPERTY(BlueprintReadOnly, Category = "Interaction")
	class AActor* CurrentInteractable = nullptr;

protected:
	virtual void TickComponent(float DeltaTime, enum ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
};
