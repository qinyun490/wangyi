// Fill out your copyright notice in the Description page of Project Settings.


#include  "Player/CsPlayerState.h"
#include "Net/UnrealNetwork.h"
#include "Player/CsPlayerController.h"
#include "UI/CsUserWidget.h"

void ACsPlayerState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ACsPlayerState, Death);
	DOREPLIFETIME(ACsPlayerState, Kills);
	DOREPLIFETIME(ACsPlayerState, Team);
	DOREPLIFETIME(ACsPlayerState, Money);
}

UCsUserWidget* ACsPlayerState::GetHUDWidget() const
{
	if (ACsPlayerController* PC = Cast<ACsPlayerController>(GetPlayerController()))
	{
		return PC->GetHUDWidget();
	}
	return nullptr;
}

void ACsPlayerState::OnRep_Death()
{
	if (UCsUserWidget* HUD = GetHUDWidget())
	{
		HUD->UpdateDeath(Death);
		HUD->UpdateHealth(0.f, 100.f);
	}
}

void ACsPlayerState::OnRep_Kills()
{
	if (UCsUserWidget* HUD = GetHUDWidget())
	{
		HUD->UpdateKills(Kills);
	}
}

void ACsPlayerState::OnRep_Team()
{
	// 骨架阶段先空着;将来做阵营 UI 时,在这里刷新阵营显示。
}

void ACsPlayerState::OnRep_Money()
{
	// 骨架阶段先空着;将来做经济 UI(买枪菜单、金钱显示)时,在这里刷新。
}
