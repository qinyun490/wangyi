// Fill out your copyright notice in the Description page of Project Settings.


#include "UI/CsUserWidget.h"
#include "Components/ProgressBar.h"
#include "Components/TextBlock.h"


void UCsUserWidget::UpdateHealth(float Current, float Max)
{
	if (Health && Max > 0.f)
	{
		Health->SetPercent(Current/Max);
	}
}

void UCsUserWidget::UpdateAmmo(int32 Current, int32 Max)
{
	if (AmmoText)
	{
		AmmoText->SetText(FText::FromString(FString::Printf(TEXT("%d / %d"), Current, Max)));
	}
}

void UCsUserWidget::UpdateKills(int32 Current)
{
	if (Kills)
	{
		Kills->SetText(FText::FromString(FString::Printf(TEXT("Kills: %d"), Current)));
	}
}

void UCsUserWidget::UpdateDeath(int32 Current)
{
	if (Death)
	{
		Death->SetText(FText::FromString(FString::Printf(TEXT("Death: %d"), Current)));
	}
}
