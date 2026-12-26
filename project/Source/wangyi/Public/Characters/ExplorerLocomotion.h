// 系统：角色 / 职责：探索者移动与跳跃动画配置（给静态网格体角色配动作） / 信号：无 / 方法：UExplorerLocomotion::ConfigureBody / 依赖：UActorComponent, UAnimSequence
#pragma once

#include "Components/ActorComponent.h"
#include "ExplorerLocomotion.generated.h"

class ACharacter;
class UAnimSequence;

UCLASS(meta=(DisplayName="探索者移动动画"))
class WANGYI_API UExplorerLocomotion : public UActorComponent
{
    GENERATED_BODY()
public:
    UExplorerLocomotion();
    bool PlayAttack(UAnimSequence* Sequence, FSimpleDelegate OnImpact,
        TDelegate<void(float, float)> OnWindow = {});
    void StopAttack();
    bool IsAttacking() const { return Attack != nullptr; }
    static void ConfigureBody(ACharacter& Character, bool bFirstPerson);
protected:
    virtual void BeginPlay() override;
    virtual void TickComponent(float Delta, ELevelTick Tick, FActorComponentTickFunction* TickFunction) override;
private:
    UPROPERTY() TObjectPtr<UAnimSequence> Idle;
    UPROPERTY() TObjectPtr<UAnimSequence> Walk;
    UPROPERTY() TObjectPtr<UAnimSequence> Run;
    UPROPERTY() TObjectPtr<UAnimSequence> Rise;
    UPROPERTY() TObjectPtr<UAnimSequence> Fall;
    UPROPERTY() TObjectPtr<UAnimSequence> Land;
    UPROPERTY(Transient) TObjectPtr<UAnimSequence> Current;
    UPROPERTY(Transient) TObjectPtr<UAnimSequence> Attack;
    FSimpleDelegate Impact;
    TDelegate<void(float, float)> AttackWindow;
    float WindowStart = 0.f;
    float WindowEnd = 0.f;
    float AttackTime = 0.f;
    float ReleaseTime = 0.f;
    bool bOrientBeforeAttack = false;
    float LandingRemaining = 0.f;
    bool bWasAirborne = false;
    // 冲刺意图短暂保持：0 体力时 bWantsToSprint 会在体力恢复/消耗周期上抖动，别让动画跟着逐帧重播。
    float SprintIntentRemaining = 0.f;
    void UpdatePose(float Delta);
};