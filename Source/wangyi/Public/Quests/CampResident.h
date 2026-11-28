#pragma once
#include "GameFramework/Character.h"
#include "GameFramework/HUD.h"
#include "CampResident.generated.h"

UCLASS(meta=(DisplayName="营地角色"))
class WANGYI_API ACampResident : public ACharacter
{
    GENERATED_BODY()
public:
    ACampResident();
    UFUNCTION(BlueprintPure, Category="营地角色", meta=(DisplayName="当前对准的设施")) class ACampStation* FocusedStation() const;
    UFUNCTION(BlueprintCallable, Category="营地角色", meta=(DisplayName="交互")) void Interact();
protected:
    virtual void SetupPlayerInputComponent(UInputComponent* Input) override;
private:
    void CampJump();
    virtual void Tick(float DeltaSeconds) override;

};

UCLASS(meta=(DisplayName="营地交互提示"))
class WANGYI_API ACampHouseHUD : public AHUD
{
    GENERATED_BODY()
    virtual void DrawHUD() override;
};


