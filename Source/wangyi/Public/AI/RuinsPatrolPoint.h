#pragma once

#include "Engine/TargetPoint.h"
#include "RuinsPatrolPoint.generated.h"

UCLASS()
class WANGYI_API ARuinsPatrolPoint : public ATargetPoint
{
    GENERATED_BODY()
public:
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Patrol") FName Route;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Patrol") int32 Order = 0;
    // The first point in sorted order defines the settings for the shared route.
    UPROPERTY(EditAnywhere, Category="Patrol", meta=(ClampMin="0",ClampMax="8")) int32 GuardCount = 1;
    UPROPERTY(EditAnywhere, Category="Patrol") bool bClosedLoop = true;
    UPROPERTY(EditAnywhere, Category="Encounter") bool bAmbush = false;
    UPROPERTY(EditAnywhere, Category="Encounter") bool bElite = false;
};
