// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "EnemyHealthWidget.generated.h"

class UProgressBar;

/**
 * 
 */

UCLASS(meta=(DisplayName="敌人血条"))
class WANGYI_API UEnemyHealthWidget : public UUserWidget
{
	GENERATED_BODY()

	UPROPERTY(meta = (DisplayName="生命进度条", BindWidget))
	UProgressBar* HealthBar;

public:
	void UpdateHealth(float Current, float Max);
};