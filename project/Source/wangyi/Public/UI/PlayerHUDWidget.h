// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "PlayerHUDWidget.generated.h"

class UProgressBar;
class UTextBlock;

/**
 * 
 */
UCLASS()
class WANGYI_API UPlayerHUDWidget : public UUserWidget
{
	GENERATED_BODY()
	
	UPROPERTY(meta = (BindWidget))
	UProgressBar* Health;

	UPROPERTY(meta = (BindWidget))
	UTextBlock* AmmoText;
	
	UPROPERTY(meta = (BindWidget))
	UTextBlock* Kills;
	
	UPROPERTY(meta = (BindWidget))
	UTextBlock* Death;
	
public:

	void UpdateHealth(float Current, float Max);
	void UpdateAmmo(int32 Current, int32 Max);
	void UpdateKills(int32 Current);
	void UpdateDeath(int32 Current);
};
