// 系统：事件 / 职责：宝箱连锁事件分发，开箱→广播→同组响应，防循环触发 / 信号：OnChestOpened, OnChainTriggered / 方法：RegisterChest, TriggerChain / 依赖：UObject
// 挂载场景：主地图中作为事件分发中心放置
// 系统：事件 / 职责：宝箱连锁事件分发，开箱→广播→同组响应，防循环触发 / 信号：OnChestOpened, OnChainTriggered / 方法：RegisterChest, TriggerChain / 依赖：UObject
// 挂载场景：主地图中作为事件分发中心放置
#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "MJEventSystem.generated.h"

// 事件：宝箱被开启
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnChestOpened);

// 事件：连锁触发
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnChainTriggered);

USTRUCT(BlueprintType)
struct FChainGroupInfo
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chain")
	FName GroupID;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chain")
	TArray<class AActor*> MemberChests; // 同组宝箱列表

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chain")
	bool bTriggered = false; // 是否已触发过（防止循环）
};

UCLASS()
class WANGYI_API UMJEventSystem : public UObject
{
	GENERATED_BODY()

public:
	UMJEventSystem();

	// 连锁组配置
	UPROPERTY()
	TArray<FChainGroupInfo> ChainGroups;

public:
	// 注册宝箱到连锁组
	UFUNCTION(BlueprintCallable, Category = "Chain")
	void RegisterChest(class AActor* ChestActor, FName ChainGroupID);

	// 触发连锁：开启红箱后，同组蓝箱解锁（仅触发一次）
	UFUNCTION(BlueprintCallable, Category = "Chain")
	void TriggerChain(FName ChainGroupID, class AActor* TriggerChest);

	// 检查指定组是否已触发过
	UFUNCTION(BlueprintCallable, Category = "Chain")
	bool IsChainTriggered(FName ChainGroupID) const;

	// 事件：宝箱被开启
	UPROPERTY(BlueprintAssignable, Category = "Chain")
	FOnChestOpened OnChestOpened;

	// 事件：连锁触发
	UPROPERTY(BlueprintAssignable, Category = "Chain")
	FOnChainTriggered OnChainTriggered;
};
