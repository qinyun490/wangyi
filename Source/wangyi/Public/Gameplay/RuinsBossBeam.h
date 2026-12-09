#pragma once
#include "GameFramework/Actor.h"
#include "RuinsBossBeam.generated.h"

class ACombatCharacter;
class UMaterialInstanceDynamic;
class UStaticMeshComponent;

UCLASS(meta=(DisplayName="遗迹首领激光"))
class WANGYI_API ARuinsBossBeam : public AActor
{
    GENERATED_BODY()
public:
    ARuinsBossBeam();
    virtual void Tick(float DeltaSeconds) override;
    void Aim(FVector Direction, float Range, float Radius, FLinearColor Tint);
    void Pulse(float Duration);
    void UpdateBeam(ACombatCharacter* Target, float Damage, float DeltaSeconds);
    UFUNCTION(NetMulticast, Reliable) void MulticastAim(FVector Direction, float Range, float Radius, FLinearColor Tint);
    UFUNCTION(NetMulticast, Reliable) void MulticastPulse(float Duration);
private:
    void ApplyAim(FVector Direction, float Range, float Radius, FLinearColor Tint);
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Core;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Halo;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> SourceFlare;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> ImpactFlare;
    FVector Axis = FVector::ForwardVector;
    float Reach = 0, BeamRadius = 0, PulseTime = 0, PulseLength = 0, Age = 0;
    bool bHitThisPulse = false;
    bool bFired = false;
};
