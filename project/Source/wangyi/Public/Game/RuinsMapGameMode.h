#pragma once

#include "CoreMinimal.h"
#include "Game/SurvivalGameMode.h"
#include "RuinsMapGameMode.generated.h"

UCLASS()
class WANGYI_API ARuinsMapGameMode : public ASurvivalGameMode
{
    GENERATED_BODY()
public:
    ARuinsMapGameMode();
    virtual void Tick(float DeltaSeconds) override;
    virtual bool PlayerCanRestart_Implementation(APlayerController* Player) override;
};
