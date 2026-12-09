// 系统：营地 / 职责：营地里的玩家角色——WSAD 走动、走到设施前按 E 交互、HUD 提示 / 信号：无 / 方法：FocusedStation, SetupPlayerInputComponent, Tick, Interact, DrawHUD / 依赖：ACharacter, ACampStation, AHUD
// 挂载场景：营地地图 L_QuestHub 的 DefaultPawn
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
public:
    virtual void DrawHUD() override;
    /** 关闭当前设施界面、回到营地房间（营地面板由 AQuestHubMode 持有）。 */
    void ReturnToHouse();
};
