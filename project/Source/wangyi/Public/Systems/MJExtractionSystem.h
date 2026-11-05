// 系统：撤离 / 职责：撤离点条件化，撤离门开放时机 + 读秒结算 / 信号：OnExitOpened, OnExtractionProgress / 方法：OpenExit, StartExtraction, CancelExtraction / 依赖：AActor
// 挂载场景：主地图中作为撤离系统管理器放置
// 系统：撤离 / 职责：撤离点条件化，撤离门开放时机 + 读秒结算 / 信号：OnExitOpened, OnExtractionProgress / 方法：OpenExit, StartExtraction, CancelExtraction / 依赖：AActor
// 挂载场景：主地图中作为撤离系统管理器放置
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "MJExtractionSystem.generated.h"

// 事件：撤离门开放
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnExitOpened);

// 事件：读秒进度变化
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnExtractionProgress);

UCLASS()
class WANGYI_API AMJExtractionSystem : public AActor
{
	GENERATED_BODY()

public:
	AMJExtractionSystem();

	// 撤离开放时间（秒，从局开始计）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Extraction")
	float ExitOpenTime = 120.f;

	// 撤离读秒所需时间（秒，连续停留）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Extraction")
	float ExtractionDuration = 8.f;

	// 撤离门是否已开放
	UPROPERTY(BlueprintReadOnly, Category = "Extraction")
	bool bExitOpen = false;

	// 当前读秒进度（0-1）
	UPROPERTY(BlueprintReadOnly, Category = "Extraction")
	float ExitProgress = 0.f;

	// 是否正在读秒中
	UPROPERTY(BlueprintReadOnly, Category = "Extraction")
	bool bExtracting = false;

public:
	// 开放撤离门（由对局状态机在第2分钟调用）
	UFUNCTION(BlueprintCallable, Category = "Extraction")
	void OpenExit();

	// 开始撤离读秒（玩家进入撤离区调用）
	UFUNCTION(BlueprintCallable, Category = "Extraction")
	void StartExtraction();

	// 取消撤离读秒（玩家离开撤离区调用）
	UFUNCTION(BlueprintCallable, Category = "Extraction")
	void CancelExtraction();

	// 每帧更新读秒进度
	void TickExtraction(float DeltaSeconds);

	// 事件：撤离门开放
	UPROPERTY(BlueprintAssignable, Category = "Extraction")
	FOnExitOpened OnExitOpened;

	// 事件：读秒进度变化
	UPROPERTY(BlueprintAssignable, Category = "Extraction")
	FOnExtractionProgress OnExtractionProgress;
};
