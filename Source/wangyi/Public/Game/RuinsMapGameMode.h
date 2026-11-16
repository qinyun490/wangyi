#pragma once

#include "CoreMinimal.h"
#include "Game/SurvivalGameMode.h"
#include "RuinsMapGameMode.generated.h"

class ARuinsPatrolGuard;

UCLASS()
class WANGYI_API ARuinsMapGameMode : public ASurvivalGameMode
{
    GENERATED_BODY()
public:
    ARuinsMapGameMode();
private:
    TSet<TWeakObjectPtr<ULevel>> PopulatedPatrolLevels;
    UPROPERTY(EditDefaultsOnly, Category="Patrol") TSubclassOf<ARuinsPatrolGuard> SurfaceGuard;
    UPROPERTY(EditDefaultsOnly, Category="Patrol") TSubclassOf<ARuinsPatrolGuard> UndergroundGuard;
    float ExtractionResultSeconds = 0.f;
    bool bReturningToCamp = false;
    float PatrolLevelCheck = 0.f;
public:
    virtual void Tick(float DeltaSeconds) override;
    virtual bool PlayerCanRestart_Implementation(APlayerController* Player) override;
};

