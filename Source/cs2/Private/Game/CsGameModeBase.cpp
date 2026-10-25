#include "Game/CsGameModeBase.h"
#include "Player/CsPlayerController.h"
#include "Characters/CsSpectatorPawn.h"

ACsGameModeBase::ACsGameModeBase()
{
    PlayerControllerClass = ACsPlayerController::StaticClass();
    SpectatorClass = ACsSpectatorPawn::StaticClass();
}

void ACsGameModeBase::HandleDeath(AController* DeadController, AController* AttackController)
{
    if (APlayerController* PC = Cast<APlayerController>(DeadController))
    {
        PC->ChangeState(NAME_Spectating);
        PC->ClientGotoState(NAME_Spectating);
    }
}
bool ACsGameModeBase::PlayerCanRestart_Implementation(APlayerController* Player)
{
    // Respawn is scheduled by the mode, never by spectator input.
    return Player && !Player->IsInState(NAME_Spectating) && Super::PlayerCanRestart_Implementation(Player);
}