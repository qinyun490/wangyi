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
        TDelegate<void(float, float)> OnWindow = {}, float Rate = 1.f);
    void StopAttack();
    void SetRangedPose(bool bEnabled);
    bool IsAttacking() const { return Attack != nullptr; }
    static void ConfigureBody(ACharacter& Character, bool bFirstPerson);
protected:
    virtual void BeginPlay() override;
    virtual void TickComponent(float Delta, ELevelTick Tick, FActorComponentTickFunction* TickFunction) override;
private:
    UPROPERTY() TObjectPtr<UAnimSequence> Idle;
    UPROPERTY() TObjectPtr<UAnimSequence> Walk;
    UPROPERTY() TObjectPtr<UAnimSequence> Run;
    UPROPERTY() TObjectPtr<UAnimSequence> RangedIdle;
    UPROPERTY() TObjectPtr<UAnimSequence> RangedWalk;
    UPROPERTY() TObjectPtr<UAnimSequence> RangedRun;
    bool bRangedPose = false;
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
    float AttackRate = 1.f;
    float ReleaseTime = 0.f;
    bool bOrientBeforeAttack = false;
    float LandingRemaining = 0.f;
    bool bWasAirborne = false;
    void UpdatePose(float Delta);
};
