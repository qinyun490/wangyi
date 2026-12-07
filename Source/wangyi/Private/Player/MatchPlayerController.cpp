#include "Player/MatchPlayerController.h"
#include "EnhancedInputSubsystems.h"
#include "UI/PlayerHUDWidget.h"
#include "Blueprint/UserWidget.h"
#include "Characters/RuinsMapCharacter.h"


void AMatchPlayerController::BeginPlay()
{
	Super::BeginPlay();
	
	if (!IsLocalController()) return;
	
	if (UEnhancedInputLocalPlayerSubsystem* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(GetLocalPlayer()))
	{
		if (DefaultMappingContext) Subsystem->AddMappingContext(DefaultMappingContext, 0);
	}
	
    if (HUDWidgetClass)
	{
		HUDWidget = CreateWidget<UPlayerHUDWidget>(this, HUDWidgetClass);
		if (HUDWidget)
		{
			HUDWidget->AddToViewport();
		}
	}
}

void AMatchPlayerController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);
	if (!IsLocalController()) return;
	ACombatCharacter* Ch = Cast<ACombatCharacter>(InPawn);
	if (Ch) Ch->RefreshHUD();
}
