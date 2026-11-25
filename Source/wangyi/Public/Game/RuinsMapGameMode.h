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
    UPROPERTY(EditDefaultsOnly, Category="Patrol") TSubclassOf<ARuinsPatrolGuard> SurfaceGuard;
    UPROPERTY(EditDefaultsOnly, Category="Patrol") TSubclassOf<ARuinsPatrolGuard> UndergroundGuard;
    float ExtractionResultSeconds = 0.f;
    bool bReturningToCamp = false;
    float PatrolLevelCheck = 0.f;
    int32 NextPatrolLevel = 0;
public:
    UPROPERTY(EditDefaultsOnly, Category="Patrol") TArray<FName> AmbushRoutes = {TEXT("D05"), TEXT("U06")};
    UPROPERTY(EditDefaultsOnly, Category="Patrol", meta=(ClampMin="0")) int32 MaxEnemiesPerLevel = 16;
    UPROPERTY(EditDefaultsOnly, Category="Patrol", meta=(ClampMin="1",ClampMax="8")) int32 SpawnBudgetPerSecond = 2;
    virtual void Tick(float DeltaSeconds) override;
    virtual bool PlayerCanRestart_Implementation(APlayerController* Player) override;
};

