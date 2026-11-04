#pragma once

#include "CoreMinimal.h"
#include "MyCharacter.h"
#include "RuinsMapCharacter.generated.h"

class UStaticMeshComponent;

// Self-contained controls for the imported map; no external Input assets required.
UCLASS()
class WANGYI_API ARuinsMapCharacter : public AMyCharacter
{
    GENERATED_BODY()

public:
    ARuinsMapCharacter();
    virtual void Tick(float DeltaSeconds) override;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Map") TObjectPtr<UStaticMeshComponent> ExplorerBody;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Map") TObjectPtr<UStaticMeshComponent> ExplorerHead;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Map|Controls") float MouseSensitivity = 1.f;
    UPROPERTY(BlueprintReadOnly, Category="Map|Interaction") FString InteractionPrompt;
    UPROPERTY(BlueprintReadOnly, Category="Map|Interaction") FString Notice;

    UFUNCTION(BlueprintCallable, Category="Map|Keys") void GrantKey(FName KeyId);
    UFUNCTION(BlueprintPure, Category="Map|Keys") bool HasKey(FName KeyId) const;
    UFUNCTION(BlueprintPure, Category="Map|Keys") int32 GetKeyCount() const { return Keys.Num(); }
    UFUNCTION(BlueprintCallable, Category="Map|Interaction") void ShowNotice(const FString& Text);

protected:
    virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;

private:
    UPROPERTY() TSet<FName> Keys;
    TWeakObjectPtr<AActor> InteractionTarget;
    float NoticeRemaining = 0.f;
    float InteractionRefresh = 0.f;
    bool CanControl() const;
    void MouseYaw(float Value);
    void MousePitch(float Value);
    void MapJump();
    void MapStopJump();
    void MapInteract();
    void MapInventory();
    void MapFire();
    void MapStopFire();
    void MapReload();
    void BuySpeed();
    void BuyHealth();
    void RefreshInteraction();
};
