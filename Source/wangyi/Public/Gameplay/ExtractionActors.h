#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ExtractionActors.generated.h"
class UBoxComponent;
class ACombatCharacter;

UCLASS()
class WANGYI_API AExtractionZone : public AActor
{
 GENERATED_BODY()
public:
 AExtractionZone();
 UPROPERTY(VisibleAnywhere, BlueprintReadOnly) UBoxComponent* Bounds;
 bool ContainsPlayer(const AActor* Player) const;
};

UCLASS()
class WANGYI_API AExtractionChest : public AActor
{
 GENERATED_BODY()
public:
 AExtractionChest();
 virtual void BeginPlay() override;
 UPROPERTY(EditAnywhere,Category="Loot") FName LootPool;
 UPROPERTY(EditAnywhere,Category="Loot") FString PointID;
 UPROPERTY(EditAnywhere,Category="Loot") bool bPlaceGroundPoint=true;
 UPROPERTY(EditAnywhere,Category="Loot") FVector GroundOffset=FVector(140,0,45);
 UPROPERTY(VisibleAnywhere,Category="Loot") TObjectPtr<class UInventoryComponent> Loot;
 bool CanSearch(const AActor* Player)const;
 void SyncLoot();
 bool UnlockLinkedChests();
 FString LootLabel()const;
 UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Chest") int32 GoldReward=20;
 UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Chest") FName ChainGroup;
 UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Chest") bool bLocked=false;
 UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Chest") bool bTriggersChain=false;
 UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Chest") FName RelicID;
 UPROPERTY(BlueprintReadOnly, Category="Chest") bool bOpened=false;
 UFUNCTION(BlueprintCallable, Category="Chest") bool Open(ACombatCharacter* Player);
 UFUNCTION(BlueprintImplementableEvent, Category="Chest") void OnOpened();
 UFUNCTION(BlueprintImplementableEvent, Category="Chest") void OnUnlocked();
};

UCLASS()
class WANGYI_API AExtractionGold : public AActor
{
 GENERATED_BODY()
public:
 AExtractionGold();
 UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Loot") int32 Amount=10;
 UFUNCTION(BlueprintCallable, Category="Loot") bool Collect(ACombatCharacter* Player);
private:
 bool bCollected=false;
};

UCLASS()
class WANGYI_API AExtractionFogZone : public AExtractionZone
{
 GENERATED_BODY()
public:
 AExtractionFogZone();
 virtual void Tick(float DeltaSeconds) override;
 UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Fog") float ActivateAt=180.f;
 UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Fog") float WarningSeconds=15.f;
 UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Fog") float DamagePerSecond=3.f;
 UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Fog") TSubclassOf<AExtractionChest> TreasureClass;
 UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Fog") float TreasureAt=240.f;
 UPROPERTY(BlueprintReadOnly, Category="Fog") bool bActive=false;
 UPROPERTY(BlueprintReadOnly, Category="Fog") bool bWarning=false;
 UFUNCTION(BlueprintImplementableEvent, Category="Fog") void OnFogChanged();
private:
 bool bTreasureSpawned=false;
};

