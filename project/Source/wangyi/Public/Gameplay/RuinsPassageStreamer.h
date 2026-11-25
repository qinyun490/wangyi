// 系统：关卡流转 / 职责：通道关卡流式加载——玩家进通道时预载目的地、离开时卸载出发区域 / 信号：无 / 方法：BeginPlay, OnPreloadEntered, OnExitLeft / 依赖：AActor, ULevelStreaming, ATriggerBox
// 挂载场景：连接通道里，配合通道两端的触发盒
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RuinsPassageStreamer.generated.h"

class ATriggerBox;
class ULevelStreaming;

UCLASS()
class WANGYI_API ARuinsPassageStreamer : public AActor
{
	GENERATED_BODY()

protected:
	virtual void BeginPlay() override;

private:
	UPROPERTY(EditInstanceOnly, Category = "Streaming")
	TObjectPtr<ATriggerBox> TopTrigger;

	UPROPERTY(EditInstanceOnly, Category = "Streaming")
	TObjectPtr<ATriggerBox> BottomTrigger;

	UPROPERTY(Transient)
	TObjectPtr<ULevelStreaming> Surface;

	UPROPERTY(Transient)
	TObjectPtr<ULevelStreaming> Underground;

	UPROPERTY(EditInstanceOnly, Category = "Streaming")
	TObjectPtr<ATriggerBox> SurfaceExitTrigger;

	UPROPERTY(EditInstanceOnly, Category = "Streaming")
	TObjectPtr<ATriggerBox> SurfacePreloadTrigger;

	bool bPassageActive = false;

	UFUNCTION()
	void OnPreloadEntered(AActor* Trigger, AActor* OtherActor);

	UFUNCTION()
	void OnExitLeft(AActor* Trigger, AActor* OtherActor);

	UFUNCTION()
	void TryFinishPassage();

	UPROPERTY(Transient)
	TObjectPtr<ULevelStreaming> PendingExitLevel;
};
