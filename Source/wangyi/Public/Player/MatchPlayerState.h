// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerState.h"
#include "MatchPlayerState.generated.h"

class UPlayerHUDWidget;

UCLASS(meta=(DisplayName="对局玩家状态"))
class WANGYI_API AMatchPlayerState : public APlayerState
{
	GENERATED_BODY()

public:
	UPROPERTY(ReplicatedUsing = OnRep_Death)
	int32 Death = 0;

	UPROPERTY(ReplicatedUsing = OnRep_Kills)
	int32 Kills = 0;

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UFUNCTION()
	void OnRep_Death();

	UFUNCTION()
	void OnRep_Kills();

private:

	UPlayerHUDWidget* GetHUDWidget() const;
};
