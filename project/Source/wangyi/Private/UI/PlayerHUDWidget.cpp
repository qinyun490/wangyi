// Fill out your copyright notice in the Description page of Project Settings.


#include "UI/PlayerHUDWidget.h"
#include "Components/ProgressBar.h"
#include "Components/TextBlock.h"


void UPlayerHUDWidget::UpdateHealth(float Current, float Max)
{
	if (Health && Max > 0.f)
	{
		Health->SetPercent(Current/Max);
	}
}

void UPlayerHUDWidget::UpdateAmmo(int32 Current, int32 Max)
{
	if (AmmoText)
	{
		AmmoText->SetText(FText::FromString(FString::Printf(TEXT("%d / %d"), Current, Max)));
	}
}

void UPlayerHUDWidget::UpdateKills(int32 Current)
{
	if (Kills)
	{
		Kills->SetText(FText::FromString(FString::Printf(TEXT("Kills: %d"), Current)));
	}
}

void UPlayerHUDWidget::UpdateDeath(int32 Current)
{
	if (Death)
	{
		Death->SetText(FText::FromString(FString::Printf(TEXT("Death: %d"), Current)));
	}
}
