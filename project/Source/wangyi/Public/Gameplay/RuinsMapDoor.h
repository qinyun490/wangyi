// 系统：游戏 / 职责：门，双叶开合、锁定/解锁、交互半径、碰撞检测 / 信号：无 / 方法：Interact, SetOpen, Unlock, InitializeLeaves, GetInteractionLocation, InteractionDistance / 依赖：AActor, AStaticMeshActor, UBoxComponent, ARuinsMapCharacter
// 挂载场景：关卡中放置门
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RuinsMapDoor.generated.h"

class AStaticMeshActor;
class UBoxComponent;
class ARuinsMapCharacter;

// Bind the two closed glTF leaves. Their mesh origins normally are the hinges.
UCLASS()
class WANGYI_API ARuinsMapDoor : public AActor
{
    GENERATED_BODY()

public:
    ARuinsMapDoor();
    virtual void Tick(float DeltaSeconds) override;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Door") FString DoorLabel = TEXT("Door");
    UPROPERTY(EditInstanceOnly, BlueprintReadWrite, Category="Door|Leaves") TObjectPtr<AStaticMeshActor> LeftLeaf;
    UPROPERTY(EditInstanceOnly, BlueprintReadWrite, Category="Door|Leaves") TObjectPtr<AStaticMeshActor> RightLeaf;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Door|Leaves") bool bUseLeafOriginsAsHinges = true;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Door|Leaves", meta=(EditCondition="!bUseLeafOriginsAsHinges")) FVector LeftHingeWorld = FVector::ZeroVector;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Door|Leaves", meta=(EditCondition="!bUseLeafOriginsAsHinges")) FVector RightHingeWorld = FVector::ZeroVector;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Door|Movement") float LeftOpenAngleDegrees = -90.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Door|Movement") float RightOpenAngleDegrees = 90.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Door|Movement", meta=(ClampMin="0", ClampMax="1")) float InitialOpenFraction = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Door|Movement", meta=(ClampMin="0.1")) float OpenSeconds = 1.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Door|Lock") bool bLocked = false;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Door|Lock") FName KeyId;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Door|Interaction", meta=(ClampMin="100")) float InteractionRadius = 350.f;
    UPROPERTY(BlueprintReadOnly, Category="Door") float OpenFraction = 0.f;
    UPROPERTY(BlueprintReadOnly, Category="Door") bool bOpen = false;

    UFUNCTION(BlueprintCallable, Category="Door") bool Interact(ARuinsMapCharacter* Player);
    UFUNCTION(BlueprintCallable, Category="Door") bool SetOpen(bool bNewOpen);
    UFUNCTION(BlueprintCallable, Category="Door") void Unlock();
    UFUNCTION(BlueprintCallable, Category="Door") void InitializeLeaves();
    UFUNCTION(BlueprintPure, Category="Door") FVector GetInteractionLocation() const;
    UFUNCTION(BlueprintPure, Category="Door") float InteractionDistance(const AActor* Player) const;

protected:
    virtual void BeginPlay() override;

private:
    UPROPERTY(Transient) TObjectPtr<UBoxComponent> LeftCollision;
    UPROPERTY(Transient) TObjectPtr<UBoxComponent> RightCollision;
    FTransform LeftClosed;
    FTransform RightClosed;
    bool bInitialized = false;
    UBoxComponent* PrepareLeaf(AStaticMeshActor* Leaf, FTransform& ClosedTransform, const TCHAR* Name);
    FTransform LeafTransform(const FTransform& Closed, const FVector& Hinge, float Angle, float Fraction) const;
    void ApplyFraction(float Fraction);
    bool IsBlockedByPawn(float Fraction) const;
};
