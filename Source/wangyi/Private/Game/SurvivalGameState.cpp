#include "Game/SurvivalGameState.h"

void ASurvivalGameState::BeginPlay()
{
    Super::BeginPlay();
}

void ASurvivalGameState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
}