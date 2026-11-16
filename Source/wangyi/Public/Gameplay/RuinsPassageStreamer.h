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
