#include "Game/RuinsMapGameMode.h"
#include "Characters/RuinsMapCharacter.h"
#include "UI/RuinsMapHUD.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "InputCoreTypes.h"

ARuinsMapGameMode::ARuinsMapGameMode()
{
    DefaultPawnClass = ARuinsMapCharacter::StaticClass();
    HUDClass = ARuinsMapHUD::StaticClass();
}

bool ARuinsMapGameMode::PlayerCanRestart_Implementation(APlayerController* Player)
{
    // A newly logged-in controller starts in Spectating before it has its first pawn.
    // Use the engine's readiness / spectator-only checks for this initial spawn;
    // the match-mode filter treats that temporary state as a post-death spectator.
    return Result == EExtractionResult::Waiting && AGameModeBase::PlayerCanRestart_Implementation(Player);
}

void ARuinsMapGameMode::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    // The original extraction mode disables pawn input on completion, so restart belongs to the mode.
    if (Result != EExtractionResult::Waiting && !IsRunning())
        if (APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0))
            if (PC->WasInputKeyJustPressed(EKeys::R)) RestartRun();
}
