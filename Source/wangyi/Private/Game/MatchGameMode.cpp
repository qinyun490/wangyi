#include "Game/MatchGameMode.h"
#include "Player/MatchPlayerController.h"
#include "Characters/MatchSpectatorPawn.h"

AMatchGameMode::AMatchGameMode()
{
    PlayerControllerClass = AMatchPlayerController::StaticClass();
    SpectatorClass = AMatchSpectatorPawn::StaticClass();
}

void AMatchGameMode::HandleDeath(AController* DeadController, AController* AttackController)
{
    if (APlayerController* PC = Cast<APlayerController>(DeadController))
    {
        PC->ChangeState(NAME_Spectating);
        PC->ClientGotoState(NAME_Spectating);
    }
}
bool AMatchGameMode::PlayerCanRestart_Implementation(APlayerController* Player)
{
    // Respawn is scheduled by the mode, never by spectator input.
    return Player && !Player->IsInState(NAME_Spectating) && Super::PlayerCanRestart_Implementation(Player);
}