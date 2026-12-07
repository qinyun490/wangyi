// Fill out your copyright notice in the Description page of Project Settings.


#include  "Player/MatchPlayerState.h"
#include "Net/UnrealNetwork.h"
#include "Player/MatchPlayerController.h"
#include "UI/PlayerHUDWidget.h"

void AMatchPlayerState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AMatchPlayerState, Death);
	DOREPLIFETIME(AMatchPlayerState, Kills);
}

UPlayerHUDWidget* AMatchPlayerState::GetHUDWidget() const
{
	if (AMatchPlayerController* PC = Cast<AMatchPlayerController>(GetPlayerController()))
	{
		return PC->GetHUDWidget();
	}
	return nullptr;
}

void AMatchPlayerState::OnRep_Death()
{
	if (UPlayerHUDWidget* HUD = GetHUDWidget())
	{
		HUD->UpdateDeath(Death);
		HUD->UpdateHealth(0.f, 100.f);
	}
}

void AMatchPlayerState::OnRep_Kills()
{
	if (UPlayerHUDWidget* HUD = GetHUDWidget())
	{
		HUD->UpdateKills(Kills);
	}
}
