#pragma once
#include "Engine/StaticMeshActor.h"
#include "CampStation.generated.h"

UENUM(BlueprintType)
enum class ECampStationType : uint8 { Board, Craft, Shop, Storage, Departure };

UCLASS()
class WANGYI_API ACampStation : public AStaticMeshActor
{
    GENERATED_BODY()
public:
    UPROPERTY(EditAnywhere, Category="Camp") ECampStationType StationType = ECampStationType::Board;
    FString DisplayName() const;
};

