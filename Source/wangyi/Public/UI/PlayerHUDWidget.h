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
UCLASS(meta=(DisplayName="玩家状态界面"))
class WANGYI_API UPlayerHUDWidget : public UUserWidget
{
	GENERATED_BODY()
	
	UPROPERTY(meta = (DisplayName="生命进度条", BindWidget))
	UProgressBar* Health;

	UPROPERTY(meta = (DisplayName="弹药文字", BindWidget))
	UTextBlock* AmmoText;
	
	UPROPERTY(meta = (DisplayName="击败数", BindWidget))
	UTextBlock* Kills;
	
	UPROPERTY(meta = (DisplayName="死亡次数", BindWidget))
	UTextBlock* Death;
	
public:

	void UpdateHealth(float Current, float Max);
	void UpdateAmmo(int32 Current, int32 Max);
	void UpdateKills(int32 Current);
	void UpdateDeath(int32 Current);
};
