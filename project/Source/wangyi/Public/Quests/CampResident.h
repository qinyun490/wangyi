// 系统：营地 / 职责：营地里的玩家角色——WSAD 走动、走到设施前按 E 交互、HUD 提示 / 信号：无 / 方法：FocusedStation, SetupPlayerInputComponent, Tick, Interact, DrawHUD / 依赖：ACharacter, ACampStation, AHUD
// 挂载场景：营地地图 L_QuestHub 的 DefaultPawn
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


