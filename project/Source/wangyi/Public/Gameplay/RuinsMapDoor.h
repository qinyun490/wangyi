// 系统：游戏 / 职责：门，双叶开合、锁定/解锁、交互半径、碰撞检测 / 信号：无 / 方法：Interact, SetOpen, Unlock, InitializeLeaves, GetInteractionLocation, InteractionDistance / 依赖：AActor, AStaticMeshActor, UBoxComponent, ARuinsMapCharacter
// 挂载场景：关卡中放置门
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Gameplay/Interactable.h"
#include "RuinsMapDoor.generated.h"

class AStaticMeshActor;
class UBoxComponent;
class ARuinsMapCharacter;

// 指定关闭时的两侧门扇，模型原点通常位于铰链处。
UCLASS(meta=(DisplayName="遗迹交互门"))
class WANGYI_API ARuinsMapDoor : public AActor, public IInteractable
{
    GENERATED_BODY()

public:
    ARuinsMapDoor();
    virtual void Tick(float DeltaSeconds) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="门", meta=(DisplayName="门的名称")) FString DoorLabel = TEXT("Door");
    UPROPERTY(EditInstanceOnly, BlueprintReadWrite, Category="门|门扇", meta=(DisplayName="左门扇")) TObjectPtr<AStaticMeshActor> LeftLeaf;
    UPROPERTY(EditInstanceOnly, BlueprintReadWrite, Category="门|门扇", meta=(DisplayName="右门扇")) TObjectPtr<AStaticMeshActor> RightLeaf;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="门|门扇", meta=(DisplayName="使用门扇原点作铰链")) bool bUseLeafOriginsAsHinges = true;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="门|门扇", meta=(DisplayName="左铰链世界坐标", EditCondition="!bUseLeafOriginsAsHinges")) FVector LeftHingeWorld = FVector::ZeroVector;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="门|门扇", meta=(DisplayName="右铰链世界坐标", EditCondition="!bUseLeafOriginsAsHinges")) FVector RightHingeWorld = FVector::ZeroVector;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="门|移动", meta=(DisplayName="左门开启角度")) float LeftOpenAngleDegrees = -90.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="门|移动", meta=(DisplayName="右门开启角度")) float RightOpenAngleDegrees = 90.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="门|移动", meta=(DisplayName="初始开启比例", ClampMin="0", ClampMax="1")) float InitialOpenFraction = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="门|移动", meta=(DisplayName="开门时长（秒）", ClampMin="0.1")) float OpenSeconds = 1.f;
    UPROPERTY(ReplicatedUsing=OnRep_DoorState, EditAnywhere, BlueprintReadWrite, Category="门|门锁", meta=(DisplayName="已上锁")) bool bLocked = false;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="门|门锁", meta=(DisplayName="钥匙标识")) FName KeyId;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="门|交互", meta=(DisplayName="交互半径", ClampMin="100")) float InteractionRadius = 350.f;
    UPROPERTY(BlueprintReadOnly, Category="门", meta=(DisplayName="当前开启比例")) float OpenFraction = 0.f;
    UPROPERTY(Replicated, BlueprintReadOnly, Category="门", meta=(DisplayName="权威开启比例")) float AuthoritativeFraction = 0.f;
    UPROPERTY(ReplicatedUsing=OnRep_DoorState, BlueprintReadOnly, Category="门", meta=(DisplayName="已开启")) bool bOpen = false;
    UFUNCTION() void OnRep_DoorState();

    UFUNCTION(BlueprintCallable, Category="门", meta=(DisplayName="交互")) bool ToggleOpenForPlayer(UPARAM(DisplayName="玩家") ARuinsMapCharacter* Player);
    UFUNCTION(BlueprintCallable, Category="门", meta=(DisplayName="设置开关状态")) bool SetOpen(UPARAM(DisplayName="开启") bool bNewOpen);
    UFUNCTION(BlueprintCallable, Category="门", meta=(DisplayName="解锁")) void Unlock();
    UFUNCTION(BlueprintCallable, Category="门", meta=(DisplayName="初始化门扇")) void InitializeLeaves();
    UFUNCTION(BlueprintPure, Category="门", meta=(DisplayName="获取交互位置")) FVector GetDoorInteractionPoint() const;
    UFUNCTION(BlueprintPure, Category="门", meta=(DisplayName="交互距离")) float InteractionDistance(UPARAM(DisplayName="玩家") const AActor* Player) const;

    // ==== IInteractable ====
    virtual bool CanInteract_Implementation(AActor* Interactor) override;
    virtual FString GetInteractionText_Implementation(AActor* Interactor) override;
    virtual void Interact_Implementation(AActor* Interactor) override;
    virtual float GetInteractionRadius_Implementation() override;
    virtual FVector GetInteractionLocation_Implementation() override;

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