#include "Game/CsGameStateBase_SD.h"

void ACsGameStateBase_SD::BeginPlay()
{
    Super::BeginPlay();
}

void ACsGameStateBase_SD::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
}