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
    UFUNCTION(BlueprintCallable,Category="Inventory") void ToggleStorage();
    UFUNCTION(BlueprintCallable,Category="Inventory") void CloseStorage();
    TWeakObjectPtr<class AExtractionChest> SearchedChest;
    bool CanUseLoot(class UInventoryComponent* Container)const;
    bool DropAtFeet(UInventoryComponent* From,int32 UID);
    void PickupGround(class ARaidGroundLoot* Ground);
    virtual float TakeDamage(float Damage,const FDamageEvent& Event,AController* InstigatorController,AActor* Causer) override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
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
    UPROPERTY() TObjectPtr<class AWeapon_Melee> Blade;
    TSharedPtr<SWidget> StoragePanel;
    TWeakObjectPtr<APlayerController> StorageController;
    bool CanControl() const;
    void MouseYaw(float Value);
    void MousePitch(float Value);
    void MapJump();
    void MapStopJump();
    void MapInteract();

    float ShotReady=0.f, Stamina=100.f, HealAt=0.f;
    FName PendingMedical;
    void Bandage(); void FirstAid(); void Tonic();
    void BeginMedicine(FName ID,float Seconds);
    void MapFire();
    void MapStopFire();
    void MapReload();
    void BuySpeed();
    void BuyHealth();
    void RefreshInteraction();
};

