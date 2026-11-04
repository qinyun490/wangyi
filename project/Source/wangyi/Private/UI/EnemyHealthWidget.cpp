// Fill out your copyright notice in the Description page of Project Settings.


#include "UI/EnemyHealthWidget.h"
#include "Components/ProgressBar.h"

void UEnemyHealthWidget::UpdateHealth(float Current, float Max)
{
	if (HealthBar && Max > 0.f)
	{
		HealthBar->SetPercent(Current / Max);
	}
}
