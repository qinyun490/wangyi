#pragma once
#include "GameFramework/Character.h"
#include "GameFramework/HUD.h"
#include "CampResident.generated.h"

UCLASS()
class WANGYI_API ACampResident : public ACharacter
{
    GENERATED_BODY()
public:
    ACampResident();
    UFUNCTION(BlueprintPure) class ACampStation* FocusedStation() const;
protected:
    virtual void SetupPlayerInputComponent(UInputComponent* Input) override;
private:
    virtual void Tick(float DeltaSeconds) override;

    UFUNCTION(BlueprintCallable) void Interact();
};

UCLASS()
class WANGYI_API ACampHouseHUD : public AHUD
{
    GENERATED_BODY()
    virtual void DrawHUD() override;
};


