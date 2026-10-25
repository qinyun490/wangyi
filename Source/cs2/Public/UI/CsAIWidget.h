// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "CsAIWidget.generated.h"

class UProgressBar;

/**
 * 
 */

UCLASS()
class CS2_API UCsAIWidget : public UUserWidget
{
	GENERATED_BODY()

	UPROPERTY(meta = (BindWidget))
	UProgressBar* HealthBar;

public:
	void UpdateHealth(float Current, float Max);
};