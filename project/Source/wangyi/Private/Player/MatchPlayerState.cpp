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
	DOREPLIFETIME(AMatchPlayerState, Team);
	DOREPLIFETIME(AMatchPlayerState, Money);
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

void AMatchPlayerState::OnRep_Team()
{
	// 骨架阶段先空着;将来做阵营 UI 时,在这里刷新阵营显示。
}

void AMatchPlayerState::OnRep_Money()
{
	// 骨架阶段先空着;将来做经济 UI(买枪菜单、金钱显示)时,在这里刷新。
}
